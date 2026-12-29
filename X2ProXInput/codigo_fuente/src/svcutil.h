// Pure helpers for the service/installer side (no Windows dependencies, unit-tested).
#pragma once
#include <string>
#include <vector>

namespace x2p {

enum class Mode { Run, Calibrate, Diagnose, Service, Install, Uninstall, Status, Version, Help };

struct Args {
    Mode mode = Mode::Run;
    bool noPause = false;
};

inline Args parseArgs(const std::vector<std::wstring>& a) {
    Args r;
    for (const auto& s : a) {
        if (s == L"--calibrar" || s == L"--calibrate" || s == L"/calibrar") r.mode = Mode::Calibrate;
        else if (s == L"--diagnostico" || s == L"--diagnose" || s == L"/diagnostico") r.mode = Mode::Diagnose;
        else if (s == L"--servicio" || s == L"--service") r.mode = Mode::Service;
        else if (s == L"--instalar" || s == L"--install") r.mode = Mode::Install;
        else if (s == L"--desinstalar" || s == L"--uninstall") r.mode = Mode::Uninstall;
        else if (s == L"--estado" || s == L"--status") r.mode = Mode::Status;
        else if (s == L"--sin-pausa" || s == L"--no-pause") r.noPause = true;
        else if (s == L"--version") r.mode = Mode::Version;
        else r.mode = Mode::Help;
    }
    return r;
}

// Service command line: quoted exe path (Program Files has spaces) + service switch.
inline std::wstring serviceCommandLine(const std::wstring& exe) { return L"\"" + exe + L"\" --servicio"; }

// Directory part of a path ("C:\a\b.exe" -> "C:\a"); "." when there is none.
inline std::wstring dirOf(const std::wstring& p) {
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}

// Case-insensitive path equality, ignoring a trailing separator and '/' vs '\'.
inline bool samePath(std::wstring a, std::wstring b) {
    auto norm = [](std::wstring& s) {
        for (auto& c : s) {
            if (c == L'/') c = L'\\';
            if (c >= L'A' && c <= L'Z') c = wchar_t(c - L'A' + L'a');
        }
        while (s.size() > 3 && s.back() == L'\\') s.pop_back();
    };
    norm(a);
    norm(b);
    return a == b;
}

// Last n lines of a text (without a trailing empty line); CRLF tolerated.
inline std::string tailLines(const std::string& text, size_t n) {
    std::vector<std::string> lines;
    std::string cur;
    for (char c : text) {
        if (c == '\r') continue;
        if (c == '\n') { lines.push_back(cur); cur.clear(); }
        else cur += c;
    }
    if (!cur.empty()) lines.push_back(cur);
    std::string out;
    size_t start = lines.size() > n ? lines.size() - n : 0;
    for (size_t i = start; i < lines.size(); ++i) out += lines[i] + "\n";
    return out;
}

// Turns console-style output into log lines: drops '\r' progress rewrites, splits on '\n',
// keeps an unfinished line in `pending`. Returns the complete, non-blank lines.
inline std::vector<std::string> splitLogLines(std::string& pending, const std::string& chunk) {
    std::vector<std::string> out;
    for (char c : chunk) {
        if (c == '\r') { pending.clear(); continue; }
        if (c == '\n') {
            if (pending.find_first_not_of(" \t") != std::string::npos) out.push_back(pending);
            pending.clear();
        } else {
            pending += c;
        }
    }
    return out;
}

inline bool needsRotation(long long currentSize, long long cap) { return cap > 0 && currentSize >= cap; }

}  // namespace x2p
