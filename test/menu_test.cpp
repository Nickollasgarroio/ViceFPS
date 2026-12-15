// Teste do menu e do frame gen fora do jogo. Uso: menu_test <ViceFPS.asi> <pasta dos .bmp>. So envia teclas com a propria janela em foco.
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <string>
HWND h; int keys = 0, clicks = 0; std::wstring out;
LRESULT CALLBACK P(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_KEYDOWN) keys++; if (m == WM_LBUTTONDOWN) clicks++; return DefWindowProcW(w, m, a, b); }
using GS = int (*)(const void*, void*, const void*); GS gs;
DWORD WINAPI Present(LPVOID) { char st[128]; for (;;) { gs(st, st, nullptr); Sleep(16); } }
void Pump(int ms) { DWORD e = GetTickCount() + ms; MSG m; while (GetTickCount() < e) { while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(5); } }
bool Send(INPUT i) { if (GetForegroundWindow() != h) { printf("sem foco\n"); return false; } return SendInput(1, &i, sizeof i) == 1; }
void Key(WORD vk) { INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = vk; Send(i); Sleep(8); i.ki.dwFlags = KEYEVENTF_KEYUP; Send(i); Pump(150); }
void Mouse(DWORD f, int x = 0, int y = 0) { INPUT i{}; i.type = INPUT_MOUSE; i.mi.dwFlags = f; i.mi.dx = x; i.mi.dy = y; Send(i); Pump(80); }
void Shot(const wchar_t* n) {
    RECT r; GetClientRect(h, &r); POINT o{0, 0}; ClientToScreen(h, &o); HDC s = GetDC(0), d = CreateCompatibleDC(s);
    BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), r.right, r.bottom, 1, 32}; void* p; HBITMAP b = CreateDIBSection(d, &bi, 0, &p, 0, 0); SelectObject(d, b);
    BitBlt(d, 0, 0, r.right, r.bottom, s, o.x, o.y, SRCCOPY | CAPTUREBLT); GdiFlush();
    BITMAPFILEHEADER f{0x4D42, 0, 0, 0, 54}; FILE* q = _wfopen((out + L"/" + n + L".bmp").c_str(), L"wb"); fwrite(&f, 14, 1, q); fwrite(&bi, 40, 1, q); fwrite(p, r.right * r.bottom * 4, 1, q); fclose(q);
}
int wmain(int, wchar_t** v) {
    out = v[2];
    HMODULE sl = LoadLibraryW(L"sl.interposer.dll"); void* f; ((int (*)(uint32_t, const char*, void**))GetProcAddress(sl, "slGetFeatureFunction"))(1000, "slDLSSGGetState", &f); gs = (GS)f;
    WNDCLASSEXW wc{sizeof wc}; wc.lpfnWndProc = P; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"sgaWindowClass"; wc.hbrBackground = CreateSolidBrush(RGB(40, 90, 140)); RegisterClassExW(&wc);
    h = CreateWindowExW(0, wc.lpszClassName, L"Americas | larp 60 fps 16.7 ms/frame 104 draws/frame", WS_POPUP, 60, 60, 1280, 720, 0, 0, wc.hInstance, 0);
    ShowWindow(h, SW_SHOW); SetForegroundWindow(h); CreateThread(0, 0, Present, 0, 0, 0);
    if (!LoadLibraryW(v[1])) return 1;
    Pump(4500); if (GetForegroundWindow() != h) { printf("janela de teste sem foco\n"); return 2; }
    Key(VK_F1); Key(VK_DOWN); Key(VK_DOWN); Key(VK_RETURN); Pump(200);
    Mouse(MOUSEEVENTF_LEFTDOWN); Mouse(MOUSEEVENTF_MOVE, 15, 10); for (int i = 0; i < 10; i++) Mouse(MOUSEEVENTF_MOVE, 30, 20); Mouse(MOUSEEVENTF_LEFTUP);
    Key(VK_RIGHT); Key(VK_DOWN); Pump(300); Shot(L"1_mover"); Key(VK_RETURN);
    for (int i = 0; i < 4; i++) Key(VK_DOWN);
    const wchar_t* n[] = {L"2", L"3", L"4", L"5", L"6"};
    for (auto x : n) { Pump(200); Shot(x); Key(VK_RIGHT); }
    printf("com menu aberto chegaram ao jogo: teclas=%d cliques=%d\n", keys, clicks);
    Key(VK_F1); Pump(300); Shot(L"5_fechado"); Key('A'); printf("depois de fechar: teclas=%d\n", keys);
}
