#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace loq {

inline constexpr std::size_t kPacketSize = 33;
inline constexpr std::size_t kZoneCount = 4;

inline constexpr std::uint8_t kReportId = 0xCC;
inline constexpr std::uint8_t kCommandByte = 0x16;

// Single place defining wave direction byte mapping.
// Flipped per live GUI/hardware report at Gate 3 ("wave directions are inverted"):
// byte 18 moves left-to-right; byte 19 moves right-to-left.
inline constexpr std::size_t kWaveByteLeftToRight = 18;
inline constexpr std::size_t kWaveByteRightToLeft = 19;

inline constexpr int kMinSpeed = 1;
inline constexpr int kMaxSpeed = 4;
inline constexpr int kMinBrightness = 1;
inline constexpr int kMaxBrightness = 2;

enum class Effect : std::uint8_t {
    Static = 0x01,
    Breath = 0x03,
    Wave = 0x04,
    Smooth = 0x06,
};

enum class WaveDirection : std::uint8_t {
    LeftToRight = 0,
    RightToLeft = 1,
};

struct Rgb {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;

    bool operator==(const Rgb&) const = default;
};

struct PacketParams {
    Effect effect = Effect::Static;
    int speed = 1;      // clamped to [1, 4]
    int brightness = 1; // clamped to [1, 2] (1 = low, 2 = high)
    std::array<Rgb, kZoneCount> zones{};
    WaveDirection waveDirection = WaveDirection::LeftToRight;
    bool powerOn = true;
};

namespace Packet {

using Bytes = std::array<std::uint8_t, kPacketSize>;

int clampSpeed(int speed);
int clampBrightness(int brightness);
Rgb clampRgb(int r, int g, int b);

// Builds a 33-byte HID feature report packet.
// When powerOn is false, returns the safe Off packet (static, all-zero RGB, brightness 0x01).
// Wave and Smooth ignore zone colours and write 0x00 into bytes 5-16.
Bytes build(const PacketParams& params);

// Safe Off packet: static effect, speed 1, brightness 1 (low), all colours 0x00.
Bytes buildOff();

// Golden verification packet: static red on all 4 zones, speed 1, brightness 2 (high).
Bytes buildGolden();

// Builds a Wave packet with an explicit wave direction byte index (must be 18 or 19).
// Used by the Phase 1 probe CLI to confirm hardware direction mapping.
std::optional<Bytes> buildWaveWithRawByte(int speed, int brightness, std::size_t waveByteIndex);

// Strict #RRGGBB (or RRGGBB) hex parser.
std::optional<Rgb> parseHexColor(std::string_view text);

// Returns uppercase #RRGGBB string.
std::string formatHexColor(const Rgb& color);

// Returns uppercase space-separated hex dump of all 33 bytes.
std::string toHex(const Bytes& packet);

bool effectUsesColors(Effect effect);
bool effectUsesWaveDirection(Effect effect);

} // namespace Packet

} // namespace loq
