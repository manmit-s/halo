#include "daemon/AmbientSupervisor.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace loq {

AmbientSupervisor::AmbientSupervisor(RgbController& controller, QObject* parent)
    : QObject(parent)
    , m_controller(controller)
    , m_config(loadAmbientConfig()) {
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &AmbientSupervisor::onHelperReadyReadStdout);
    connect(&m_process, &QProcess::readyReadStandardError, this, &AmbientSupervisor::onHelperReadyReadStderr);
    connect(&m_process, &QProcess::finished, this, &AmbientSupervisor::onHelperFinished);
    connect(&m_process, &QProcess::errorOccurred, this, &AmbientSupervisor::onHelperError);
}

AmbientSupervisor::~AmbientSupervisor() {
    m_stoppingIntentionally = true;
    if (m_process.state() != QProcess::NotRunning) {
        m_process.terminate();
        if (!m_process.waitForFinished(1500)) {
            m_process.kill();
            m_process.waitForFinished(500);
        }
    }
}

bool AmbientSupervisor::isRunning() const {
    return m_process.state() != QProcess::NotRunning;
}

QString AmbientSupervisor::findHelperBinary() const {
    const QString adjacent = QCoreApplication::applicationDirPath() + QStringLiteral("/halo-ambient");
    if (QFileInfo::exists(adjacent) && QFileInfo(adjacent).isExecutable()) {
        return adjacent;
    }
    const QString installed = QStringLiteral("/usr/local/bin/halo-ambient");
    if (QFileInfo::exists(installed) && QFileInfo(installed).isExecutable()) {
        return installed;
    }
    return QStandardPaths::findExecutable(QStringLiteral("halo-ambient"));
}

bool AmbientSupervisor::setEnabled(bool enabled) {
    if (!enabled) {
        m_wasActiveBeforeSleep = false;
        stopHelper(QStringLiteral("idle"), QString());
        return true;
    }

    if (!m_controller.desiredState().powerOn) {
        m_state = QStringLiteral("stopped");
        m_message = QStringLiteral("Turn keyboard lights on before starting Ambient mode.");
        emitStatus();
        return false;
    }

    if (m_controller.isSleeping()) {
        m_state = QStringLiteral("stopped");
        m_message = QStringLiteral("Cannot start Ambient mode while sleeping.");
        emitStatus();
        return false;
    }

    m_config = loadAmbientConfig();
    if (isRunning()) {
        return true;
    }
    return launchHelper(false);
}

bool AmbientSupervisor::setParams(double smoothness, double intensity) {
    m_config = loadAmbientConfig();
    m_config.params.smoothness = AmbientSampler::clampSmoothness(static_cast<float>(smoothness));
    m_config.params.intensity = AmbientSampler::clampIntensity(static_cast<float>(intensity));
    const bool ok = saveAmbientConfig(m_config);
    sendParamsToHelper();
    emitStatus();
    return ok;
}

void AmbientSupervisor::sendParamsToHelper() {
    if (!isRunning()) {
        return;
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("smoothness"), static_cast<double>(m_config.params.smoothness));
    obj.insert(QStringLiteral("intensity"), static_cast<double>(m_config.params.intensity));
    const QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
    m_process.write(line);
}

bool AmbientSupervisor::launchHelper(bool silentRestore) {
    const QString bin = findHelperBinary();
    if (bin.isEmpty()) {
        m_active = false;
        m_state = QStringLiteral("error");
        m_message = QStringLiteral("Helper binary halo-ambient was not found. Rebuild and reinstall.");
        emitStatus();
        return false;
    }

    m_stdoutBuf.clear();
    m_stoppingIntentionally = false;
    m_active = true;
    m_state = QStringLiteral("requesting");
    m_message = silentRestore
        ? QStringLiteral("Attempting silent screen-share restore…")
        : QStringLiteral("Waiting for screen-share permission…");
    emitStatus();

    QStringList args;
    if (silentRestore) {
        args << QStringLiteral("--silent-restore");
    }
    m_process.start(bin, args, QIODevice::ReadWrite);
    return true;
}

void AmbientSupervisor::stopHelper(const QString& reasonState, const QString& reasonMessage) {
    m_active = false;
    m_stoppingIntentionally = true;
    if (m_process.state() != QProcess::NotRunning) {
        m_process.terminate();
        if (!m_process.waitForFinished(1500)) {
            m_process.kill();
            m_process.waitForFinished(500);
        }
    }
    m_controller.clearLiveColors();
    m_state = reasonState;
    m_message = reasonMessage;
    emitStatus();
}

void AmbientSupervisor::onPrepareForSleep(bool goingToSleep) {
    if (goingToSleep) {
        m_wasActiveBeforeSleep = m_active || isRunning();
        if (m_wasActiveBeforeSleep) {
            stopHelper(QStringLiteral("stopped"), QStringLiteral("Paused for sleep."));
        }
        return;
    }

    if (!m_wasActiveBeforeSleep) {
        return;
    }
    m_wasActiveBeforeSleep = false;

    if (!m_controller.desiredState().powerOn) {
        m_state = QStringLiteral("stopped");
        m_message = QStringLiteral("Ambient stopped after sleep because lights are off.");
        emitStatus();
        return;
    }

    m_config = loadAmbientConfig();
    if (m_config.restoreToken.isEmpty()) {
        m_active = false;
        m_state = QStringLiteral("stopped");
        m_message = QStringLiteral("Ambient stopped after sleep: no saved screen-sharing permission.");
        emitStatus();
        return;
    }

    launchHelper(true);
}

void AmbientSupervisor::onPowerChanged(bool powerOn) {
    if (!powerOn && (m_active || isRunning())) {
        m_wasActiveBeforeSleep = false;
        stopHelper(QStringLiteral("idle"), QStringLiteral("Stopped because lights were turned off."));
    }
}

void AmbientSupervisor::onHelperReadyReadStdout() {
    m_stdoutBuf.append(m_process.readAllStandardOutput());
    while (true) {
        const qsizetype nl = m_stdoutBuf.indexOf('\n');
        if (nl < 0) {
            break;
        }
        const QByteArray line = m_stdoutBuf.left(nl).trimmed();
        m_stdoutBuf.remove(0, nl + 1);
        if (line.isEmpty()) {
            continue;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(line);
        if (!doc.isObject()) {
            continue;
        }
        const QJsonObject obj = doc.object();
        const QString ev = obj.value(QStringLiteral("event")).toString();
        const QString msg = obj.value(QStringLiteral("message")).toString();

        if (ev == QStringLiteral("capturing")) {
            m_state = QStringLiteral("capturing");
            m_message = msg.isEmpty() ? QStringLiteral("Capturing screen.") : msg;
            m_config = loadAmbientConfig();
            emitStatus();
        } else if (ev == QStringLiteral("requesting")) {
            m_state = QStringLiteral("requesting");
            m_message = msg;
            emitStatus();
        } else if (ev == QStringLiteral("revoked")) {
            m_state = QStringLiteral("stopped");
            m_message = msg.isEmpty() ? QStringLiteral("Screen sharing was stopped or revoked.") : msg;
            emitStatus();
        } else if (ev == QStringLiteral("silent_timeout")) {
            m_state = QStringLiteral("stopped");
            m_message = QStringLiteral("Ambient stopped after sleep: saved permission required a prompt.");
            emitStatus();
        } else if (ev == QStringLiteral("error")) {
            m_state = QStringLiteral("error");
            m_message = msg;
            emitStatus();
        }
    }
}

void AmbientSupervisor::onHelperReadyReadStderr() {
    const QByteArray err = m_process.readAllStandardError().trimmed();
    if (!err.isEmpty()) {
        qWarning().noquote() << QStringLiteral("[halo-ambient] %1").arg(QString::fromUtf8(err));
    }
}

void AmbientSupervisor::onHelperFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    const bool intentional = m_stoppingIntentionally;
    m_stoppingIntentionally = false;
    m_active = false;
    m_controller.clearLiveColors();

    if (intentional) {
        return;
    }

    if (exitStatus == QProcess::CrashExit) {
        m_state = QStringLiteral("error");
        m_message = QStringLiteral("Capture helper crashed (previous colours restored).");
    } else if (exitCode == 3) {
        m_state = QStringLiteral("stopped");
        m_message = QStringLiteral("Ambient stopped after sleep: saved permission required a prompt.");
    } else if (exitCode == 2) {
        m_state = QStringLiteral("stopped");
        m_message = QStringLiteral("Screen sharing ended or was revoked.");
    } else if (exitCode != 0 && m_state != QStringLiteral("error")) {
        m_state = QStringLiteral("error");
        m_message = QStringLiteral("Ambient helper exited with code %1.").arg(exitCode);
    } else if (exitCode == 0 && m_state == QStringLiteral("capturing")) {
        m_state = QStringLiteral("idle");
        m_message.clear();
    }
    emitStatus();
}

void AmbientSupervisor::onHelperError(QProcess::ProcessError error) {
    if (m_stoppingIntentionally) {
        return;
    }
    m_active = false;
    m_controller.clearLiveColors();
    m_state = QStringLiteral("error");
    if (error == QProcess::FailedToStart) {
        m_message = QStringLiteral("Failed to start halo-ambient helper.");
    } else if (error == QProcess::Crashed) {
        m_message = QStringLiteral("Capture helper crashed (previous colours restored).");
    } else {
        m_message = m_process.errorString();
    }
    emitStatus();
}

QString AmbientSupervisor::statusJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("active"), m_active);
    obj.insert(QStringLiteral("state"), m_state);
    obj.insert(QStringLiteral("message"), m_message);
    obj.insert(QStringLiteral("smoothness"), static_cast<double>(m_config.params.smoothness));
    obj.insert(QStringLiteral("intensity"), static_cast<double>(m_config.params.intensity));
    obj.insert(QStringLiteral("hasToken"), !m_config.restoreToken.isEmpty());
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

void AmbientSupervisor::emitStatus() {
    emit statusChanged(statusJson());
}

} // namespace loq
