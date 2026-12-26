#include "core/HidTransport.h"
#include "core/Packet.h"
#include "core/RgbController.h"
#include "core/State.h"
#include "core/StateStore.h"
#include "daemon/AmbientSupervisor.h"
#include "daemon/DbusService.h"
#include "daemon/SleepMonitor.h"
#include "gui/DaemonClient.h"
#include "gui/TrayController.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDebug>
#include <QIcon>
#include <QImage>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTimer>

#include <array>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <grp.h>
#include <iomanip>
#include <iostream>
#include <pwd.h>
#include <sstream>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {

int g_sigPipe[2] = {-1, -1};

void unixSignalHandler(int /*sig*/) {
    const char byte = 1;
    const ssize_t ignored = ::write(g_sigPipe[0], &byte, 1);
    (void)ignored;
}

void installSignalHandlers(QCoreApplication& app, std::function<void()> onQuit) {
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, g_sigPipe) != 0) {
        qWarning().noquote() << QStringLiteral("Failed to create signal socketpair: %1")
                                    .arg(QString::fromLocal8Bit(std::strerror(errno)));
        return;
    }

    auto* notifier = new QSocketNotifier(g_sigPipe[1], QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, [notifier, onQuit = std::move(onQuit)]() {
        notifier->setEnabled(false);
        char tmp = 0;
        const ssize_t ignored = ::read(g_sigPipe[1], &tmp, 1);
        (void)ignored;
        onQuit();
    });

    struct sigaction sa{};
    sa.sa_handler = unixSignalHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGTERM, &sa, nullptr);
}

std::string hex16(std::uint16_t value) {
    std::ostringstream oss;
    oss << std::hex << std::uppercase << std::setfill('0') << std::setw(4) << value;
    return oss.str();
}

std::string formatMode(mode_t mode) {
    std::ostringstream oss;
    oss << std::oct << (mode & 0777);
    return oss.str();
}

std::string ownerName(uid_t uid) {
    if (const passwd* pw = ::getpwuid(uid); pw != nullptr && pw->pw_name != nullptr) {
        return pw->pw_name;
    }
    return std::to_string(uid);
}

std::string groupName(gid_t gid) {
    if (const group* gr = ::getgrgid(gid); gr != nullptr && gr->gr_name != nullptr) {
        return gr->gr_name;
    }
    return std::to_string(gid);
}

std::string describePermissions(const std::string& path) {
    struct stat st{};
    if (::stat(path.c_str(), &st) != 0) {
        return std::string("stat failed: ") + std::strerror(errno);
    }

    const bool canRead = (::access(path.c_str(), R_OK) == 0);
    const bool canWrite = (::access(path.c_str(), W_OK) == 0);

    std::ostringstream oss;
    oss << "mode=0" << formatMode(st.st_mode)
        << " owner=" << ownerName(st.st_uid)
        << " group=" << groupName(st.st_gid)
        << " access=" << (canRead ? "r" : "-") << (canWrite ? "w" : "-");
    return oss.str();
}

bool isDaemonRunning() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || bus.interface() == nullptr) {
        return false;
    }
    return bus.interface()->isServiceRegistered(QString::fromLatin1(loq::kDbusServiceName)).value();
}

void warnIfCompetingControllers() {
    const QStringList competing = loq::RgbController::detectCompetingControllers();
    if (!competing.isEmpty()) {
        qWarning().noquote()
            << QStringLiteral("Detected possible competing RGB controller(s): %1. Close them if lights flicker.")
                   .arg(competing.join(QStringLiteral(", ")));
    }
}

void printUsage(const char* argv0) {
    std::cout
        << "Usage: " << argv0 << " [OPTION]\n"
        << "\n"
        << "Runtime modes:\n"
        << "  (no args)                       Launch GUI and system tray (talks to daemon over D-Bus)\n"
        << "  --daemon                        Run headless background daemon (sole device writer)\n"
        << "  --apply                         Reapply saved state (via daemon if running, else directly)\n"
        << "  --off                           Turn lights off (via daemon if running, else directly)\n"
        << "  --probe                         Read-only HID enumeration diagnostics (writes nothing)\n"
        << "\n"
        << "Diagnostic one-shot writes:\n"
        << "  --write-golden                  Send golden packet (static red all zones, speed 1, high)\n"
        << "  --write-zones                   Send 4 distinct colours (Z1=red, Z2=green, Z3=blue, Z4=yellow)\n"
        << "  --write-wave-byte <18|19>       Send wave packet with raw byte 18 or 19 set to 0x01\n"
        << "  --write <static|breath|wave|smooth>  Send a custom one-shot packet\n"
        << "      --speed <1-4>               Effect speed (default: 1)\n"
        << "      --brightness <1|2>          1=low, 2=high (default: 2)\n"
        << "      --dir <ltr|rtl>             Wave direction (default: ltr)\n"
        << "      --color <#RRGGBB>           Set all 4 zones to one colour\n"
        << "      --colors <c1,c2,c3,c4>      Set zones 1..4 individually (#RRGGBB)\n"
        << "  --dry-run                       Print the 33-byte packet without opening or writing\n"
        << "  --help                          Show this help\n";
}

int runDaemon(QCoreApplication& app) {
    warnIfCompetingControllers();

    loq::StateStore store;
    const loq::StateLoadOutcome loaded = store.load();
    if (loaded.missing) {
        qInfo().noquote() << QStringLiteral("No state file at %1; using safe default (static white, low).")
                                 .arg(store.statePath());
    }

    loq::RealHidTransport transport;
    loq::RgbController controller(transport);
    loq::AmbientSupervisor ambient(controller);
    loq::DbusService dbusService(controller, store, &ambient);

    QString regErr;
    if (!dbusService.registerOnSessionBus(regErr)) {
        std::cerr << "Error: " << regErr.toStdString() << "\n";
        return 1;
    }

    loq::SleepMonitor sleepMonitor;
    QObject::connect(&sleepMonitor, &loq::SleepMonitor::prepareForSleep, &app, [&](bool goingToSleep) {
        if (goingToSleep) {
            ambient.onPrepareForSleep(true);
            controller.onPrepareForSleep(true);
            store.flush();
        } else {
            controller.onPrepareForSleep(false);
            ambient.onPrepareForSleep(false);
        }
    });

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [&]() {
        ambient.setEnabled(false);
        controller.stopTimers();
        store.flush();
        transport.close();
    });

    installSignalHandlers(app, [&app]() {
        qInfo().noquote() << QStringLiteral("Received termination signal; flushing state and exiting.");
        app.quit();
    });

    qInfo().noquote() << QStringLiteral("Halo daemon registered on session D-Bus as %1.")
                             .arg(QString::fromLatin1(loq::kDbusServiceName));

    controller.applyNow(loaded.state);
    return app.exec();
}

int runApply() {
    if (isDaemonRunning()) {
        QDBusInterface iface(
            QString::fromLatin1(loq::kDbusServiceName),
            QString::fromLatin1(loq::kDbusObjectPath),
            QString::fromLatin1(loq::kDbusInterfaceName),
            QDBusConnection::sessionBus());
        QDBusReply<bool> reply = iface.call(QStringLiteral("Reapply"));
        if (!reply.isValid()) {
            std::cerr << "Error: daemon Reapply failed: " << reply.error().message().toStdString() << "\n";
            return 1;
        }
        if (!reply.value()) {
            std::cerr << "Error: daemon failed to reapply keyboard state.\n";
            return 1;
        }
        std::cout << "Reapplied saved state via running Halo daemon.\n";
        return 0;
    }

    warnIfCompetingControllers();
    loq::StateStore store;
    const loq::StateLoadOutcome loaded = store.load();
    loq::RealHidTransport transport;
    loq::RgbController controller(transport);
    if (!controller.applyNow(loaded.state)) {
        std::cerr << "Error: " << controller.lastError().toStdString() << "\n";
        if (controller.status() == loq::DeviceStatus::PermissionDenied) {
            std::cerr << "Fix: install /etc/udev/rules.d/70-halo.rules (see packaging/install.sh) and reload udev.\n";
        }
        return 1;
    }
    std::cout << "Applied saved state directly from " << store.statePath().toStdString() << ".\n";
    return 0;
}

int runOff(bool dryRun) {
    if (dryRun) {
        const auto packet = loq::Packet::buildOff();
        std::cout << "Off packet (static #000000, brightness low)\n";
        std::cout << "Packet (" << packet.size() << " bytes): " << loq::Packet::toHex(packet) << "\n";
        std::cout << "Dry run: device was not opened and nothing was written.\n";
        return 0;
    }

    if (isDaemonRunning()) {
        QDBusInterface iface(
            QString::fromLatin1(loq::kDbusServiceName),
            QString::fromLatin1(loq::kDbusObjectPath),
            QString::fromLatin1(loq::kDbusInterfaceName),
            QDBusConnection::sessionBus());
        QDBusReply<bool> reply = iface.call(QStringLiteral("SetPower"), false);
        if (!reply.isValid()) {
            std::cerr << "Error: daemon SetPower(false) failed: " << reply.error().message().toStdString() << "\n";
            return 1;
        }
        if (!reply.value()) {
            std::cerr << "Error: daemon failed to turn lights off.\n";
            return 1;
        }
        std::cout << "Lights turned off via running Halo daemon.\n";
        return 0;
    }

    loq::RealHidTransport transport;
    const auto target = loq::findTargetDevice(transport);
    if (!target.has_value()) {
        std::cerr << "Error: no exact target device found (expected VID 048d, PID c993, usage page 0xFF89, usage 0x00CC).\n";
        return 1;
    }
    const auto openRes = transport.open(target->path);
    if (!openRes.ok) {
        std::cerr << "Error opening " << openRes.path << ": " << openRes.error << "\n";
        if (openRes.permissionDenied) {
            std::cerr << "Fix: install /etc/udev/rules.d/70-halo.rules (see packaging/install.sh) and reload udev.\n";
        }
        return 1;
    }
    const auto writeRes = transport.sendFeatureReport(loq::Packet::buildOff());
    transport.close();
    if (!writeRes.ok) {
        std::cerr << "Error sending Off report: returned " << writeRes.bytesWritten << ": " << writeRes.error << "\n";
        return 1;
    }
    std::cout << "Lights off packet sent (33 bytes).\n";
    return 0;
}

int runProbe() {
    loq::RealHidTransport transport;
    const auto devices = transport.enumerate(loq::kTargetVendorId, 0);

    std::cout << "Read-only HID probe for vendor 0x" << hex16(loq::kTargetVendorId)
              << " (target: " << hex16(loq::kTargetVendorId) << ":" << hex16(loq::kTargetProductId)
              << " usage_page=0x" << hex16(loq::kTargetUsagePage)
              << " usage=0x" << hex16(loq::kTargetUsage) << ")\n";
    std::cout << "Note: no data is written to any device during --probe.\n\n";

    if (devices.empty()) {
        std::cout << "No HID devices enumerated for vendor 0x" << hex16(loq::kTargetVendorId) << ".\n";
        std::cout << "Check `lsusb -d 048d:` and `/dev/hidraw*` permissions.\n";
        return 1;
    }

    bool foundExact = false;
    for (std::size_t i = 0; i < devices.size(); ++i) {
        const auto& d = devices[i];
        const bool exact = d.matchesTarget();
        if (exact) {
            foundExact = true;
        }
        std::cout << "[" << i << "] " << (exact ? "MATCH (target)" : "skip") << "\n"
                  << "    path:       " << d.path << "\n"
                  << "    vid:pid:    " << hex16(d.vendorId) << ":" << hex16(d.productId) << "\n"
                  << "    usage_page: 0x" << hex16(d.usagePage) << "\n"
                  << "    usage:      0x" << hex16(d.usage) << "\n"
                  << "    interface:  " << d.interfaceNumber << "\n"
                  << "    bus_type:   " << d.busType << "\n"
                  << "    product:    " << d.product << "\n"
                  << "    mfg:        " << d.manufacturer << "\n"
                  << "    perms:      " << describePermissions(d.path) << "\n";
    }

    std::cout << "\nSummary: " << (foundExact ? "Exact target interface found." : "NO exact target interface found!") << "\n";
    return foundExact ? 0 : 1;
}

int sendOneShot(const loq::Packet::Bytes& packet, bool dryRun, const std::string& label) {
    std::cout << label << "\n";
    std::cout << "Packet (" << packet.size() << " bytes): " << loq::Packet::toHex(packet) << "\n";

    if (dryRun) {
        std::cout << "Dry run: device was not opened and nothing was written.\n";
        return 0;
    }

    if (isDaemonRunning()) {
        std::cerr << "Warning: Halo daemon is running; direct diagnostic writes bypass the single-writer daemon.\n";
    }

    loq::RealHidTransport transport;
    const auto target = loq::findTargetDevice(transport);
    if (!target.has_value()) {
        std::cerr << "Error: no exact target device found (expected VID 048d, PID c993, usage page 0xFF89, usage 0x00CC).\n";
        std::cerr << "Run `halo --probe` to inspect detected interfaces.\n";
        return 1;
    }

    std::cout << "Opening target: " << target->path
              << " (usage_page=0x" << hex16(target->usagePage)
              << " usage=0x" << hex16(target->usage) << ")\n";

    const auto openRes = transport.open(target->path);
    if (!openRes.ok) {
        std::cerr << "Error opening " << openRes.path << ": " << openRes.error << "\n";
        if (openRes.permissionDenied) {
            std::cerr << "Permission denied. Check udev rules (/etc/udev/rules.d/70-halo.rules) and device mode.\n";
        }
        return 1;
    }

    const auto writeRes = transport.sendFeatureReport(packet);
    transport.close();

    if (!writeRes.ok) {
        std::cerr << "Error sending feature report: hid_send_feature_report returned "
                  << writeRes.bytesWritten << " (expected " << loq::kPacketSize << "): "
                  << writeRes.error << "\n";
        return 1;
    }

    std::cout << "hid_send_feature_report returned " << writeRes.bytesWritten
              << " bytes. (Hardware visual effect must be confirmed visually.)\n";
    return 0;
}

std::optional<int> parseIntArg(std::string_view s) {
    if (s.empty()) {
        return std::nullopt;
    }
    char* end = nullptr;
    const std::string copy(s);
    errno = 0;
    const long val = std::strtol(copy.c_str(), &end, 10);
    if (errno != 0 || end == copy.c_str() || *end != '\0') {
        return std::nullopt;
    }
    return static_cast<int>(val);
}

std::optional<loq::Effect> parseEffect(std::string_view s) {
    if (s == "static") {
        return loq::Effect::Static;
    }
    if (s == "breath") {
        return loq::Effect::Breath;
    }
    if (s == "wave") {
        return loq::Effect::Wave;
    }
    if (s == "smooth") {
        return loq::Effect::Smooth;
    }
    return std::nullopt;
}

std::optional<std::array<loq::Rgb, loq::kZoneCount>> parseColorsCsv(std::string_view csv) {
    std::array<loq::Rgb, loq::kZoneCount> out{};
    std::size_t start = 0;
    for (std::size_t i = 0; i < loq::kZoneCount; ++i) {
        const std::size_t comma = csv.find(',', start);
        const std::string_view token = (comma == std::string_view::npos)
            ? csv.substr(start)
            : csv.substr(start, comma - start);
        const auto color = loq::Packet::parseHexColor(token);
        if (!color.has_value()) {
            return std::nullopt;
        }
        out[i] = *color;
        if (i + 1 < loq::kZoneCount) {
            if (comma == std::string_view::npos) {
                return std::nullopt;
            }
            start = comma + 1;
        } else if (comma != std::string_view::npos) {
            return std::nullopt;
        }
    }
    return out;
}

QIcon loadAppIcon() {
    QIcon icon = QIcon::fromTheme(QStringLiteral("io.github.halo"));
    if (!icon.isNull()) {
        return icon;
    }
    icon = QIcon(QStringLiteral(":/qt/qml/Halo/packaging/io.github.halo.png"));
    if (!icon.isNull()) {
        return icon;
    }
    return QIcon(QStringLiteral("/usr/share/icons/hicolor/512x512/apps/io.github.halo.png"));
}

int runGui(int argc, char* argv[]) {
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Halo"));
    app.setOrganizationName(QStringLiteral("Halo"));
    app.setQuitOnLastWindowClosed(false);
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.halo"));

    const QString socketName = QStringLiteral("halo-gui-%1").arg(::getuid());
    {
        QLocalSocket probe;
        probe.connectToServer(socketName);
        if (probe.waitForConnected(200)) {
            probe.write("raise\n");
            probe.flush();
            probe.waitForBytesWritten(200);
            return 0;
        }
    }

    QLocalServer server;
    QLocalServer::removeServer(socketName);
    if (!server.listen(socketName)) {
        qWarning().noquote() << QStringLiteral("Single-instance IPC listen failed: %1").arg(server.errorString());
    }

    const QIcon icon = loadAppIcon();
    app.setWindowIcon(icon);

    loq::DaemonClient client;
    loq::TrayController tray(client, icon);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("daemonClient"), &client);
    engine.rootContext()->setContextProperty(QStringLiteral("trayController"), &tray);

    QQuickWindow* mainWindow = nullptr;
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreated,
        &app,
        [&mainWindow](QObject* obj, const QUrl& objUrl) {
            if (!obj) {
                std::cerr << "Error: failed to load QML root object from "
                          << objUrl.toString().toStdString() << "\n";
                QCoreApplication::exit(1);
                return;
            }
            mainWindow = qobject_cast<QQuickWindow*>(obj);
        },
        Qt::DirectConnection);

    engine.loadFromModule(QStringLiteral("Halo"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    auto raiseWindow = [&mainWindow]() {
        if (!mainWindow) {
            return;
        }
        mainWindow->show();
        if (mainWindow->windowStates() & Qt::WindowMinimized) {
            mainWindow->setWindowStates(mainWindow->windowStates() & ~Qt::WindowMinimized);
        }
        mainWindow->raise();
        mainWindow->requestActivate();
    };

    QObject::connect(&tray, &loq::TrayController::openRequested, &app, raiseWindow);
    QObject::connect(&tray, &loq::TrayController::quitRequested, &app, &QCoreApplication::quit);

    QObject::connect(&server, &QLocalServer::newConnection, &app, [&server, &raiseWindow]() {
        while (QLocalSocket* sock = server.nextPendingConnection()) {
            QObject::connect(sock, &QLocalSocket::readyRead, sock, [sock, &raiseWindow]() {
                const QByteArray msg = sock->readAll();
                if (msg.contains("raise")) {
                    raiseWindow();
                }
                sock->disconnectFromServer();
            });
            QObject::connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
        }
    });

    if (const QString screenshotPath = qEnvironmentVariable("HALO_SCREENSHOT"); !screenshotPath.isEmpty()) {
        if (const QString sizeEnv = qEnvironmentVariable("HALO_SCREENSHOT_SIZE"); !sizeEnv.isEmpty() && mainWindow) {
            const QStringList parts = sizeEnv.split(QLatin1Char('x'));
            if (parts.size() == 2) {
                bool okW = false;
                bool okH = false;
                const int w = parts[0].toInt(&okW);
                const int h = parts[1].toInt(&okH);
                if (okW && okH) {
                    mainWindow->resize(w, h);
                }
            }
        }
        QTimer::singleShot(600, &app, [&mainWindow, screenshotPath, &app]() {
            if (mainWindow) {
                const QImage img = mainWindow->grabWindow();
                img.save(screenshotPath);
            }
            app.quit();
        });
    }

    return app.exec();
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc == 1) {
        return runGui(argc, argv);
    }

    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("halo"));

    std::vector<std::string_view> args;
    args.reserve(static_cast<std::size_t>(argc - 1));
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

    if (args[0] == "--help" || args[0] == "-h") {
        printUsage(argv[0]);
        return 0;
    }

    bool dryRun = false;
    std::vector<std::string_view> positional;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--dry-run") {
            dryRun = true;
        } else {
            positional.push_back(args[i]);
        }
    }

    if (positional.empty()) {
        printUsage(argv[0]);
        return 1;
    }

    const std::string_view cmd = positional[0];

    if (cmd == "--daemon") {
        return runDaemon(app);
    }

    if (cmd == "--apply") {
        return runApply();
    }

    if (cmd == "--probe") {
        return runProbe();
    }

    if (cmd == "--off") {
        return runOff(dryRun);
    }

    if (cmd == "--write-golden") {
        return sendOneShot(loq::Packet::buildGolden(), dryRun, "Golden packet (static #FF0000 all zones, speed 1, brightness high)");
    }

    if (cmd == "--write-zones") {
        loq::PacketParams params;
        params.effect = loq::Effect::Static;
        params.speed = 1;
        params.brightness = 2;
        params.powerOn = true;
        params.zones = {
            loq::Rgb{0xFF, 0x00, 0x00},
            loq::Rgb{0x00, 0xFF, 0x00},
            loq::Rgb{0x00, 0x00, 0xFF},
            loq::Rgb{0xFF, 0xFF, 0x00},
        };
        return sendOneShot(
            loq::Packet::build(params),
            dryRun,
            "Zone order test: Z1=Red (#FF0000), Z2=Green (#00FF00), Z3=Blue (#0000FF), Z4=Yellow (#FFFF00), brightness high");
    }

    if (cmd == "--write-wave-byte") {
        if (positional.size() < 2) {
            std::cerr << "Error: --write-wave-byte requires 18 or 19.\n";
            return 1;
        }
        const auto byteIdx = parseIntArg(positional[1]);
        if (!byteIdx.has_value() || (*byteIdx != 18 && *byteIdx != 19)) {
            std::cerr << "Error: wave byte must be 18 or 19.\n";
            return 1;
        }
        int speed = 2;
        int brightness = 2;
        for (std::size_t i = 2; i < positional.size(); ++i) {
            if (positional[i] == "--speed" && i + 1 < positional.size()) {
                const auto v = parseIntArg(positional[++i]);
                if (!v.has_value()) {
                    std::cerr << "Error: invalid --speed value.\n";
                    return 1;
                }
                speed = *v;
            } else if (positional[i] == "--brightness" && i + 1 < positional.size()) {
                const auto v = parseIntArg(positional[++i]);
                if (!v.has_value()) {
                    std::cerr << "Error: invalid --brightness value.\n";
                    return 1;
                }
                brightness = *v;
            } else {
                std::cerr << "Error: unknown option '" << positional[i] << "'.\n";
                return 1;
            }
        }
        const auto pkt = loq::Packet::buildWaveWithRawByte(speed, brightness, static_cast<std::size_t>(*byteIdx));
        if (!pkt.has_value()) {
            std::cerr << "Error: invalid wave byte index.\n";
            return 1;
        }
        return sendOneShot(
            *pkt,
            dryRun,
            "Wave direction test: byte " + std::to_string(*byteIdx) + "=0x01 (other=0x00), speed=" + std::to_string(loq::Packet::clampSpeed(speed)) + ", brightness=" + std::to_string(loq::Packet::clampBrightness(brightness)));
    }

    if (cmd == "--write") {
        if (positional.size() < 2) {
            std::cerr << "Error: --write requires an effect name (static, breath, wave, smooth).\n";
            return 1;
        }
        const auto effect = parseEffect(positional[1]);
        if (!effect.has_value()) {
            std::cerr << "Error: unknown effect '" << positional[1] << "'. Expected static, breath, wave, or smooth.\n";
            return 1;
        }

        loq::PacketParams params;
        params.effect = *effect;
        params.speed = 1;
        params.brightness = 2;
        params.powerOn = true;
        params.zones.fill(loq::Rgb{0xFF, 0xFF, 0xFF});

        for (std::size_t i = 2; i < positional.size(); ++i) {
            const std::string_view opt = positional[i];
            if (opt == "--speed" && i + 1 < positional.size()) {
                const auto v = parseIntArg(positional[++i]);
                if (!v.has_value()) {
                    std::cerr << "Error: invalid --speed value.\n";
                    return 1;
                }
                params.speed = *v;
            } else if (opt == "--brightness" && i + 1 < positional.size()) {
                const auto v = parseIntArg(positional[++i]);
                if (!v.has_value()) {
                    std::cerr << "Error: invalid --brightness value.\n";
                    return 1;
                }
                params.brightness = *v;
            } else if (opt == "--dir" && i + 1 < positional.size()) {
                const std::string_view d = positional[++i];
                if (d == "ltr") {
                    params.waveDirection = loq::WaveDirection::LeftToRight;
                } else if (d == "rtl") {
                    params.waveDirection = loq::WaveDirection::RightToLeft;
                } else {
                    std::cerr << "Error: --dir must be ltr or rtl.\n";
                    return 1;
                }
            } else if (opt == "--color" && i + 1 < positional.size()) {
                const auto c = loq::Packet::parseHexColor(positional[++i]);
                if (!c.has_value()) {
                    std::cerr << "Error: invalid --color hex value (expected #RRGGBB).\n";
                    return 1;
                }
                params.zones.fill(*c);
            } else if (opt == "--colors" && i + 1 < positional.size()) {
                const auto cs = parseColorsCsv(positional[++i]);
                if (!cs.has_value()) {
                    std::cerr << "Error: invalid --colors value (expected 4 comma-separated #RRGGBB values).\n";
                    return 1;
                }
                params.zones = *cs;
            } else {
                std::cerr << "Error: unknown or incomplete option '" << opt << "'.\n";
                return 1;
            }
        }

        return sendOneShot(loq::Packet::build(params), dryRun, "One-shot write (" + std::string(positional[1]) + ")");
    }

    std::cerr << "Error: unknown command '" << cmd << "'.\n";
    printUsage(argv[0]);
    return 1;
}
