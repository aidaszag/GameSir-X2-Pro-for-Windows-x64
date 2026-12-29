// Unit tests for the pure mapping / normalisation / calibration logic.
#include <cstdio>
#include <cstdlib>
#include "../src/mapping.h"

using namespace x2p;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond) do { if (cond) ++g_pass; else { ++g_fail; printf("FALLO %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); if (_a == _b) ++g_pass; else { ++g_fail; \
    printf("FALLO %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

static ValueInfo val(uint16_t page, uint16_t usage, int32_t mn, int32_t mx, uint16_t bits = 8, uint8_t rid = 0) {
    ValueInfo v; v.page = page; v.usage = usage; v.logicalMin = mn; v.logicalMax = mx; v.bitSize = bits; v.reportId = rid;
    return v;
}

// Typical GameSir-like descriptor: 15 buttons, hat 0..7, X/Y/Z/Rz 0..255, Brake/Accel 0..255.
static DeviceDesc gamesirDesc() {
    DeviceDesc d;
    for (uint16_t u = 1; u <= 15; ++u) d.buttons[key(PAGE_BUTTON, u)] = 0;
    ValueInfo hat = val(PAGE_GENERIC, U_HAT, 0, 7, 4); hat.hasNull = true;
    d.values = {val(PAGE_GENERIC, U_X, 0, 255), val(PAGE_GENERIC, U_Y, 0, 255), val(PAGE_GENERIC, U_Z, 0, 255),
                val(PAGE_GENERIC, U_RZ, 0, 255), val(PAGE_SIMULATION, U_BRAKE, 0, 255),
                val(PAGE_SIMULATION, U_ACCELERATOR, 0, 255), hat};
    return d;
}
static InputState restState(const DeviceDesc& d) {
    InputState s;
    for (auto& v : d.values) s.values[key(v.page, v.usage)] = v.isHat() ? 8 /*null*/ : (v.page == PAGE_SIMULATION ? 0 : 128);
    return s;
}

static void testDecode() {
    CHECK_EQ(decodeRaw(0xFF, 8, -128), -1);
    CHECK_EQ(decodeRaw(0x80, 8, -128), -128);
    CHECK_EQ(decodeRaw(0x7F, 8, -128), 127);
    CHECK_EQ(decodeRaw(0xFF, 8, 0), 255);
    CHECK_EQ(decodeRaw(0x8000, 16, -32768), -32768);
    CHECK_EQ(decodeRaw(0xFFFF, 16, 0), 65535);
    CHECK_EQ(decodeRaw(0x1FFF, 12, -2048), -1);
    int32_t mn = 0, mx = -1;
    fixLogicalRange(mn, mx, 16);
    CHECK_EQ(mx, 65535);
    mn = -32768; mx = 32767; fixLogicalRange(mn, mx, 16);
    CHECK_EQ(mx, 32767);
}

static void testHat() {
    ValueInfo h = val(PAGE_GENERIC, U_HAT, 0, 7, 4);
    CHECK_EQ(hatToDir8(h, 0), 0);
    CHECK_EQ(hatToDir8(h, 7), 7);
    CHECK_EQ(hatToDir8(h, 8), -1);   // null
    CHECK_EQ(hatToDir8(h, 15), -1);
    ValueInfo h1 = val(PAGE_GENERIC, U_HAT, 1, 8, 4);  // 1-based with 0 = null
    CHECK_EQ(hatToDir8(h1, 0), -1);
    CHECK_EQ(hatToDir8(h1, 1), 0);
    CHECK_EQ(hatToDir8(h1, 3), 2);
    ValueInfo h4 = val(PAGE_GENERIC, U_HAT, 0, 3, 2);  // 4-way hat
    CHECK_EQ(hatToDir8(h4, 1), 2);
    CHECK_EQ(hatToDir8(h4, 3), 6);
}

static void testStickTrigger() {
    Binding b; b.kind = Kind::Axis; b.lo = 0; b.center = 128; b.hi = 255;
    CHECK_EQ(stickValue(b, 128, 0.0), 0);
    CHECK_EQ(stickValue(b, 255, 0.0), 32767);
    CHECK_EQ(stickValue(b, 0, 0.0), -32768);
    CHECK_EQ(stickValue(b, 300, 0.0), 32767);      // clamped
    CHECK_EQ(stickValue(b, 133, 0.06), 0);         // inside deadzone (drift)
    CHECK(stickValue(b, 200, 0.06) > 0);
    b.invert = true;
    CHECK_EQ(stickValue(b, 255, 0.0), -32768);
    CHECK_EQ(stickValue(b, 0, 0.0), 32767);
    Binding s16; s16.kind = Kind::Axis; s16.lo = -32768; s16.center = 0; s16.hi = 32767;
    CHECK_EQ(stickValue(s16, -32768, 0.0), -32768);
    CHECK_EQ(stickValue(s16, 32767, 0.0), 32767);
    Binding degenerate; degenerate.lo = degenerate.center = degenerate.hi = 5;
    CHECK_EQ(stickValue(degenerate, 9, 0.0), 0);   // no division by zero

    Binding t; t.kind = Kind::Axis; t.center = 0; t.hi = 255;
    CHECK_EQ(triggerValue(t, 0, 0.04), 0);
    CHECK_EQ(triggerValue(t, 255, 0.04), 255);
    CHECK_EQ(triggerValue(t, 5, 0.04), 0);         // noise
    Binding tr; tr.kind = Kind::Axis; tr.center = 1023; tr.hi = 0;  // reversed trigger
    CHECK_EQ(triggerValue(tr, 1023, 0.0), 0);
    CHECK_EQ(triggerValue(tr, 0, 0.0), 255);
}

static void testDefaults() {
    DeviceDesc d = gamesirDesc();
    Config c = defaultConfig(d);
    CHECK(c.b[T_A].kind == Kind::Button && c.b[T_A].usage == 1);
    CHECK(c.b[T_B].usage == 2);
    CHECK(c.b[T_X].usage == 4);
    CHECK(c.b[T_Y].usage == 5);
    CHECK(c.b[T_LB].usage == 7 && c.b[T_RB].usage == 8);
    CHECK(c.b[T_BACK].usage == 11 && c.b[T_START].usage == 12 && c.b[T_GUIDE].usage == 13);
    CHECK(c.b[T_L3].usage == 14 && c.b[T_R3].usage == 15);
    CHECK(c.b[T_LT].kind == Kind::Axis && c.b[T_LT].usage == U_BRAKE);
    CHECK(c.b[T_RT].kind == Kind::Axis && c.b[T_RT].usage == U_ACCELERATOR);
    CHECK(c.b[T_RX].usage == U_Z && c.b[T_RY].usage == U_RZ && c.b[T_RY].invert);
    CHECK(c.b[T_DUP].kind == Kind::Hat && c.b[T_DUP].dir8 == 0 && c.b[T_DLEFT].dir8 == 6);

    // Fallback: no Simulation page, Rx/Ry present, right stick on Z/Rz -> triggers on Rx/Ry
    DeviceDesc d2 = gamesirDesc();
    d2.values.erase(d2.values.begin() + 4, d2.values.begin() + 6);
    d2.values.push_back(val(PAGE_GENERIC, U_RX, 0, 255));
    d2.values.push_back(val(PAGE_GENERIC, U_RY, 0, 255));
    Config c2 = defaultConfig(d2);
    CHECK(c2.b[T_LT].usage == U_RX && c2.b[T_RT].usage == U_RY);

    // Fallback: no analog triggers at all -> digital buttons 9/10 (zero-based 8/9)
    DeviceDesc d3 = gamesirDesc();
    d3.values.erase(d3.values.begin() + 4, d3.values.begin() + 6);
    Config c3 = defaultConfig(d3);
    CHECK(c3.b[T_LT].kind == Kind::Button && c3.b[T_LT].usage == 9);
    CHECK(c3.b[T_RT].kind == Kind::Button && c3.b[T_RT].usage == 10);

    // Missing buttons are left unmapped
    DeviceDesc d4; d4.buttons[key(PAGE_BUTTON, 1)] = 0;
    Config c4 = defaultConfig(d4);
    CHECK(c4.b[T_A].kind == Kind::Button && c4.b[T_B].kind == Kind::None && c4.b[T_LX].kind == Kind::None);
}

static void testEvaluate() {
    DeviceDesc d = gamesirDesc();
    Config c = defaultConfig(d);
    InputState s = restState(d);
    XReport r = evaluate(c, d, s);
    CHECK_EQ(r.buttons, 0); CHECK_EQ(r.lx, 0); CHECK_EQ(r.ly, 0); CHECK_EQ(r.lt, 0);

    s.pressed.insert(key(PAGE_BUTTON, 1));   // A
    s.pressed.insert(key(PAGE_BUTTON, 12));  // Menu -> START
    s.values[key(PAGE_GENERIC, U_HAT)] = 1;  // up-right diagonal
    s.values[key(PAGE_GENERIC, U_Y)] = 0;    // stick fully up
    s.values[key(PAGE_SIMULATION, U_ACCELERATOR)] = 255;
    r = evaluate(c, d, s);
    CHECK_EQ(r.buttons, XB_A | XB_START | XB_DPAD_UP | XB_DPAD_RIGHT);
    CHECK_EQ(r.ly, 32767);                   // up is positive in XInput
    CHECK_EQ(r.rt, 255);
    CHECK_EQ(r.lt, 0);

    // Values not present in the state (e.g. other report id not received yet) are neutral
    InputState empty;
    r = evaluate(c, d, empty);
    CHECK(r == XReport());
}

static void testConfigRoundTrip() {
    DeviceDesc d = gamesirDesc();
    Config c = defaultConfig(d);
    c.b[T_GUIDE] = Binding();
    c.b[T_LX].center = 131; c.b[T_LX].lo = 3; c.b[T_LX].hi = 250;
    c.stickDeadzone = 0.1;
    std::string txt = serializeConfig(c);
    Config p;  // start from empty bindings
    std::vector<std::string> w;
    CHECK(parseConfig(txt, p, &w));
    CHECK(w.empty());
    for (int t = 0; t < T_COUNT; ++t) {
        CHECK(p.b[t].kind == c.b[t].kind);
        CHECK_EQ(p.b[t].usage, c.b[t].usage);
        CHECK_EQ(p.b[t].center, c.b[t].center);
        CHECK_EQ(p.b[t].invert, c.b[t].invert);
        CHECK_EQ(p.b[t].dir8, c.b[t].dir8);
    }
    CHECK(p.stickDeadzone > 0.099 && p.stickDeadzone < 0.101);
    CHECK_EQ(p.vid, 0x3537); CHECK_EQ(p.pid, 0x0101);

    Config q; w.clear();
    CHECK(parseConfig("A = button page=0x09 usage=3\nFOO = button\nB = banana\nLX = axis page=1 usage=0x30 lo=10 center=5 hi=20\n", q, &w));
    CHECK_EQ(w.size(), 3u);
    CHECK(q.b[T_A].usage == 3);
    CHECK(q.b[T_LX].kind == Kind::None);   // invalid range rejected
    Config e; CHECK(!parseConfig("# solo comentarios\n\n", e, nullptr));
}

static void testCalibration() {
    DeviceDesc d = gamesirDesc();
    std::vector<InputState> samples;
    for (int i = 0; i < 20; ++i) {   // resting with a little noise and slight drift on X
        InputState s = restState(d);
        s.values[key(PAGE_GENERIC, U_X)] = 134 + (i % 3) - 1;
        samples.push_back(s);
    }
    Baseline b = computeBaseline(d, samples);
    CHECK_EQ(b.rest[key(PAGE_GENERIC, U_X)], 134);
    std::set<uint64_t> used;

    InputState s = restState(d);
    s.values[key(PAGE_GENERIC, U_X)] = 140;  // drift only
    CHECK(isAtRest(d, b, s));
    CHECK(!detect(DetectMode::Button, d, b, s, used).found);
    CHECK(!detect(DetectMode::Stick, d, b, s, used).found);

    // Button press
    s.pressed.insert(key(PAGE_BUTTON, 4));
    Detection det = detect(DetectMode::Button, d, b, s, used);
    CHECK(det.found && det.binding.kind == Kind::Button && det.binding.usage == 4);
    used.insert(usedKey(det.binding));
    CHECK(!detect(DetectMode::Button, d, b, s, used).found);  // already used -> ignored
    CHECK(!isAtRest(d, b, s));

    // Hat directions: each direction used once
    InputState h = restState(d);
    h.values[key(PAGE_GENERIC, U_HAT)] = 0;
    det = detect(DetectMode::Button, d, b, h, used);
    CHECK(det.found && det.binding.kind == Kind::Hat && det.binding.dir8 == 0);
    used.insert(usedKey(det.binding));
    h.values[key(PAGE_GENERIC, U_HAT)] = 4;
    det = detect(DetectMode::Button, d, b, h, used);
    CHECK(det.found && det.binding.kind == Kind::Hat && det.binding.dir8 == 4);

    // Trigger whose analog axis AND digital button both fire -> axis wins, button reported as extra
    InputState t = restState(d);
    t.values[key(PAGE_SIMULATION, U_BRAKE)] = 250;
    t.pressed.insert(key(PAGE_BUTTON, 9));
    det = detect(DetectMode::Trigger, d, b, t, used);
    CHECK(det.found && det.binding.kind == Kind::Axis && det.binding.usage == U_BRAKE);
    CHECK_EQ(det.extraKey, key(PAGE_BUTTON, 9));
    CHECK_EQ(det.binding.center, 0); CHECK_EQ(det.binding.hi, 250);
    // Digital-only trigger -> button
    InputState t2 = restState(d);
    t2.pressed.insert(key(PAGE_BUTTON, 10));
    det = detect(DetectMode::Trigger, d, b, t2, used);
    CHECK(det.found && det.binding.kind == Kind::Button && det.binding.usage == 10);

    // Stick: moving "up" decreases Y -> invert so that up is positive
    InputState st = restState(d);
    st.values[key(PAGE_GENERIC, U_Y)] = 5;
    det = detect(DetectMode::Stick, d, b, st, used);
    CHECK(det.found && det.binding.usage == U_Y && det.binding.invert);
    CHECK_EQ(det.binding.center, 128);
    Config c; c.b[T_LY] = det.binding;
    XReport r = evaluate(c, d, st);
    CHECK(r.ly > 30000);
    // Stick moved right on X: rest captured with drift, not inverted
    st = restState(d);
    st.values[key(PAGE_GENERIC, U_X)] = 250;
    det = detect(DetectMode::Stick, d, b, st, used);
    CHECK(det.found && det.binding.usage == U_X && !det.binding.invert && det.binding.center == 134);
    // Small push is not enough for a stick
    st.values[key(PAGE_GENERIC, U_X)] = 170;
    CHECK(!detect(DetectMode::Stick, d, b, st, used).found);

    // Noisy axis raises its own threshold
    std::vector<InputState> noisy;
    for (int i = 0; i < 10; ++i) { InputState n = restState(d); n.values[key(PAGE_GENERIC, U_Z)] = 100 + (i % 2) * 40; noisy.push_back(n); }
    Baseline nb = computeBaseline(d, noisy);
    CHECK_EQ(axisThreshold(*d.findValue(PAGE_GENERIC, U_Z), nb), 160);

    // Button held while resting is ignored ("stuck")
    std::vector<InputState> stuck(3, restState(d));
    stuck[1].pressed.insert(key(PAGE_BUTTON, 2));
    Baseline sb = computeBaseline(d, stuck);
    InputState sp = restState(d); sp.pressed.insert(key(PAGE_BUTTON, 2));
    CHECK(!detect(DetectMode::Button, d, sb, sp, {}).found);
    CHECK(isAtRest(d, sb, sp));
}

int main() {
    testDecode();
    testHat();
    testStickTrigger();
    testDefaults();
    testEvaluate();
    testConfigRoundTrip();
    testCalibration();
    printf("%d comprobaciones OK, %d fallos\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
