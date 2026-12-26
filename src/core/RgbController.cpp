#include "core/RgbController.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>

namespace loq {

QString deviceStatusToString(DeviceStatus status) {
    switch (status) {
    case DeviceStatus::Connected:
        return QStringLiteral("connected");
    case DeviceStatus::NotFound:
        return QStringLiteral("not_found");
    case DeviceStatus::PermissionDenied:
        return QStringLiteral("permission_denied");
    case DeviceStatus::Disconnected:
        return QStringLiteral("disconnected");
    case DeviceStatus::Error:
        return QStringLiteral("error");
    case DeviceStatus::Unknown:
        return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

RgbController::RgbController(HidTransport& transport, QObject* parent)
    : QObject(parent)
    , m_transport(transport)
    , m_clock([]() { return QDateTime::currentMSecsSinceEpoch(); }) {
    m_throttleTimer.setSingleShot(true);
    connect(&m_throttleTimer, &QTimer::timeout, this, [this]() {
        flushThrottled();
    });

    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, [this]() {
        if (m_sleeping) {
            return;
        }
        qInfo().noquote() << QStringLiteral("Reconnect attempt %1/%2...")
                                 .arg(m_retryIndex + 1)
                                 .arg(static_cast<int>(m_retryDelaysMs.size()));
        writePacket(m_desiredState, m_waitingForResumeFirstSuccess);
    });

    m_postResumeTimer.setSingleShot(true);
    connect(&m_postResumeTimer, &QTimer::timeout, this, [this]() {
        if (m_sleeping) {
            return;
        }
        qInfo().noquote() << QStringLiteral("Post-resume confirmation reapply.");
        writePacket(m_desiredState, false);
    });
}

qint64 RgbController::nowMs() const {
    return m_clock ? m_clock() : QDateTime::currentMSecsSinceEpoch();
}

void RgbController::setStatus(DeviceStatus status, const QString& detail) {
    const bool changed = (m_status != status || m_lastError != detail);
    m_status = status;
    m_lastError = detail;
    if (changed) {
        emit deviceStatusChanged(status, detail);
    }
}

void RgbController::stopTimers() {
    m_throttleTimer.stop();
    m_retryTimer.stop();
    m_postResumeTimer.stop();
    m_hasPendingWrite = false;
}

void RgbController::setDesiredState(const State& state) {
    m_desiredState = state;
    if (m_sleeping) {
        return;
    }

    const qint64 now = nowMs();
    const qint64 elapsed = m_hasSentBefore ? (now - m_lastWriteAttemptMs) : m_minWriteIntervalMs;
    if (elapsed >= m_minWriteIntervalMs && !m_throttleTimer.isActive()) {
        writePacket(state, false);
    } else {
        m_pendingWriteState = state;
        m_hasPendingWrite = true;
        if (!m_throttleTimer.isActive()) {
            const int waitMs = static_cast<int>(std::max<qint64>(1, m_minWriteIntervalMs - elapsed));
            m_throttleTimer.start(waitMs);
        }
    }
}

void RgbController::flushThrottled() {
    if (m_sleeping || !m_hasPendingWrite) {
        return;
    }
    const State s = m_pendingWriteState;
    m_hasPendingWrite = false;
    writePacket(s, false);
}

bool RgbController::applyNow(const State& state) {
    m_desiredState = state;
    if (!state.powerOn) {
        m_hasLiveOverride = false;
    }
    m_hasPendingWrite = false;
    m_throttleTimer.stop();
    if (m_sleeping) {
        return false;
    }
    return writePacket(state, false);
}

bool RgbController::reapply() {
    if (m_sleeping) {
        return false;
    }
    m_retryTimer.stop();
    m_retryIndex = 0;
    return writePacket(m_desiredState, false);
}

void RgbController::setLiveColors(const std::array<Rgb, kZoneCount>& zones) {
    if (m_sleeping || !m_desiredState.powerOn) {
        return;
    }
    m_hasLiveOverride = true;
    m_liveZones = zones;

    State live = m_desiredState;
    live.effect = Effect::Static;
    live.zones = zones;
    live.powerOn = true;

    const qint64 now = nowMs();
    const qint64 elapsed = m_hasSentBefore ? (now - m_lastWriteAttemptMs) : m_minWriteIntervalMs;
    if (elapsed >= m_minWriteIntervalMs && !m_throttleTimer.isActive()) {
        writePacket(live, false);
    } else {
        m_pendingWriteState = live;
        m_hasPendingWrite = true;
        if (!m_throttleTimer.isActive()) {
            const int waitMs = static_cast<int>(std::max<qint64>(1, m_minWriteIntervalMs - elapsed));
            m_throttleTimer.start(waitMs);
        }
    }
}

void RgbController::clearLiveColors() {
    if (!m_hasLiveOverride) {
        return;
    }
    m_hasLiveOverride = false;
    m_hasPendingWrite = false;
    m_throttleTimer.stop();
    if (!m_sleeping) {
        writePacket(m_desiredState, false);
    }
}

void RgbController::onPrepareForSleep(bool goingToSleep) {
    if (goingToSleep) {
        qInfo().noquote() << QStringLiteral("System preparing for sleep: stopping timers.");
        m_sleeping = true;
        m_hasLiveOverride = false;
        m_waitingForResumeFirstSuccess = false;
        stopTimers();
        emit stoppingEffects();
        return;
    }

    qInfo().noquote() << QStringLiteral("System resumed: closing old handle, re-enumerating, reapplying.");
    m_sleeping = false;
    stopTimers();
    m_transport.close();
    m_retryIndex = 0;
    m_waitingForResumeFirstSuccess = true;
    writePacket(m_desiredState, true);
}

bool RgbController::ensureOpen() {
    if (m_transport.isOpen()) {
        return true;
    }

    const HidOpenResult res = openTargetDevice(m_transport);
    if (!res.ok) {
        const QString err = QString::fromStdString(res.error);
        if (res.permissionDenied) {
            setStatus(DeviceStatus::PermissionDenied, err);
        } else if (res.notFound) {
            setStatus(DeviceStatus::NotFound, err);
        } else {
            setStatus(DeviceStatus::Error, err);
        }
        qWarning().noquote() << QStringLiteral("Open failed: %1").arg(err);
        return false;
    }

    setStatus(DeviceStatus::Connected, QString());
    return true;
}

bool RgbController::writePacket(const State& state, bool isResumeApply) {
    m_hasSentBefore = true;
    m_lastWriteAttemptMs = nowMs();

    if (!ensureOpen()) {
        scheduleReconnect();
        return false;
    }

    const Packet::Bytes packet = Packet::build(state.toPacketParams());
    const HidWriteResult writeRes = m_transport.sendFeatureReport(packet);
    if (!writeRes.ok) {
        const QString err = QStringLiteral("hid_send_feature_report returned %1 (expected %2): %3")
                                .arg(writeRes.bytesWritten)
                                .arg(static_cast<int>(kPacketSize))
                                .arg(QString::fromStdString(writeRes.error));
        qWarning().noquote() << err;
        m_transport.close();
        setStatus(DeviceStatus::Disconnected, err);
        scheduleReconnect();
        return false;
    }

    m_retryTimer.stop();
    m_retryIndex = 0;
    m_lastAppliedState = state;
    m_lastAppliedMs = nowMs();
    setStatus(DeviceStatus::Connected, QString());
    emit stateApplied(state, m_lastAppliedMs);

    if (isResumeApply && m_waitingForResumeFirstSuccess) {
        m_waitingForResumeFirstSuccess = false;
        m_postResumeTimer.start(m_postResumeReapplyDelayMs);
    }
    return true;
}

void RgbController::scheduleReconnect() {
    if (m_sleeping || m_retryTimer.isActive()) {
        return;
    }
    if (m_retryIndex >= static_cast<int>(m_retryDelaysMs.size())) {
        qWarning().noquote() << QStringLiteral("Reconnect attempts exhausted; waiting for next reapply or resume.");
        return;
    }
    const int delayMs = m_retryDelaysMs[static_cast<std::size_t>(m_retryIndex)];
    ++m_retryIndex;
    m_retryTimer.start(delayMs);
}

QStringList RgbController::detectCompetingControllers() {
    QStringList found;
    QDir proc(QStringLiteral("/proc"));
    const QStringList entries = proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        bool isPid = false;
        entry.toULong(&isPid);
        if (!isPid) {
            continue;
        }
        QFile commFile(proc.filePath(entry + QStringLiteral("/comm")));
        if (!commFile.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QString comm = QString::fromUtf8(commFile.readAll()).trimmed().toLower();
        if (comm.contains(QStringLiteral("openrgb"))) {
            found.push_back(QStringLiteral("%1 (pid %2)").arg(comm, entry));
        }
    }
    return found;
}

} // namespace loq
