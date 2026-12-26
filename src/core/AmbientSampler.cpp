#include "core/AmbientSampler.h"
#include "core/StateStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>
#include <cmath>

namespace loq {

namespace {

inline constexpr int kSampleGridWidth = 32;  // 8 samples wide per zone
inline constexpr int kSampleGridHeight = 18; // 18 rows sampled per frame

void decodePixel(const std::uint8_t* px, PixelFormat format, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
    switch (format) {
    case PixelFormat::RGBx:
    case PixelFormat::RGBA:
        r = px[0];
        g = px[1];
        b = px[2];
        break;
    case PixelFormat::BGRx:
    case PixelFormat::BGRA:
        b = px[0];
        g = px[1];
        r = px[2];
        break;
    }
}

} // namespace

float AmbientSampler::clampSmoothness(float smoothness) {
    if (!std::isfinite(smoothness)) {
        return 0.65f;
    }
    return std::clamp(smoothness, 0.0f, 0.95f);
}

float AmbientSampler::clampIntensity(float intensity) {
    if (!std::isfinite(intensity)) {
        return 1.0f;
    }
    return std::clamp(intensity, 0.1f, 1.5f);
}

void AmbientSampler::reset() {
    m_hasPrevious = false;
    m_hasLastFrameTime = false;
    m_lastFrameMs = 0;
    m_smoothed = {};
}

std::optional<std::array<Rgb, kZoneCount>> AmbientSampler::processFrame(
    const std::uint8_t* data,
    int width,
    int height,
    int stride,
    PixelFormat format,
    const AmbientParams& params,
    qint64 nowMs) {
    if (data == nullptr || width <= 0 || height <= 0 || stride < width * 4) {
        return std::nullopt;
    }

    if (m_hasLastFrameTime && (nowMs - m_lastFrameMs) < kAmbientMinFrameIntervalMs) {
        return std::nullopt;
    }
    m_hasLastFrameTime = true;
    m_lastFrameMs = nowMs;

    const float smooth = clampSmoothness(params.smoothness);
    const float intensity = clampIntensity(params.intensity);
    const float alpha = 1.0f - smooth;

    std::array<double, kZoneCount> sumR{};
    std::array<double, kZoneCount> sumG{};
    std::array<double, kZoneCount> sumB{};
    std::array<double, kZoneCount> sumW{};

    const int sampleW = std::min(width, kSampleGridWidth);
    const int sampleH = std::min(height, kSampleGridHeight);

    for (int sy = 0; sy < sampleH; ++sy) {
        const int y = (sy * height + height / 2) / sampleH;
        const std::uint8_t* row = data + static_cast<std::size_t>(std::clamp(y, 0, height - 1)) * static_cast<std::size_t>(stride);

        for (int sx = 0; sx < sampleW; ++sx) {
            const int x = std::clamp((sx * width + width / 2) / sampleW, 0, width - 1);
            const std::size_t zone = std::min<std::size_t>(
                kZoneCount - 1,
                static_cast<std::size_t>((x * static_cast<int>(kZoneCount)) / width));

            std::uint8_t r8 = 0;
            std::uint8_t g8 = 0;
            std::uint8_t b8 = 0;
            decodePixel(row + static_cast<std::size_t>(x) * 4, format, r8, g8, b8);

            const double r = static_cast<double>(r8);
            const double g = static_cast<double>(g8);
            const double b = static_cast<double>(b8);
            const double cMax = std::max({r, g, b});
            const double cMin = std::min({r, g, b});
            const double sat = (cMax > 0.0) ? ((cMax - cMin) / cMax) : 0.0;
            const double val = cMax / 255.0;

            // Strongly favour vivid saturated colours over washed-out greys/whites.
            const double weight = 0.02 + std::pow(sat, 1.5) * (0.15 + 0.85 * val);

            sumR[zone] += r * weight;
            sumG[zone] += g * weight;
            sumB[zone] += b * weight;
            sumW[zone] += weight;
        }
    }

    std::array<Rgb, kZoneCount> out{};
    for (std::size_t z = 0; z < kZoneCount; ++z) {
        const double invW = (sumW[z] > 0.0) ? (1.0 / sumW[z]) : 0.0;
        const float targetR = std::clamp(static_cast<float>(sumR[z] * invW) * intensity, 0.0f, 255.0f);
        const float targetG = std::clamp(static_cast<float>(sumG[z] * invW) * intensity, 0.0f, 255.0f);
        const float targetB = std::clamp(static_cast<float>(sumB[z] * invW) * intensity, 0.0f, 255.0f);

        if (!m_hasPrevious) {
            m_smoothed[z] = {targetR, targetG, targetB};
        } else {
            m_smoothed[z][0] += alpha * (targetR - m_smoothed[z][0]);
            m_smoothed[z][1] += alpha * (targetG - m_smoothed[z][1]);
            m_smoothed[z][2] += alpha * (targetB - m_smoothed[z][2]);
        }

        out[z] = Rgb{
            static_cast<std::uint8_t>(std::clamp(std::lround(m_smoothed[z][0]), 0L, 255L)),
            static_cast<std::uint8_t>(std::clamp(std::lround(m_smoothed[z][1]), 0L, 255L)),
            static_cast<std::uint8_t>(std::clamp(std::lround(m_smoothed[z][2]), 0L, 255L)),
        };
    }
    m_hasPrevious = true;
    return out;
}

QString defaultAmbientConfigPath() {
    return StateStore::defaultConfigDir() + QStringLiteral("/ambient.json");
}

AmbientConfig loadAmbientConfig(const QString& path) {
    AmbientConfig cfg;
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return cfg;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return cfg;
    }
    const QJsonObject obj = doc.object();
    if (obj.value(QStringLiteral("smoothness")).isDouble()) {
        cfg.params.smoothness = AmbientSampler::clampSmoothness(
            static_cast<float>(obj.value(QStringLiteral("smoothness")).toDouble()));
    }
    if (obj.value(QStringLiteral("intensity")).isDouble()) {
        cfg.params.intensity = AmbientSampler::clampIntensity(
            static_cast<float>(obj.value(QStringLiteral("intensity")).toDouble()));
    }
    if (obj.value(QStringLiteral("restoreToken")).isString()) {
        cfg.restoreToken = obj.value(QStringLiteral("restoreToken")).toString();
    }
    return cfg;
}

bool saveAmbientConfig(const AmbientConfig& config, const QString& path) {
    const QDir dir = QFileInfo(path).dir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        return false;
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), 1);
    obj.insert(QStringLiteral("smoothness"), static_cast<double>(AmbientSampler::clampSmoothness(config.params.smoothness)));
    obj.insert(QStringLiteral("intensity"), static_cast<double>(AmbientSampler::clampIntensity(config.params.intensity)));
    if (!config.restoreToken.isEmpty()) {
        obj.insert(QStringLiteral("restoreToken"), config.restoreToken);
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const QByteArray bytes = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

} // namespace loq
