#include "hid_win.h"

#include <setupapi.h>
#include <cstdio>

namespace x2p {

static HANDLE openForQuery(const std::wstring& path) {
    // Zero access rights is enough for attributes/caps and works even if another app holds the device.
    return CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
}

std::vector<HidInfo> enumerateHid(uint16_t vid) {
    std::vector<HidInfo> out;
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);
    HDEVINFO set = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return out;
    SP_DEVICE_INTERFACE_DATA ifd{};
    ifd.cbSize = sizeof(ifd);
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &hidGuid, i, &ifd); ++i) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &ifd, nullptr, 0, &need, nullptr);
        if (need == 0) continue;
        std::vector<uint8_t> mem(need + sizeof(WCHAR));
        auto* det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(mem.data());
        det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, det, need, nullptr, nullptr)) continue;
        HidInfo info;
        info.path = det->DevicePath;
        HANDLE h = openForQuery(info.path);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES attr{};
        attr.Size = sizeof(attr);
        if (HidD_GetAttributes(h, &attr) && (vid == 0 || attr.VendorID == vid)) {
            info.vid = attr.VendorID;
            info.pid = attr.ProductID;
            PHIDP_PREPARSED_DATA ppd = nullptr;
            if (HidD_GetPreparsedData(h, &ppd)) {
                HIDP_CAPS caps{};
                if (HidP_GetCaps(ppd, &caps) == HIDP_STATUS_SUCCESS) { info.usagePage = caps.UsagePage; info.usage = caps.Usage; }
                HidD_FreePreparsedData(ppd);
            }
            wchar_t name[128] = {0};
            if (HidD_GetProductString(h, name, sizeof(name) - sizeof(wchar_t))) info.product = name;
            out.push_back(info);
        }
        CloseHandle(h);
    }
    SetupDiDestroyDeviceInfoList(set);
    return out;
}

HidDevice::HidDevice() { ov_.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr); }
HidDevice::~HidDevice() {
    close();
    if (ov_.hEvent) CloseHandle(ov_.hEvent);
}

OpenStatus HidDevice::open(const std::wstring& path, DWORD& err) {
    close();
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE;
    h_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, share, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (h_ == INVALID_HANDLE_VALUE)
        h_ = CreateFileW(path.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (h_ == INVALID_HANDLE_VALUE) {
        err = GetLastError();
        return (err == ERROR_SHARING_VIOLATION || err == ERROR_ACCESS_DENIED) ? OpenStatus::Locked : OpenStatus::Failed;
    }
    if (!HidD_GetPreparsedData(h_, &ppd_) || HidP_GetCaps(ppd_, &caps_) != HIDP_STATUS_SUCCESS) {
        err = GetLastError();
        close();
        return OpenStatus::Failed;
    }
    HidD_SetNumInputBuffers(h_, 64);
    buildDesc();
    buf_.assign(caps_.InputReportByteLength ? caps_.InputReportByteLength : 64, 0);
    err = 0;
    return OpenStatus::Ok;
}

void HidDevice::close() {
    if (h_ != INVALID_HANDLE_VALUE) {
        if (pending_) {
            CancelIo(h_);
            DWORD n;
            GetOverlappedResult(h_, &ov_, &n, TRUE);  // wait so the buffer is no longer in use
            pending_ = false;
        }
        CloseHandle(h_);
        h_ = INVALID_HANDLE_VALUE;
    }
    if (ppd_) { HidD_FreePreparsedData(ppd_); ppd_ = nullptr; }
    desc_ = DeviceDesc();
    valueCaps_.clear();
    buttonCaps_.clear();
}

void HidDevice::buildDesc() {
    desc_ = DeviceDesc();
    USHORT n = caps_.NumberInputButtonCaps;
    buttonCaps_.resize(n);
    if (n && HidP_GetButtonCaps(HidP_Input, buttonCaps_.data(), &n, ppd_) == HIDP_STATUS_SUCCESS) buttonCaps_.resize(n);
    else buttonCaps_.clear();
    n = caps_.NumberInputValueCaps;
    valueCaps_.resize(n);
    if (n && HidP_GetValueCaps(HidP_Input, valueCaps_.data(), &n, ppd_) == HIDP_STATUS_SUCCESS) valueCaps_.resize(n);
    else valueCaps_.clear();

    for (const auto& bc : buttonCaps_) {
        USAGE lo = bc.IsRange ? bc.Range.UsageMin : bc.NotRange.Usage;
        USAGE hi = bc.IsRange ? bc.Range.UsageMax : bc.NotRange.Usage;
        for (unsigned u = lo; u <= hi && u - lo < 256; ++u) desc_.buttons.emplace(key(bc.UsagePage, USAGE(u)), bc.ReportID);
    }
    for (const auto& vc : valueCaps_) {
        if (vc.ReportCount > 1 && !vc.IsRange) continue;  // value arrays: not used by gamepads, see diagnostics
        USAGE lo = vc.IsRange ? vc.Range.UsageMin : vc.NotRange.Usage;
        USAGE hi = vc.IsRange ? vc.Range.UsageMax : vc.NotRange.Usage;
        for (unsigned u = lo; u <= hi && u - lo < 64; ++u) {
            if (desc_.findValue(vc.UsagePage, USAGE(u))) continue;  // keep first occurrence
            ValueInfo v;
            v.page = vc.UsagePage; v.usage = USAGE(u); v.reportId = vc.ReportID;
            v.linkCollection = vc.LinkCollection; v.bitSize = vc.BitSize; v.hasNull = vc.HasNull != 0;
            v.logicalMin = vc.LogicalMin; v.logicalMax = vc.LogicalMax;
            fixLogicalRange(v.logicalMin, v.logicalMax, v.bitSize);
            desc_.values.push_back(v);
        }
    }
    maxUsages_ = HidP_MaxUsageListLength(HidP_Input, 0, ppd_);
}

std::string HidDevice::describeCaps() const {
    std::string s;
    char line[512];
    snprintf(line, sizeof line, "Colección superior: UsagePage=0x%02X Usage=0x%02X  InputReportByteLength=%u  "
             "OutputReportByteLength=%u  FeatureReportByteLength=%u\n  NumberInputButtonCaps=%u NumberInputValueCaps=%u "
             "NumberLinkCollectionNodes=%u NumberOutputValueCaps=%u\n",
             caps_.UsagePage, caps_.Usage, caps_.InputReportByteLength, caps_.OutputReportByteLength,
             caps_.FeatureReportByteLength, caps_.NumberInputButtonCaps, caps_.NumberInputValueCaps,
             caps_.NumberLinkCollectionNodes, caps_.NumberOutputValueCaps);
    s += line;
    for (const auto& bc : buttonCaps_) {
        snprintf(line, sizeof line, "  BOTONES page=0x%02X usages=0x%02X..0x%02X reportId=%u link=%u dataIndex=%u..%u\n",
                 bc.UsagePage, bc.IsRange ? bc.Range.UsageMin : bc.NotRange.Usage,
                 bc.IsRange ? bc.Range.UsageMax : bc.NotRange.Usage, bc.ReportID, bc.LinkCollection,
                 bc.IsRange ? bc.Range.DataIndexMin : bc.NotRange.DataIndex,
                 bc.IsRange ? bc.Range.DataIndexMax : bc.NotRange.DataIndex);
        s += line;
    }
    for (const auto& vc : valueCaps_) {
        snprintf(line, sizeof line, "  VALOR page=0x%02X usages=0x%02X..0x%02X reportId=%u link=%u bits=%u count=%u "
                 "logical=%ld..%ld physical=%ld..%ld hasNull=%u units=0x%lX\n",
                 vc.UsagePage, vc.IsRange ? vc.Range.UsageMin : vc.NotRange.Usage,
                 vc.IsRange ? vc.Range.UsageMax : vc.NotRange.Usage, vc.ReportID, vc.LinkCollection, vc.BitSize,
                 vc.ReportCount, (long)vc.LogicalMin, (long)vc.LogicalMax, (long)vc.PhysicalMin, (long)vc.PhysicalMax,
                 vc.HasNull, (unsigned long)vc.Units);
        s += line;
    }
    return s;
}

int HidDevice::read(std::vector<uint8_t>& report, DWORD timeoutMs) {
    if (h_ == INVALID_HANDLE_VALUE) return -1;
    DWORD got = 0;
    if (!pending_) {
        ResetEvent(ov_.hEvent);
        if (ReadFile(h_, buf_.data(), DWORD(buf_.size()), &got, &ov_)) {
            report.assign(buf_.begin(), buf_.begin() + got);
            return 1;
        }
        DWORD e = GetLastError();
        if (e != ERROR_IO_PENDING) { lastErr_ = e; return -1; }
        pending_ = true;
    }
    DWORD w = WaitForSingleObject(ov_.hEvent, timeoutMs);
    if (w == WAIT_TIMEOUT) return 0;
    pending_ = false;
    if (w != WAIT_OBJECT_0 || !GetOverlappedResult(h_, &ov_, &got, FALSE)) {
        lastErr_ = GetLastError();
        return -1;
    }
    report.assign(buf_.begin(), buf_.begin() + got);
    return 1;
}

void HidDevice::parse(const std::vector<uint8_t>& rep, InputState& st) const {
    if (rep.empty() || !ppd_) return;
    const uint8_t rid = rep[0];  // 0 when the device does not use report IDs
    PCHAR data = reinterpret_cast<PCHAR>(const_cast<uint8_t*>(rep.data()));
    ULONG len = ULONG(rep.size());

    for (const auto& v : desc_.values) {
        if (v.reportId != rid) continue;
        ULONG raw = 0;
        if (HidP_GetUsageValue(HidP_Input, v.page, v.linkCollection, v.usage, &raw, ppd_, data, len) == HIDP_STATUS_SUCCESS)
            st.values[key(v.page, v.usage)] = decodeRaw(raw, v.bitSize, v.logicalMin);
    }
    // Buttons of this report ID are fully described by the report: clear then set.
    for (const auto& b : desc_.buttons)
        if (b.second == rid) st.pressed.erase(b.first);
    if (maxUsages_) {
        std::vector<USAGE_AND_PAGE> list(maxUsages_);
        ULONG n = maxUsages_;
        if (HidP_GetUsagesEx(HidP_Input, 0, list.data(), &n, ppd_, data, len) == HIDP_STATUS_SUCCESS)
            for (ULONG i = 0; i < n; ++i) st.pressed.insert(key(list[i].UsagePage, list[i].Usage));
    }
}

}  // namespace x2p
