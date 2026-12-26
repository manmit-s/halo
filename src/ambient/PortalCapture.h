#pragma once

#include "core/AmbientSampler.h"

#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include <cstdint>
#include <memory>

namespace loq {

struct PipeWireState;

class PortalCapture final : public QObject {
    Q_OBJECT

public:
    explicit PortalCapture(bool silentRestore, QObject* parent = nullptr);
    ~PortalCapture() override;

    void start();
    void stop(bool clearDaemonColors = true);
    void updateParams(const AmbientParams& params);

signals:
    void finishedWithCode(int code);

private slots:
    void onCreateSessionResponse(uint code, const QVariantMap& results);
    void onSelectSourcesResponse(uint code, const QVariantMap& results);
    void onStartResponse(uint code, const QVariantMap& results);
    void onSessionClosed();
    void onSilentRestoreTimeout();
    void onColorsReady(const QStringList& hexColors);

private:
    void emitEvent(const QString& event, const QString& message = QString());
    QString makeToken(const QString& prefix);
    void callSelectSources();
    void callStart();
    void callOpenPipeWireRemote(std::uint64_t targetSerial, std::uint32_t fallbackNodeId);
    bool startPipeWire(int pwFd, std::uint64_t targetSerial, std::uint32_t fallbackNodeId);
    void stopPipeWire();
    void closePortalSession();
    void closePendingRequest();
    void sendClearLiveColors();

    bool m_silentRestore = false;
    bool m_stopped = false;
    int m_tokenCounter = 0;

    AmbientConfig m_config;
    QMutex m_paramsMutex;
    AmbientParams m_liveParams;
    AmbientSampler m_sampler;

    QString m_sessionHandle;
    QString m_pendingRequestPath;
    QTimer m_silentTimer;

    bool m_sendInFlight = false;
    bool m_hasPendingColors = false;
    QStringList m_pendingColors;

    std::unique_ptr<PipeWireState> m_pw;
};

} // namespace loq
