#include "gui/DaemonClient.h"
#include "daemon/DbusService.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QGuiApplication>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTime>
#include <QVariantMap>

namespace loq {

namespace {

QString normalizeHex(const QString& hex) {
    const auto parsed = Packet::parseHexColor(hex.toStdString());
    if (!parsed.has_value()) {
        return {};
    }
    return QString::fromStdString(Packet::formatHexColor(*parsed));
}

QVariantMap makePreset(const QString& id, const QString& label, const QString& c1, const QString& c2, const QString& c3, const QString& c4, bool powerOn = true, const QString& effect = QStringLiteral("static"), int brightness = 2) {
    QVariantMap m;
    m.insert(QStringLiteral("id"), id);
    m.insert(QStringLiteral("label"), label);
    m.insert(QStringLiteral("colors"), QStringList{c1, c2, c3, c4});
    m.insert(QStringLiteral("powerOn"), powerOn);
    m.insert(QStringLiteral("effect"), effect);
    m.insert(QStringLiteral("brightness"), brightness);
    return m;
}

} // namespace

DaemonClient::DaemonClient(QObject* parent)
    : QObject(parent)
    , m_watcher(std::make_unique<QDBusServiceWatcher>(
          QString::fromLatin1(kDbusServiceName),
          QDBusConnection::sessionBus(),
          QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
          this)) {
    loadUiPrefs();

    const StateLoadOutcome loaded = m_store.load();
    m_state = loaded.state;
    reloadProfiles();

    connect(m_watcher.get(), &QDBusServiceWatcher::serviceRegistered, this, &DaemonClient::onServiceRegistered);
    connect(m_watcher.get(), &QDBusServiceWatcher::serviceUnregistered, this, &DaemonClient::onServiceUnregistered);

    connectToDaemon();
}

DaemonClient::~DaemonClient() = default;

QString DaemonClient::deviceStatusLabel() const {
    if (!m_daemonRunning) {
        return QStringLiteral("Daemon stopped");
    }
    if (m_deviceStatus == QStringLiteral("connected")) {
        return QStringLiteral("Connected");
    }
    if (m_deviceStatus == QStringLiteral("not_found")) {
        return QStringLiteral("Not found");
    }
    if (m_deviceStatus == QStringLiteral("permission_denied")) {
        return QStringLiteral("Permission denied");
    }
    if (m_deviceStatus == QStringLiteral("disconnected")) {
        return QStringLiteral("Disconnected");
    }
    if (m_deviceStatus == QStringLiteral("error")) {
        return QStringLiteral("Error");
    }
    return QStringLiteral("Connected (status pending)");
}

QString DaemonClient::deviceStatusHelp() const {
    if (!m_daemonRunning) {
        return QStringLiteral("Start the background daemon with: systemctl --user start halo.service");
    }
    if (m_deviceStatus == QStringLiteral("permission_denied")) {
        return QStringLiteral("Permission denied on /dev/hidraw. Run: bash packaging/install.sh (then replug or reboot).");
    }
    if (m_deviceStatus == QStringLiteral("not_found")) {
        return QStringLiteral("Keyboard RGB interface 048d:c993 (0xFF89:0x00CC) was not found. Check: halo --probe");
    }
    if (m_deviceStatus == QStringLiteral("disconnected")) {
        return QStringLiteral("Connection to the keyboard was lost. Daemon is retrying automatically; click Reapply to retry now.");
    }
    if (m_deviceStatus == QStringLiteral("error")) {
        return QStringLiteral("Device write failed. Inspect logs with: journalctl --user -u halo.service -n 30");
    }
    return QString();
}

bool DaemonClient::hasErrorStatus() const {
    return !m_daemonRunning
        || m_deviceStatus == QStringLiteral("not_found")
        || m_deviceStatus == QStringLiteral("permission_denied")
        || m_deviceStatus == QStringLiteral("disconnected")
        || m_deviceStatus == QStringLiteral("error");
}

QStringList DaemonClient::zones() const {
    QStringList out;
    out.reserve(static_cast<qsizetype>(kZoneCount));
    for (const auto& z : m_state.zones) {
        out.push_back(QString::fromStdString(Packet::formatHexColor(z)));
    }
    return out;
}

void DaemonClient::setSelectedZone(int zone) {
    const int clamped = std::clamp(zone, 0, static_cast<int>(kZoneCount) - 1);
    if (m_selectedZone != clamped) {
        m_selectedZone = clamped;
        emit selectedZoneChanged();
    }
}

void DaemonClient::setSyncAllZones(bool sync) {
    if (m_syncAllZones != sync) {
        m_syncAllZones = sync;
        emit syncAllZonesChanged();
        if (sync && Packet::effectUsesColors(m_state.effect)) {
            const Rgb c = m_state.zones[static_cast<std::size_t>(m_selectedZone)];
            State next = m_state;
            next.zones.fill(c);
            applyStateLocallyAndSend(next);
        }
    }
}

void DaemonClient::setMinimizeToTray(bool minimize) {
    if (m_minimizeToTray != minimize) {
        m_minimizeToTray = minimize;
        saveUiPrefs();
        emit minimizeToTrayChanged();
    }
}

void DaemonClient::markTrayNoticeShown() {
    if (!m_trayNoticeShown) {
        m_trayNoticeShown = true;
        saveUiPrefs();
        emit trayNoticeShownChanged();
    }
}

bool DaemonClient::isValidHexColor(const QString& hex) const {
    return hex.startsWith(QLatin1Char('#')) && Packet::parseHexColor(hex.toStdString()).has_value();
}

QVariantList DaemonClient::presets() const {
    return {
        makePreset(QStringLiteral("twilight"), QStringLiteral("Twilight"),
                   QStringLiteral("#4A5CE8"), QStringLiteral("#8A60E8"), QStringLiteral("#D46A92"), QStringLiteral("#F28C5E"),
                   true, QStringLiteral("static"), 1),
        makePreset(QStringLiteral("nordic_forest"), QStringLiteral("Nordic Forest"),
                   QStringLiteral("#1E9E6E"), QStringLiteral("#2FB89C"), QStringLiteral("#3FA9CC"), QStringLiteral("#5C8CE6"),
                   true, QStringLiteral("static"), 1),
        makePreset(QStringLiteral("ember_gold"), QStringLiteral("Ember & Gold"),
                   QStringLiteral("#B83244"), QStringLiteral("#D95B38"), QStringLiteral("#ED8E34"), QStringLiteral("#F5C45E"),
                   true, QStringLiteral("static"), 1),
        makePreset(QStringLiteral("matcha_cream"), QStringLiteral("Matcha & Cream"),
                   QStringLiteral("#5B9A68"), QStringLiteral("#88BA82"), QStringLiteral("#D6C28F"), QStringLiteral("#E09F70"),
                   true, QStringLiteral("static"), 1),
    };
}

QVariantList DaemonClient::profiles() const {
    QVariantList out;
    for (const auto& p : m_profiles) {
        QVariantMap entry;
        entry.insert(QStringLiteral("name"), p.name);
        entry.insert(QStringLiteral("effect"), effectToString(p.state.effect));
        entry.insert(QStringLiteral("powerOn"), p.state.powerOn);
        entry.insert(QStringLiteral("brightness"), p.state.brightness);
        QStringList colors;
        for (const auto& z : p.state.zones) {
            colors.push_back(QString::fromStdString(Packet::formatHexColor(z)));
        }
        entry.insert(QStringLiteral("colors"), colors);
        out.append(entry);
    }
    return out;
}

void DaemonClient::setEffect(const QString& effectName) {
    const auto eff = effectFromString(effectName);
    if (!eff.has_value()) {
        return;
    }
    State next = m_state;
    next.effect = *eff;
    applyStateLocallyAndSend(next);
}

void DaemonClient::setSpeed(int speed) {
    const int clamped = Packet::clampSpeed(speed);
    if (m_state.speed == clamped) {
        return;
    }
    State next = m_state;
    next.speed = clamped;
    applyStateLocallyAndSend(next);
}

void DaemonClient::setBrightnessLevel(int level) {
    State next = m_state;
    if (level <= 0) {
        next.powerOn = false;
    } else {
        next.powerOn = true;
        next.brightness = Packet::clampBrightness(level);
    }
    applyStateLocallyAndSend(next);
}

void DaemonClient::setPower(bool on) {
    State next = m_state;
    next.powerOn = on;
    m_state = next;
    emit stateChanged();

    if (!m_daemonRunning || !m_iface || !m_iface->isValid()) {
        setLastError(QStringLiteral("Daemon is not running."));
        return;
    }

    QDBusPendingCall pending = m_iface->asyncCall(QStringLiteral("SetPower"), on);
    auto* watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        QDBusPendingReply<bool> reply = *w;
        if (reply.isError()) {
            setLastError(reply.error().message());
            return;
        }
        if (reply.value()) {
            setLastError(QString());
            recordLastAppliedNow();
        }
    });
}

void DaemonClient::setZoneColor(int zoneIndex, const QString& hex) {
    const QString norm = normalizeHex(hex);
    if (norm.isEmpty()) {
        return;
    }
    const auto parsed = Packet::parseHexColor(norm.toStdString());
    if (!parsed.has_value()) {
        return;
    }

    State next = m_state;
    if (m_syncAllZones) {
        next.zones.fill(*parsed);
    } else if (zoneIndex >= 0 && zoneIndex < static_cast<int>(kZoneCount)) {
        next.zones[static_cast<std::size_t>(zoneIndex)] = *parsed;
    } else {
        return;
    }
    applyStateLocallyAndSend(next);
}

void DaemonClient::setAllZonesColor(const QString& hex) {
    const auto parsed = Packet::parseHexColor(hex.toStdString());
    if (!parsed.has_value()) {
        return;
    }
    State next = m_state;
    next.zones.fill(*parsed);
    applyStateLocallyAndSend(next);
}

void DaemonClient::setZoneColors(const QStringList& hexes) {
    if (hexes.size() != static_cast<qsizetype>(kZoneCount)) {
        return;
    }
    State next = m_state;
    for (std::size_t i = 0; i < kZoneCount; ++i) {
        const auto parsed = Packet::parseHexColor(hexes[static_cast<qsizetype>(i)].toStdString());
        if (!parsed.has_value()) {
            return;
        }
        next.zones[i] = *parsed;
    }
    applyStateLocallyAndSend(next);
}

void DaemonClient::copyToClipboard(const QString& text) {
    if (QClipboard* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(text);
    }
}

void DaemonClient::setWaveDirection(const QString& dir) {
    const auto parsed = waveDirectionFromString(dir);
    if (!parsed.has_value()) {
        return;
    }
    State next = m_state;
    next.waveDirection = *parsed;
    applyStateLocallyAndSend(next);
}

void DaemonClient::reapply() {
    if (!m_daemonRunning || !m_iface || !m_iface->isValid()) {
        setLastError(QStringLiteral("Daemon is not running."));
        return;
    }
    QDBusPendingCall pending = m_iface->asyncCall(QStringLiteral("Reapply"));
    auto* watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        QDBusPendingReply<bool> reply = *w;
        if (reply.isError()) {
            setLastError(reply.error().message());
            return;
        }
        if (reply.value()) {
            setLastError(QString());
            recordLastAppliedNow();
            queryDeviceStatus();
        }
    });
}

void DaemonClient::applyPreset(const QString& presetId) {
    const QVariantList list = presets();
    for (const QVariant& item : list) {
        const QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toString() != presetId) {
            continue;
        }
        State next = m_state;
        next.powerOn = map.value(QStringLiteral("powerOn")).toBool();
        if (const auto eff = effectFromString(map.value(QStringLiteral("effect")).toString()); eff.has_value()) {
            next.effect = *eff;
        }
        next.brightness = Packet::clampBrightness(map.value(QStringLiteral("brightness")).toInt());
        const QStringList colors = map.value(QStringLiteral("colors")).toStringList();
        if (colors.size() == static_cast<qsizetype>(kZoneCount)) {
            for (std::size_t i = 0; i < kZoneCount; ++i) {
                if (const auto c = Packet::parseHexColor(colors[static_cast<qsizetype>(i)].toStdString()); c.has_value()) {
                    next.zones[i] = *c;
                }
            }
        }
        applyStateLocallyAndSend(next);
        return;
    }
}

bool DaemonClient::saveProfile(const QString& name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        setProfileError(QStringLiteral("Profile name cannot be empty."));
        return false;
    }
    for (const auto& p : m_profiles) {
        if (p.name.compare(trimmed, Qt::CaseInsensitive) == 0) {
            setProfileError(QStringLiteral("A profile named '%1' already exists.").arg(trimmed));
            return false;
        }
    }
    m_profiles.push_back(Profile{trimmed, m_state});
    if (!m_store.saveProfilesNow(m_profiles)) {
        m_profiles.pop_back();
        setProfileError(QStringLiteral("Could not save profiles.json."));
        return false;
    }
    setProfileError(QString());
    emit profilesChanged();
    return true;
}

bool DaemonClient::loadProfile(const QString& name) {
    for (const auto& p : m_profiles) {
        if (p.name == name) {
            setProfileError(QString());
            applyStateLocallyAndSend(p.state);
            return true;
        }
    }
    setProfileError(QStringLiteral("Profile '%1' was not found.").arg(name));
    return false;
}

bool DaemonClient::renameProfile(const QString& oldName, const QString& newName) {
    const QString trimmed = newName.trimmed();
    if (trimmed.isEmpty()) {
        setProfileError(QStringLiteral("Profile name cannot be empty."));
        return false;
    }
    int targetIdx = -1;
    for (int i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles[i].name == oldName) {
            targetIdx = i;
        } else if (m_profiles[i].name.compare(trimmed, Qt::CaseInsensitive) == 0) {
            setProfileError(QStringLiteral("A profile named '%1' already exists.").arg(trimmed));
            return false;
        }
    }
    if (targetIdx < 0) {
        setProfileError(QStringLiteral("Profile '%1' was not found.").arg(oldName));
        return false;
    }
    const QString prev = m_profiles[targetIdx].name;
    m_profiles[targetIdx].name = trimmed;
    if (!m_store.saveProfilesNow(m_profiles)) {
        m_profiles[targetIdx].name = prev;
        setProfileError(QStringLiteral("Could not save profiles.json."));
        return false;
    }
    setProfileError(QString());
    emit profilesChanged();
    return true;
}

bool DaemonClient::deleteProfile(const QString& name) {
    for (int i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles[i].name == name) {
            const Profile removed = m_profiles.takeAt(i);
            if (!m_store.saveProfilesNow(m_profiles)) {
                m_profiles.insert(i, removed);
                setProfileError(QStringLiteral("Could not save profiles.json."));
                return false;
            }
            setProfileError(QString());
            emit profilesChanged();
            return true;
        }
    }
    setProfileError(QStringLiteral("Profile '%1' was not found.").arg(name));
    return false;
}

void DaemonClient::clearProfileError() {
    setProfileError(QString());
}

void DaemonClient::connectToDaemon() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    const bool registered = bus.isConnected()
        && bus.interface() != nullptr
        && bus.interface()->isServiceRegistered(QString::fromLatin1(kDbusServiceName)).value();

    m_daemonRunning = registered;
    if (!registered) {
        m_iface.reset();
        m_deviceStatus = QStringLiteral("daemon_stopped");
        emit statusChanged();
        return;
    }

    m_iface = std::make_unique<QDBusInterface>(
        QString::fromLatin1(kDbusServiceName),
        QString::fromLatin1(kDbusObjectPath),
        QString::fromLatin1(kDbusInterfaceName),
        bus);

    bus.connect(
        QString::fromLatin1(kDbusServiceName),
        QString::fromLatin1(kDbusObjectPath),
        QString::fromLatin1(kDbusInterfaceName),
        QStringLiteral("StateChanged"),
        this,
        SLOT(onDaemonStateChanged(QString)));

    bus.connect(
        QString::fromLatin1(kDbusServiceName),
        QString::fromLatin1(kDbusObjectPath),
        QString::fromLatin1(kDbusInterfaceName),
        QStringLiteral("DeviceStatusChanged"),
        this,
        SLOT(onDaemonDeviceStatusChanged(QString)));

    bus.connect(
        QString::fromLatin1(kDbusServiceName),
        QString::fromLatin1(kDbusObjectPath),
        QString::fromLatin1(kDbusInterfaceName),
        QStringLiteral("AmbientChanged"),
        this,
        SLOT(onDaemonAmbientChanged(QString)));

    refreshFromDaemon();
    queryDeviceStatus();
    queryAmbientStatus();
    emit statusChanged();
}

void DaemonClient::refreshFromDaemon() {
    if (!m_daemonRunning || !m_iface || !m_iface->isValid()) {
        return;
    }
    QDBusReply<QString> reply = m_iface->call(QStringLiteral("GetState"));
    if (!reply.isValid()) {
        setLastError(reply.error().message());
        return;
    }
    const StateLoadResult parsed = stateFromJsonBytes(reply.value().toUtf8());
    if (parsed.ok) {
        m_state = parsed.state;
        emit stateChanged();
    }
}

void DaemonClient::queryDeviceStatus() {
    if (!m_daemonRunning) {
        m_deviceStatus = QStringLiteral("daemon_stopped");
        emit statusChanged();
        return;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kDbusServiceName),
        QString::fromLatin1(kDbusObjectPath),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("Get"));
    msg << QString::fromLatin1(kDbusInterfaceName) << QStringLiteral("DeviceStatus");

    QDBusReply<QDBusVariant> reply = QDBusConnection::sessionBus().call(msg);
    if (reply.isValid()) {
        const QString status = reply.value().variant().toString();
        if (!status.isEmpty()) {
            m_deviceStatus = status;
            emit statusChanged();
            return;
        }
    }

    // Older daemon without DeviceStatus property: stay neutral until signal arrives.
    m_deviceStatus = QStringLiteral("unknown");
    emit statusChanged();
}

void DaemonClient::applyStateLocallyAndSend(const State& next) {
    m_state = next;
    emit stateChanged();

    if (!m_daemonRunning || !m_iface || !m_iface->isValid()) {
        setLastError(QStringLiteral("Daemon is not running; changes were not sent to hardware."));
        return;
    }

    m_pendingSendState = next;
    m_hasPendingSend = true;
    flushPendingSend();
}

void DaemonClient::flushPendingSend() {
    if (m_sendInFlight || !m_hasPendingSend || !m_daemonRunning || !m_iface || !m_iface->isValid()) {
        return;
    }

    m_hasPendingSend = false;
    m_sendInFlight = true;
    m_ignoreNextEcho = true;

    const QString payload = QString::fromUtf8(stateToJsonBytes(m_pendingSendState, true));
    QDBusPendingCall pending = m_iface->asyncCall(QStringLiteral("SetState"), payload);
    auto* watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        m_sendInFlight = false;
        QDBusPendingReply<bool> reply = *w;
        if (reply.isError()) {
            m_ignoreNextEcho = false;
            setLastError(reply.error().message());
        } else {
            setLastError(QString());
            recordLastAppliedNow();
        }
        flushPendingSend();
    });
}

void DaemonClient::onDaemonStateChanged(const QString& json) {
    if (m_ignoreNextEcho) {
        m_ignoreNextEcho = false;
        if (m_sendInFlight || m_hasPendingSend) {
            return;
        }
    }
    const StateLoadResult parsed = stateFromJsonBytes(json.toUtf8());
    if (parsed.ok) {
        m_state = parsed.state;
        emit stateChanged();
        recordLastAppliedNow();
    }
}

void DaemonClient::onDaemonDeviceStatusChanged(const QString& status) {
    if (m_deviceStatus != status) {
        m_deviceStatus = status;
        emit statusChanged();
    }
}

void DaemonClient::onDaemonAmbientChanged(const QString& json) {
    applyAmbientStatusJson(json);
}

void DaemonClient::queryAmbientStatus() {
    if (!m_daemonRunning) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kDbusServiceName),
        QString::fromLatin1(kDbusObjectPath),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("Get"));
    msg << QString::fromLatin1(kDbusInterfaceName) << QStringLiteral("AmbientStatus");
    QDBusReply<QDBusVariant> reply = QDBusConnection::sessionBus().call(msg);
    if (reply.isValid()) {
        applyAmbientStatusJson(reply.value().variant().toString());
    }
}

void DaemonClient::applyAmbientStatusJson(const QString& json) {
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();
    m_ambientActive = obj.value(QStringLiteral("active")).toBool();
    m_ambientState = obj.value(QStringLiteral("state")).toString(QStringLiteral("idle"));
    m_ambientMessage = obj.value(QStringLiteral("message")).toString();
    if (obj.value(QStringLiteral("smoothness")).isDouble()) {
        m_ambientSmoothness = obj.value(QStringLiteral("smoothness")).toDouble();
    }
    if (obj.value(QStringLiteral("intensity")).isDouble()) {
        m_ambientIntensity = obj.value(QStringLiteral("intensity")).toDouble();
    }
    m_ambientHasToken = obj.value(QStringLiteral("hasToken")).toBool();
    emit ambientChanged();
}

void DaemonClient::setAmbient(bool enabled) {
    if (!m_daemonRunning || !m_iface || !m_iface->isValid()) {
        setLastError(QStringLiteral("Daemon is not running."));
        return;
    }
    QDBusPendingCall pending = m_iface->asyncCall(QStringLiteral("SetAmbient"), enabled);
    auto* watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        QDBusPendingReply<bool> reply = *w;
        if (reply.isError()) {
            setLastError(reply.error().message());
        }
    });
}

void DaemonClient::setAmbientParams(double smoothness, double intensity) {
    m_ambientSmoothness = std::clamp(smoothness, 0.0, 0.95);
    m_ambientIntensity = std::clamp(intensity, 0.1, 1.5);
    emit ambientChanged();

    if (!m_daemonRunning || !m_iface || !m_iface->isValid()) {
        return;
    }
    m_iface->asyncCall(QStringLiteral("SetAmbientParams"), m_ambientSmoothness, m_ambientIntensity);
}

void DaemonClient::onServiceRegistered(const QString&) {
    connectToDaemon();
}

void DaemonClient::onServiceUnregistered(const QString&) {
    m_daemonRunning = false;
    m_iface.reset();
    m_sendInFlight = false;
    m_hasPendingSend = false;
    m_deviceStatus = QStringLiteral("daemon_stopped");
    m_ambientActive = false;
    m_ambientState = QStringLiteral("idle");
    emit statusChanged();
    emit ambientChanged();
}

void DaemonClient::setLastError(const QString& err) {
    if (m_lastError != err) {
        m_lastError = err;
        emit lastErrorChanged();
    }
}

void DaemonClient::setProfileError(const QString& err) {
    if (m_profileError != err) {
        m_profileError = err;
        emit profileErrorChanged();
    }
}

void DaemonClient::recordLastAppliedNow() {
    m_lastAppliedText = QStringLiteral("Last applied %1").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
    emit lastAppliedTextChanged();
}

QString DaemonClient::uiPrefsPath() const {
    return StateStore::defaultConfigDir() + QStringLiteral("/ui.json");
}

void DaemonClient::loadUiPrefs() {
    QFile file(uiPrefsPath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();
    if (obj.value(QStringLiteral("minimizeToTray")).isBool()) {
        m_minimizeToTray = obj.value(QStringLiteral("minimizeToTray")).toBool();
    }
    if (obj.value(QStringLiteral("trayNoticeShown")).isBool()) {
        m_trayNoticeShown = obj.value(QStringLiteral("trayNoticeShown")).toBool();
    }
}

void DaemonClient::saveUiPrefs() const {
    const QString path = uiPrefsPath();
    const QDir dir = QFileInfo(path).dir();
    if (!dir.exists()) {
        dir.mkpath(QStringLiteral("."));
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
    obj.insert(QStringLiteral("minimizeToTray"), m_minimizeToTray);
    obj.insert(QStringLiteral("trayNoticeShown"), m_trayNoticeShown);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    file.commit();
}

void DaemonClient::reloadProfiles() {
    const ProfilesLoadOutcome loaded = m_store.loadProfiles();
    m_profiles = loaded.profiles;
    emit profilesChanged();
}

} // namespace loq
