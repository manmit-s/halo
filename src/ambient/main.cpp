#include "ambient/PortalCapture.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>

#include <csignal>
#include <cstring>
#include <sys/socket.h>
#include <unistd.h>

namespace {

int g_sigPipe[2] = {-1, -1};

void sigHandler(int /*sig*/) {
    const char b = 1;
    const ssize_t ignored = ::write(g_sigPipe[0], &b, 1);
    (void)ignored;
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("halo-ambient"));

    bool silentRestore = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--silent-restore") == 0) {
            silentRestore = true;
        }
    }

    loq::PortalCapture capture(silentRestore);
    QObject::connect(&capture, &loq::PortalCapture::finishedWithCode, &app, [&](int code) {
        app.exit(code);
    });

    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, g_sigPipe) == 0) {
        auto* sigNotifier = new QSocketNotifier(g_sigPipe[1], QSocketNotifier::Read, &app);
        QObject::connect(sigNotifier, &QSocketNotifier::activated, &app, [sigNotifier, &capture, &app]() {
            sigNotifier->setEnabled(false);
            char tmp = 0;
            const ssize_t ignored = ::read(g_sigPipe[1], &tmp, 1);
            (void)ignored;
            capture.stop(true);
            app.exit(0);
        });
        struct sigaction sa{};
        sa.sa_handler = sigHandler;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        ::sigaction(SIGTERM, &sa, nullptr);
        ::sigaction(SIGINT, &sa, nullptr);
    }

    // Listen for live smoothness/intensity updates from the daemon over stdin.
    QByteArray stdinBuf;
    auto* stdinNotifier = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, &app);
    QObject::connect(stdinNotifier, &QSocketNotifier::activated, &app, [stdinNotifier, &stdinBuf, &capture]() {
        char chunk[512];
        const ssize_t n = ::read(STDIN_FILENO, chunk, sizeof(chunk));
        if (n <= 0) {
            stdinNotifier->setEnabled(false);
            return;
        }
        stdinBuf.append(chunk, n);
        while (true) {
            const qsizetype nl = stdinBuf.indexOf('\n');
            if (nl < 0) {
                break;
            }
            const QByteArray line = stdinBuf.left(nl).trimmed();
            stdinBuf.remove(0, nl + 1);
            const QJsonDocument doc = QJsonDocument::fromJson(line);
            if (!doc.isObject()) {
                continue;
            }
            const QJsonObject obj = doc.object();
            loq::AmbientParams params;
            if (obj.value(QStringLiteral("smoothness")).isDouble()) {
                params.smoothness = static_cast<float>(obj.value(QStringLiteral("smoothness")).toDouble());
            }
            if (obj.value(QStringLiteral("intensity")).isDouble()) {
                params.intensity = static_cast<float>(obj.value(QStringLiteral("intensity")).toDouble());
            }
            capture.updateParams(params);
        }
    });

    capture.start();
    return app.exec();
}
