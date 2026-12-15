// Host de teste: imita a janela do vodka (classe sgaWindowClass + FPS no titulo) e carrega o .asi.
#include <windows.h>
#include <cstdio>
int wmain(int argc, wchar_t** argv) {
    WNDCLASSEXW wc{sizeof(wc)}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"sgaWindowClass"; wc.hbrBackground = CreateSolidBrush(RGB(40, 90, 140)); RegisterClassExW(&wc);
    HWND h = CreateWindowExW(0, wc.lpszClassName, L"Americas | larp 60 fps 16.7 ms/frame 104 draws/frame", WS_OVERLAPPEDWINDOW,
                             100, 100, 1280, 720, nullptr, nullptr, wc.hInstance, nullptr);
    ShowWindow(h, SW_SHOW); SetForegroundWindow(h);
    if (!LoadLibraryW(argv[1])) { printf("LoadLibrary falhou %lu\n", GetLastError()); return 1; }
    DWORD end = GetTickCount() + _wtoi(argv[2]) * 1000; int i = 0;
    while (GetTickCount() < end) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (++i % 20 == 0) { wchar_t t[128]; swprintf(t, 128, L"Americas | larp %d fps %.1f ms/frame 104 draws/frame", 50 + (i / 20) % 30, 1000.0 / (50 + (i / 20) % 30)); SetWindowTextW(h, t); }
        Sleep(25);
    }
    return 0;
}
