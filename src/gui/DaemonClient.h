#pragma once

#include "core/State.h"
#include "core/StateStore.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <memory>

class QDBusInterface;
class QDBusServiceWatcher;

namespace loq {

class DaemonClient final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool daemonRunning READ daemonRunning NOTIFY statusChanged)
    Q_PROPERTY(QString deviceStatus READ deviceStatus NOTIFY statusChanged)
    Q_PROPERTY(QString deviceStatusLabel READ deviceStatusLabel NOTIFY statusChanged)
    Q_PROPERTY(QString deviceStatusHelp READ deviceStatusHelp NOTIFY statusChanged)
    Q_PROPERTY(bool hasErrorStatus READ hasErrorStatus NOTIFY statusChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString lastAppliedText READ lastAppliedText NOTIFY lastAppliedTextChanged)

    Q_PROPERTY(QString effect READ effect NOTIFY stateChanged)
    Q_PROPERTY(int speed READ speed NOTIFY stateChanged)
    Q_PROPERTY(int brightness READ brightness NOTIFY stateChanged)
    Q_PROPERTY(bool powerOn READ powerOn NOTIFY stateChanged)
    Q_PROPERTY(QStringList zones READ zones NOTIFY stateChanged)
    Q_PROPERTY(QString waveDirection READ waveDirection NOTIFY stateChanged)
    Q_PROPERTY(bool usesColors READ usesColors NOTIFY stateChanged)
    Q_PROPERTY(bool usesSpeed READ usesSpeed NOTIFY stateChanged)
    Q_PROPERTY(bool usesWaveDirection READ usesWaveDirection NOTIFY stateChanged)

    Q_PROPERTY(int selectedZone READ selectedZone WRITE setSelectedZone NOTIFY selectedZoneChanged)
    Q_PROPERTY(bool syncAllZones READ syncAllZones WRITE setSyncAllZones NOTIFY syncAllZonesChanged)
    Q_PROPERTY(bool minimizeToTray READ minimizeToTray WRITE setMinimizeToTray NOTIFY minimizeToTrayChanged)
    Q_PROPERTY(bool trayNoticeShown READ trayNoticeShown NOTIFY trayNoticeShownChanged)

    Q_PROPERTY(QVariantList presets READ presets CONSTANT)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(QString profileError READ profileError NOTIFY profileErrorChanged)

    Q_PROPERTY(bool ambientActive READ ambientActive NOTIFY ambientChanged)
    Q_PROPERTY(QString ambientState READ ambientState NOTIFY ambientChanged)
    Q_PROPERTY(QString ambientMessage READ ambientMessage NOTIFY ambientChanged)
    Q_PROPERTY(double ambientSmoothness READ ambientSmoothness NOTIFY ambientChanged)
    Q_PROPERTY(double ambientIntensity READ ambientIntensity NOTIFY ambientChanged)
    Q_PROPERTY(bool ambientHasToken READ ambientHasToken NOTIFY ambientChanged)

public:
    explicit DaemonClient(QObject* parent = nullptr);
    ~DaemonClient() override;

    bool daemonRunning() const { return m_daemonRunning; }
    QString deviceStatus() const { return m_deviceStatus; }
    QString deviceStatusLabel() const;
    QString deviceStatusHelp() const;
    bool hasErrorStatus() const;
    QString lastError() const { return m_lastError; }
    QString lastAppliedText() const { return m_lastAppliedText; }

    QString effect() const { return effectToString(m_state.effect); }
    int speed() const { return m_state.speed; }
    int brightness() const { return m_state.brightness; }
    bool powerOn() const { return m_state.powerOn; }
    QStringList zones() const;
    QString waveDirection() const { return waveDirectionToString(m_state.waveDirection); }
    bool usesColors() const { return Packet::effectUsesColors(m_state.effect); }
    bool usesSpeed() const { return m_state.effect != Effect::Static; }
    bool usesWaveDirection() const { return Packet::effectUsesWaveDirection(m_state.effect); }

    int selectedZone() const { return m_selectedZone; }
    void setSelectedZone(int zone);
    bool syncAllZones() const { return m_syncAllZones; }
    void setSyncAllZones(bool sync);
    bool minimizeToTray() const { return m_minimizeToTray; }
    void setMinimizeToTray(bool minimize);
    bool trayNoticeShown() const { return m_trayNoticeShown; }

    QVariantList presets() const;
    QVariantList profiles() const;
    QString profileError() const { return m_profileError; }

    bool ambientActive() const { return m_ambientActive; }
    QString ambientState() const { return m_ambientState; }
    QString ambientMessage() const { return m_ambientMessage; }
    double ambientSmoothness() const { return m_ambientSmoothness; }
    double ambientIntensity() const { return m_ambientIntensity; }
    bool ambientHasToken() const { return m_ambientHasToken; }

    Q_INVOKABLE void setEffect(const QString& effectName);
    Q_INVOKABLE void setSpeed(int speed);
    Q_INVOKABLE void setBrightnessLevel(int level); // 0 = Off, 1 = Low, 2 = High
    Q_INVOKABLE void setPower(bool on);
    Q_INVOKABLE void setZoneColor(int zoneIndex, const QString& hex);
    Q_INVOKABLE void setAllZonesColor(const QString& hex);
    Q_INVOKABLE void setZoneColors(const QStringList& hexes);
    Q_INVOKABLE void copyToClipboard(const QString& text);
    Q_INVOKABLE void setWaveDirection(const QString& dir);
    Q_INVOKABLE void reapply();
    Q_INVOKABLE void refreshFromDaemon();

    Q_INVOKABLE void applyPreset(const QString& presetId);
    Q_INVOKABLE bool saveProfile(const QString& name);
    Q_INVOKABLE bool loadProfile(const QString& name);
    Q_INVOKABLE bool renameProfile(const QString& oldName, const QString& newName);
    Q_INVOKABLE bool deleteProfile(const QString& name);
    Q_INVOKABLE void clearProfileError();

    Q_INVOKABLE void markTrayNoticeShown();
    Q_INVOKABLE bool isValidHexColor(const QString& hex) const;

    Q_INVOKABLE void setAmbient(bool enabled);
    Q_INVOKABLE void setAmbientParams(double smoothness, double intensity);

signals:
    void statusChanged();
    void lastErrorChanged();
    void lastAppliedTextChanged();
    void stateChanged();
    void selectedZoneChanged();
    void syncAllZonesChanged();
    void minimizeToTrayChanged();
    void trayNoticeShownChanged();
    void profilesChanged();
    void profileErrorChanged();
    void ambientChanged();

private slots:
    void onDaemonStateChanged(const QString& json);
    void onDaemonDeviceStatusChanged(const QString& status);
    void onDaemonAmbientChanged(const QString& json);
    void onServiceRegistered(const QString& service);
    void onServiceUnregistered(const QString& service);

private:
    void connectToDaemon();
    void queryDeviceStatus();
    void queryAmbientStatus();
    void applyAmbientStatusJson(const QString& json);
    void applyStateLocallyAndSend(const State& next);
    void flushPendingSend();
    void setLastError(const QString& err);
    void setProfileError(const QString& err);
    void recordLastAppliedNow();
    void loadUiPrefs();
    void saveUiPrefs() const;
    QString uiPrefsPath() const;
    void reloadProfiles();

    StateStore m_store;
    State m_state = State::safeDefault();
    QVector<Profile> m_profiles;

    bool m_daemonRunning = false;
    QString m_deviceStatus = QStringLiteral("daemon_stopped");
    QString m_lastError;
    QString m_lastAppliedText = QStringLiteral("Not yet applied in this session");
    QString m_profileError;

    int m_selectedZone = 0;
    bool m_syncAllZones = false;
    bool m_minimizeToTray = true;
    bool m_trayNoticeShown = false;

    bool m_sendInFlight = false;
    bool m_hasPendingSend = false;
    State m_pendingSendState = State::safeDefault();
    bool m_ignoreNextEcho = false;

    bool m_ambientActive = false;
    QString m_ambientState = QStringLiteral("idle");
    QString m_ambientMessage;
    double m_ambientSmoothness = 0.65;
    double m_ambientIntensity = 1.0;
    bool m_ambientHasToken = false;

    std::unique_ptr<QDBusInterface> m_iface;
    std::unique_ptr<QDBusServiceWatcher> m_watcher;
};

} // namespace loq
