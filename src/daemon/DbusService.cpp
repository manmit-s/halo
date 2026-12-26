#include "daemon/DbusService.h"
#include "daemon/AmbientSupervisor.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDebug>

namespace loq {

DbusAdaptor::DbusAdaptor(DbusService* service)
    : QDBusAbstractAdaptor(service)
    , m_service(service) {
    setAutoRelaySignals(false);
}

QString DbusAdaptor::DeviceStatus() const {
    return m_service->handleGetDeviceStatus();
}

QString DbusAdaptor::AmbientStatus() const {
    return m_service->handleGetAmbientStatus();
}

QString DbusAdaptor::GetState() {
    return m_service->handleGetState();
}

bool DbusAdaptor::SetState(const QString& json) {
    return m_service->handleSetState(json);
}

bool DbusAdaptor::Reapply() {
    return m_service->handleReapply();
}

bool DbusAdaptor::SetPower(bool on) {
    return m_service->handleSetPower(on);
}

bool DbusAdaptor::SetLiveColors(const QStringList& zones) {
    return m_service->handleSetLiveColors(zones);
}

void DbusAdaptor::ClearLiveColors() {
    m_service->handleClearLiveColors();
}

bool DbusAdaptor::SetAmbient(bool enabled) {
    return m_service->handleSetAmbient(enabled);
}

bool DbusAdaptor::SetAmbientParams(double smoothness, double intensity) {
    return m_service->handleSetAmbientParams(smoothness, intensity);
}

DbusService::DbusService(RgbController& controller, StateStore& store, AmbientSupervisor* ambient, QObject* parent)
    : QObject(parent)
    , m_controller(controller)
    , m_store(store)
    , m_ambient(ambient)
    , m_adaptor(new DbusAdaptor(this)) {
    connect(&m_controller, &RgbController::deviceStatusChanged, this, [this](DeviceStatus status, const QString&) {
        emit m_adaptor->DeviceStatusChanged(deviceStatusToString(status));
    });
    if (m_ambient) {
        connect(m_ambient, &AmbientSupervisor::statusChanged, this, [this](const QString& json) {
            emit m_adaptor->AmbientChanged(json);
        });
    }
}

bool DbusService::registerOnSessionBus(QString& errorOut) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        errorOut = QStringLiteral("Session D-Bus unavailable: %1").arg(bus.lastError().message());
        return false;
    }

    if (!bus.registerService(QString::fromLatin1(kDbusServiceName))) {
        errorOut = QStringLiteral("Failed to register D-Bus service '%1' (is another Halo daemon already running?): %2")
                       .arg(QString::fromLatin1(kDbusServiceName), bus.lastError().message());
        return false;
    }

    if (!bus.registerObject(QString::fromLatin1(kDbusObjectPath), this, QDBusConnection::ExportAdaptors)) {
        errorOut = QStringLiteral("Failed to register D-Bus object '%1': %2")
                       .arg(QString::fromLatin1(kDbusObjectPath), bus.lastError().message());
        bus.unregisterService(QString::fromLatin1(kDbusServiceName));
        return false;
    }

    return true;
}

QString DbusService::handleGetDeviceStatus() const {
    return deviceStatusToString(m_controller.status());
}

QString DbusService::handleGetAmbientStatus() const {
    if (!m_ambient) {
        return QStringLiteral("{\"active\":false,\"state\":\"idle\",\"message\":\"\",\"smoothness\":0.65,\"intensity\":1.0,\"hasToken\":false}");
    }
    return m_ambient->statusJson();
}

QString DbusService::handleGetState() const {
    return QString::fromUtf8(stateToJsonBytes(m_controller.desiredState(), true));
}

bool DbusService::handleSetState(const QString& json) {
    const StateLoadResult parsed = stateFromJsonBytes(json.toUtf8());
    if (!parsed.ok) {
        qWarning().noquote() << QStringLiteral("Rejected invalid SetState payload: %1").arg(parsed.error);
        if (calledFromDBus()) {
            sendErrorReply(QDBusError::InvalidArgs, parsed.error);
        }
        return false;
    }

    if (!parsed.state.powerOn && m_ambient) {
        m_ambient->onPowerChanged(false);
    }
    m_store.scheduleSave(parsed.state);
    m_controller.setDesiredState(parsed.state);
    emit m_adaptor->StateChanged(QString::fromUtf8(stateToJsonBytes(parsed.state, true)));
    return true;
}

bool DbusService::handleReapply() {
    const bool ok = m_controller.reapply();
    if (!ok && calledFromDBus()) {
        sendErrorReply(QDBusError::Failed,
                       m_controller.lastError().isEmpty()
                           ? QStringLiteral("Failed to reapply keyboard lighting state.")
                           : m_controller.lastError());
    }
    return ok;
}

bool DbusService::handleSetPower(bool on) {
    if (!on && m_ambient) {
        m_ambient->onPowerChanged(false);
    }
    State next = m_controller.desiredState();
    next.powerOn = on;
    m_store.scheduleSave(next);
    const bool ok = m_controller.applyNow(next);
    emit m_adaptor->StateChanged(QString::fromUtf8(stateToJsonBytes(next, true)));
    if (!ok && calledFromDBus()) {
        sendErrorReply(QDBusError::Failed,
                       m_controller.lastError().isEmpty()
                           ? QStringLiteral("Failed to update keyboard power state.")
                           : m_controller.lastError());
    }
    return ok;
}

bool DbusService::handleSetLiveColors(const QStringList& zones) {
    if (zones.size() != static_cast<qsizetype>(kZoneCount)) {
        const QString err = QStringLiteral("SetLiveColors requires exactly %1 #RRGGBB strings.").arg(kZoneCount);
        if (calledFromDBus()) {
            sendErrorReply(QDBusError::InvalidArgs, err);
        }
        return false;
    }

    std::array<Rgb, kZoneCount> parsed{};
    for (std::size_t i = 0; i < kZoneCount; ++i) {
        const QString s = zones[static_cast<qsizetype>(i)];
        if (!s.startsWith(QLatin1Char('#'))) {
            const QString err = QStringLiteral("Invalid hex colour '%1' at zone %2.").arg(s).arg(i + 1);
            if (calledFromDBus()) {
                sendErrorReply(QDBusError::InvalidArgs, err);
            }
            return false;
        }
        const auto c = Packet::parseHexColor(s.toStdString());
        if (!c.has_value()) {
            const QString err = QStringLiteral("Invalid hex colour '%1' at zone %2.").arg(s).arg(i + 1);
            if (calledFromDBus()) {
                sendErrorReply(QDBusError::InvalidArgs, err);
            }
            return false;
        }
        parsed[i] = *c;
    }

    // Live colours NEVER save to state.json.
    m_controller.setLiveColors(parsed);
    return true;
}

void DbusService::handleClearLiveColors() {
    m_controller.clearLiveColors();
}

bool DbusService::handleSetAmbient(bool enabled) {
    if (!m_ambient) {
        return false;
    }
    return m_ambient->setEnabled(enabled);
}

bool DbusService::handleSetAmbientParams(double smoothness, double intensity) {
    if (!m_ambient) {
        return false;
    }
    return m_ambient->setParams(smoothness, intensity);
}

} // namespace loq
