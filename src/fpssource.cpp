// Fonte de FPS sem hook: titulo da janela do vodka + status do RTXMFG (frame generation).
#include "vicefps.h"
#include <cwchar>
#include <cstdlib>


namespace {

struct Find { HWND best = nullptr; long area = 0; bool exact = false; };

BOOL CALLBACK EnumProc(HWND h, LPARAM lp) {
    auto* f = reinterpret_cast<Find*>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (wcscmp(cls, L"sgaWindowClass") == 0) { f->best = h; f->exact = true; return FALSE; }  // janela do jogo no vodka
    if (wcscmp(cls, L"ViceFPSOverlay") == 0) return TRUE;
    if (GetWindowLongPtrW(h, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_LAYERED)) return TRUE;  // overlays (vise-menu, Perf HUD)
    wchar_t title[64]{};
    InternalGetWindowText(h, title, 64);
    if (wcsstr(title, L"Perf HUD") || wcsstr(title, L"Overlay")) return TRUE;
    RECT r;
    GetClientRect(h, &r);
    long a = r.right * r.bottom;
    if (a > f->area) { f->area = a; f->best = h; }
    return TRUE;
}

// Numero logo antes de `suffix` no texto (ex: "60 fps" -> 60).
bool NumberBefore(const wchar_t* text, const wchar_t* suffix, float& out) {
    const wchar_t* p = wcsstr(text, suffix);
    if (!p) return false;
    const wchar_t* e = p;
    while (e > text && e[-1] == L' ') --e;
    const wchar_t* b = e;
    while (b > text && (iswdigit(b[-1]) || b[-1] == L'.' || b[-1] == L',')) --b;
    if (b == e) return false;
    std::wstring n(b, e);
    for (auto& c : n) if (c == L',') c = L'.';
    out = (float)_wtof(n.c_str());
    return true;
}

// Le "chave": numero do JSON sem parser (o arquivo e plano e pequeno).
bool JsonNum(const std::string& j, const char* key, double& out) {
    std::string k = std::string("\"") + key + "\":";
    size_t p = j.find(k);
    if (p == std::string::npos) return false;
    out = atof(j.c_str() + p + k.size());
    return true;
}
bool JsonBool(const std::string& j, const char* key) {
    std::string k = std::string("\"") + key + "\":true";
    return j.find(k) != std::string::npos;
}

std::string ReadShared(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    std::string s;
    LARGE_INTEGER sz{};
    if (GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && sz.QuadPart < (1 << 20)) {
        s.resize((size_t)sz.QuadPart);
        DWORD rd = 0;
        ReadFile(h, s.data(), (DWORD)s.size(), &rd, nullptr);
        s.resize(rd);
    }
    CloseHandle(h);
    return s;
}

}  // namespace

HWND FindGameWindow() {
    Find f;
    EnumWindows(EnumProc, (LPARAM)&f);
    return f.best;
}

FpsSample ReadFps(HWND game) {
    FpsSample s;
    if (game) {
        wchar_t t[256]{};
        InternalGetWindowText(game, t, 256);
        s.ok = NumberBefore(t, L" fps", s.fps);
        NumberBefore(t, L" ms/frame", s.ms);
        if (s.ok && s.ms <= 0 && s.fps > 0) s.ms = 1000.0f / s.fps;
    }
    if (s.ok && s.fps > 0) FgCount::TryInstall();
    if (FgCount::Read(s.fgReal, s.fgOut)) {
        s.fg = true;
        s.ms = 1000.0f / s.fgReal;
        return s;
    }
    s.fgReal = s.fgOut = 0;
    // RTXMFG fica na raiz do vodka (pasta acima de plugins). So vale se for deste processo e recente.
    static const std::wstring path = ModuleDir() + L"\\..\\RTXMFG-Universal.status.json";
    std::string j = ReadShared(path);
    double pid = 0, real = 0, out = 0, age = 1e9;
    if (!j.empty() && JsonNum(j, "pid", pid) && (DWORD)pid == GetCurrentProcessId() &&
        JsonBool(j, "appliedFrameGenerationOn") && JsonNum(j, "realFpsMilli", real) && JsonNum(j, "dlssFpsMilli", out) &&
        JsonNum(j, "fpsSampleAgeMs", age) && age < 3000 && real > 0 && out > 0) {
        s.fg = true;
        s.fgReal = (float)(real / 1000.0);
        s.fgOut = (float)(out / 1000.0);
    }
    return s;
}
