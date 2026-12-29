// Pure, platform-independent mapping logic: HID controls -> Xbox 360 report.
// No Windows headers here so it can be unit-tested on any OS.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace x2p {

// HID usage pages / usages we care about.
constexpr uint16_t PAGE_GENERIC = 0x01;
constexpr uint16_t PAGE_SIMULATION = 0x02;
constexpr uint16_t PAGE_BUTTON = 0x09;
constexpr uint16_t U_X = 0x30, U_Y = 0x31, U_Z = 0x32, U_RX = 0x33, U_RY = 0x34, U_RZ = 0x35;
constexpr uint16_t U_HAT = 0x39;
constexpr uint16_t U_ACCELERATOR = 0xC4, U_BRAKE = 0xC5;

inline uint32_t key(uint16_t page, uint16_t usage) { return (uint32_t(page) << 16) | usage; }

// One input value (axis or hat) as declared by the HID descriptor.
struct ValueInfo {
    uint16_t page = 0, usage = 0;
    uint8_t reportId = 0;
    uint16_t linkCollection = 0;
    uint16_t bitSize = 8;
    int32_t logicalMin = 0, logicalMax = 255;  // already normalised by fixLogicalRange
    bool hasNull = false;
    bool isHat() const { return page == PAGE_GENERIC && usage == U_HAT; }
    int hatPositions() const { return int(int64_t(logicalMax) - logicalMin + 1); }
};

// Device description built from HidP_* caps.
struct DeviceDesc {
    std::vector<ValueInfo> values;
    std::map<uint32_t, uint8_t> buttons;  // key(page,usage) -> report id
    const ValueInfo* findValue(uint16_t page, uint16_t usage) const;
    bool hasButton(uint16_t page, uint16_t usage) const { return buttons.count(key(page, usage)) != 0; }
};

// Current state of every control (decoded logical values; buttons pressed).
struct InputState {
    std::set<uint32_t> pressed;           // key(page,usage)
    std::map<uint32_t, int32_t> values;   // key(page,usage) -> logical (sign-extended) value
    bool isPressed(uint16_t p, uint16_t u) const { return pressed.count(key(p, u)) != 0; }
    bool get(uint16_t p, uint16_t u, int32_t& out) const;
};

// Descriptor fix-ups: some devices declare e.g. 0..65535 in 16 bits, which the
// HID parser reports as LogicalMax = -1. Treat such a max as unsigned.
void fixLogicalRange(int32_t& logMin, int32_t& logMax, uint16_t bitSize);
// HidP_GetUsageValue returns raw bits; sign-extend when the field is signed.
int32_t decodeRaw(uint32_t raw, uint16_t bitSize, int32_t logMin);
// Hat value -> 8-way direction index 0..7 (0=up, clockwise), or -1 when centred/null.
int hatToDir8(const ValueInfo& hat, int32_t value);

// ---- Output (same bit layout as ViGEm XUSB_REPORT) ----
enum : uint16_t {
    XB_DPAD_UP = 0x0001, XB_DPAD_DOWN = 0x0002, XB_DPAD_LEFT = 0x0004, XB_DPAD_RIGHT = 0x0008,
    XB_START = 0x0010, XB_BACK = 0x0020, XB_LTHUMB = 0x0040, XB_RTHUMB = 0x0080,
    XB_LB = 0x0100, XB_RB = 0x0200, XB_GUIDE = 0x0400,
    XB_A = 0x1000, XB_B = 0x2000, XB_X = 0x4000, XB_Y = 0x8000
};
struct XReport {
    uint16_t buttons = 0;
    uint8_t lt = 0, rt = 0;
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
    bool operator==(const XReport& o) const {
        return buttons == o.buttons && lt == o.lt && rt == o.rt && lx == o.lx && ly == o.ly && rx == o.rx && ry == o.ry;
    }
    bool operator!=(const XReport& o) const { return !(*this == o); }
};

// ---- Bindings ----
enum class Kind { None, Button, Axis, Hat };
struct Binding {
    Kind kind = Kind::None;
    uint16_t page = 0, usage = 0;
    // Axis (stick): lo/center/hi raw values; output positive towards `hi` unless invert.
    // Axis (trigger or digital-from-axis): `center`=rest value, `hi`=fully pressed value (may be < rest).
    int32_t lo = 0, center = 0, hi = 0;
    bool invert = false;
    int dir8 = 0;  // Hat: 8-way direction that activates this binding (+-1 neighbour also counts)
};

// Targets in the virtual Xbox 360 pad.
enum Target {
    T_A, T_B, T_X, T_Y, T_LB, T_RB, T_BACK, T_START, T_GUIDE, T_L3, T_R3,
    T_DUP, T_DDOWN, T_DLEFT, T_DRIGHT,
    T_LT, T_RT, T_LX, T_LY, T_RX, T_RY,
    T_COUNT
};
const char* targetName(int t);       // config key, e.g. "A", "LT", "LX"
int targetFromName(const std::string& s);
bool targetIsStick(int t);
bool targetIsTrigger(int t);
uint16_t targetButtonBit(int t);     // 0 for analog targets

struct Config {
    uint16_t vid = 0x3537, pid = 0x0101;
    double stickDeadzone = 0.06;   // fraction of half-range, radial-ish per axis
    double triggerDeadzone = 0.04; // fraction of travel
    Binding b[T_COUNT];
};

// Default mapping (GameSir Windows HID convention, NOT verified on the X2 Pro).
Config defaultConfig(const DeviceDesc& d);
// Map current input state to an Xbox 360 report.
XReport evaluate(const Config& c, const DeviceDesc& d, const InputState& s);

// Normalisation helpers (exposed for tests).
int16_t stickValue(const Binding& b, int32_t v, double deadzone);
uint8_t triggerValue(const Binding& b, int32_t v, double deadzone);

// Config file (simple "KEY = kind page=.. usage=.. ..." text).
std::string serializeConfig(const Config& c);
// Returns false only if nothing usable was parsed; warnings collects bad lines.
bool parseConfig(const std::string& text, Config& out, std::vector<std::string>* warnings);

// ---- Calibration helpers ----
struct Baseline {
    std::map<uint32_t, int32_t> rest;    // mean resting value per axis
    std::map<uint32_t, int32_t> noise;   // max-min observed while resting
    std::set<uint32_t> stuckButtons;     // buttons already "pressed" at rest (ignored)
};
Baseline computeBaseline(const DeviceDesc& d, const std::vector<InputState>& samples);
// Movement threshold for one axis: big enough to ignore drift/noise.
int32_t axisThreshold(const ValueInfo& v, const Baseline& b);

enum class DetectMode { Button, Trigger, Stick };
struct Detection {
    bool found = false;
    Binding binding;
    uint32_t sourceKey = 0;   // key(page,usage) of chosen source
    uint32_t extraKey = 0;    // trigger: digital button that fired together with the axis
    int32_t deviation = 0;    // for axes: signed delta from rest
};
// Inspect a state against the baseline. `used` holds keys already assigned
// (hats are tracked as key | (dir8+1) << 28 so each direction is used once).
Detection detect(DetectMode mode, const DeviceDesc& d, const Baseline& b, const InputState& s,
                 const std::set<uint64_t>& used);
uint64_t usedKey(const Binding& b);
// True when nothing deviates from rest (used to wait for "release everything").
bool isAtRest(const DeviceDesc& d, const Baseline& b, const InputState& s);

}  // namespace x2p
