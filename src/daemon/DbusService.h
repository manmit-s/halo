#pragma once

#include "core/RgbController.h"
#include "core/StateStore.h"

#include <QDBusAbstractAdaptor>
#include <QDBusContext>
#include <QObject>
#include <QString>
#include <QStringList>

namespace loq {

inline constexpr const char* kDbusServiceName = "io.github.halo";
inline constexpr const char* kDbusObjectPath = "/io/github/halo";
inline constexpr const char* kDbusInterfaceName = "io.github.halo";

class AmbientSupervisor;
class DbusService;

class DbusAdaptor final : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.halo")
    Q_PROPERTY(QString DeviceStatus READ DeviceStatus)
    Q_PROPERTY(QString AmbientStatus READ AmbientStatus)

public:
    explicit DbusAdaptor(DbusService* service);

    QString DeviceStatus() const;
    QString AmbientStatus() const;

public slots:
    QString GetState();
    bool SetState(const QString& json);
    bool Reapply();
    bool SetPower(bool on);
    bool SetLiveColors(const QStringList& zones);
    void ClearLiveColors();
    bool SetAmbient(bool enabled);
    bool SetAmbientParams(double smoothness, double intensity);

signals:
    void StateChanged(const QString& json);
    void DeviceStatusChanged(const QString& status);
    void AmbientChanged(const QString& json);

private:
    DbusService* m_service = nullptr;
};

class DbusService final : public QObject, protected QDBusContext {
    Q_OBJECT

public:
    DbusService(RgbController& controller, StateStore& store, AmbientSupervisor* ambient = nullptr, QObject* parent = nullptr);

    bool registerOnSessionBus(QString& errorOut);

    QString handleGetDeviceStatus() const;
    QString handleGetAmbientStatus() const;
    QString handleGetState() const;
    bool handleSetState(const QString& json);
    bool handleReapply();
    bool handleSetPower(bool on);
    bool handleSetLiveColors(const QStringList& zones);
    void handleClearLiveColors();
    bool handleSetAmbient(bool enabled);
    bool handleSetAmbientParams(double smoothness, double intensity);

private:
    RgbController& m_controller;
    StateStore& m_store;
    AmbientSupervisor* m_ambient = nullptr;
    DbusAdaptor* m_adaptor = nullptr;
};

} // namespace loq
