#include <QtTest/QtTest>

#include "core/HidTransport.h"
#include "core/RgbController.h"

#include <QStringList>
#include <vector>

using namespace loq;

namespace {

HidDeviceInfo makeTarget(const std::string& path = "/dev/hidraw1") {
    HidDeviceInfo d;
    d.path = path;
    d.vendorId = kTargetVendorId;
    d.productId = kTargetProductId;
    d.usagePage = kTargetUsagePage;
    d.usage = kTargetUsage;
    return d;
}

class FakeHidTransport final : public HidTransport {
public:
    std::vector<HidDeviceInfo> devices = {makeTarget()};
    int openCalls = 0;
    int closeCalls = 0;
    int enumerateCalls = 0;
    int failOpenCount = 0;
    bool openPermissionDenied = false;
    int failWriteCount = 0;
    bool isOpenFlag = false;
    std::string currentPath;
    std::vector<Packet::Bytes> sentPackets;
    std::vector<std::string> events;

    std::vector<HidDeviceInfo> enumerate(std::uint16_t vendorId, std::uint16_t productId) const override {
        const_cast<FakeHidTransport*>(this)->enumerateCalls++;
        const_cast<FakeHidTransport*>(this)->events.push_back("enumerate");
        std::vector<HidDeviceInfo> out;
        for (const auto& d : devices) {
            if ((vendorId == 0 || d.vendorId == vendorId) && (productId == 0 || d.productId == productId)) {
                out.push_back(d);
            }
        }
        return out;
    }

    HidOpenResult open(const std::string& path) override {
        ++openCalls;
        events.push_back("open:" + path);
        if (failOpenCount > 0) {
            --failOpenCount;
            return HidOpenResult{
                .ok = false,
                .notFound = !openPermissionDenied,
                .permissionDenied = openPermissionDenied,
                .path = path,
                .error = openPermissionDenied ? "permission denied" : "open failed",
            };
        }
        isOpenFlag = true;
        currentPath = path;
        return HidOpenResult{.ok = true, .notFound = false, .permissionDenied = false, .path = path, .error = {}};
    }

    void close() override {
        if (isOpenFlag) {
            ++closeCalls;
            events.push_back("close");
        }
        isOpenFlag = false;
        currentPath.clear();
    }

    bool isOpen() const override {
        return isOpenFlag;
    }

    std::string openPath() const override {
        return currentPath;
    }

    HidWriteResult sendFeatureReport(const Packet::Bytes& packet) override {
        if (failWriteCount > 0) {
            --failWriteCount;
            events.push_back("write:fail");
            return HidWriteResult{.ok = false, .bytesWritten = -1, .error = "device disconnected"};
        }
        events.push_back("write:ok");
        sentPackets.push_back(packet);
        return HidWriteResult{.ok = true, .bytesWritten = static_cast<int>(kPacketSize), .error = {}};
    }
};

} // namespace

class ControllerTest final : public QObject {
    Q_OBJECT

private slots:
    void defaultBackoffScheduleMatchesSpec() {
        FakeHidTransport fake;
        RgbController controller(fake);
        const std::vector<int> expected = {500, 1000, 2000, 4000, 8000};
        QCOMPARE(controller.retryDelaysMs(), expected);
    }

    void reconnectAfterFailedWrite() {
        FakeHidTransport fake;
        RgbController controller(fake);
        controller.setRetryDelaysMs({10, 20, 40, 80, 160});

        State s = State::safeDefault();
        s.zones.fill(Rgb{0xFF, 0x00, 0x00});
        QVERIFY(controller.applyNow(s));
        QCOMPARE(controller.status(), DeviceStatus::Connected);
        QCOMPARE(fake.sentPackets.size(), std::size_t{1});

        // Next write fails once, then succeeds on reconnect.
        fake.failWriteCount = 1;
        State s2 = s;
        s2.zones.fill(Rgb{0x00, 0xFF, 0x00});
        QVERIFY(!controller.applyNow(s2));
        QCOMPARE(controller.status(), DeviceStatus::Disconnected);
        QVERIFY(!fake.isOpen());
        QVERIFY(controller.isReconnecting());

        QTRY_COMPARE_WITH_TIMEOUT(controller.status(), DeviceStatus::Connected, 500);
        QCOMPARE(fake.sentPackets.size(), std::size_t{2});
        QCOMPARE(fake.sentPackets.back(), Packet::build(s2.toPacketParams()));
        QVERIFY(!controller.isReconnecting());
    }

    void backoffExhaustsWithoutBusyLoop() {
        FakeHidTransport fake;
        fake.devices.clear();
        RgbController controller(fake);
        controller.setRetryDelaysMs({5, 5});

        QVERIFY(!controller.applyNow(State::safeDefault()));
        QCOMPARE(controller.status(), DeviceStatus::NotFound);
        QVERIFY(controller.isReconnecting());

        QTRY_VERIFY_WITH_TIMEOUT(!controller.isReconnecting(), 500);
        QCOMPARE(controller.retryAttempt(), 2);
        // 1 initial + 2 retries = 3 enumerations, never loops further.
        const int countAfterExhaust = fake.enumerateCalls;
        QCOMPARE(countAfterExhaust, 3);
        QTest::qWait(50);
        QCOMPARE(fake.enumerateCalls, countAfterExhaust);
    }

    void sleepAndResumeOrderAndPostResumeReapply() {
        FakeHidTransport fake;
        RgbController controller(fake);
        controller.setRetryDelaysMs({10, 20});
        controller.setPostResumeReapplyDelayMs(40);

        int stopEffectsCount = 0;
        connect(&controller, &RgbController::stoppingEffects, this, [&]() {
            ++stopEffectsCount;
        });

        State s = State::safeDefault();
        s.zones.fill(Rgb{0x00, 0x80, 0xFF});
        QVERIFY(controller.applyNow(s));
        fake.events.clear();

        // Going to sleep: stops effects/timers, sends nothing.
        controller.onPrepareForSleep(true);
        QCOMPARE(stopEffectsCount, 1);
        QVERIFY(controller.isSleeping());
        QVERIFY(fake.events.empty());

        // Resume: close old handle -> enumerate -> open -> write:ok -> +post-resume write:ok.
        controller.onPrepareForSleep(false);
        QVERIFY(!controller.isSleeping());
        QCOMPARE(fake.events.size(), std::size_t{4});
        QCOMPARE(fake.events[0], std::string("close"));
        QCOMPARE(fake.events[1], std::string("enumerate"));
        QCOMPARE(fake.events[2], std::string("open:/dev/hidraw1"));
        QCOMPARE(fake.events[3], std::string("write:ok"));

        // Confirm the extra post-resume reapply fires (~2 s in production, 40 ms here).
        QTRY_COMPARE_WITH_TIMEOUT(fake.events.size(), std::size_t{5}, 500);
        QCOMPARE(fake.events[4], std::string("write:ok"));
    }

    void throttlesRapidUpdatesAndAlwaysSendsFinalValue() {
        FakeHidTransport fake;
        RgbController controller(fake);
        qint64 fakeClock = 1000;
        controller.setClock([&]() { return fakeClock; });
        controller.setMinWriteIntervalMs(34);

        State s1 = State::safeDefault();
        s1.zones.fill(Rgb{0x11, 0x00, 0x00});
        State s2 = State::safeDefault();
        s2.zones.fill(Rgb{0x22, 0x00, 0x00});
        State s3 = State::safeDefault();
        s3.zones.fill(Rgb{0x33, 0x00, 0x00});

        controller.setDesiredState(s1);
        QCOMPARE(fake.sentPackets.size(), std::size_t{1});

        // Rapid updates within the 34 ms throttle window.
        fakeClock = 1005;
        controller.setDesiredState(s2);
        fakeClock = 1010;
        controller.setDesiredState(s3);
        QCOMPARE(fake.sentPackets.size(), std::size_t{1});

        // Wait for trailing throttle flush; final value (s3) must be sent.
        QTRY_COMPARE_WITH_TIMEOUT(fake.sentPackets.size(), std::size_t{2}, 500);
        QCOMPARE(fake.sentPackets.back(), Packet::build(s3.toPacketParams()));
    }

    void permissionDeniedStatusReported() {
        FakeHidTransport fake;
        fake.failOpenCount = 1;
        fake.openPermissionDenied = true;

        RgbController controller(fake);
        controller.setRetryDelaysMs({});
        QVERIFY(!controller.applyNow(State::safeDefault()));
        QCOMPARE(controller.status(), DeviceStatus::PermissionDenied);
        QVERIFY(fake.sentPackets.empty());
    }
};

QTEST_MAIN(ControllerTest)
#include "tst_controller.moc"
