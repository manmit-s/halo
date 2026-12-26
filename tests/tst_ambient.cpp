#include <QtTest/QtTest>

#include "core/AmbientSampler.h"
#include "core/HidTransport.h"
#include "core/RgbController.h"

#include <QFileInfo>
#include <QTemporaryDir>

#include <vector>

using namespace loq;

namespace {

std::vector<std::uint8_t> makeSolidStrips(int w, int h, const std::array<Rgb, 4>& strips, PixelFormat fmt) {
    std::vector<std::uint8_t> buf(static_cast<std::size_t>(w * h * 4), 255);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t z = std::min<std::size_t>(3, static_cast<std::size_t>((x * 4) / w));
            const Rgb c = strips[z];
            std::uint8_t* px = buf.data() + static_cast<std::size_t>((y * w + x) * 4);
            if (fmt == PixelFormat::BGRx || fmt == PixelFormat::BGRA) {
                px[0] = c.b;
                px[1] = c.g;
                px[2] = c.r;
                px[3] = 255;
            } else {
                px[0] = c.r;
                px[1] = c.g;
                px[2] = c.b;
                px[3] = 255;
            }
        }
    }
    return buf;
}

HidDeviceInfo makeTarget() {
    HidDeviceInfo d;
    d.path = "/dev/hidraw1";
    d.vendorId = kTargetVendorId;
    d.productId = kTargetProductId;
    d.usagePage = kTargetUsagePage;
    d.usage = kTargetUsage;
    return d;
}

class FakeTransport final : public HidTransport {
public:
    std::vector<Packet::Bytes> sent;
    bool openFlag = false;

    std::vector<HidDeviceInfo> enumerate(std::uint16_t, std::uint16_t) const override {
        return {makeTarget()};
    }
    HidOpenResult open(const std::string& path) override {
        openFlag = true;
        return HidOpenResult{.ok = true, .notFound = false, .permissionDenied = false, .path = path, .error = {}};
    }
    void close() override { openFlag = false; }
    bool isOpen() const override { return openFlag; }
    std::string openPath() const override { return openFlag ? "/dev/hidraw1" : ""; }
    HidWriteResult sendFeatureReport(const Packet::Bytes& pkt) override {
        sent.push_back(pkt);
        return HidWriteResult{.ok = true, .bytesWritten = static_cast<int>(kPacketSize), .error = {}};
    }
};

} // namespace

class AmbientTest final : public QObject {
    Q_OBJECT

private slots:
    void splitsFourVerticalStripsForAllFormats() {
        const std::array<Rgb, 4> strips = {
            Rgb{255, 0, 0},
            Rgb{0, 255, 0},
            Rgb{0, 0, 255},
            Rgb{255, 255, 0},
        };
        const AmbientParams p{.smoothness = 0.0f, .intensity = 1.0f};

        for (PixelFormat fmt : {PixelFormat::BGRx, PixelFormat::BGRA, PixelFormat::RGBx, PixelFormat::RGBA}) {
            AmbientSampler sampler;
            const auto buf = makeSolidStrips(64, 36, strips, fmt);
            const auto res = sampler.processFrame(buf.data(), 64, 36, 64 * 4, fmt, p, 1000);
            QVERIFY(res.has_value());
            QCOMPARE(*res, strips);
        }
    }

    void capsFrameRateAt20Fps() {
        AmbientSampler sampler;
        const std::array<Rgb, 4> strips = {Rgb{255, 0, 0}, Rgb{255, 0, 0}, Rgb{255, 0, 0}, Rgb{255, 0, 0}};
        const auto buf = makeSolidStrips(32, 18, strips, PixelFormat::BGRx);
        const AmbientParams p{.smoothness = 0.0f, .intensity = 1.0f};

        QVERIFY(sampler.processFrame(buf.data(), 32, 18, 32 * 4, PixelFormat::BGRx, p, 1000).has_value());
        QVERIFY(!sampler.processFrame(buf.data(), 32, 18, 32 * 4, PixelFormat::BGRx, p, 1020).has_value());
        QVERIFY(!sampler.processFrame(buf.data(), 32, 18, 32 * 4, PixelFormat::BGRx, p, 1049).has_value());
        QVERIFY(sampler.processFrame(buf.data(), 32, 18, 32 * 4, PixelFormat::BGRx, p, 1050).has_value());
    }

    void favoursSaturatedColourOverGreyAverage() {
        const int w = 32;
        const int h = 18;
        std::vector<std::uint8_t> buf(static_cast<std::size_t>(w * h * 4), 255);
        // Mostly neutral grey background (#A0A0A0), with a vivid red accent patch (20% of pixels)
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                std::uint8_t* px = buf.data() + static_cast<std::size_t>((y * w + x) * 4);
                const bool vivid = (y < 4);
                px[0] = vivid ? 0 : 160;
                px[1] = vivid ? 0 : 160;
                px[2] = vivid ? 255 : 160;
                px[3] = 255;
            }
        }
        AmbientSampler sampler;
        const AmbientParams p{.smoothness = 0.0f, .intensity = 1.0f};
        const auto res = sampler.processFrame(buf.data(), w, h, w * 4, PixelFormat::BGRx, p, 1000);
        QVERIFY(res.has_value());
        // Red channel should strongly exceed green and blue (plain average would be ~181,124,124)
        QVERIFY((*res)[0].r > 230);
        QVERIFY((*res)[0].g < 60);
        QVERIFY((*res)[0].b < 60);
    }

    void smoothsOverTimeAndScalesIntensity() {
        AmbientSampler sampler;
        const AmbientParams p{.smoothness = 0.5f, .intensity = 1.0f};

        const auto red = makeSolidStrips(32, 18, {Rgb{200, 0, 0}, Rgb{200, 0, 0}, Rgb{200, 0, 0}, Rgb{200, 0, 0}}, PixelFormat::RGBx);
        const auto blue = makeSolidStrips(32, 18, {Rgb{0, 0, 200}, Rgb{0, 0, 200}, Rgb{0, 0, 200}, Rgb{0, 0, 200}}, PixelFormat::RGBx);

        const auto r1 = sampler.processFrame(red.data(), 32, 18, 32 * 4, PixelFormat::RGBx, p, 1000);
        QVERIFY(r1.has_value());
        QCOMPARE((*r1)[0].r, std::uint8_t{200});

        const auto r2 = sampler.processFrame(blue.data(), 32, 18, 32 * 4, PixelFormat::RGBx, p, 1060);
        QVERIFY(r2.has_value());
        QCOMPARE((*r2)[0].r, std::uint8_t{100});
        QCOMPARE((*r2)[0].b, std::uint8_t{100});

        const AmbientParams dim{.smoothness = 0.0f, .intensity = 0.5f};
        const auto r3 = sampler.processFrame(red.data(), 32, 18, 32 * 4, PixelFormat::RGBx, dim, 1120);
        QVERIFY(r3.has_value());
        QCOMPARE((*r3)[0].r, std::uint8_t{100});
    }

    void ambientConfigPersistsWithOwnerOnlyPermissions() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("ambient.json"));

        AmbientConfig cfg;
        cfg.params.smoothness = 0.8f;
        cfg.params.intensity = 1.25f;
        cfg.restoreToken = QStringLiteral("tok-abc-123");
        QVERIFY(saveAmbientConfig(cfg, path));

        const QFileInfo fi(path);
        QVERIFY(!(fi.permissions() & QFileDevice::ReadGroup));
        QVERIFY(!(fi.permissions() & QFileDevice::ReadOther));

        const AmbientConfig loaded = loadAmbientConfig(path);
        QVERIFY(std::abs(loaded.params.smoothness - 0.8f) < 0.001f);
        QVERIFY(std::abs(loaded.params.intensity - 1.25f) < 0.001f);
        QCOMPARE(loaded.restoreToken, QStringLiteral("tok-abc-123"));
    }

    void liveColorsDoNotOverwriteDesiredStateAndRestoreOnClear() {
        FakeTransport fake;
        RgbController controller(fake);
        controller.setMinWriteIntervalMs(0);

        State saved = State::safeDefault();
        saved.zones.fill(Rgb{0x10, 0x20, 0x30});
        saved.brightness = 2;
        QVERIFY(controller.applyNow(saved));
        QCOMPARE(fake.sent.size(), std::size_t{1});

        const std::array<Rgb, 4> live = {
            Rgb{0xFF, 0x00, 0x00},
            Rgb{0x00, 0xFF, 0x00},
            Rgb{0x00, 0x00, 0xFF},
            Rgb{0xFF, 0xFF, 0x00},
        };
        controller.setLiveColors(live);
        QCOMPARE(controller.desiredState(), saved); // Saved desired state untouched!
        QCOMPARE(fake.sent.size(), std::size_t{2});
        QCOMPARE(fake.sent.back()[5], std::uint8_t{0xFF});
        QCOMPARE(fake.sent.back()[9], std::uint8_t{0xFF});

        controller.clearLiveColors();
        QCOMPARE(fake.sent.size(), std::size_t{3});
        QCOMPARE(fake.sent.back(), Packet::build(saved.toPacketParams()));
    }
};

QTEST_MAIN(AmbientTest)
#include "tst_ambient.moc"
