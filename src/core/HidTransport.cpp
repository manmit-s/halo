#include "core/HidTransport.h"

#include <hidapi.h>

#include <QString>

#include <cerrno>
#include <cstring>
#include <unistd.h>

namespace loq {

namespace {

std::string wideToUtf8(const wchar_t* wstr) {
    if (wstr == nullptr) {
        return {};
    }
    return QString::fromWCharArray(wstr).toStdString();
}

std::string hidErrorString(hid_device* dev) {
    const wchar_t* err = hid_error(dev);
    if (err == nullptr) {
        return "unknown HID error";
    }
    return wideToUtf8(err);
}

} // namespace

std::optional<HidDeviceInfo> findTargetDevice(const HidTransport& transport) {
    const auto devices = transport.enumerate(kTargetVendorId, kTargetProductId);
    for (const auto& info : devices) {
        if (info.matchesTarget()) {
            return info;
        }
    }
    return std::nullopt;
}

HidOpenResult openTargetDevice(HidTransport& transport) {
    const auto target = findTargetDevice(transport);
    if (!target.has_value()) {
        return HidOpenResult{
            .ok = false,
            .notFound = true,
            .permissionDenied = false,
            .path = {},
            .error = "No matching device found (expected VID 048d, PID c993, usage page 0xFF89, usage 0x00CC).",
        };
    }
    return transport.open(target->path);
}

RealHidTransport::RealHidTransport() {
    hid_init();
}

RealHidTransport::~RealHidTransport() {
    close();
}

std::vector<HidDeviceInfo> RealHidTransport::enumerate(std::uint16_t vendorId, std::uint16_t productId) const {
    std::vector<HidDeviceInfo> result;
    hid_device_info* head = hid_enumerate(vendorId, productId);
    for (hid_device_info* cur = head; cur != nullptr; cur = cur->next) {
        HidDeviceInfo info;
        info.path = cur->path ? cur->path : "";
        info.vendorId = cur->vendor_id;
        info.productId = cur->product_id;
        info.usagePage = cur->usage_page;
        info.usage = cur->usage;
        info.interfaceNumber = cur->interface_number;
        info.busType = static_cast<int>(cur->bus_type);
        info.manufacturer = wideToUtf8(cur->manufacturer_string);
        info.product = wideToUtf8(cur->product_string);
        info.serialNumber = wideToUtf8(cur->serial_number);
        result.push_back(std::move(info));
    }
    if (head != nullptr) {
        hid_free_enumeration(head);
    }
    return result;
}

HidOpenResult RealHidTransport::open(const std::string& path) {
    close();

    hid_device* dev = hid_open_path(path.c_str());
    if (dev == nullptr) {
        HidOpenResult res;
        res.ok = false;
        res.path = path;
        res.error = hidErrorString(nullptr);

        errno = 0;
        if (::access(path.c_str(), R_OK | W_OK) != 0) {
            if (errno == EACCES || errno == EPERM) {
                res.permissionDenied = true;
            } else if (errno == ENOENT) {
                res.notFound = true;
            }
        }
        return res;
    }

    m_device = dev;
    m_openPath = path;
    return HidOpenResult{
        .ok = true,
        .notFound = false,
        .permissionDenied = false,
        .path = path,
        .error = {},
    };
}

void RealHidTransport::close() {
    if (m_device != nullptr) {
        hid_close(m_device);
        m_device = nullptr;
    }
    m_openPath.clear();
}

bool RealHidTransport::isOpen() const {
    return m_device != nullptr;
}

std::string RealHidTransport::openPath() const {
    return m_openPath;
}

HidWriteResult RealHidTransport::sendFeatureReport(const Packet::Bytes& packet) {
    if (m_device == nullptr) {
        return HidWriteResult{
            .ok = false,
            .bytesWritten = -1,
            .error = "Device is not open.",
        };
    }

    const int written = hid_send_feature_report(m_device, packet.data(), packet.size());
    if (written != static_cast<int>(kPacketSize)) {
        std::string err = hidErrorString(m_device);
        return HidWriteResult{
            .ok = false,
            .bytesWritten = written,
            .error = err,
        };
    }

    return HidWriteResult{
        .ok = true,
        .bytesWritten = written,
        .error = {},
    };
}

} // namespace loq
