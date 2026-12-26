#pragma once

#include "core/AmbientSampler.h"
#include "core/RgbController.h"

#include <QObject>
#include <QProcess>
#include <QString>

namespace loq {

class AmbientSupervisor final : public QObject {
    Q_OBJECT

public:
    explicit AmbientSupervisor(RgbController& controller, QObject* parent = nullptr);
    ~AmbientSupervisor() override;

    bool setEnabled(bool enabled);
    bool setParams(double smoothness, double intensity);
    bool isRunning() const;

    QString statusJson() const;

    void onPrepareForSleep(bool goingToSleep);
    void onPowerChanged(bool powerOn);

signals:
    void statusChanged(const QString& json);

private slots:
    void onHelperReadyReadStdout();
    void onHelperReadyReadStderr();
    void onHelperFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onHelperError(QProcess::ProcessError error);

private:
    bool launchHelper(bool silentRestore);
    void stopHelper(const QString& reasonState, const QString& reasonMessage);
    void emitStatus();
    QString findHelperBinary() const;
    void sendParamsToHelper();

    RgbController& m_controller;
    QProcess m_process;
    QByteArray m_stdoutBuf;

    AmbientConfig m_config;
    QString m_state = QStringLiteral("idle"); // idle | requesting | capturing | stopped | error
    QString m_message;
    bool m_active = false;
    bool m_stoppingIntentionally = false;
    bool m_wasActiveBeforeSleep = false;
};

} // namespace loq
