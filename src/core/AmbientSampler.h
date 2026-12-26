#pragma once

#include "core/Packet.h"

#include <QString>

#include <array>
#include <cstdint>
#include <optional>

namespace loq {

inline constexpr int kAmbientMaxFps = 20;
inline constexpr qint64 kAmbientMinFrameIntervalMs = 1000 / kAmbientMaxFps; // 50 ms

enum class PixelFormat {
    RGBx,
    RGBA,
    BGRx,
    BGRA,
};

struct AmbientParams {
    float smoothness = 0.65f; // [0.0, 0.95] (0 = instant, higher = smoother)
    float intensity = 1.0f;   // [0.1, 1.5]

    bool operator==(const AmbientParams&) const = default;
};

struct AmbientConfig {
    AmbientParams params;
    QString restoreToken;
};

class AmbientSampler final {
public:
    AmbientSampler() = default;

    void reset();

    // Downscales directly via sparse strided sampling (never copies the full frame),
    // enforces a hard 20 FPS cap, splits into 4 vertical strips, favours saturated
    // colours over plain averages, scales by intensity, and applies EMA smoothing.
    // Returns std::nullopt when skipped by FPS cap or invalid input.
    std::optional<std::array<Rgb, kZoneCount>> processFrame(
        const std::uint8_t* data,
        int width,
        int height,
        int stride,
        PixelFormat format,
        const AmbientParams& params,
        qint64 nowMs);

    static float clampSmoothness(float smoothness);
    static float clampIntensity(float intensity);

private:
    bool m_hasPrevious = false;
    bool m_hasLastFrameTime = false;
    qint64 m_lastFrameMs = 0;
    std::array<std::array<float, 3>, kZoneCount> m_smoothed{};
};

// Persists Ambient settings and the single-use ScreenCast restore_token
// atomically with mode 0600 at $XDG_CONFIG_HOME/halo/ambient.json.
QString defaultAmbientConfigPath();
AmbientConfig loadAmbientConfig(const QString& path = defaultAmbientConfigPath());
bool saveAmbientConfig(const AmbientConfig& config, const QString& path = defaultAmbientConfigPath());

} // namespace loq
