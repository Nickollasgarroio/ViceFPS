// Teclado e mouse por hooks de baixo nivel, numa thread so deles (o hook atrasa a entrada do sistema se a
// thread demorar). Nao perde toques rapidos e, com o menu aberto, impede que teclas e cliques cheguem ao jogo.
#include "vicefps.h"
#include <atomic>
#include <mutex>

namespace {

std::atomic<bool> g_open{false};
std::mutex g_m;
std::vector<InputEvent> g_queue;
DWORD g_tid = 0;
HHOOK g_kb = nullptr, g_mouse = nullptr;
bool g_down[256]{}, g_eaten[256]{};
bool g_btnEaten = false;

bool Focused() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
void Push(InputEvent e) {
    std::lock_guard<std::mutex> lk(g_m);
    if (e.type == InputEvent::Move && !g_queue.empty() && g_queue.back().type == InputEvent::Move) {
        g_queue.back().x += e.x;
        g_queue.back().y += e.y;
    } else if (g_queue.size() < 256) {
        g_queue.push_back(e);
    }
}
bool MenuKey(int vk) {
    return vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == VK_RETURN || vk == VK_SPACE || vk == VK_ESCAPE;
}
bool HotKey(int vk) {
    return vk == g_cfg.keyToggle || vk == g_cfg.keyMode || vk == g_cfg.keyPos || vk == g_cfg.keyBg || vk == g_cfg.keyEdit ||
           vk == g_cfg.keyReset;
}

LRESULT CALLBACK KbProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const int vk = (int)(reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp)->vkCode & 0xFF);
        if (wp == WM_KEYUP || wp == WM_SYSKEYUP) {
            g_down[vk] = false;
            if (g_eaten[vk]) { g_eaten[vk] = false; return 1; }  // so engole o "soltar" do que engoliu ao apertar
        } else {
            const bool repeat = g_down[vk];
            g_down[vk] = true;
            if (Focused()) {
                const bool open = g_open.load();
                if (vk == g_cfg.keyMenu || (open && vk == VK_ESCAPE)) {
                    if (!repeat) Input::SetMenuOpen(!open);
                    g_eaten[vk] = true;
                    return 1;
                }
                if (open && MenuKey(vk)) {
                    Push({InputEvent::Key, vk, 0, 0});  // repeticao vale: segurar a seta move o controle
                    g_eaten[vk] = true;
                    return 1;
                }
                if (!repeat && HotKey(vk)) Push({InputEvent::Key, vk, 0, 0});
            }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

LRESULT CALLBACK MouseProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
        if (wp == WM_LBUTTONUP && g_btnEaten) {
            g_btnEaten = false;
            Push({InputEvent::LUp, 0, 0, 0});
            return 1;
        }
        if (g_open.load() && Focused()) {
            switch (wp) {
                case WM_MOUSEMOVE: {
                    // O cursor do sistema fica parado (o jogo costuma prende-lo); o menu tem o proprio.
                    POINT c;
                    if (GetCursorPos(&c)) Push({InputEvent::Move, 0, (float)(m->pt.x - c.x), (float)(m->pt.y - c.y)});
                    return 1;
                }
                case WM_LBUTTONDOWN: g_btnEaten = true; Push({InputEvent::LDown, 0, 0, 0}); return 1;
                case WM_MOUSEWHEEL: Push({InputEvent::Wheel, (short)HIWORD(m->mouseData) > 0 ? 1 : -1, 0, 0}); return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

DWORD WINAPI HookThread(LPVOID) {
    // Coordenadas fisicas: o ponto do hook e GetCursorPos precisam estar na mesma escala.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&KbProc, &self);
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);  // cria a fila antes de alguem postar
    g_kb = SetWindowsHookExW(WH_KEYBOARD_LL, KbProc, self, 0);
    Log("Teclado: %s", g_kb ? "ok" : "hook falhou");
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message != WM_APP) continue;
        // Mouse so e observado com o menu aberto.
        if (g_open.load() && !g_mouse) g_mouse = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, self, 0);
        else if (!g_open.load() && g_mouse && !g_btnEaten) { UnhookWindowsHookEx(g_mouse); g_mouse = nullptr; }
    }
    return 0;
}

}  // namespace

void Input::Start() {
    if (HANDLE h = CreateThread(nullptr, 0, HookThread, nullptr, 0, &g_tid)) CloseHandle(h);
}
bool Input::MenuOpen() { return g_open.load(); }
void Input::SetMenuOpen(bool open) {
    g_open = open;
    PostThreadMessageW(g_tid, WM_APP, 0, 0);
}
void Input::Take(std::vector<InputEvent>& out) {
    out.clear();
    std::lock_guard<std::mutex> lk(g_m);
    out.swap(g_queue);
}
