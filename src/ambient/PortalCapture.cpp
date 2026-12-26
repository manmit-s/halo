#include "ambient/PortalCapture.h"
#include "daemon/DbusService.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iostream>
#include <unistd.h>

// PipeWire and SPA C headers use GNU statement expressions and C99 designated
// initializers that trigger -Wpedantic under strict C++20. Suppress only for
// these third-party C headers; all Halo code remains warning-free.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/video/raw.h>
#include <spa/pod/builder.h>
#pragma GCC diagnostic pop

namespace loq {

namespace {

inline constexpr const char* kPortalService = "org.freedesktop.portal.Desktop";
inline constexpr const char* kPortalPath = "/org/freedesktop/portal/desktop";
inline constexpr const char* kScreenCastIface = "org.freedesktop.portal.ScreenCast";
inline constexpr const char* kRequestIface = "org.freedesktop.portal.Request";
inline constexpr const char* kSessionIface = "org.freedesktop.portal.Session";

std::optional<PixelFormat> spaToPixelFormat(uint32_t fmt) {
    switch (fmt) {
    case SPA_VIDEO_FORMAT_BGRx:
        return PixelFormat::BGRx;
    case SPA_VIDEO_FORMAT_BGRA:
        return PixelFormat::BGRA;
    case SPA_VIDEO_FORMAT_RGBx:
        return PixelFormat::RGBx;
    case SPA_VIDEO_FORMAT_RGBA:
        return PixelFormat::RGBA;
    default:
        return std::nullopt;
    }
}

} // namespace

struct PipeWireState {
    PortalCapture* owner = nullptr;
    AmbientSampler* sampler = nullptr;
    QMutex* paramsMutex = nullptr;
    AmbientParams* liveParams = nullptr;

    struct pw_thread_loop* loop = nullptr;
    struct pw_context* context = nullptr;
    struct pw_core* core = nullptr;
    struct pw_stream* stream = nullptr;
    struct spa_hook streamListener{};

    struct spa_video_info_raw videoFormat{};
    bool hasVideoFormat = false;
    std::atomic<bool> reportedCapturing{false};
    std::atomic<bool> shuttingDown{false};
};

namespace {

void onStreamParamChanged(void* userdata, uint32_t id, const struct spa_pod* param) {
    auto* pw = static_cast<PipeWireState*>(userdata);
    if (!pw || param == nullptr || id != SPA_PARAM_Format) {
        return;
    }

    uint32_t mediaType = 0;
    uint32_t mediaSubtype = 0;
    if (spa_format_parse(param, &mediaType, &mediaSubtype) < 0) {
        return;
    }
    if (mediaType != SPA_MEDIA_TYPE_video || mediaSubtype != SPA_MEDIA_SUBTYPE_raw) {
        return;
    }
    if (spa_format_video_raw_parse(param, &pw->videoFormat) < 0) {
        return;
    }
    pw->hasVideoFormat = true;
}

void onStreamProcess(void* userdata) {
    auto* pw = static_cast<PipeWireState*>(userdata);
    if (!pw || pw->shuttingDown.load() || !pw->stream) {
        return;
    }

    struct pw_buffer* b = pw_stream_dequeue_buffer(pw->stream);
    if (!b) {
        return;
    }

    if (pw->hasVideoFormat && b->buffer && b->buffer->n_datas > 0) {
        const auto fmtOpt = spaToPixelFormat(pw->videoFormat.format);
        struct spa_data* d = &b->buffer->datas[0];
        const int width = static_cast<int>(pw->videoFormat.size.width);
        const int height = static_cast<int>(pw->videoFormat.size.height);

        if (fmtOpt.has_value() && d->data != nullptr && d->chunk != nullptr && width > 0 && height > 0) {
            const int stride = (d->chunk->stride > 0) ? d->chunk->stride : (width * 4);
            const std::uint32_t offset = d->chunk->offset;
            const std::uint32_t size = d->chunk->size;
            const std::uint64_t required = static_cast<std::uint64_t>(stride) * static_cast<std::uint64_t>(height);

            if (size >= required && offset <= d->maxsize && (d->maxsize - offset) >= required) {
                const auto* pixels = static_cast<const std::uint8_t*>(d->data) + offset;

                AmbientParams params;
                {
                    QMutexLocker lock(pw->paramsMutex);
                    params = *pw->liveParams;
                }

                const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
                const auto zonesOpt = pw->sampler->processFrame(
                    pixels, width, height, stride, *fmtOpt, params, nowMs);

                if (zonesOpt.has_value()) {
                    QStringList hexList;
                    hexList.reserve(static_cast<qsizetype>(kZoneCount));
                    for (const Rgb& c : *zonesOpt) {
                        hexList.push_back(QString::fromStdString(Packet::formatHexColor(c)));
                    }
                    QMetaObject::invokeMethod(
                        pw->owner,
                        "onColorsReady",
                        Qt::QueuedConnection,
                        Q_ARG(QStringList, hexList));
                }
            }
        }
    }

    pw_stream_queue_buffer(pw->stream, b);
}

void onStreamStateChanged(void* userdata, enum pw_stream_state /*old*/, enum pw_stream_state state, const char* error) {
    auto* pw = static_cast<PipeWireState*>(userdata);
    if (!pw || pw->shuttingDown.load()) {
        return;
    }
    if (state == PW_STREAM_STATE_STREAMING && !pw->reportedCapturing.exchange(true)) {
        QMetaObject::invokeMethod(pw->owner, [owner = pw->owner]() {
            QJsonObject obj;
            obj.insert(QStringLiteral("event"), QStringLiteral("capturing"));
            obj.insert(QStringLiteral("message"), QStringLiteral("Capturing screen (max 20 FPS)."));
            std::cout << QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString() << std::endl;
            (void)owner;
        }, Qt::QueuedConnection);
    } else if (state == PW_STREAM_STATE_ERROR && error != nullptr) {
        const QString errStr = QString::fromUtf8(error);
        QMetaObject::invokeMethod(pw->owner, [errStr]() {
            QJsonObject obj;
            obj.insert(QStringLiteral("event"), QStringLiteral("error"));
            obj.insert(QStringLiteral("message"), QStringLiteral("PipeWire stream error: %1").arg(errStr));
            std::cout << QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString() << std::endl;
        }, Qt::QueuedConnection);
    }
}

const struct pw_stream_events kStreamEvents = {
    PW_VERSION_STREAM_EVENTS,
    nullptr, // destroy
    onStreamStateChanged,
    nullptr, // control_info
    nullptr, // io_changed
    onStreamParamChanged,
    nullptr, // add_buffer
    nullptr, // remove_buffer
    onStreamProcess,
    nullptr, // drained
    nullptr, // command
    nullptr, // trigger_done
};

} // namespace

PortalCapture::PortalCapture(bool silentRestore, QObject* parent)
    : QObject(parent)
    , m_silentRestore(silentRestore)
    , m_config(loadAmbientConfig())
    , m_liveParams(m_config.params) {
    m_silentTimer.setSingleShot(true);
    m_silentTimer.setInterval(1500);
    connect(&m_silentTimer, &QTimer::timeout, this, &PortalCapture::onSilentRestoreTimeout);
}

PortalCapture::~PortalCapture() {
    stop(true);
}

void PortalCapture::emitEvent(const QString& event, const QString& message) {
    QJsonObject obj;
    obj.insert(QStringLiteral("event"), event);
    if (!message.isEmpty()) {
        obj.insert(QStringLiteral("message"), message);
    }
    std::cout << QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString() << std::endl;
}

QString PortalCapture::makeToken(const QString& prefix) {
    ++m_tokenCounter;
    return QStringLiteral("halo_%1_%2_%3").arg(prefix).arg(::getpid()).arg(m_tokenCounter);
}

void PortalCapture::updateParams(const AmbientParams& params) {
    QMutexLocker lock(&m_paramsMutex);
    m_liveParams.smoothness = AmbientSampler::clampSmoothness(params.smoothness);
    m_liveParams.intensity = AmbientSampler::clampIntensity(params.intensity);
}

void PortalCapture::start() {
    if (m_silentRestore && m_config.restoreToken.isEmpty()) {
        emitEvent(QStringLiteral("error"), QStringLiteral("No saved restore token for silent resume."));
        emit finishedWithCode(3);
        return;
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emitEvent(QStringLiteral("error"), QStringLiteral("Session D-Bus unavailable."));
        emit finishedWithCode(1);
        return;
    }

    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), makeToken(QStringLiteral("create")));
    options.insert(QStringLiteral("session_handle_token"), makeToken(QStringLiteral("sess")));

    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService),
        QString::fromLatin1(kPortalPath),
        QString::fromLatin1(kScreenCastIface),
        QStringLiteral("CreateSession"));
    call << options;

    QDBusReply<QDBusObjectPath> reply = bus.call(call);
    if (!reply.isValid()) {
        emitEvent(QStringLiteral("error"), QStringLiteral("ScreenCast CreateSession failed: %1").arg(reply.error().message()));
        emit finishedWithCode(1);
        return;
    }

    m_pendingRequestPath = reply.value().path();
    bus.connect(
        QString::fromLatin1(kPortalService),
        m_pendingRequestPath,
        QString::fromLatin1(kRequestIface),
        QStringLiteral("Response"),
        this,
        SLOT(onCreateSessionResponse(uint,QVariantMap)));
}

void PortalCapture::onCreateSessionResponse(uint code, const QVariantMap& results) {
    m_pendingRequestPath.clear();
    if (m_stopped) {
        return;
    }
    if (code != 0) {
        emitEvent(QStringLiteral("error"), QStringLiteral("ScreenCast session creation was denied or cancelled (code %1).").arg(code));
        emit finishedWithCode(1);
        return;
    }

    m_sessionHandle = results.value(QStringLiteral("session_handle")).toString();
    if (m_sessionHandle.isEmpty()) {
        emitEvent(QStringLiteral("error"), QStringLiteral("ScreenCast returned empty session_handle."));
        emit finishedWithCode(1);
        return;
    }

    QDBusConnection::sessionBus().connect(
        QString::fromLatin1(kPortalService),
        m_sessionHandle,
        QString::fromLatin1(kSessionIface),
        QStringLiteral("Closed"),
        this,
        SLOT(onSessionClosed()));

    callSelectSources();
}

void PortalCapture::callSelectSources() {
    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), makeToken(QStringLiteral("select")));
    options.insert(QStringLiteral("types"), static_cast<uint>(1));        // MONITOR
    options.insert(QStringLiteral("multiple"), false);
    options.insert(QStringLiteral("cursor_mode"), static_cast<uint>(1));  // Hidden
    options.insert(QStringLiteral("persist_mode"), static_cast<uint>(2)); // Persist until revoked
    if (!m_config.restoreToken.isEmpty()) {
        options.insert(QStringLiteral("restore_token"), m_config.restoreToken);
    }

    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService),
        QString::fromLatin1(kPortalPath),
        QString::fromLatin1(kScreenCastIface),
        QStringLiteral("SelectSources"));
    call << QDBusObjectPath(m_sessionHandle) << options;

    QDBusReply<QDBusObjectPath> reply = QDBusConnection::sessionBus().call(call);
    if (!reply.isValid()) {
        emitEvent(QStringLiteral("error"), QStringLiteral("ScreenCast SelectSources failed: %1").arg(reply.error().message()));
        stop(true);
        emit finishedWithCode(1);
        return;
    }

    m_pendingRequestPath = reply.value().path();
    QDBusConnection::sessionBus().connect(
        QString::fromLatin1(kPortalService),
        m_pendingRequestPath,
        QString::fromLatin1(kRequestIface),
        QStringLiteral("Response"),
        this,
        SLOT(onSelectSourcesResponse(uint,QVariantMap)));
}

void PortalCapture::onSelectSourcesResponse(uint code, const QVariantMap&) {
    m_pendingRequestPath.clear();
    if (m_stopped) {
        return;
    }
    if (code != 0) {
        emitEvent(QStringLiteral("error"), QStringLiteral("ScreenCast SelectSources failed (code %1).").arg(code));
        stop(true);
        emit finishedWithCode(1);
        return;
    }
    callStart();
}

void PortalCapture::callStart() {
    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), makeToken(QStringLiteral("start")));

    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService),
        QString::fromLatin1(kPortalPath),
        QString::fromLatin1(kScreenCastIface),
        QStringLiteral("Start"));
    call << QDBusObjectPath(m_sessionHandle) << QString() << options;

    QDBusReply<QDBusObjectPath> reply = QDBusConnection::sessionBus().call(call);
    if (!reply.isValid()) {
        emitEvent(QStringLiteral("error"), QStringLiteral("ScreenCast Start failed: %1").arg(reply.error().message()));
        stop(true);
        emit finishedWithCode(1);
        return;
    }

    m_pendingRequestPath = reply.value().path();
    QDBusConnection::sessionBus().connect(
        QString::fromLatin1(kPortalService),
        m_pendingRequestPath,
        QString::fromLatin1(kRequestIface),
        QStringLiteral("Response"),
        this,
        SLOT(onStartResponse(uint,QVariantMap)));

    if (m_silentRestore) {
        m_silentTimer.start();
    }
}

void PortalCapture::onSilentRestoreTimeout() {
    emitEvent(QStringLiteral("silent_timeout"), QStringLiteral("Silent restore timed out; staying stopped."));
    closePendingRequest();
    stop(true);
    emit finishedWithCode(3);
}

void PortalCapture::onStartResponse(uint code, const QVariantMap& results) {
    m_silentTimer.stop();
    m_pendingRequestPath.clear();
    if (m_stopped) {
        return;
    }
    if (code != 0) {
        emitEvent(QStringLiteral("revoked"), QStringLiteral("Screen sharing permission was declined or cancelled."));
        stop(true);
        emit finishedWithCode(2);
        return;
    }

    // Rotate and persist the single-use restore_token immediately (mode 0600).
    const QString newToken = results.value(QStringLiteral("restore_token")).toString();
    if (!newToken.isEmpty()) {
        m_config = loadAmbientConfig();
        m_config.restoreToken = newToken;
        saveAmbientConfig(m_config);
    }

    std::uint32_t nodeId = 0;
    std::uint64_t targetSerial = 0;
    bool gotStream = false;

    const QVariant streamsVar = results.value(QStringLiteral("streams"));
    if (streamsVar.canConvert<QDBusArgument>()) {
        const auto arg = streamsVar.value<QDBusArgument>();
        arg.beginArray();
        if (!arg.atEnd()) {
            arg.beginStructure();
            QVariantMap props;
            arg >> nodeId >> props;
            arg.endStructure();
            gotStream = true;
            if (props.contains(QStringLiteral("pipewire-serial"))) {
                targetSerial = props.value(QStringLiteral("pipewire-serial")).toULongLong();
            }
        }
        arg.endArray();
    }

    if (!gotStream) {
        emitEvent(QStringLiteral("error"), QStringLiteral("ScreenCast Start returned no PipeWire streams."));
        stop(true);
        emit finishedWithCode(1);
        return;
    }

    callOpenPipeWireRemote(targetSerial, nodeId);
}

void PortalCapture::callOpenPipeWireRemote(std::uint64_t targetSerial, std::uint32_t fallbackNodeId) {
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService),
        QString::fromLatin1(kPortalPath),
        QString::fromLatin1(kScreenCastIface),
        QStringLiteral("OpenPipeWireRemote"));
    call << QDBusObjectPath(m_sessionHandle) << QVariantMap{};

    QDBusReply<QDBusUnixFileDescriptor> reply = QDBusConnection::sessionBus().call(call);
    if (!reply.isValid() || !reply.value().isValid()) {
        emitEvent(QStringLiteral("error"), QStringLiteral("OpenPipeWireRemote failed: %1").arg(reply.error().message()));
        stop(true);
        emit finishedWithCode(1);
        return;
    }

    const int dupFd = ::dup(reply.value().fileDescriptor());
    if (dupFd < 0) {
        emitEvent(QStringLiteral("error"), QStringLiteral("Failed to duplicate PipeWire remote FD."));
        stop(true);
        emit finishedWithCode(1);
        return;
    }

    if (!startPipeWire(dupFd, targetSerial, fallbackNodeId)) {
        emitEvent(QStringLiteral("error"), QStringLiteral("Failed to connect PipeWire capture stream."));
        stop(true);
        emit finishedWithCode(1);
    }
}

bool PortalCapture::startPipeWire(int pwFd, std::uint64_t targetSerial, std::uint32_t fallbackNodeId) {
    pw_init(nullptr, nullptr);
    m_sampler.reset();

    m_pw = std::make_unique<PipeWireState>();
    m_pw->owner = this;
    m_pw->sampler = &m_sampler;
    m_pw->paramsMutex = &m_paramsMutex;
    m_pw->liveParams = &m_liveParams;

    m_pw->loop = pw_thread_loop_new("halo-ambient", nullptr);
    if (!m_pw->loop) {
        ::close(pwFd);
        m_pw.reset();
        return false;
    }

    pw_thread_loop_lock(m_pw->loop);
    m_pw->context = pw_context_new(pw_thread_loop_get_loop(m_pw->loop), nullptr, 0);
    if (!m_pw->context) {
        ::close(pwFd);
        pw_thread_loop_unlock(m_pw->loop);
        stopPipeWire();
        return false;
    }

    m_pw->core = pw_context_connect_fd(m_pw->context, pwFd, nullptr, 0);
    if (!m_pw->core) {
        pw_thread_loop_unlock(m_pw->loop);
        stopPipeWire();
        return false;
    }

    const std::string targetStr = (targetSerial > 0)
        ? std::to_string(targetSerial)
        : std::to_string(fallbackNodeId);

    struct pw_properties* props = pw_properties_new(
        PW_KEY_MEDIA_TYPE, "Video",
        PW_KEY_MEDIA_CATEGORY, "Capture",
        PW_KEY_MEDIA_ROLE, "Screen",
        PW_KEY_TARGET_OBJECT, targetStr.c_str(),
        nullptr);

    m_pw->stream = pw_stream_new(m_pw->core, "halo-ambient", props);
    if (!m_pw->stream) {
        pw_thread_loop_unlock(m_pw->loop);
        stopPipeWire();
        return false;
    }

    pw_stream_add_listener(m_pw->stream, &m_pw->streamListener, &kStreamEvents, m_pw.get());

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
    std::uint8_t formatBuf[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(formatBuf, sizeof(formatBuf));
    struct spa_rectangle defSize = SPA_RECTANGLE(320, 180);
    struct spa_rectangle minSize = SPA_RECTANGLE(1, 1);
    struct spa_rectangle maxSize = SPA_RECTANGLE(8192, 8192);
    struct spa_fraction defRate = SPA_FRACTION(20, 1);
    struct spa_fraction minRate = SPA_FRACTION(0, 1);
    struct spa_fraction maxRate = SPA_FRACTION(20, 1);

    const struct spa_pod* params[2];
    params[0] = static_cast<const struct spa_pod*>(spa_pod_builder_add_object(
        &b,
        SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(
            5,
            SPA_VIDEO_FORMAT_BGRx,
            SPA_VIDEO_FORMAT_BGRx,
            SPA_VIDEO_FORMAT_BGRA,
            SPA_VIDEO_FORMAT_RGBx,
            SPA_VIDEO_FORMAT_RGBA),
        SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&defSize, &minSize, &maxSize),
        SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_RANGE_Fraction(&defRate, &minRate, &maxRate)));

    std::uint8_t bufParamData[256];
    struct spa_pod_builder b2 = SPA_POD_BUILDER_INIT(bufParamData, sizeof(bufParamData));
    params[1] = static_cast<const struct spa_pod*>(spa_pod_builder_add_object(
        &b2,
        SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
        SPA_PARAM_BUFFERS_dataType, SPA_POD_Int((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr))));
#pragma GCC diagnostic pop

    const int res = pw_stream_connect(
        m_pw->stream,
        PW_DIRECTION_INPUT,
        PW_ID_ANY,
        static_cast<enum pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS),
        params,
        2);

    if (res < 0) {
        pw_thread_loop_unlock(m_pw->loop);
        stopPipeWire();
        return false;
    }

    const int startRes = pw_thread_loop_start(m_pw->loop);
    pw_thread_loop_unlock(m_pw->loop);
    if (startRes < 0) {
        stopPipeWire();
        return false;
    }
    return true;
}

void PortalCapture::stopPipeWire() {
    if (!m_pw) {
        return;
    }
    m_pw->shuttingDown.store(true);
    if (m_pw->loop) {
        pw_thread_loop_stop(m_pw->loop);
    }
    if (m_pw->stream) {
        pw_stream_destroy(m_pw->stream);
        m_pw->stream = nullptr;
    }
    if (m_pw->core) {
        pw_core_disconnect(m_pw->core);
        m_pw->core = nullptr;
    }
    if (m_pw->context) {
        pw_context_destroy(m_pw->context);
        m_pw->context = nullptr;
    }
    if (m_pw->loop) {
        pw_thread_loop_destroy(m_pw->loop);
        m_pw->loop = nullptr;
    }
    m_pw.reset();
    pw_deinit();
}

void PortalCapture::closePendingRequest() {
    if (m_pendingRequestPath.isEmpty()) {
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService),
        m_pendingRequestPath,
        QString::fromLatin1(kRequestIface),
        QStringLiteral("Close"));
    QDBusConnection::sessionBus().asyncCall(call);
    m_pendingRequestPath.clear();
}

void PortalCapture::closePortalSession() {
    if (m_sessionHandle.isEmpty()) {
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService),
        m_sessionHandle,
        QString::fromLatin1(kSessionIface),
        QStringLiteral("Close"));
    QDBusConnection::sessionBus().call(call);
    m_sessionHandle.clear();
}

void PortalCapture::sendClearLiveColors() {
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kDbusServiceName),
        QString::fromLatin1(kDbusObjectPath),
        QString::fromLatin1(kDbusInterfaceName),
        QStringLiteral("ClearLiveColors"));
    QDBusConnection::sessionBus().call(call);
}

void PortalCapture::onSessionClosed() {
    if (m_stopped) {
        return;
    }
    emitEvent(QStringLiteral("revoked"), QStringLiteral("Screen sharing was stopped or revoked."));
    m_sessionHandle.clear();
    stop(true);
    emit finishedWithCode(2);
}

void PortalCapture::stop(bool clearDaemonColors) {
    if (m_stopped) {
        return;
    }
    m_stopped = true;
    m_silentTimer.stop();
    closePendingRequest();
    stopPipeWire();
    closePortalSession();
    if (clearDaemonColors) {
        sendClearLiveColors();
    }
}

void PortalCapture::onColorsReady(const QStringList& hexColors) {
    if (m_stopped) {
        return;
    }
    m_pendingColors = hexColors;
    m_hasPendingColors = true;
    if (m_sendInFlight) {
        return;
    }

    m_hasPendingColors = false;
    m_sendInFlight = true;

    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kDbusServiceName),
        QString::fromLatin1(kDbusObjectPath),
        QString::fromLatin1(kDbusInterfaceName),
        QStringLiteral("SetLiveColors"));
    call << m_pendingColors;

    QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(call);
    auto* watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        m_sendInFlight = false;
        if (!m_stopped && m_hasPendingColors) {
            onColorsReady(m_pendingColors);
        }
    });
}

} // namespace loq
