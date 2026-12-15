// ViceFPS: overlay de FPS e telemetria (carregado como .asi). Desenha numa janela propria por cima
// do jogo, sem tocar na swapchain (o vodka apresenta via Streamline/DLSS-G e proxies do RTXMFG).
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <cstdint>
#include <string>
#include <vector>

// ---------- util (main.cpp) ----------
void Log(const char* fmt, ...);
const std::wstring& ModuleDir();

// ---------- config (config.cpp) ----------
enum Mode : int { MODE_COMPACT = 0, MODE_NORMAL, MODE_DETAILED, MODE_FULL, MODE_COUNT };
enum Anchor : int {
    ANCHOR_TL = 0, ANCHOR_TC, ANCHOR_TR, ANCHOR_BL, ANCHOR_BC, ANCHOR_BR, ANCHOR_CUSTOM, ANCHOR_COUNT
};

enum Lang : int { LANG_PT = 0, LANG_EN, LANG_ES, LANG_IT, LANG_RU, LANG_COUNT };

struct Config {
    int   lang = LANG_EN;
    bool  enabled = true;
    int   mode = MODE_NORMAL;
    int   anchor = ANCHOR_TL;
    float customX = 0.02f, customY = 0.02f;  // fracao da tela (canto superior esquerdo do HUD)
    float margin = 16.0f;                     // px em 1080p
    bool  background = true;
    float opacity = 0.80f;
    float scale = 1.0f;
    float fpsGood = 60.0f, fpsWarn = 30.0f;
    int   graphFrames = 120;
    float statsWindowSec = 10.0f;
    int   updateMs = 500;
    bool  showClock = true;
    int   keyMenu = VK_F1;
    int   keyToggle = 0, keyMode = 0, keyPos = 0, keyBg = 0, keyEdit = 0, keyReset = 0;  // 0 = sem atalho
};
extern Config g_cfg;
void LoadConfig();
void SaveConfig();

// ---------- textos (lang.cpp) ----------
enum Text : int {  // os grupos de itens, modos e posicoes seguem a ordem dos respectivos enums
    T_OVERLAY = 0, T_MODE, T_POS, T_MOVE, T_OPACITY, T_BG, T_SCALE, T_LANG, T_CLOSE,
    T_ON, T_OFF, T_BG_ON, T_BG_OFF,
    T_MODE0, T_MODE_LAST = T_MODE0 + MODE_COUNT - 1,
    T_ANCHOR0, T_ANCHOR_LAST = T_ANCHOR0 + ANCHOR_COUNT - 1,
    T_HELP_KEYS, T_HELP_MOUSE, T_MOVE_TITLE, T_MOVE_HELP,
    T_BASE, T_GENERATED, T_MIN, T_AVG, T_MAX, T_NO_NVML, T_NA, T_GAME, T_SESSION, T_COUNT
};
const wchar_t* Tr(Text t);
const wchar_t* LangName(int lang);
const wchar_t* LangCode(int lang);
int LangFromCode(const wchar_t* code);  // desconhecido ou "auto": idioma do Windows

// ---------- telemetria do sistema (telemetry.cpp, thread propria) ----------
struct SysInfo {
    bool gpuOk = false;
    std::string gpuName;
    unsigned gpuUtil = 0, gpuTemp = 0, gpuClock = 0, gpuMemClock = 0, gpuFan = 0;
    float gpuPowerW = 0;
    bool vramNvml = false;
    uint64_t vramUsed = 0, vramTotal = 0;      // GPU inteira (NVML)
    bool vramDxgi = false;
    uint64_t vramProc = 0, vramBudget = 0;     // processo do jogo (DXGI)
    bool cpuOk = false;
    std::string cpuName;
    float cpuUtil = 0, cpuMHz = 0;
    std::vector<float> cores;
    uint64_t ramUsed = 0, ramTotal = 0, ramProc = 0;
};
namespace Telemetry {
void Start();
void SetAdapter(LUID luid);
void Get(SysInfo& out);
}

// ---------- fonte de FPS (fpssource.cpp) ----------
struct FpsSample {
    bool ok = false;        // achou a janela do jogo e leu o titulo
    float fps = 0, ms = 0;  // do titulo da janela do vodka ("... 60 fps 16.7 ms/frame ...")
    bool fg = false;        // frame generation ativo (FgCount ou RTXMFG-Universal.status.json)
    float fgReal = 0, fgOut = 0;
};
HWND FindGameWindow();
FpsSample ReadFps(HWND game);

// ---------- quadros gerados (fgcount.cpp) ----------
namespace FgCount {
void TryInstall();                   // chamar so com o jogo ja apresentando quadros
bool Read(float& base, float& out);  // true = frame generation gerando; quadros/s do jogo e da tela
}

// ---------- teclado e mouse (input.cpp) ----------
struct InputEvent {
    enum Type { Key, Move, LDown, LUp, Wheel } type;
    int code;    // tecla virtual, ou +1/-1 na roda
    float x, y;  // deslocamento (Move)
};
namespace Input {
void Start();
bool MenuOpen();
void SetMenuOpen(bool open);
void Take(std::vector<InputEvent>& out);
}

// ---------- overlay (overlay.cpp): janela propria, transparente e que deixa o clique passar ----------
namespace Overlay { void Start(); }
