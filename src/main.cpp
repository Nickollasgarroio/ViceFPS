// Entrada do .asi: log, diretorio do modulo e thread de inicializacao.
#include "vicefps.h"
#include <cstdarg>
#include <cstdio>
#include <mutex>

static HMODULE g_module = nullptr;

const std::wstring& ModuleDir() {
    static std::wstring dir = [] {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(g_module, buf, MAX_PATH);
        std::wstring s(buf);
        size_t p = s.find_last_of(L"\\/");
        return p == std::wstring::npos ? std::wstring(L".") : s.substr(0, p);
    }();
    return dir;
}

void Log(const char* fmt, ...) {
    static std::mutex m;
    static FILE* f = nullptr;
    std::lock_guard<std::mutex> lk(m);
    if (!f) {
        f = _wfopen((ModuleDir() + L"\\ViceFPS.log").c_str(), L"w");
        if (!f) return;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(f, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a;
    va_start(a, fmt);
    vfprintf(f, fmt, a);
    va_end(a);
    fputc('\n', f);
    fflush(f);
}

static DWORD WINAPI InitThread(LPVOID) {
    Log("ViceFPS iniciando");
    LoadConfig();
    Telemetry::Start();
    Input::Start();
    Overlay::Start();
    return 0;
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = mod;
        DisableThreadLibraryCalls(mod);
        if (HANDLE h = CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr)) CloseHandle(h);
    }
    return TRUE;
}
