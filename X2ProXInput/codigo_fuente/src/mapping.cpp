#include "mapping.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace x2p {

const ValueInfo* DeviceDesc::findValue(uint16_t page, uint16_t usage) const {
    for (const auto& v : values)
        if (v.page == page && v.usage == usage) return &v;
    return nullptr;
}

bool InputState::get(uint16_t p, uint16_t u, int32_t& out) const {
    auto it = values.find(key(p, u));
    if (it == values.end()) return false;
    out = it->second;
    return true;
}

void fixLogicalRange(int32_t& logMin, int32_t& logMax, uint16_t bitSize) {
    if (logMin >= 0 && logMax < logMin && bitSize > 0 && bitSize < 32) {
        uint32_t mask = (1u << bitSize) - 1u;
        logMax = int32_t(uint32_t(logMax) & mask);
    }
}

int32_t decodeRaw(uint32_t raw, uint16_t bitSize, int32_t logMin) {
    if (bitSize == 0 || bitSize >= 32) return int32_t(raw);
    uint32_t mask = (1u << bitSize) - 1u;
    raw &= mask;
    if (logMin < 0 && (raw & (1u << (bitSize - 1)))) raw |= ~mask;  // sign-extend
    return int32_t(raw);
}

int hatToDir8(const ValueInfo& hat, int32_t value) {
    if (value < hat.logicalMin || value > hat.logicalMax) return -1;  // null state = centred
    int n = hat.hatPositions();
    int idx = int(int64_t(value) - hat.logicalMin);
    if (n == 8) return idx;
    if (n == 4) return idx * 2;
    if (n <= 0) return -1;
    return int(std::lround(double(idx) * 8.0 / n)) % 8;
}

// ---------------------------------------------------------------- targets
static const char* kNames[T_COUNT] = {"A", "B", "X", "Y", "LB", "RB", "BACK", "START", "GUIDE", "L3", "R3",
                                      "DUP", "DDOWN", "DLEFT", "DRIGHT", "LT", "RT", "LX", "LY", "RX", "RY"};
const char* targetName(int t) { return (t >= 0 && t < T_COUNT) ? kNames[t] : "?"; }
int targetFromName(const std::string& s) {
    std::string u = s;
    for (auto& ch : u) ch = char(toupper((unsigned char)ch));
    for (int i = 0; i < T_COUNT; ++i)
        if (u == kNames[i]) return i;
    return -1;
}
bool targetIsStick(int t) { return t == T_LX || t == T_LY || t == T_RX || t == T_RY; }
bool targetIsTrigger(int t) { return t == T_LT || t == T_RT; }
uint16_t targetButtonBit(int t) {
    switch (t) {
        case T_A: return XB_A; case T_B: return XB_B; case T_X: return XB_X; case T_Y: return XB_Y;
        case T_LB: return XB_LB; case T_RB: return XB_RB; case T_BACK: return XB_BACK; case T_START: return XB_START;
        case T_GUIDE: return XB_GUIDE; case T_L3: return XB_LTHUMB; case T_R3: return XB_RTHUMB;
        case T_DUP: return XB_DPAD_UP; case T_DDOWN: return XB_DPAD_DOWN;
        case T_DLEFT: return XB_DPAD_LEFT; case T_DRIGHT: return XB_DPAD_RIGHT;
        default: return 0;
    }
}

// ---------------------------------------------------------------- defaults
static Binding buttonB(uint16_t usage) {
    Binding b; b.kind = Kind::Button; b.page = PAGE_BUTTON; b.usage = usage; return b;
}
static int32_t midpoint(int32_t lo, int32_t hi) {
    int64_t s = int64_t(lo) + hi + 1;
    return int32_t(s >= 0 ? s / 2 : -((-s + 1) / 2));
}
static Binding stickB(const ValueInfo& v, bool invert) {
    Binding b; b.kind = Kind::Axis; b.page = v.page; b.usage = v.usage;
    b.lo = v.logicalMin; b.hi = v.logicalMax; b.center = midpoint(v.logicalMin, v.logicalMax); b.invert = invert;
    return b;
}
static Binding triggerB(const ValueInfo& v) {
    Binding b; b.kind = Kind::Axis; b.page = v.page; b.usage = v.usage;
    b.lo = v.logicalMin; b.center = v.logicalMin; b.hi = v.logicalMax;  // rest at min, full at max
    return b;
}

Config defaultConfig(const DeviceDesc& d) {
    Config c;
    // Zero-based GameSir convention -> HID button usage = index + 1.
    const struct { int t; int idx; } btn[] = {{T_A, 0}, {T_B, 1}, {T_X, 3}, {T_Y, 4}, {T_LB, 6}, {T_RB, 7},
                                              {T_BACK, 10}, {T_START, 11}, {T_GUIDE, 12}, {T_L3, 13}, {T_R3, 14}};
    for (auto& e : btn)
        if (d.hasButton(PAGE_BUTTON, uint16_t(e.idx + 1))) c.b[e.t] = buttonB(uint16_t(e.idx + 1));

    if (const ValueInfo* hat = d.findValue(PAGE_GENERIC, U_HAT)) {
        const struct { int t; int dir; } dp[] = {{T_DUP, 0}, {T_DRIGHT, 2}, {T_DDOWN, 4}, {T_DLEFT, 6}};
        for (auto& e : dp) {
            Binding b; b.kind = Kind::Hat; b.page = hat->page; b.usage = hat->usage; b.dir8 = e.dir;
            c.b[e.t] = b;
        }
    }
    if (auto v = d.findValue(PAGE_GENERIC, U_X)) c.b[T_LX] = stickB(*v, false);
    if (auto v = d.findValue(PAGE_GENERIC, U_Y)) c.b[T_LY] = stickB(*v, true);   // HID Y grows downwards
    bool rxUsed = false, ryUsed = false;
    if (auto v = d.findValue(PAGE_GENERIC, U_Z)) c.b[T_RX] = stickB(*v, false);
    else if (auto v2 = d.findValue(PAGE_GENERIC, U_RX)) { c.b[T_RX] = stickB(*v2, false); rxUsed = true; }
    if (auto v = d.findValue(PAGE_GENERIC, U_RZ)) c.b[T_RY] = stickB(*v, true);
    else if (auto v2 = d.findValue(PAGE_GENERIC, U_RY)) { c.b[T_RY] = stickB(*v2, true); ryUsed = true; }

    // Triggers: Simulation Brake/Accelerator -> Rx/Ry -> digital buttons 8/9 (zero-based).
    if (auto v = d.findValue(PAGE_SIMULATION, U_BRAKE)) c.b[T_LT] = triggerB(*v);
    else if (auto v2 = d.findValue(PAGE_GENERIC, U_RX); v2 && !rxUsed) c.b[T_LT] = triggerB(*v2);
    else if (d.hasButton(PAGE_BUTTON, 9)) c.b[T_LT] = buttonB(9);
    if (auto v = d.findValue(PAGE_SIMULATION, U_ACCELERATOR)) c.b[T_RT] = triggerB(*v);
    else if (auto v2 = d.findValue(PAGE_GENERIC, U_RY); v2 && !ryUsed) c.b[T_RT] = triggerB(*v2);
    else if (d.hasButton(PAGE_BUTTON, 10)) c.b[T_RT] = buttonB(10);
    return c;
}

// ---------------------------------------------------------------- evaluation
static double applyDeadzone(double f, double dz) {
    double a = std::fabs(f);
    if (a <= dz) return 0.0;
    if (dz >= 1.0) return 0.0;
    double r = (a - dz) / (1.0 - dz);
    if (r > 1.0) r = 1.0;
    return f < 0 ? -r : r;
}

int16_t stickValue(const Binding& b, int32_t v, double deadzone) {
    double f = 0.0;
    if (v >= b.center) {
        double span = double(b.hi) - b.center;
        f = span > 0 ? (double(v) - b.center) / span : 0.0;
    } else {
        double span = double(b.center) - b.lo;
        f = span > 0 ? -(double(b.center) - v) / span : 0.0;
    }
    f = std::max(-1.0, std::min(1.0, f));
    f = applyDeadzone(f, deadzone);
    if (b.invert) f = -f;
    long out = f >= 0 ? std::lround(f * 32767.0) : std::lround(f * 32768.0);
    return int16_t(std::max(-32768L, std::min(32767L, out)));
}

uint8_t triggerValue(const Binding& b, int32_t v, double deadzone) {
    double travel = double(b.hi) - b.center;
    if (travel == 0) return 0;
    double f = (double(v) - b.center) / travel;
    f = std::max(0.0, std::min(1.0, f));
    f = applyDeadzone(f, deadzone);
    return uint8_t(std::lround(f * 255.0));
}

// Digital activation for any binding kind (used for button targets).
static bool isActive(const Binding& b, const DeviceDesc& d, const InputState& s) {
    switch (b.kind) {
        case Kind::Button: return s.isPressed(b.page, b.usage);
        case Kind::Hat: {
            const ValueInfo* hv = d.findValue(b.page, b.usage);
            int32_t v;
            if (!hv || !s.get(b.page, b.usage, v)) return false;
            int dir = hatToDir8(*hv, v);
            if (dir < 0) return false;
            int diff = std::abs(dir - b.dir8) % 8;
            return std::min(diff, 8 - diff) <= 1;
        }
        case Kind::Axis: {
            int32_t v;
            if (!s.get(b.page, b.usage, v)) return false;
            double travel = double(b.hi) - b.center;
            return travel != 0 && (double(v) - b.center) / travel >= 0.5;
        }
        default: return false;
    }
}

XReport evaluate(const Config& c, const DeviceDesc& d, const InputState& s) {
    XReport r;
    for (int t = 0; t < T_COUNT; ++t) {
        const Binding& b = c.b[t];
        if (b.kind == Kind::None) continue;
        if (uint16_t bit = targetButtonBit(t)) {
            if (isActive(b, d, s)) r.buttons |= bit;
        } else if (targetIsTrigger(t)) {
            uint8_t val = 0;
            int32_t v;
            if (b.kind == Kind::Axis) { if (s.get(b.page, b.usage, v)) val = triggerValue(b, v, c.triggerDeadzone); }
            else if (isActive(b, d, s)) val = 255;
            (t == T_LT ? r.lt : r.rt) = val;
        } else if (targetIsStick(t)) {
            int16_t val = 0;
            int32_t v;
            if (b.kind == Kind::Axis) { if (s.get(b.page, b.usage, v)) val = stickValue(b, v, c.stickDeadzone); }
            else if (isActive(b, d, s)) val = b.invert ? -32768 : 32767;
            switch (t) { case T_LX: r.lx = val; break; case T_LY: r.ly = val; break;
                         case T_RX: r.rx = val; break; default: r.ry = val; break; }
        }
    }
    // Opposite d-pad directions at once make no sense for games.
    if ((r.buttons & XB_DPAD_UP) && (r.buttons & XB_DPAD_DOWN)) r.buttons &= uint16_t(~(XB_DPAD_UP | XB_DPAD_DOWN));
    if ((r.buttons & XB_DPAD_LEFT) && (r.buttons & XB_DPAD_RIGHT)) r.buttons &= uint16_t(~(XB_DPAD_LEFT | XB_DPAD_RIGHT));
    return r;
}

// ---------------------------------------------------------------- config file
static std::string hex(unsigned v) { char buf[16]; snprintf(buf, sizeof buf, "0x%02X", v); return buf; }
static std::string hex4(unsigned v) { char buf[16]; snprintf(buf, sizeof buf, "0x%04X", v); return buf; }

std::string serializeConfig(const Config& c) {
    std::ostringstream o;
    o << "# X2ProXInput - configuracion de botones (generada por la calibracion)\n"
         "# Borra este archivo para volver al mapeo por defecto.\n";
    o << "vid = " << hex4(c.vid) << "\npid = " << hex4(c.pid) << "\n";
    o << "stick_deadzone = " << c.stickDeadzone << "\ntrigger_deadzone = " << c.triggerDeadzone << "\n";
    for (int t = 0; t < T_COUNT; ++t) {
        const Binding& b = c.b[t];
        o << targetName(t) << " = ";
        switch (b.kind) {
            case Kind::None: o << "none"; break;
            case Kind::Button: o << "button page=" << hex(b.page) << " usage=" << hex(b.usage); break;
            case Kind::Hat: o << "hat page=" << hex(b.page) << " usage=" << hex(b.usage) << " dir=" << b.dir8; break;
            case Kind::Axis:
                o << "axis page=" << hex(b.page) << " usage=" << hex(b.usage) << " lo=" << b.lo
                  << " center=" << b.center << " hi=" << b.hi << " invert=" << (b.invert ? 1 : 0);
                break;
        }
        o << "\n";
    }
    return o.str();
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), z = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, z - a + 1);
}
static bool parseLong(const std::string& s, long& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = strtol(s.c_str(), &end, 0);
    return end && *end == 0;
}

bool parseConfig(const std::string& text, Config& out, std::vector<std::string>* warnings) {
    std::istringstream in(text);
    std::string line;
    int lineNo = 0, good = 0;
    auto warn = [&](const std::string& m) { if (warnings) warnings->push_back("linea " + std::to_string(lineNo) + ": " + m); };
    while (std::getline(in, line)) {
        ++lineNo;
        size_t hashPos = line.find_first_of("#;");
        if (hashPos != std::string::npos) line = line.substr(0, hashPos);
        line = trim(line);
        if (line.empty()) continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) { warn("falta '='"); continue; }
        std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        std::string kl = k;
        for (auto& ch : kl) ch = char(tolower((unsigned char)ch));
        long n;
        if (kl == "vid" || kl == "pid") {
            if (!parseLong(v, n) || n < 0 || n > 0xFFFF) { warn("valor no valido"); continue; }
            (kl == "vid" ? out.vid : out.pid) = uint16_t(n); ++good; continue;
        }
        if (kl == "stick_deadzone" || kl == "trigger_deadzone") {
            char* end = nullptr; double dv = strtod(v.c_str(), &end);
            if (!end || *end || dv < 0 || dv > 0.9) { warn("zona muerta no valida"); continue; }
            (kl == "stick_deadzone" ? out.stickDeadzone : out.triggerDeadzone) = dv; ++good; continue;
        }
        int t = targetFromName(k);
        if (t < 0) { warn("control desconocido '" + k + "'"); continue; }
        std::istringstream ts(v);
        std::string kind, tok;
        ts >> kind;
        Binding b;
        if (kind == "none") { out.b[t] = b; ++good; continue; }
        if (kind == "button") b.kind = Kind::Button;
        else if (kind == "axis") b.kind = Kind::Axis;
        else if (kind == "hat") b.kind = Kind::Hat;
        else { warn("tipo desconocido '" + kind + "'"); continue; }
        bool ok = true, hasPage = false, hasUsage = false;
        while (ts >> tok) {
            size_t e = tok.find('=');
            if (e == std::string::npos || !parseLong(tok.substr(e + 1), n)) { ok = false; break; }
            std::string f = tok.substr(0, e);
            if (f == "page") { b.page = uint16_t(n); hasPage = true; }
            else if (f == "usage") { b.usage = uint16_t(n); hasUsage = true; }
            else if (f == "lo") b.lo = int32_t(n);
            else if (f == "center") b.center = int32_t(n);
            else if (f == "hi") b.hi = int32_t(n);
            else if (f == "invert") b.invert = n != 0;
            else if (f == "dir") b.dir8 = int(((n % 8) + 8) % 8);
            else { ok = false; break; }
        }
        if (!ok || !hasPage || !hasUsage) { warn("formato no valido"); continue; }
        if (b.kind == Kind::Axis && targetIsStick(t) && !(b.lo <= b.center && b.center <= b.hi)) {
            warn("rango de eje no valido"); continue;
        }
        out.b[t] = b;
        ++good;
    }
    return good > 0;
}

// ---------------------------------------------------------------- calibration
Baseline computeBaseline(const DeviceDesc& d, const std::vector<InputState>& samples) {
    Baseline b;
    for (const auto& v : d.values) {
        if (v.isHat()) continue;
        uint32_t k = key(v.page, v.usage);
        int64_t sum = 0; int cnt = 0; int32_t mn = 0, mx = 0;
        for (const auto& s : samples) {
            auto it = s.values.find(k);
            if (it == s.values.end()) continue;
            if (cnt == 0) mn = mx = it->second;
            mn = std::min(mn, it->second); mx = std::max(mx, it->second);
            sum += it->second; ++cnt;
        }
        if (cnt) { b.rest[k] = int32_t(std::llround(double(sum) / cnt)); b.noise[k] = mx - mn; }
    }
    for (const auto& s : samples)
        for (uint32_t k : s.pressed) b.stuckButtons.insert(k);
    return b;
}

int32_t axisThreshold(const ValueInfo& v, const Baseline& b) {
    int64_t range = int64_t(v.logicalMax) - v.logicalMin;
    int64_t thr = range / 4;  // 25% of the full range = half of a stick's travel
    auto it = b.noise.find(key(v.page, v.usage));
    if (it != b.noise.end()) thr = std::max<int64_t>(thr, int64_t(it->second) * 4);
    return int32_t(std::max<int64_t>(thr, 1));
}

uint64_t usedKey(const Binding& b) {
    uint64_t k = key(b.page, b.usage);
    if (b.kind == Kind::Hat) k |= uint64_t(b.dir8 + 1) << 32;
    return k;
}

static bool axisDeviation(const ValueInfo& v, const Baseline& b, const InputState& s, int32_t& dev, int32_t& cur) {
    uint32_t k = key(v.page, v.usage);
    auto r = b.rest.find(k);
    auto it = s.values.find(k);
    if (r == b.rest.end() || it == s.values.end()) return false;
    cur = it->second;
    dev = it->second - r->second;
    return true;
}

Detection detect(DetectMode mode, const DeviceDesc& d, const Baseline& b, const InputState& s,
                 const std::set<uint64_t>& used) {
    Detection out;
    // Newly pressed, unused button (lowest usage first for determinism).
    uint32_t newButton = 0;
    for (uint32_t k : s.pressed)
        if (!b.stuckButtons.count(k) && !used.count(k)) { newButton = k; break; }

    // Biggest unused axis movement above its noise-aware threshold.
    const ValueInfo* bestAxis = nullptr;
    int32_t bestDev = 0, bestCur = 0;
    double bestFrac = 0;
    for (const auto& v : d.values) {
        if (v.isHat() || used.count(key(v.page, v.usage))) continue;
        int32_t dev, cur;
        if (!axisDeviation(v, b, s, dev, cur)) continue;
        int32_t thr = axisThreshold(v, b);
        if (mode == DetectMode::Button) thr = std::max<int32_t>(thr, int32_t((int64_t(v.logicalMax) - v.logicalMin) * 2 / 5));
        if (std::abs(dev) < thr) continue;
        double frac = double(std::abs(dev)) / std::max<int64_t>(1, int64_t(v.logicalMax) - v.logicalMin);
        if (frac > bestFrac) { bestFrac = frac; bestAxis = &v; bestDev = dev; bestCur = cur; }
    }

    auto buttonDet = [&](uint32_t k) {
        out.found = true; out.sourceKey = k;
        out.binding.kind = Kind::Button; out.binding.page = uint16_t(k >> 16); out.binding.usage = uint16_t(k & 0xFFFF);
    };
    auto axisDet = [&]() {
        out.found = true; out.sourceKey = key(bestAxis->page, bestAxis->usage); out.deviation = bestDev;
        Binding& bb = out.binding;
        bb.kind = Kind::Axis; bb.page = bestAxis->page; bb.usage = bestAxis->usage;
        int32_t rest = bestCur - bestDev;
        if (mode == DetectMode::Stick) {
            bb.lo = bestAxis->logicalMin; bb.hi = bestAxis->logicalMax;
            bb.center = std::max(bb.lo, std::min(bb.hi, rest));
            bb.invert = bestDev < 0;  // user pushed towards the target's positive direction
        } else {
            bb.lo = bestAxis->logicalMin; bb.center = rest; bb.hi = bestCur;  // rest -> pressed
        }
    };

    if (mode == DetectMode::Button) {
        if (newButton) { buttonDet(newButton); return out; }
        for (const auto& v : d.values) {
            if (!v.isHat()) continue;
            int32_t val;
            if (!s.get(v.page, v.usage, val)) continue;
            int dir = hatToDir8(v, val);
            if (dir < 0) continue;
            Binding hb; hb.kind = Kind::Hat; hb.page = v.page; hb.usage = v.usage; hb.dir8 = dir;
            if (used.count(usedKey(hb))) continue;
            out.found = true; out.binding = hb; out.sourceKey = key(v.page, v.usage);
            return out;
        }
        if (bestAxis) axisDet();
        return out;
    }
    if (mode == DetectMode::Trigger) {
        if (bestAxis) { axisDet(); out.extraKey = newButton; return out; }
        if (newButton) buttonDet(newButton);
        return out;
    }
    // Stick: needs a clearly larger deflection (30% of range = 60% of stick travel).
    if (bestAxis && bestFrac >= 0.30) axisDet();
    return out;
}

bool isAtRest(const DeviceDesc& d, const Baseline& b, const InputState& s) {
    for (uint32_t k : s.pressed)
        if (!b.stuckButtons.count(k)) return false;
    for (const auto& v : d.values) {
        int32_t val;
        if (!s.get(v.page, v.usage, val)) continue;
        if (v.isHat()) { if (hatToDir8(v, val) >= 0) return false; continue; }
        int32_t dev, cur;
        if (axisDeviation(v, b, s, dev, cur) && std::abs(dev) >= axisThreshold(v, b) / 2) return false;
    }
    return true;
}

}  // namespace x2p
