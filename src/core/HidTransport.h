#pragma once

#include "core/Packet.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct hid_device_;

namespace loq {

inline constexpr std::uint16_t kTargetVendorId = 0x048D;
inline constexpr std::uint16_t kTargetProductId = 0xC993;
inline constexpr std::uint16_t kTargetUsagePage = 0xFF89;
inline constexpr std::uint16_t kTargetUsage = 0x00CC;

struct HidDeviceInfo {
    std::string path;
    std::uint16_t vendorId = 0;
    std::uint16_t productId = 0;
    std::uint16_t usagePage = 0;
    std::uint16_t usage = 0;
    int interfaceNumber = -1;
    int busType = 0;
    std::string manufacturer;
    std::string product;
    std::string serialNumber;

    bool matchesTarget() const {
        return vendorId == kTargetVendorId
            && productId == kTargetProductId
            && usagePage == kTargetUsagePage
            && usage == kTargetUsage;
    }
};

struct HidOpenResult {
    bool ok = false;
    bool notFound = false;
    bool permissionDenied = false;
    std::string path;
    std::string error;
};

struct HidWriteResult {
    bool ok = false;
    int bytesWritten = -1;
    std::string error;
};

class HidTransport {
public:
    virtual ~HidTransport() = default;

    virtual std::vector<HidDeviceInfo> enumerate(std::uint16_t vendorId, std::uint16_t productId) const = 0;
    virtual HidOpenResult open(const std::string& path) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual std::string openPath() const = 0;
    virtual HidWriteResult sendFeatureReport(const Packet::Bytes& packet) = 0;
};

// Finds the exact target HID interface matching VID 048d, PID c993,
// usage page 0xFF89, usage 0x00CC. Returns nullopt if absent or unmatched.
std::optional<HidDeviceInfo> findTargetDevice(const HidTransport& transport);

// Opens the exact target device without sending anything to it.
HidOpenResult openTargetDevice(HidTransport& transport);

class RealHidTransport final : public HidTransport {
public:
    RealHidTransport();
    ~RealHidTransport() override;

    RealHidTransport(const RealHidTransport&) = delete;
    RealHidTransport& operator=(const RealHidTransport&) = delete;

    std::vector<HidDeviceInfo> enumerate(std::uint16_t vendorId, std::uint16_t productId) const override;
    HidOpenResult open(const std::string& path) override;
    void close() override;
    bool isOpen() const override;
    std::string openPath() const override;
    HidWriteResult sendFeatureReport(const Packet::Bytes& packet) override;

private:
    ::hid_device_* m_device = nullptr;
    std::string m_openPath;
};

} // namespace loq
