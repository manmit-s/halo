#include <QtTest/QtTest>

#include "core/HidTransport.h"
#include "core/Packet.h"

#include <array>
#include <vector>

using namespace loq;

namespace {

class FakeHidTransport final : public HidTransport {
public:
    std::vector<HidDeviceInfo> devices;
    HidOpenResult nextOpenResult{.ok = true, .notFound = false, .permissionDenied = false, .path = {}, .error = {}};
    std::vector<Packet::Bytes> sentPackets;
    bool openState = false;
    std::string currentPath;

    std::vector<HidDeviceInfo> enumerate(std::uint16_t vendorId, std::uint16_t productId) const override {
        std::vector<HidDeviceInfo> out;
        for (const auto& d : devices) {
            if ((vendorId == 0 || d.vendorId == vendorId) && (productId == 0 || d.productId == productId)) {
                out.push_back(d);
            }
        }
        return out;
    }

    HidOpenResult open(const std::string& path) override {
        if (!nextOpenResult.ok) {
            HidOpenResult res = nextOpenResult;
            res.path = path;
            return res;
        }
        openState = true;
        currentPath = path;
        return HidOpenResult{.ok = true, .notFound = false, .permissionDenied = false, .path = path, .error = {}};
    }

    void close() override {
        openState = false;
        currentPath.clear();
    }

    bool isOpen() const override {
        return openState;
    }

    std::string openPath() const override {
        return currentPath;
    }

    HidWriteResult sendFeatureReport(const Packet::Bytes& packet) override {
        sentPackets.push_back(packet);
        return HidWriteResult{.ok = true, .bytesWritten = static_cast<int>(kPacketSize), .error = {}};
    }
};

} // namespace

class PacketTest final : public QObject {
    Q_OBJECT

private slots:
    void goldenPacketExactBytes() {
        const Packet::Bytes expected = {
            0xCC, 0x16, 0x01, 0x01, 0x02,
            0xFF, 0x00, 0x00,
            0xFF, 0x00, 0x00,
            0xFF, 0x00, 0x00,
            0xFF, 0x00, 0x00,
            0x00,
            0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        };
        QCOMPARE(Packet::buildGolden(), expected);
        QCOMPARE(Packet::buildGolden().size(), std::size_t{33});
    }

    void staticFourDistinctZones() {
        PacketParams p;
        p.effect = Effect::Static;
        p.speed = 3;
        p.brightness = 1;
        p.zones = {
            Rgb{0x11, 0x22, 0x33},
            Rgb{0x44, 0x55, 0x66},
            Rgb{0x77, 0x88, 0x99},
            Rgb{0xAA, 0xBB, 0xCC},
        };
        const Packet::Bytes expected = {
            0xCC, 0x16, 0x01, 0x03, 0x01,
            0x11, 0x22, 0x33,
            0x44, 0x55, 0x66,
            0x77, 0x88, 0x99,
            0xAA, 0xBB, 0xCC,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        };
        QCOMPARE(Packet::build(p), expected);
    }

    void breathEffectExactBytes() {
        PacketParams p;
        p.effect = Effect::Breath;
        p.speed = 2;
        p.brightness = 2;
        p.zones.fill(Rgb{0x00, 0xAA, 0xFF});
        const Packet::Bytes expected = {
            0xCC, 0x16, 0x03, 0x02, 0x02,
            0x00, 0xAA, 0xFF,
            0x00, 0xAA, 0xFF,
            0x00, 0xAA, 0xFF,
            0x00, 0xAA, 0xFF,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        };
        QCOMPARE(Packet::build(p), expected);
    }

    void waveBothDirectionsAndIgnoresColors() {
        PacketParams ltr;
        ltr.effect = Effect::Wave;
        ltr.speed = 4;
        ltr.brightness = 2;
        ltr.waveDirection = WaveDirection::LeftToRight;
        ltr.zones.fill(Rgb{0xFF, 0x12, 0x34});
        const Packet::Bytes ltrPkt = Packet::build(ltr);
        QCOMPARE(ltrPkt[0], std::uint8_t{0xCC});
        QCOMPARE(ltrPkt[1], std::uint8_t{0x16});
        QCOMPARE(ltrPkt[2], std::uint8_t{0x04});
        QCOMPARE(ltrPkt[3], std::uint8_t{0x04});
        QCOMPARE(ltrPkt[4], std::uint8_t{0x02});
        for (std::size_t i = 5; i <= 17; ++i) {
            QCOMPARE(ltrPkt[i], std::uint8_t{0x00});
        }
        QCOMPARE(kWaveByteLeftToRight, std::size_t{18});
        QCOMPARE(kWaveByteRightToLeft, std::size_t{19});
        QCOMPARE(ltrPkt[18], std::uint8_t{0x01});
        QCOMPARE(ltrPkt[19], std::uint8_t{0x00});
        for (std::size_t i = 20; i < kPacketSize; ++i) {
            QCOMPARE(ltrPkt[i], std::uint8_t{0x00});
        }

        PacketParams rtl = ltr;
        rtl.waveDirection = WaveDirection::RightToLeft;
        const Packet::Bytes rtlPkt = Packet::build(rtl);
        QCOMPARE(rtlPkt[18], std::uint8_t{0x00});
        QCOMPARE(rtlPkt[19], std::uint8_t{0x01});
    }

    void waveRawByteHelper() {
        const auto p18 = Packet::buildWaveWithRawByte(2, 2, 18);
        QVERIFY(p18.has_value());
        QCOMPARE((*p18)[18], std::uint8_t{0x01});
        QCOMPARE((*p18)[19], std::uint8_t{0x00});

        const auto p19 = Packet::buildWaveWithRawByte(2, 2, 19);
        QVERIFY(p19.has_value());
        QCOMPARE((*p19)[18], std::uint8_t{0x00});
        QCOMPARE((*p19)[19], std::uint8_t{0x01});

        QVERIFY(!Packet::buildWaveWithRawByte(2, 2, 17).has_value());
        QVERIFY(!Packet::buildWaveWithRawByte(2, 2, 20).has_value());
    }

    void smoothEffectExactBytesAndIgnoresColors() {
        PacketParams p;
        p.effect = Effect::Smooth;
        p.speed = 3;
        p.brightness = 1;
        p.waveDirection = WaveDirection::RightToLeft;
        p.zones.fill(Rgb{0xDE, 0xAD, 0xBE});
        const Packet::Bytes expected = {
            0xCC, 0x16, 0x06, 0x03, 0x01,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        };
        QCOMPARE(Packet::build(p), expected);
    }

    void offPacketUsesStaticZeroAndLowBrightness() {
        PacketParams p;
        p.effect = Effect::Wave;
        p.speed = 4;
        p.brightness = 2;
        p.waveDirection = WaveDirection::LeftToRight;
        p.zones.fill(Rgb{0xFF, 0xFF, 0xFF});
        p.powerOn = false;

        const Packet::Bytes expected = {
            0xCC, 0x16, 0x01, 0x01, 0x01,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        };
        QCOMPARE(Packet::build(p), expected);
        QCOMPARE(Packet::buildOff(), expected);
    }

    void clampsInvalidSpeedBrightnessAndRgb() {
        PacketParams low;
        low.speed = -5;
        low.brightness = 0;
        low.zones.fill(Packet::clampRgb(-10, 128, 300));
        const Packet::Bytes lowPkt = Packet::build(low);
        QCOMPARE(lowPkt[3], std::uint8_t{1});
        QCOMPARE(lowPkt[4], std::uint8_t{1});
        QCOMPARE(lowPkt[5], std::uint8_t{0});
        QCOMPARE(lowPkt[6], std::uint8_t{128});
        QCOMPARE(lowPkt[7], std::uint8_t{255});

        PacketParams high;
        high.speed = 99;
        high.brightness = 9;
        const Packet::Bytes highPkt = Packet::build(high);
        QCOMPARE(highPkt[3], std::uint8_t{4});
        QCOMPARE(highPkt[4], std::uint8_t{2});
    }

    void hexColorParsingAndFormatting() {
        const auto parsed = Packet::parseHexColor("#a1B2c3");
        QVERIFY(parsed.has_value());
        QCOMPARE(*parsed, (Rgb{0xA1, 0xB2, 0xC3}));
        QCOMPARE(Packet::formatHexColor(*parsed), std::string("#A1B2C3"));

        QVERIFY(Packet::parseHexColor("00ff09").has_value());
        QVERIFY(!Packet::parseHexColor("#12345").has_value());
        QVERIFY(!Packet::parseHexColor("#1234567").has_value());
        QVERIFY(!Packet::parseHexColor("#GGGGGG").has_value());
        QVERIFY(!Packet::parseHexColor("").has_value());
    }

    void targetDeviceSelectionRequiresExactUsagePageAndUsage() {
        FakeHidTransport fake;
        HidDeviceInfo wrongUsage;
        wrongUsage.path = "/dev/hidraw0";
        wrongUsage.vendorId = 0x048D;
        wrongUsage.productId = 0xC993;
        wrongUsage.usagePage = 0x0001;
        wrongUsage.usage = 0x0006;

        HidDeviceInfo wrongPid;
        wrongPid.path = "/dev/hidraw1";
        wrongPid.vendorId = 0x048D;
        wrongPid.productId = 0xC996;
        wrongPid.usagePage = 0xFF89;
        wrongPid.usage = 0x00CC;

        fake.devices = {wrongUsage, wrongPid};
        QVERIFY(!findTargetDevice(fake).has_value());
        const auto failedOpen = openTargetDevice(fake);
        QVERIFY(!failedOpen.ok);
        QVERIFY(failedOpen.notFound);
        QVERIFY(fake.sentPackets.empty());

        HidDeviceInfo exactMatch;
        exactMatch.path = "/dev/hidraw2";
        exactMatch.vendorId = 0x048D;
        exactMatch.productId = 0xC993;
        exactMatch.usagePage = 0xFF89;
        exactMatch.usage = 0x00CC;

        fake.devices.push_back(exactMatch);
        const auto found = findTargetDevice(fake);
        QVERIFY(found.has_value());
        QCOMPARE(found->path, std::string("/dev/hidraw2"));
        const auto okOpen = openTargetDevice(fake);
        QVERIFY(okOpen.ok);
        QCOMPARE(okOpen.path, std::string("/dev/hidraw2"));
        // Opening must never send any packet automatically.
        QVERIFY(fake.sentPackets.empty());
    }
};

QTEST_MAIN(PacketTest)
#include "tst_packet.moc"
