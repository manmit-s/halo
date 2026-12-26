#include "core/Packet.h"

#include <algorithm>
#include <array>

namespace loq::Packet {

namespace {

int hexValue(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

void appendHexByte(std::string& out, std::uint8_t value) {
    static constexpr std::array<char, 16> kDigits = {
        '0', '1', '2', '3', '4', '5', '6', '7',
        '8', '9', 'A', 'B', 'C', 'D', 'E', 'F',
    };
    out.push_back(kDigits[(value >> 4) & 0x0F]);
    out.push_back(kDigits[value & 0x0F]);
}

bool isValidEffectByte(Effect effect) {
    switch (effect) {
    case Effect::Static:
    case Effect::Breath:
    case Effect::Wave:
    case Effect::Smooth:
        return true;
    }
    return false;
}

} // namespace

int clampSpeed(int speed) {
    return std::clamp(speed, kMinSpeed, kMaxSpeed);
}

int clampBrightness(int brightness) {
    return std::clamp(brightness, kMinBrightness, kMaxBrightness);
}

Rgb clampRgb(int r, int g, int b) {
    return Rgb{
        static_cast<std::uint8_t>(std::clamp(r, 0, 255)),
        static_cast<std::uint8_t>(std::clamp(g, 0, 255)),
        static_cast<std::uint8_t>(std::clamp(b, 0, 255)),
    };
}

bool effectUsesColors(Effect effect) {
    return effect == Effect::Static || effect == Effect::Breath;
}

bool effectUsesWaveDirection(Effect effect) {
    return effect == Effect::Wave;
}

Bytes buildOff() {
    Bytes pkt{};
    pkt[0] = kReportId;
    pkt[1] = kCommandByte;
    pkt[2] = static_cast<std::uint8_t>(Effect::Static);
    pkt[3] = static_cast<std::uint8_t>(kMinSpeed);
    pkt[4] = static_cast<std::uint8_t>(kMinBrightness); // 0x01, do not rely on 0x00
    // Bytes 5..32 remain 0x00
    return pkt;
}

Bytes buildGolden() {
    PacketParams params;
    params.effect = Effect::Static;
    params.speed = 1;
    params.brightness = 2;
    params.powerOn = true;
    params.zones.fill(Rgb{0xFF, 0x00, 0x00});
    return build(params);
}

Bytes build(const PacketParams& params) {
    if (!params.powerOn) {
        return buildOff();
    }

    Bytes pkt{};
    const Effect safeEffect = isValidEffectByte(params.effect) ? params.effect : Effect::Static;

    pkt[0] = kReportId;
    pkt[1] = kCommandByte;
    pkt[2] = static_cast<std::uint8_t>(safeEffect);
    pkt[3] = static_cast<std::uint8_t>(clampSpeed(params.speed));
    pkt[4] = static_cast<std::uint8_t>(clampBrightness(params.brightness));

    if (effectUsesColors(safeEffect)) {
        for (std::size_t i = 0; i < kZoneCount; ++i) {
            const std::size_t base = 5 + i * 3;
            pkt[base] = params.zones[i].r;
            pkt[base + 1] = params.zones[i].g;
            pkt[base + 2] = params.zones[i].b;
        }
    }

    if (effectUsesWaveDirection(safeEffect)) {
        const std::size_t dirByte = (params.waveDirection == WaveDirection::LeftToRight)
            ? kWaveByteLeftToRight
            : kWaveByteRightToLeft;
        pkt[dirByte] = 0x01;
    }

    return pkt;
}

std::optional<Bytes> buildWaveWithRawByte(int speed, int brightness, std::size_t waveByteIndex) {
    if (waveByteIndex != kWaveByteLeftToRight && waveByteIndex != kWaveByteRightToLeft) {
        return std::nullopt;
    }

    Bytes pkt{};
    pkt[0] = kReportId;
    pkt[1] = kCommandByte;
    pkt[2] = static_cast<std::uint8_t>(Effect::Wave);
    pkt[3] = static_cast<std::uint8_t>(clampSpeed(speed));
    pkt[4] = static_cast<std::uint8_t>(clampBrightness(brightness));
    pkt[waveByteIndex] = 0x01;
    return pkt;
}

std::optional<Rgb> parseHexColor(std::string_view text) {
    if (!text.empty() && text.front() == '#') {
        text.remove_prefix(1);
    }
    if (text.size() != 6) {
        return std::nullopt;
    }

    std::array<std::uint8_t, 3> bytes{};
    for (std::size_t i = 0; i < 3; ++i) {
        const int hi = hexValue(text[i * 2]);
        const int lo = hexValue(text[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            return std::nullopt;
        }
        bytes[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }

    return Rgb{bytes[0], bytes[1], bytes[2]};
}

std::string formatHexColor(const Rgb& color) {
    std::string out;
    out.reserve(7);
    out.push_back('#');
    appendHexByte(out, color.r);
    appendHexByte(out, color.g);
    appendHexByte(out, color.b);
    return out;
}

std::string toHex(const Bytes& packet) {
    std::string out;
    out.reserve(packet.size() * 3);
    for (std::size_t i = 0; i < packet.size(); ++i) {
        if (i > 0) {
            out.push_back(' ');
        }
        appendHexByte(out, packet[i]);
    }
    return out;
}

} // namespace loq::Packet
