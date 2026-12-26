#pragma once

#include "core/HidTransport.h"
#include "core/State.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <vector>

namespace loq {

inline constexpr int kMinWriteIntervalMs = 34; // <= ~29.4 writes/s (max 30 Hz)
inline constexpr int kPostResumeReapplyDelayMs = 2000;

enum class DeviceStatus {
    Unknown,
    Connected,
    NotFound,
    PermissionDenied,
    Disconnected,
    Error,
};

QString deviceStatusToString(DeviceStatus status);

class RgbController final : public QObject {
    Q_OBJECT

public:
    using ClockFn = std::function<qint64()>;

    explicit RgbController(HidTransport& transport, QObject* parent = nullptr);

    void setDesiredState(const State& state);
    State desiredState() const { return m_desiredState; }

    // Synchronously writes state to the device (opens target if not already open).
    // On failure, closes the handle and enters the backoff reconnect path.
    bool applyNow(const State& state);
    bool reapply();

    // Live colour override (used by Ambient mode). Never modifies desiredState
    // and never touches state.json. Ignored when powered off or sleeping.
    void setLiveColors(const std::array<Rgb, kZoneCount>& zones);
    void clearLiveColors();
    bool hasLiveColors() const { return m_hasLiveOverride; }

    // Handles org.freedesktop.login1.Manager.PrepareForSleep(bool).
    void onPrepareForSleep(bool goingToSleep);
    void stopTimers();

    DeviceStatus status() const { return m_status; }
    QString lastError() const { return m_lastError; }
    std::optional<State> lastAppliedState() const { return m_lastAppliedState; }
    qint64 lastAppliedTimestampMs() const { return m_lastAppliedMs; }

    bool isSleeping() const { return m_sleeping; }
    bool isReconnecting() const { return m_retryTimer.isActive(); }
    int retryAttempt() const { return m_retryIndex; }

    const std::vector<int>& retryDelaysMs() const { return m_retryDelaysMs; }
    void setRetryDelaysMs(const std::vector<int>& delaysMs) { m_retryDelaysMs = delaysMs; }
    void setPostResumeReapplyDelayMs(int delayMs) { m_postResumeReapplyDelayMs = delayMs; }
    void setMinWriteIntervalMs(int intervalMs) { m_minWriteIntervalMs = intervalMs; }
    void setClock(ClockFn clock) { m_clock = std::move(clock); }

    // Read-only scan of /proc for known competing RGB controllers (e.g. OpenRGB).
    static QStringList detectCompetingControllers();

signals:
    void deviceStatusChanged(loq::DeviceStatus status, const QString& detail);
    void stateApplied(const loq::State& state, qint64 timestampMs);
    void stoppingEffects();

private:
    bool ensureOpen();
    bool writePacket(const State& state, bool isResumeApply);
    void setStatus(DeviceStatus status, const QString& detail);
    void scheduleReconnect();
    void flushThrottled();
    qint64 nowMs() const;

    HidTransport& m_transport;
    State m_desiredState = State::safeDefault();
    std::optional<State> m_lastAppliedState;
    qint64 m_lastAppliedMs = 0;

    bool m_hasLiveOverride = false;
    std::array<Rgb, kZoneCount> m_liveZones{};

    DeviceStatus m_status = DeviceStatus::Unknown;
    QString m_lastError;

    bool m_sleeping = false;
    bool m_hasPendingWrite = false;
    State m_pendingWriteState = State::safeDefault();
    bool m_hasSentBefore = false;
    qint64 m_lastWriteAttemptMs = 0;

    std::vector<int> m_retryDelaysMs = {500, 1000, 2000, 4000, 8000};
    int m_retryIndex = 0;
    bool m_waitingForResumeFirstSuccess = false;
    int m_postResumeReapplyDelayMs = kPostResumeReapplyDelayMs;
    int m_minWriteIntervalMs = kMinWriteIntervalMs;

    ClockFn m_clock;
    QTimer m_throttleTimer;
    QTimer m_retryTimer;
    QTimer m_postResumeTimer;
};

} // namespace loq
