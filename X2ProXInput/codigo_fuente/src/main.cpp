// X2ProXInput: GameSir X2 Pro (USB HID 3537:0101) -> virtual Xbox 360 pad via ViGEmBus.
#include <windows.h>
#include <shlobj.h>
#include <conio.h>
#include <algorithm>
#include <cstdarg>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#include "hid_win.h"
#include "mapping.h"
#include "ViGEm/Client.h"
#include "svcutil.h"

using namespace x2p;

static const char* kVersion = "1.1.0";
static const wchar_t* kSvcName = L"X2ProXInput";
static volatile LONG g_stop = 0;
static bool g_noPause = false;
static bool g_service = false;  // running under the Service Control Manager: output goes to the log file

// ------------------------------------------------------------------ log (service mode)
static const long long kLogCap = 1024 * 1024;
static std::wstring envDir(const wchar_t* var, const wchar_t* fallback) {
    wchar_t b[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(var, b, MAX_PATH);
    return (n && n < MAX_PATH) ? std::wstring(b, n) : std::wstring(fallback);
}
static std::wstring logDir() {  // C:\ProgramData\X2ProXInput, same for the service (SYSTEM) and the user
    wchar_t b[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_COMMON_APPDATA, nullptr, 0, b))) return std::wstring(b) + L"\\X2ProXInput";
    return envDir(L"ProgramData", L"C:\\ProgramData") + L"\\X2ProXInput";
}
static std::wstring logPath() { return logDir() + L"\\X2ProXInput.log"; }
static void logWrite(const std::string& chunk) {
    static std::string pending;
    std::vector<std::string> lines = splitLogLines(pending, chunk);
    if (lines.empty()) return;
    CreateDirectoryW(logDir().c_str(), nullptr);
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(logPath().c_str(), GetFileExInfoStandard, &fa) &&
        needsRotation((long long)(((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow), kLogCap))
        MoveFileExW(logPath().c_str(), (logPath() + L".old").c_str(), MOVEFILE_REPLACE_EXISTING);
    FILE* f = _wfopen(logPath().c_str(), L"ab");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    for (auto& l : lines)
        fprintf(f, "%04u-%02u-%02u %02u:%02u:%02u  %s\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, l.c_str());
    fclose(f);
}

// ------------------------------------------------------------------ console
static void outRaw(const std::string& utf8) {
    if (g_service) { logWrite(utf8); return; }
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode, n;
    if (GetConsoleMode(h, &mode)) {
        int wn = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), int(utf8.size()), nullptr, 0);
        std::wstring w(size_t(wn), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), int(utf8.size()), &w[0], wn);
        WriteConsoleW(h, w.c_str(), DWORD(w.size()), &n, nullptr);
    } else {
        WriteFile(h, utf8.data(), DWORD(utf8.size()), &n, nullptr);
    }
}
static void say(const char* fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    outRaw(buf);
}
static bool ownConsole() {
    DWORD ids[4];
    return GetConsoleProcessList(ids, 4) == 1;  // launched by double-click
}
static void pauseIfNeeded(bool force) {
    if (g_noPause) return;
    if (!force && !ownConsole()) return;
    say("\nPulsa una tecla para cerrar esta ventana...");
    while (_kbhit()) _getch();
    _getch();
}
static int pollKey() {  // -1 = none
    if (!_kbhit()) return -1;
    int c = _getch();
    if (c == 0 || c == 0xE0) { _getch(); return -1; }
    return c;
}
static volatile LONG g_resumeService = 0;  // the service was paused for calibration: restart it on any exit
static void startServiceNoWait();
static BOOL WINAPI ctrlHandler(DWORD type) {
    InterlockedExchange(&g_stop, 1);
    bool closing = type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT;
    if (closing && InterlockedExchange(&g_resumeService, 0)) startServiceNoWait();  // window closed with the X
    if (type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT) Sleep(1500);  // let cleanup run
    return TRUE;
}
static bool stopping() { return InterlockedCompareExchange(&g_stop, 0, 0) != 0; }

// ------------------------------------------------------------------ files
static std::wstring exeDir() {
    wchar_t p[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH * 2);
    return dirOf(std::wstring(p, n));
}
static std::wstring exePath() {
    wchar_t p[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH * 2);
    return std::wstring(p, n);
}
static std::wstring installDir() { return envDir(L"ProgramFiles", L"C:\\Program Files") + L"\\X2ProXInput"; }
static unsigned long long fileStamp(const std::wstring& path) {  // 0 = missing
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return 0;
    unsigned long long t = (unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32 | fa.ftLastWriteTime.dwLowDateTime;
    return (t ^ ((unsigned long long)fa.nFileSizeLow << 1)) | 1;
}
static std::wstring configPath() { return exeDir() + L"\\X2ProXInput.ini"; }
static std::string narrow(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}
static bool readFile(const std::wstring& path, std::string& out) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char buf[4096];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}
static bool writeFile(const std::wstring& path, const std::string& data) {
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    return fclose(f) == 0 && ok;
}

// Config: defaults from the descriptor, overridden by X2ProXInput.ini if present.
static Config loadConfig(const DeviceDesc& d, bool verbose) {
    Config c = defaultConfig(d);
    std::string txt;
    if (readFile(configPath(), txt)) {
        std::vector<std::string> warns;
        Config fileCfg = c;
        if (parseConfig(txt, fileCfg, &warns)) {
            c = fileCfg;
            if (verbose) say("Usando tu calibración guardada (X2ProXInput.ini).\n");
        } else if (verbose) {
            say("AVISO: X2ProXInput.ini no tiene nada válido; uso el mapeo por defecto.\n");
        }
        if (verbose)
            for (auto& w : warns) say("  AVISO en X2ProXInput.ini, %s (se ignora)\n", w.c_str());
    } else if (verbose) {
        say("Usando el mapeo por defecto (si algún botón no cuadra, usa CALIBRAR.bat).\n");
    }
    return c;
}
static Config peekVidPid() {  // only vid/pid matter before the device is open
    Config c;
    std::string txt;
    if (readFile(configPath(), txt)) parseConfig(txt, c, nullptr);
    return c;
}

// ------------------------------------------------------------------ device helpers
static bool findGamepad(uint16_t vid, uint16_t pid, HidInfo& out) {
    for (auto& i : enumerateHid(vid))
        if (i.pid == pid && i.isGamepad()) { out = i; return true; }
    return false;
}
static void sayLocked(DWORD err) {
    say("\nERROR: Windows no deja leer el mando (código %lu).\n"
        "  Otro programa lo tiene bloqueado en exclusiva (por ejemplo Steam, DS4Windows, reWASD,\n"
        "  PadForge, x360ce u otra copia de este programa). Ciérralo y vuelve a probar.\n"
        "  Si usas HidHide, añade X2ProXInput.exe a su lista de aplicaciones permitidas.\n"
        "  Sigo reintentando cada pocos segundos...\n", (unsigned long)err);
}
// Waits for the controller and opens it. Returns false if the user stopped.
static bool waitAndOpen(HidDevice& dev, uint16_t vid, uint16_t pid, bool allowEsc) {
    bool toldWaiting = false, toldLocked = false;
    while (!stopping()) {
        HidInfo info;
        if (findGamepad(vid, pid, info)) {
            DWORD err = 0;
            OpenStatus st = dev.open(info.path, err);
            if (st == OpenStatus::Ok) {
                say("Mando encontrado: %s (VID %04X, PID %04X).\n",
                    info.product.empty() ? "GameSir X2 Pro" : narrow(info.product).c_str(), vid, pid);
                return true;
            }
            if (!toldLocked) {
                if (st == OpenStatus::Locked) sayLocked(err);
                else say("\nERROR: no se pudo abrir el mando (código %lu). Reintentando...\n", (unsigned long)err);
                toldLocked = true;
            }
        } else if (!toldWaiting) {
            say("Esperando al mando... Conecta el GameSir X2 Pro al portátil por su conector USB-C.\n");
            if (allowEsc) say("(ESC para cancelar)\n");
            toldWaiting = true;
        }
        for (int i = 0; i < 10 && !stopping(); ++i) {
            if (allowEsc && pollKey() == 27) return false;
            Sleep(100);
        }
    }
    return false;
}

static std::string describeReport(const XReport& r) {
    static const struct { uint16_t bit; const char* n; } names[] = {
        {XB_A, "A"}, {XB_B, "B"}, {XB_X, "X"}, {XB_Y, "Y"}, {XB_LB, "LB"}, {XB_RB, "RB"}, {XB_BACK, "View"},
        {XB_START, "Menu"}, {XB_GUIDE, "Guide"}, {XB_LTHUMB, "L3"}, {XB_RTHUMB, "R3"}, {XB_DPAD_UP, "Arriba"},
        {XB_DPAD_DOWN, "Abajo"}, {XB_DPAD_LEFT, "Izq"}, {XB_DPAD_RIGHT, "Der"}};
    std::string b;
    for (auto& n : names)
        if (r.buttons & n.bit) { if (!b.empty()) b += ' '; b += n.n; }
    if (b.empty()) b = "-";
    char buf[200];
    snprintf(buf, sizeof buf, "LT%3u RT%3u  Izq(%+6d,%+6d) Der(%+6d,%+6d)  Botones: %s", r.lt, r.rt, r.lx, r.ly, r.rx, r.ry,
             b.c_str());
    std::string s = buf;
    if (s.size() < 110) s.append(110 - s.size(), ' ');
    else s.resize(110);
    return s;
}

static std::string bindingText(const Binding& b) {
    char buf[96];
    switch (b.kind) {
        case Kind::None: return "(sin asignar)";
        case Kind::Button: snprintf(buf, sizeof buf, "botón HID %u", b.usage); break;
        case Kind::Hat: {
            static const char* d[] = {"arriba", "arriba-der", "derecha", "abajo-der", "abajo", "abajo-izq", "izquierda", "arriba-izq"};
            snprintf(buf, sizeof buf, "cruceta (hat) %s", d[b.dir8 & 7]);
            break;
        }
        case Kind::Axis: snprintf(buf, sizeof buf, "eje 0x%02X:0x%02X%s", b.page, b.usage, b.invert ? " (invertido)" : ""); break;
    }
    return buf;
}

// ------------------------------------------------------------------ ViGEm
static const char* vigemErrorText(VIGEM_ERROR e) {
    switch (e) {
        case VIGEM_ERROR_BUS_NOT_FOUND: return "no está instalado el driver ViGEmBus";
        case VIGEM_ERROR_BUS_VERSION_MISMATCH: return "la versión de ViGEmBus no es compatible (instala la 1.22.0)";
        case VIGEM_ERROR_BUS_ACCESS_FAILED: return "no se pudo acceder a ViGEmBus";
        case VIGEM_ERROR_NO_FREE_SLOT: return "no quedan huecos libres para mandos virtuales";
        default: return "error desconocido de ViGEmBus";
    }
}
static void sayNoVigem(VIGEM_ERROR e) {
    say("\nERROR: %s (código 0x%08X).\n\n"
        "Solución (solo una vez):\n"
        "  1. Descarga e instala ViGEmBus 1.22.0 (gratuito, oficial de Nefarius):\n"
        "     https://github.com/nefarius/ViGEmBus/releases/download/v1.22.0/ViGEmBus_1.22.0_x64_x86_arm64.exe\n"
        "  2. Reinicia el portátil.\n"
        "  3. Vuelve a abrir X2ProXInput.exe.\n", vigemErrorText(e), unsigned(e));
}

// ------------------------------------------------------------------ service helpers
// 0 = not installed, otherwise SERVICE_STOPPED / SERVICE_RUNNING / ... (needs no admin rights).
static DWORD serviceState() {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return 0;
    DWORD st = 0;
    SC_HANDLE s = OpenServiceW(scm, kSvcName, SERVICE_QUERY_STATUS);
    if (s) {
        SERVICE_STATUS ss{};
        st = QueryServiceStatus(s, &ss) ? ss.dwCurrentState : SERVICE_STOPPED;
        CloseServiceHandle(s);
    } else if (GetLastError() == ERROR_ACCESS_DENIED) {
        st = SERVICE_STOPPED;  // exists but unreadable
    }
    CloseServiceHandle(scm);
    return st;
}
static bool isElevated() {
    HANDLE tok;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    TOKEN_ELEVATION e{};
    DWORD n = 0;
    bool ok = GetTokenInformation(tok, TokenElevation, &e, sizeof e, &n) && e.TokenIsElevated;
    CloseHandle(tok);
    return ok;
}
static bool waitServiceState(SC_HANDLE s, DWORD want, DWORD ms) {
    DWORD t0 = GetTickCount();
    SERVICE_STATUS ss{};
    while (QueryServiceStatus(s, &ss)) {
        if (ss.dwCurrentState == want) return true;
        if (GetTickCount() - t0 > ms) return false;
        Sleep(200);
    }
    return false;
}
// Stops (start=false) or starts the installed service. Requires admin rights.
static bool controlService(bool start) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return false;
    SC_HANDLE s = OpenServiceW(scm, kSvcName, SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS);
    bool ok = false;
    if (s) {
        SERVICE_STATUS ss{};
        if (start) {
            ok = (StartServiceW(s, 0, nullptr) || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING) &&
                 waitServiceState(s, SERVICE_RUNNING, 10000);
        } else {
            ControlService(s, SERVICE_CONTROL_STOP, &ss);
            ok = waitServiceState(s, SERVICE_STOPPED, 15000);
        }
        CloseServiceHandle(s);
    }
    CloseServiceHandle(scm);
    return ok;
}
static void startServiceNoWait() {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return;
    SC_HANDLE s = OpenServiceW(scm, kSvcName, SERVICE_START);
    if (s) { StartServiceW(s, 0, nullptr); CloseServiceHandle(s); }
    CloseServiceHandle(scm);
}
// Sleeps up to ms, returning early when asked to stop.
static void sleepUnlessStopping(DWORD ms) {
    for (DWORD t = 0; t < ms && !stopping(); t += 100) Sleep(100);
}

// ------------------------------------------------------------------ RUN (default)
static VIGEM_ERROR g_lastVigemError = VIGEM_ERROR_NONE;
static int runBridge(bool service) {
    if (!service) {
        if (serviceState() == SERVICE_RUNNING) {
            say("El servicio X2ProXInput ya está funcionando en segundo plano: el mando ya va como\n"
                "mando de Xbox y NO hace falta abrir esta ventana. (Para quitarlo: DESINSTALAR_SERVICIO.bat)\n");
            return 3;
        }
        HANDLE mtx = CreateMutexW(nullptr, FALSE, L"Global\\X2ProXInput_bridge");
        if ((mtx && GetLastError() == ERROR_ALREADY_EXISTS) || (!mtx && GetLastError() == ERROR_ACCESS_DENIED)) {
            say("X2ProXInput ya se está ejecutando (en otra ventana o como servicio). Usa ese (o ciérralo antes).\n");
            return 3;
        }
        say("=== X2ProXInput %s: GameSir X2 Pro -> mando Xbox 360 virtual ===\n"
            "Deja esta ventana abierta mientras juegas (puedes minimizarla). Para salir, ciérrala o pulsa Ctrl+C.\n"
            "Consejo: con INSTALAR_SERVICIO.bat funciona solo al encender el PC, sin esta ventana.\n"
            "Nota: la vibración no está soportada.\n\n", kVersion);
    }

    PVIGEM_CLIENT client = vigem_alloc();
    if (!client) { say("ERROR: sin memoria.\n"); return 2; }
    VIGEM_ERROR ve = vigem_connect(client);
    if (!VIGEM_SUCCESS(ve)) {
        if (!service || ve != g_lastVigemError) {  // the service retries: log each problem once
            sayNoVigem(ve);
            if (service) say("(El servicio lo reintentará solo cada 15 segundos.)\n");
        }
        g_lastVigemError = ve;
        vigem_free(client);
        return 2;
    }
    if (service && g_lastVigemError != VIGEM_ERROR_NONE) say("ViGEmBus disponible.\n");
    g_lastVigemError = VIGEM_ERROR_NONE;

    Config vp = peekVidPid();
    HidDevice dev;
    std::vector<uint8_t> rep;
    int rc = 0;
    while (!stopping()) {
        if (!waitAndOpen(dev, vp.vid, vp.pid, false)) break;
        Config cfg = loadConfig(dev.desc(), true);
        unsigned long long cfgStamp = fileStamp(configPath());
        DWORD lastCfgCheck = GetTickCount();

        PVIGEM_TARGET pad = vigem_target_x360_alloc();
        ve = vigem_target_add(client, pad);
        if (!VIGEM_SUCCESS(ve)) {
            say("\nERROR: no se pudo crear el mando Xbox virtual: %s (0x%08X).\n", vigemErrorText(ve), unsigned(ve));
            vigem_target_free(pad);
            rc = 2;
            break;
        }
        ULONG idx = 0;
        if (VIGEM_SUCCESS(vigem_target_x360_get_user_index(client, pad, &idx)))
            say("¡Listo! Mando Xbox virtual activo (jugador %lu). Ya puedes abrir el juego.\n", idx + 1);
        else
            say("¡Listo! Mando Xbox virtual activo. Ya puedes abrir el juego.\n");
        if (!service) say("(Abajo verás lo que recibe el juego; si algo no cuadra, cierra y usa CALIBRAR.bat)\n");

        InputState state;
        XReport last, cur;
        XUSB_REPORT xr;
        XUSB_REPORT_INIT(&xr);
        vigem_target_x360_update(client, pad, xr);
        DWORD lastPrint = 0;
        bool dirty = true, busError = false;
        while (!stopping()) {
            int r = dev.read(rep, 100);
            if (r < 0) break;  // unplugged
            if (r > 0) {
                dev.parse(rep, state);
                cur = evaluate(cfg, dev.desc(), state);
                if (cur != last) {
                    xr.wButtons = cur.buttons; xr.bLeftTrigger = cur.lt; xr.bRightTrigger = cur.rt;
                    xr.sThumbLX = cur.lx; xr.sThumbLY = cur.ly; xr.sThumbRX = cur.rx; xr.sThumbRY = cur.ry;
                    VIGEM_ERROR ue = vigem_target_x360_update(client, pad, xr);
                    if (!VIGEM_SUCCESS(ue)) {
                        say("\nERROR: ViGEmBus dejó de responder (0x%08X). Reinicia el portátil y vuelve a probar.\n", unsigned(ue));
                        busError = true;
                        break;
                    }
                    last = cur;
                    dirty = true;
                }
            }
            DWORD now = GetTickCount();
            if (service && now - lastCfgCheck > 1000) {  // pick up a new calibration without restarting
                lastCfgCheck = now;
                unsigned long long st = fileStamp(configPath());
                if (st != cfgStamp) {
                    cfgStamp = st;
                    say("Ha cambiado X2ProXInput.ini: recargo el mapeo.\n");
                    cfg = loadConfig(dev.desc(), true);
                    last = XReport();
                    XUSB_REPORT_INIT(&xr);
                    vigem_target_x360_update(client, pad, xr);
                }
            }
            if (!service && dirty && now - lastPrint > 120) {
                say("\r%s", describeReport(last).c_str());
                lastPrint = now;
                dirty = false;
            }
        }
        // Release everything before the virtual pad goes away.
        XUSB_REPORT_INIT(&xr);
        vigem_target_x360_update(client, pad, xr);
        vigem_target_remove(client, pad);
        vigem_target_free(pad);
        dev.close();
        if (busError) { rc = 2; break; }
        if (!stopping()) say(service ? "Mando desconectado: he soltado todos los botones.\n" : "\n\nMando desconectado: he soltado todos los botones. Vuelve a conectarlo cuando quieras.\n");
    }
    vigem_disconnect(client);
    vigem_free(client);
    say("\nCerrado.\n");
    return rc;
}

// ------------------------------------------------------------------ CALIBRATE
struct Step { int target; DetectMode mode; const char* prompt; };

// Pumps reports for `ms` milliseconds into `state`. Returns false if the device was lost.
static bool pump(HidDevice& dev, InputState& state, DWORD ms) {
    std::vector<uint8_t> rep;
    DWORD start = GetTickCount();
    do {
        int r = dev.read(rep, 10);
        if (r < 0) return false;
        if (r > 0) dev.parse(rep, state);
    } while (GetTickCount() - start < ms);
    return true;
}

static int runCalibrate() {
    say("=== Calibración guiada de X2ProXInput ===\n"
        "Te iré pidiendo que pulses cada botón. Hazlo de uno en uno y suelta después.\n"
        "Si tu mando NO tiene ese control, pulsa ESPACIO en el teclado para saltarlo. ESC cancela.\n\n");
    Config vp = peekVidPid();
    HidDevice dev;
    if (!waitAndOpen(dev, vp.vid, vp.pid, true)) { say("Cancelado.\n"); return 1; }
    const DeviceDesc& d = dev.desc();
    InputState state;
    auto lost = [&]() { say("\nERROR: se ha desconectado el mando. Vuelve a empezar la calibración.\n"); return 4; };

    say("\nDeja el mando quieto, sin tocar nada (2 segundos)...\n");
    if (!pump(dev, state, 400)) return lost();
    std::vector<InputState> samples;
    for (int i = 0; i < 40; ++i) {
        if (!pump(dev, state, 40)) return lost();
        samples.push_back(state);
    }
    Baseline base = computeBaseline(d, samples);
    if (!base.stuckButtons.empty()) say("(Ignoro %u botón/es que ya estaban pulsados en reposo)\n", unsigned(base.stuckButtons.size()));

    const Step steps[] = {
        {T_A, DetectMode::Button, "Pulsa el botón A (el de abajo de los 4 botones de la derecha)"},
        {T_B, DetectMode::Button, "Pulsa el botón B (el de la derecha)"},
        {T_X, DetectMode::Button, "Pulsa el botón X (el de la izquierda)"},
        {T_Y, DetectMode::Button, "Pulsa el botón Y (el de arriba)"},
        {T_LB, DetectMode::Button, "Pulsa el botón superior izquierdo LB (el de encima del gatillo)"},
        {T_RB, DetectMode::Button, "Pulsa el botón superior derecho RB"},
        {T_BACK, DetectMode::Button, "Pulsa el botón View / Select (pequeño, a la izquierda)"},
        {T_START, DetectMode::Button, "Pulsa el botón Menu / Start (pequeño, a la derecha)"},
        {T_GUIDE, DetectMode::Button, "Pulsa el botón Home / Xbox (si no hace nada, pulsa ESPACIO)"},
        {T_L3, DetectMode::Button, "Hunde el stick IZQUIERDO como si fuera un botón (L3)"},
        {T_R3, DetectMode::Button, "Hunde el stick DERECHO como si fuera un botón (R3)"},
        {T_DUP, DetectMode::Button, "Pulsa la cruceta hacia ARRIBA"},
        {T_DDOWN, DetectMode::Button, "Pulsa la cruceta hacia ABAJO"},
        {T_DLEFT, DetectMode::Button, "Pulsa la cruceta hacia la IZQUIERDA"},
        {T_DRIGHT, DetectMode::Button, "Pulsa la cruceta hacia la DERECHA"},
        {T_LT, DetectMode::Trigger, "Aprieta A FONDO el gatillo IZQUIERDO (LT) y suéltalo"},
        {T_RT, DetectMode::Trigger, "Aprieta A FONDO el gatillo DERECHO (RT) y suéltalo"},
        {T_LX, DetectMode::Stick, "Mueve el stick IZQUIERDO a tope hacia la DERECHA y suéltalo"},
        {T_LY, DetectMode::Stick, "Mueve el stick IZQUIERDO a tope hacia ARRIBA y suéltalo"},
        {T_RX, DetectMode::Stick, "Mueve el stick DERECHO a tope hacia la DERECHA y suéltalo"},
        {T_RY, DetectMode::Stick, "Mueve el stick DERECHO a tope hacia ARRIBA y suéltalo"},
    };

    Config cfg = defaultConfig(d);
    std::string txt;
    if (readFile(configPath(), txt)) parseConfig(txt, cfg, nullptr);  // keep vid/pid/deadzones
    std::set<uint64_t> used;
    const int total = int(sizeof(steps) / sizeof(steps[0]));

    for (int si = 0; si < total; ++si) {
        const Step& st = steps[si];
        // Wait until everything is released.
        DWORD t0 = GetTickCount();
        bool warned = false;
        for (;;) {
            if (!pump(dev, state, 30)) return lost();
            if (isAtRest(d, base, state)) break;
            if (!warned && GetTickCount() - t0 > 1500) { say("  (Suelta todos los botones y sticks...)\n"); warned = true; }
            int k = pollKey();
            if (k == 27) { say("Cancelado. No se ha guardado nada.\n"); return 1; }
        }
        say("[%d/%d] %s...\n", si + 1, total, st.prompt);
        Detection best;
        bool skipped = false;
        for (;;) {
            int k = pollKey();
            if (k == 27) { say("Cancelado. No se ha guardado nada.\n"); return 1; }
            if (k == ' ' || k == 's' || k == 'S') { skipped = true; break; }
            if (!pump(dev, state, 15)) return lost();
            Detection det = detect(st.mode, d, base, state, used);
            if (!det.found) continue;
            best = det;
            if (st.mode == DetectMode::Button) {
                // Require it to still be there a moment later (filters glitches).
                if (!pump(dev, state, 40)) return lost();
                Detection again = detect(st.mode, d, base, state, used);
                if (!again.found || usedKey(again.binding) != usedKey(det.binding)) continue;
                break;
            }
            // Trigger / stick: keep watching while held to catch the peak and an axis that lags the digital button.
            std::set<uint32_t> extras;
            if (det.extraKey) extras.insert(det.extraKey);
            DWORD h0 = GetTickCount();
            while (GetTickCount() - h0 < 700) {
                if (!pump(dev, state, 15)) return lost();
                Detection d2 = detect(st.mode, d, base, state, used);
                if (!d2.found) continue;
                if (d2.extraKey) extras.insert(d2.extraKey);
                bool better = (d2.binding.kind == Kind::Axis && best.binding.kind != Kind::Axis) ||
                              (d2.binding.kind == best.binding.kind && d2.sourceKey == best.sourceKey &&
                               std::abs(d2.deviation) > std::abs(best.deviation));
                if (better) best = d2;
            }
            if (best.binding.kind == Kind::Axis && best.sourceKey) {
                // Any button that fired together with the trigger axis is its digital twin: reserve it.
                for (uint32_t e : extras) used.insert(e);
            } else if (best.binding.kind == Kind::Button) {
                for (uint32_t e : extras) if (e != best.sourceKey) used.insert(e);
            }
            break;
        }
        if (skipped) {
            cfg.b[st.target] = Binding();
            say("  -> saltado (sin asignar)\n");
            continue;
        }
        if (best.binding.kind == Kind::Axis && targetIsTrigger(st.target)) {
            // Push "full" slightly towards rest so a full press reliably reaches 255.
            int32_t travel = best.binding.hi - best.binding.center;
            best.binding.hi = best.binding.center + travel * 95 / 100;
        }
        cfg.b[st.target] = best.binding;
        used.insert(usedKey(best.binding));
        if (best.binding.kind == Kind::Axis) used.insert(best.sourceKey);
        say("  -> OK: %s\n", bindingText(best.binding).c_str());
    }

    // Stick range: circles.
    bool anyStick = false;
    for (int t : {T_LX, T_LY, T_RX, T_RY}) anyStick |= cfg.b[t].kind == Kind::Axis;
    if (anyStick) {
        say("\nAhora gira los DOS sticks en círculos grandes, tocando el borde, durante 5 segundos...\n");
        std::map<uint32_t, std::pair<int32_t, int32_t>> mm;
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 5000) {
            if (!pump(dev, state, 15)) return lost();
            for (int t : {T_LX, T_LY, T_RX, T_RY}) {
                const Binding& b = cfg.b[t];
                int32_t v;
                if (b.kind != Kind::Axis || !state.get(b.page, b.usage, v)) continue;
                auto it = mm.find(key(b.page, b.usage));
                if (it == mm.end()) mm[key(b.page, b.usage)] = {v, v};
                else { it->second.first = std::min(it->second.first, v); it->second.second = std::max(it->second.second, v); }
            }
        }
        for (int t : {T_LX, T_LY, T_RX, T_RY}) {
            Binding& b = cfg.b[t];
            if (b.kind != Kind::Axis) continue;
            auto it = mm.find(key(b.page, b.usage));
            if (it == mm.end()) continue;
            int32_t mn = it->second.first, mx = it->second.second;
            // Only trust the observed range if the user really reached at least half of each side.
            if (mx - b.center >= (b.hi - b.center) / 2) b.hi = b.center + (mx - b.center) * 96 / 100;
            if (b.center - mn >= (b.center - b.lo) / 2) b.lo = b.center - (b.center - mn) * 96 / 100;
        }
        say("  -> OK\n");
    }

    // Live test before saving.
    say("\nPRUEBA: pulsa botones y mueve sticks; abajo ves lo que recibiría el juego.\n"
        "Pulsa ENTER en el teclado para GUARDAR, o ESC para salir sin guardar.\n");
    XReport last;
    bool first = true;
    for (;;) {
        int k = pollKey();
        if (k == 27) { say("\nNo se ha guardado nada.\n"); return 1; }
        if (k == '\r' || k == '\n') break;
        if (!pump(dev, state, 30)) return lost();
        XReport r = evaluate(cfg, d, state);
        if (first || r != last) { say("\r%s", describeReport(r).c_str()); last = r; first = false; }
    }
    std::string data = serializeConfig(cfg);
    if (!writeFile(configPath(), data)) {
        say("\nERROR: no pude guardar %s.\nMueve la carpeta del programa a Documentos o al Escritorio y repite.\n",
            narrow(configPath()).c_str());
        return 5;
    }
    say("\n\nGuardado en X2ProXInput.ini. Ahora abre X2ProXInput.exe (o ciérralo y ábrelo de nuevo si ya estaba abierto).\n");
    return 0;
}

// ------------------------------------------------------------------ DIAGNOSE
static std::string windowsVersion() {
    typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOW*);
    OSVERSIONINFOW v{};
    v.dwOSVersionInfoSize = sizeof(v);
    auto fn = (RtlGetVersionFn)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    char buf[96];
    if (fn && fn(&v) == 0) snprintf(buf, sizeof buf, "Windows %lu.%lu build %lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    else snprintf(buf, sizeof buf, "desconocida");
    return buf;
}
static std::string hexBytes(const std::vector<uint8_t>& b) {
    std::string s;
    char t[4];
    for (uint8_t x : b) { snprintf(t, sizeof t, "%02X ", x); s += t; }
    return s;
}

static int runDiagnose() {
    std::wstring outPath = exeDir() + L"\\X2ProXInput_diagnostico.txt";
    std::string o;
    char line[1024];
    time_t now = time(nullptr);
    char ts[64];
    strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&now));
    say("=== Diagnóstico de X2ProXInput ===\n");
    snprintf(line, sizeof line, "X2ProXInput %s - diagnóstico %s\n%s\n", kVersion, ts, windowsVersion().c_str());
    o += line;

    PVIGEM_CLIENT client = vigem_alloc();
    VIGEM_ERROR ve = client ? vigem_connect(client) : VIGEM_ERROR_BUS_NOT_FOUND;
    snprintf(line, sizeof line, "ViGEmBus: %s (0x%08X)\n\n", VIGEM_SUCCESS(ve) ? "OK" : vigemErrorText(ve), unsigned(ve));
    o += line;
    if (client) { if (VIGEM_SUCCESS(ve)) vigem_disconnect(client); vigem_free(client); }
    say("ViGEmBus: %s\n", VIGEM_SUCCESS(ve) ? "instalado" : vigemErrorText(ve));

    Config vp = peekVidPid();
    o += "== Todos los dispositivos HID presentes ==\n";
    auto all = enumerateHid(0);
    for (auto& i : all) {
        snprintf(line, sizeof line, "VID %04X PID %04X UsagePage 0x%02X Usage 0x%02X \"%s\"\n  %s\n", i.vid, i.pid, i.usagePage,
                 i.usage, narrow(i.product).c_str(), narrow(i.path).c_str());
        o += line;
    }
    snprintf(line, sizeof line, "\n== Colecciones del mando (VID %04X) ==\n", vp.vid);
    o += line;

    std::vector<std::unique_ptr<HidDevice>> devs;
    std::vector<HidInfo> infos;
    HidDevice* pad = nullptr;
    for (auto& i : all) {
        if (i.vid != vp.vid) continue;
        snprintf(line, sizeof line, "\n-- PID %04X UsagePage 0x%02X Usage 0x%02X %s\n", i.pid, i.usagePage, i.usage, narrow(i.path).c_str());
        o += line;
        auto dev = std::make_unique<HidDevice>();
        DWORD err = 0;
        OpenStatus st = dev->open(i.path, err);
        if (st != OpenStatus::Ok) {
            snprintf(line, sizeof line, "   no se pudo abrir (%s, código %lu)\n", st == OpenStatus::Locked ? "bloqueado" : "error",
                     (unsigned long)err);
            o += line;
            continue;
        }
        o += dev->describeCaps();
        if (i.pid == vp.pid && i.isGamepad() && !pad) pad = dev.get();
        devs.push_back(std::move(dev));
        infos.push_back(i);
    }
    if (devs.empty()) {
        o += "\nNo se encontró (o no se pudo abrir) ninguna colección del mando.\n";
        say("\nNo encuentro el mando (o no lo puedo abrir). Conéctalo por USB y repite.\n"
            "Aun así guardo el informe con la lista de dispositivos.\n");
    }
    if (pad) {
        Config cfg = loadConfig(pad->desc(), false);
        o += "\n== Mapeo activo ==\n" + serializeConfig(cfg);
    }

    if (!devs.empty()) {
        say("\nDurante 20 segundos: pulsa UNO A UNO todos los botones, la cruceta, los dos gatillos\n"
            "(despacio, hasta el fondo), y mueve los dos sticks en círculos. Empieza ya...\n");
        o += "\n== Reports en bruto (solo cuando cambian; t en ms) ==\n";
        std::vector<std::vector<uint8_t>> lastRep(devs.size());
        std::vector<InputState> states(devs.size());
        std::vector<uint8_t> rep;
        int lines = 0;
        DWORD t0 = GetTickCount(), lastSec = 0;
        while (GetTickCount() - t0 < 20000 && !stopping() && lines < 1500) {
            DWORD el = GetTickCount() - t0;
            if (el / 1000 != lastSec) { lastSec = el / 1000; say("\r  quedan %2lu s ", (unsigned long)(20 - lastSec)); }
            for (size_t k = 0; k < devs.size(); ++k) {
                int r = devs[k]->read(rep, devs.size() > 1 ? 2 : 10);
                if (r <= 0 || rep == lastRep[k]) continue;
                lastRep[k] = rep;
                snprintf(line, sizeof line, "t=%5lu col%zu(UP %02X U %02X) len=%zu: ", (unsigned long)el, k, infos[k].usagePage,
                         infos[k].usage, rep.size());
                o += line + hexBytes(rep) + "\n";
                if (devs[k].get() == pad) {
                    devs[k]->parse(rep, states[k]);
                    std::string dec = "      ->";
                    for (uint32_t b : states[k].pressed) { snprintf(line, sizeof line, " btn%02X:%u", b >> 16, b & 0xFFFF); dec += line; }
                    for (auto& v : states[k].values) { snprintf(line, sizeof line, " %02X:%02X=%ld", v.first >> 16, v.first & 0xFFFF, (long)v.second); dec += line; }
                    Config cfg = loadConfig(pad->desc(), false);
                    o += dec + "\n      xbox: " + describeReport(evaluate(cfg, pad->desc(), states[k])) + "\n";
                }
                ++lines;
            }
        }
        if (lines == 0) o += "(no llegó ningún report: ¿se pulsó algo?)\n";
        say("\n");
    }
    if (!writeFile(outPath, o)) {
        say("ERROR: no pude escribir %s\n", narrow(outPath).c_str());
        return 5;
    }
    say("\nInforme guardado en:\n  %s\nEnvía ese archivo para ajustar el mapeo.\n", narrow(outPath).c_str());
    return 0;
}

// ------------------------------------------------------------------ SERVICE (runs under the SCM)
static SERVICE_STATUS_HANDLE g_svcHandle = nullptr;
static SERVICE_STATUS g_svcStatus{};

static void reportSvc(DWORD state, DWORD exitCode = NO_ERROR, DWORD waitHint = 0) {
    static DWORD checkPoint = 1;
    g_svcStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_svcStatus.dwCurrentState = state;
    g_svcStatus.dwWin32ExitCode = exitCode;
    g_svcStatus.dwWaitHint = waitHint;
    g_svcStatus.dwControlsAccepted = (state == SERVICE_RUNNING) ? (SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN) : 0;
    g_svcStatus.dwCheckPoint = (state == SERVICE_RUNNING || state == SERVICE_STOPPED) ? 0 : checkPoint++;
    if (g_svcHandle) SetServiceStatus(g_svcHandle, &g_svcStatus);
}
static DWORD WINAPI svcCtrlHandler(DWORD ctrl, DWORD, LPVOID, LPVOID) {
    switch (ctrl) {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            reportSvc(SERVICE_STOP_PENDING, NO_ERROR, 5000);
            InterlockedExchange(&g_stop, 1);  // the bridge loop notices within ~100 ms and releases everything
            return NO_ERROR;
        case SERVICE_CONTROL_INTERROGATE: return NO_ERROR;
        default: return ERROR_CALL_NOT_IMPLEMENTED;
    }
}
static void WINAPI svcMain(DWORD, LPWSTR*) {
    g_svcHandle = RegisterServiceCtrlHandlerExW(kSvcName, svcCtrlHandler, nullptr);
    if (!g_svcHandle) return;
    reportSvc(SERVICE_START_PENDING, NO_ERROR, 3000);
    HANDLE mtx = CreateMutexW(nullptr, FALSE, L"Global\\X2ProXInput_bridge");  // lets console copies notice us
    reportSvc(SERVICE_RUNNING);
    say("=== Servicio X2ProXInput %s iniciado (%s) ===\n", kVersion, narrow(exePath()).c_str());
    while (!stopping()) {
        int rc = runBridge(true);
        if (stopping()) break;
        sleepUnlessStopping(rc == 0 ? 1000 : 15000);
    }
    say("Servicio detenido.\n");
    if (mtx) CloseHandle(mtx);
    reportSvc(SERVICE_STOPPED);
}
static int runService() {
    g_service = true;
    SERVICE_TABLE_ENTRYW table[] = {{const_cast<LPWSTR>(kSvcName), svcMain}, {nullptr, nullptr}};
    if (!StartServiceCtrlDispatcherW(table)) {
        DWORD e = GetLastError();
        g_service = false;
        if (e == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT)
            say("--servicio solo lo usa Windows. Para instalarlo, haz doble clic en INSTALAR_SERVICIO.bat.\n");
        else
            say("ERROR al arrancar como servicio (código %lu).\n", (unsigned long)e);
        return 1;
    }
    return 0;
}

// ------------------------------------------------------------------ INSTALL / UNINSTALL / STATUS
static bool needAdmin(const char* bat) {
    if (isElevated()) return true;
    say("ERROR: hacen falta permisos de administrador.\n"
        "Haz doble clic en %s (pedirá permiso a Windows) en vez de abrir el exe a mano.\n", bat);
    return false;
}
static bool vigemPresent(VIGEM_ERROR* out = nullptr) {
    PVIGEM_CLIENT c = vigem_alloc();
    VIGEM_ERROR ve = c ? vigem_connect(c) : VIGEM_ERROR_BUS_NOT_FOUND;
    if (c) { if (VIGEM_SUCCESS(ve)) vigem_disconnect(c); vigem_free(c); }
    if (out) *out = ve;
    return VIGEM_SUCCESS(ve);
}
static std::string winErr(DWORD e) {
    wchar_t* msg = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0,
                   (LPWSTR)&msg, 0, nullptr);
    std::string s = msg ? narrow(msg) : "";
    if (msg) LocalFree(msg);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    char buf[32];
    snprintf(buf, sizeof buf, " (código %lu)", (unsigned long)e);
    return s + buf;
}

static int runInstall() {
    say("=== Instalar X2ProXInput como servicio de Windows ===\n");
    if (!needAdmin("INSTALAR_SERVICIO.bat")) return 6;
    const std::wstring dir = installDir(), dstExe = dir + L"\\X2ProXInput.exe";
    const bool fromInstalled = samePath(exeDir(), dir);

    // An already-installed service must be stopped so its exe can be replaced.
    if (serviceState() == SERVICE_RUNNING || serviceState() == SERVICE_START_PENDING) {
        say("Parando la versión instalada para actualizarla...\n");
        controlService(false);
    }
    if (!fromInstalled) {
        CreateDirectoryW(dir.c_str(), nullptr);
        bool copied = false;
        for (int i = 0; i < 20 && !(copied = CopyFileW(exePath().c_str(), dstExe.c_str(), FALSE)); ++i) Sleep(250);
        if (!copied) {
            say("ERROR: no pude copiar el programa a %s: %s\n", narrow(dir).c_str(), winErr(GetLastError()).c_str());
            return 7;
        }
        const std::wstring srcIni = configPath(), dstIni = dir + L"\\X2ProXInput.ini";
        if (GetFileAttributesW(srcIni.c_str()) != INVALID_FILE_ATTRIBUTES) {
            if (CopyFileW(srcIni.c_str(), dstIni.c_str(), FALSE)) say("Copiada tu calibración (X2ProXInput.ini).\n");
            else say("AVISO: no pude copiar X2ProXInput.ini: %s\n", winErr(GetLastError()).c_str());
        } else {
            DeleteFileW(dstIni.c_str());  // no calibration here: the default mapping (which works) is used
        }
        say("Programa copiado a %s\n", narrow(dir).c_str());
    }

    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
    if (!scm) { say("ERROR: no pude abrir el gestor de servicios: %s\n", winErr(GetLastError()).c_str()); return 7; }
    const std::wstring cmd = serviceCommandLine(dstExe);
    const wchar_t* display = L"GameSir X2 Pro como mando Xbox (X2ProXInput)";
    SC_HANDLE s = CreateServiceW(scm, kSvcName, display, SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
                                 SERVICE_ERROR_NORMAL, cmd.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!s && GetLastError() == ERROR_SERVICE_EXISTS) {
        s = OpenServiceW(scm, kSvcName, SERVICE_ALL_ACCESS);
        if (s) ChangeServiceConfigW(s, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, cmd.c_str(), nullptr,
                                    nullptr, nullptr, nullptr, nullptr, display);
    }
    if (!s) {
        DWORD e = GetLastError();
        CloseServiceHandle(scm);
        say("ERROR: no pude crear el servicio: %s\n", winErr(e).c_str());
        if (e == ERROR_SERVICE_MARKED_FOR_DELETE) say("Reinicia el PC y vuelve a ejecutar INSTALAR_SERVICIO.bat.\n");
        return 7;
    }
    SERVICE_DESCRIPTIONW desc{const_cast<LPWSTR>(
        L"Convierte el mando GameSir X2 Pro (USB 3537:0101) en un mando Xbox 360 virtual mediante ViGEmBus. "
        L"Registro: C:\\ProgramData\\X2ProXInput\\X2ProXInput.log")};
    ChangeServiceConfig2W(s, SERVICE_CONFIG_DESCRIPTION, &desc);
    SC_ACTION acts[3] = {{SC_ACTION_RESTART, 5000}, {SC_ACTION_RESTART, 10000}, {SC_ACTION_RESTART, 30000}};
    SERVICE_FAILURE_ACTIONSW fa{};
    fa.dwResetPeriod = 24 * 3600;
    fa.cActions = 3;
    fa.lpsaActions = acts;
    ChangeServiceConfig2W(s, SERVICE_CONFIG_FAILURE_ACTIONS, &fa);
    CloseServiceHandle(s);
    CloseServiceHandle(scm);
    say("Servicio creado: arranca solo cada vez que enciendes el PC.\n");

    if (controlService(true)) say("\n¡Listo! El servicio ya está funcionando. Ya no hace falta abrir X2ProXInput.exe:\n"
                                  "conecta el mando y juega.\n");
    else say("\nAVISO: el servicio está instalado pero no ha arrancado todavía. Reinicia el PC.\n");

    VIGEM_ERROR ve;
    if (!vigemPresent(&ve)) {
        say("\nAVISO: %s. Sin él no hay mando Xbox virtual.\n"
            "Instala ViGEmBus 1.22.0 y reinicia (el servicio lo detectará solo):\n"
            "  https://github.com/nefarius/ViGEmBus/releases/download/v1.22.0/ViGEmBus_1.22.0_x64_x86_arm64.exe\n",
            vigemErrorText(ve));
    }
    say("Para comprobarlo: ESTADO.bat. Para quitarlo: DESINSTALAR_SERVICIO.bat.\n");
    return 0;
}

static int runUninstall() {
    say("=== Desinstalar el servicio X2ProXInput ===\n");
    if (!needAdmin("DESINSTALAR_SERVICIO.bat")) return 6;
    const std::wstring dir = installDir();
    if (serviceState() == 0) {
        say("El servicio no estaba instalado.\n");
    } else {
        say("Parando el servicio (suelta el mando)...\n");
        controlService(false);
        SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        SC_HANDLE s = scm ? OpenServiceW(scm, kSvcName, DELETE) : nullptr;
        if (!s || !DeleteService(s)) {
            DWORD e = GetLastError();
            if (e != ERROR_SERVICE_MARKED_FOR_DELETE) {
                say("ERROR: no pude borrar el servicio: %s\n", winErr(e).c_str());
                if (s) CloseServiceHandle(s);
                if (scm) CloseServiceHandle(scm);
                return 7;
            }
        }
        if (s) CloseServiceHandle(s);
        if (scm) CloseServiceHandle(scm);
        say("Servicio eliminado.\n");
    }
    bool pendingReboot = false;
    for (const wchar_t* f : {L"\\X2ProXInput.exe", L"\\X2ProXInput.ini"}) {
        std::wstring p = dir + f;
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        bool ok = false;
        for (int i = 0; i < 20 && !(ok = DeleteFileW(p.c_str())); ++i) Sleep(250);
        if (!ok && MoveFileExW(p.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) pendingReboot = true;
    }
    if (!RemoveDirectoryW(dir.c_str()) && GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES)
        MoveFileExW(dir.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    for (const wchar_t* f : {L"\\X2ProXInput.log", L"\\X2ProXInput.log.old"}) DeleteFileW((logDir() + f).c_str());
    RemoveDirectoryW(logDir().c_str());
    say(pendingReboot ? "Algunos archivos se borrarán al reiniciar el PC.\n" : "Archivos borrados.\n");
    say("\nDesinstalado. (ViGEmBus sigue instalado; quítalo desde Aplicaciones de Windows si quieres.)\n"
        "La carpeta que descargaste sigue funcionando con doble clic en X2ProXInput.exe.\n");
    return 0;
}

static int runStatus() {
    say("=== Estado de X2ProXInput %s ===\n", kVersion);
    DWORD st = serviceState();
    const char* stText = st == 0 ? "NO instalado (usa INSTALAR_SERVICIO.bat)"
                       : st == SERVICE_RUNNING ? "instalado y FUNCIONANDO"
                       : st == SERVICE_STOPPED ? "instalado pero PARADO (reinicia el PC o vuelve a ejecutar INSTALAR_SERVICIO.bat)"
                       : st == SERVICE_START_PENDING ? "arrancando..."
                       : st == SERVICE_STOP_PENDING ? "parándose..." : "en otro estado";
    say("Servicio:  %s\n", stText);
    VIGEM_ERROR ve;
    say("ViGEmBus:  %s\n", vigemPresent(&ve) ? "instalado" : vigemErrorText(ve));
    Config vp = peekVidPid();
    HidInfo info;
    say("Mando:     %s\n", findGamepad(vp.vid, vp.pid, info) ? "GameSir X2 Pro conectado" : "no detectado (conéctalo por USB-C)");
    std::string txt;
    if (readFile(logPath(), txt)) say("\nÚltimas líneas del registro (%s):\n%s", narrow(logPath()).c_str(), tailLines(txt, 12).c_str());
    say("\nPrueba final: Windows + R, escribe joy.cpl y comprueba \"Controller (XBOX 360 For Windows)\".\n");
    return 0;
}

// Calibration / diagnostics need the controller to themselves: pause the service around them
// and hand a newly saved calibration to the installed copy.
static int withServicePaused(bool calibrate) {
    const DWORD st = serviceState();
    bool stopped = false;
    if (st == SERVICE_RUNNING || st == SERVICE_START_PENDING) {
        if (!isElevated()) {
            say("El servicio X2ProXInput está usando el mando. Abre %s con doble clic\n"
                "(pedirá permiso de administrador para pararlo un momento).\n", calibrate ? "CALIBRAR.bat" : "DIAGNOSTICO.bat");
            return 6;
        }
        say("Paro el servicio un momento para usar el mando...\n\n");
        stopped = controlService(false);
        if (stopped) InterlockedExchange(&g_resumeService, 1);
    }
    const unsigned long long before = fileStamp(configPath());
    int rc = calibrate ? runCalibrate() : runDiagnose();
    const std::wstring here = exeDir(), inst = installDir();
    if (st != 0 && calibrate && !samePath(here, inst)) {
        const std::wstring dst = installDir() + L"\\X2ProXInput.ini";
        if (fileStamp(configPath()) != before && fileStamp(configPath()) != 0) {
            if (isElevated() && CopyFileW(configPath().c_str(), dst.c_str(), FALSE))
                say("Calibración copiada también al servicio instalado.\n");
            else
                say("AVISO: no pude pasar la calibración al servicio. Ejecuta otra vez INSTALAR_SERVICIO.bat.\n");
        }
    }
    if (stopped && InterlockedExchange(&g_resumeService, 0)) say(controlService(true) ? "\nServicio en marcha otra vez.\n" : "\nAVISO: no pude volver a arrancar el servicio; reinicia el PC.\n");
    return rc;
}

// ------------------------------------------------------------------ main
int wmain(int argc, wchar_t** argv) {
    std::vector<std::wstring> args(argv + 1, argv + argc);
    Args a = parseArgs(args);
    g_noPause = a.noPause;
    if (a.mode == Mode::Service) return runService();  // no console handler: services get logoff events

    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCtrlHandler(ctrlHandler, TRUE);
    int rc;
    switch (a.mode) {
        case Mode::Calibrate: rc = withServicePaused(true); break;
        case Mode::Diagnose: rc = withServicePaused(false); break;
        case Mode::Install: rc = runInstall(); break;
        case Mode::Uninstall: rc = runUninstall(); break;
        case Mode::Status: rc = runStatus(); break;
        case Mode::Version: say("X2ProXInput %s\n", kVersion); return 0;
        case Mode::Help:
            say("Uso: X2ProXInput.exe [opción] [--sin-pausa]\n"
                "  sin argumentos  convierte el GameSir X2 Pro en un mando Xbox 360 virtual (ventana)\n"
                "  --calibrar      calibración guiada (guarda X2ProXInput.ini)\n"
                "  --diagnostico   crea X2ProXInput_diagnostico.txt\n"
                "  --instalar      lo instala como servicio de Windows (arranca solo; requiere administrador)\n"
                "  --desinstalar   quita el servicio (requiere administrador)\n"
                "  --estado        muestra si el servicio, ViGEmBus y el mando están bien\n");
            rc = 0;
            break;
        default: rc = runBridge(false); break;
    }
    pauseIfNeeded(false);  // only when double-clicked (own console window)
    return rc;
}
