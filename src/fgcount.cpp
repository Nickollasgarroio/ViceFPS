// Conta os quadros realmente apresentados com frame generation. O vodka ja pergunta isso a cada quadro
// (DLSS-G: slDLSSGGetState; XeSS: xefgSwapChainGetLastPresentStatus); aqui so observamos a resposta.
// Nao chamamos slDLSSGGetState por conta propria: a contagem zera a cada consulta e o vodka a usa.
#include "vicefps.h"
#include "../third_party/minhook/include/MinHook.h"
#include <atomic>

namespace {

std::atomic<uint64_t> g_frames{0}, g_presented{0};

void Count(uint32_t presented) {
    if (presented > 16) return;  // valor sem sentido
    g_frames.fetch_add(1, std::memory_order_relaxed);
    g_presented.fetch_add(presented, std::memory_order_relaxed);
}

// sl::DLSSGState: BaseStructure (32) + vram u64 + status u32 + minWidthOrHeight u32 + numFramesActuallyPresented u32
constexpr size_t kPresentedOffset = 48;
constexpr uint32_t kFeatureDlssG = 1000;
using SlGetState = int (*)(const void*, void*, const void*);
using SlGetFeatureFunction = int (*)(uint32_t, const char*, void**);
using XefgLastStatus = int (*)(void*, uint32_t*);
SlGetState g_slOrig = nullptr;
XefgLastStatus g_xeOrig = nullptr;

int SlHook(const void* viewport, void* state, const void* options) {
    const int r = g_slOrig(viewport, state, options);
    if (state && (r == 0 || r == 39))  // 39: eWarnOutOfVRAM, o estado vem preenchido
        Count(*reinterpret_cast<const uint32_t*>(static_cast<const char*>(state) + kPresentedOffset));
    return r;
}
int XeHook(void* chain, uint32_t* status) {
    const int r = g_xeOrig(chain, status);
    if (status && r >= 0) Count(status[0]);
    return r;
}

bool Hook(void* target, void* detour, void** orig, const char* what) {
    static const bool init = [] { MH_STATUS s = MH_Initialize(); return s == MH_OK || s == MH_ERROR_ALREADY_INITIALIZED; }();
    MH_STATUS s = init ? MH_CreateHook(target, detour, orig) : MH_ERROR_NOT_INITIALIZED;
    if (s == MH_OK) s = MH_EnableHook(target);
    Log("Frame gen: %s %s", what, s == MH_OK ? "observado" : MH_StatusToString(s));
    return s == MH_OK;
}

}  // namespace

void FgCount::TryInstall() {
    static bool sl = false, xe = false;
    static ULONGLONG last = 0;
    const ULONGLONG t = GetTickCount64();
    if ((sl && xe) || t - last < 2000) return;
    last = t;
    if (!sl) {
        if (HMODULE m = GetModuleHandleW(L"sl.interposer.dll")) {
            auto get = reinterpret_cast<SlGetFeatureFunction>(GetProcAddress(m, "slGetFeatureFunction"));
            void* f = nullptr;
            if (get && get(kFeatureDlssG, "slDLSSGGetState", &f) == 0 && f) {
                Hook(f, (void*)&SlHook, (void**)&g_slOrig, "slDLSSGGetState");
                sl = true;
            }
        }
    }
    if (!xe) {
        if (HMODULE m = GetModuleHandleW(L"libxess_fg.dll")) {
            if (void* f = (void*)GetProcAddress(m, "xefgSwapChainGetLastPresentStatus")) {
                Hook(f, (void*)&XeHook, (void**)&g_xeOrig, "xefgSwapChainGetLastPresentStatus");
                xe = true;
            }
        }
    }
}

bool FgCount::Read(float& base, float& out) {
    static LARGE_INTEGER freq{}, t0{};
    static uint64_t n0 = 0, p0 = 0;
    static float b = 0, o = 0;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!freq.QuadPart) { QueryPerformanceFrequency(&freq); t0 = now; }
    const double dt = (now.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
    if (dt >= 0.45) {
        const uint64_t n = g_frames.load(std::memory_order_relaxed), p = g_presented.load(std::memory_order_relaxed);
        b = (float)((n - n0) / dt);
        o = (float)((p - p0) / dt);
        n0 = n; p0 = p; t0 = now;
    }
    base = b;
    out = o;
    return b > 1 && o > b * 1.05f;  // ligado de verdade: mais quadros na tela do que o jogo fez
}
