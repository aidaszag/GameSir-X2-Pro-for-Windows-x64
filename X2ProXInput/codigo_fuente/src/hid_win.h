// Windows HID access (SetupAPI + hid.dll). Parses reports through HidP_* using the
// device's own descriptor (preparsed data): no hard-coded byte offsets.
#pragma once
#include <windows.h>
extern "C" {  // mingw-w64 hid headers lack C++ guards
#include <hidsdi.h>
}
#include <string>
#include <vector>
#include "mapping.h"

namespace x2p {

struct HidInfo {
    std::wstring path;
    uint16_t vid = 0, pid = 0, usagePage = 0, usage = 0;
    std::wstring product;
    bool isGamepad() const { return usagePage == PAGE_GENERIC && (usage == 4 || usage == 5); }
};

// Lists present HID collections. vid == 0 lists every device.
std::vector<HidInfo> enumerateHid(uint16_t vid = 0);

enum class OpenStatus { Ok, Locked, Failed };

class HidDevice {
public:
    HidDevice();
    ~HidDevice();
    HidDevice(const HidDevice&) = delete;
    HidDevice& operator=(const HidDevice&) = delete;

    OpenStatus open(const std::wstring& path, DWORD& lastError);
    void close();
    bool isOpen() const { return h_ != INVALID_HANDLE_VALUE; }

    const DeviceDesc& desc() const { return desc_; }
    const HIDP_CAPS& caps() const { return caps_; }
    // Human-readable dump of every input button/value capability.
    std::string describeCaps() const;

    // 1 = report in `report`, 0 = timeout, -1 = device gone / read error.
    int read(std::vector<uint8_t>& report, DWORD timeoutMs);
    // Updates `state` with the controls contained in this report (other report IDs untouched).
    void parse(const std::vector<uint8_t>& report, InputState& state) const;
    DWORD lastError() const { return lastErr_; }

private:
    void buildDesc();
    HANDLE h_ = INVALID_HANDLE_VALUE;
    PHIDP_PREPARSED_DATA ppd_ = nullptr;
    HIDP_CAPS caps_{};
    DeviceDesc desc_;
    std::vector<HIDP_VALUE_CAPS> valueCaps_;
    std::vector<HIDP_BUTTON_CAPS> buttonCaps_;
    OVERLAPPED ov_{};
    std::vector<uint8_t> buf_;
    bool pending_ = false;
    DWORD lastErr_ = 0;
    ULONG maxUsages_ = 0;
};

}  // namespace x2p
