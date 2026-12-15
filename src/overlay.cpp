// Janela propria do HUD: popup em camadas (alfa por pixel via UpdateLayeredWindow), que deixa o clique
// passar, sem foco, "dona" da janela do jogo (fica sempre logo acima dela). Desenho em Direct2D/DirectWrite
// num bitmap em memoria (render target por software: nao cria swapchain, entao DLSS-G/RTXMFG nao interferem).
#include "vicefps.h"
#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <map>


namespace {

// ---------- estado de FPS (amostras a cada UpdateMs) ----------
struct FpsState {
    FpsSample cur;
    std::deque<float> hist;     // FPS exibido, para o grafico
    float minFps = 0, maxFps = 0;
    double sum = 0;
    unsigned n = 0;
    ULONGLONG resetAt = 0;
} F;

void ResetStats() { F.minFps = F.maxFps = 0; F.sum = 0; F.n = 0; F.hist.clear(); F.resetAt = GetTickCount64(); }
float ShownFps() { return F.cur.fg ? F.cur.fgOut : F.cur.fps; }

void Sample(HWND game) {
    F.cur = ReadFps(game);
    if (!F.cur.ok && !F.cur.fg) return;
    float v = ShownFps();
    F.hist.push_back(v);
    while ((int)F.hist.size() > g_cfg.graphFrames) F.hist.pop_front();
    if (GetTickCount64() - F.resetAt > 5000 && v > 0) {  // ignora o comeco (loading)
        if (F.minFps == 0 || v < F.minFps) F.minFps = v;
        F.maxFps = std::max(F.maxFps, v);
        F.sum += v;
        F.n++;
    }
}

// ---------- cores ----------
struct Col { float r, g, b, a; };
constexpr Col C_TEXT{0.94f, 0.96f, 0.97f, 1}, C_DIM{0.63f, 0.67f, 0.71f, 1}, C_GOOD{0.38f, 0.89f, 0.50f, 1},
    C_WARN{0.96f, 0.79f, 0.25f, 1}, C_BAD{0.95f, 0.34f, 0.29f, 1}, C_ACCENT{1.0f, 0.36f, 0.67f, 1},
    C_ACCENT2{0.25f, 0.82f, 1.0f, 1};
Col FpsColor(float f) { return f >= g_cfg.fpsGood ? C_GOOD : (f >= g_cfg.fpsWarn ? C_WARN : C_BAD); }
Col TempColor(unsigned t) { return t >= 83 ? C_BAD : (t >= 72 ? C_WARN : C_TEXT); }
Col LoadColor(float p) { return p >= 95 ? C_BAD : (p >= 80 ? C_WARN : C_TEXT); }

// ---------- Direct2D ----------
struct Gfx {
    ID2D1Factory* d2d = nullptr;
    IDWriteFactory* dw = nullptr;
    ID2D1DCRenderTarget* rt = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;
    std::map<int, IDWriteTextFormat*> fmts;
    HDC memDC = nullptr;
    HBITMAP dib = nullptr;
    int bw = 0, bh = 0;

    bool Init() {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d))) return false;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&dw))) return false;
        auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                  D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(d2d->CreateDCRenderTarget(&props, &rt))) return false;
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);  // ClearType nao funciona com alfa
        rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush);
        memDC = CreateCompatibleDC(nullptr);
        return memDC != nullptr;
    }
    void EnsureBitmap(int w, int h) {
        if (w <= bw && h <= bh && dib) return;
        bw = std::max(w, bw);
        bh = std::max(h, bh);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = bw;
        bi.bmiHeader.biHeight = -bh;  // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP nb = CreateDIBSection(memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!nb) return;
        SelectObject(memDC, nb);
        if (dib) DeleteObject(dib);
        dib = nb;
    }
    IDWriteTextFormat* Fmt(float size) {
        int key = (int)std::lround(size * 4);
        auto it = fmts.find(key);
        if (it != fmts.end()) return it->second;
        IDWriteTextFormat* f = nullptr;
        dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, key / 4.0f, L"pt-br", &f);
        if (f) f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        fmts[key] = f;
        return f;
    }
    IDWriteTextLayout* Layout(const wchar_t* t, float size) {
        IDWriteTextLayout* l = nullptr;
        if (IDWriteTextFormat* f = Fmt(size)) dw->CreateTextLayout(t, (UINT32)wcslen(t), f, 8192, 1024, &l);
        return l;
    }
    D2D1_SIZE_F Measure(const wchar_t* t, float size) {
        IDWriteTextLayout* l = Layout(t, size);
        if (!l) return {0, 0};
        DWRITE_TEXT_METRICS m{};
        l->GetMetrics(&m);
        l->Release();
        return {m.widthIncludingTrailingWhitespace, m.height};
    }
    void Color(Col c, float alphaMul = 1) { brush->SetColor(D2D1::ColorF(c.r, c.g, c.b, c.a * alphaMul)); }
    void Text(const wchar_t* t, float size, float x, float y, Col c, bool outline) {
        IDWriteTextLayout* l = Layout(t, size);
        if (!l) return;
        if (outline) {
            const float d = std::max(1.0f, std::round(size / 14.0f));
            static const float off[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, 1}, {-1, 1}, {1, -1}};
            Color({0, 0, 0, 0.92f});
            for (auto& o : off) rt->DrawTextLayout(D2D1::Point2F(x + o[0] * d, y + o[1] * d), l, brush);
        } else {
            Color({0, 0, 0, 0.55f});
            rt->DrawTextLayout(D2D1::Point2F(x + 1, y + 1), l, brush);
        }
        Color(c);
        rt->DrawTextLayout(D2D1::Point2F(x, y), l, brush);
        l->Release();
    }
    void FillRound(float x, float y, float w, float h, float r, Col c) {
        Color(c);
        rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r), brush);
    }
    void StrokeRound(float x, float y, float w, float h, float r, Col c, float t) {
        Color(c);
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r), brush, t);
    }
    void Line(float x0, float y0, float x1, float y1, Col c, float t) {
        Color(c);
        rt->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), brush, t);
    }
} G;

// ---------- layout em linhas ----------
struct Seg { wchar_t t[64]; Col c; float size; float w, h; };
enum Kind { ROW_TEXT, ROW_GRAPH, ROW_CORES, ROW_SEP };
struct Row { Kind kind = ROW_TEXT; Seg segs[8]; int n = 0; float w = 0, h = 0; };

struct Layout {
    float s = 1;
    std::vector<Row> rows;
    const SysInfo* sys = nullptr;
    Row& NewRow(Kind k = ROW_TEXT) { rows.emplace_back(); rows.back().kind = k; return rows.back(); }
    void Add(Row& r, Col c, float size, const wchar_t* fmt, ...) {
        if (r.n >= 8) return;
        Seg& g = r.segs[r.n++];
        va_list a;
        va_start(a, fmt);
        _vsnwprintf_s(g.t, _countof(g.t), _TRUNCATE, fmt, a);
        va_end(a);
        g.c = c;
        g.size = size * s;
    }
    float Gap() const { return 9 * s; }
    void Measure() {
        for (Row& r : rows) {
            switch (r.kind) {
                case ROW_GRAPH: r.w = 230 * s; r.h = 46 * s; break;
                case ROW_SEP: r.w = 0; r.h = 7 * s; break;
                case ROW_CORES: {
                    size_t n = sys->cores.size();
                    float bw = n > 24 ? 5 * s : 7 * s;
                    r.w = n * bw + (n ? (n - 1) * 2 * s : 0);
                    r.h = 20 * s;
                    break;
                }
                default:
                    r.w = r.h = 0;
                    for (int i = 0; i < r.n; ++i) {
                        D2D1_SIZE_F z = G.Measure(r.segs[i].t, r.segs[i].size);
                        r.segs[i].w = z.width;
                        r.segs[i].h = z.height;
                        r.w += z.width + (i ? Gap() : 0);
                        r.h = std::max(r.h, z.height);
                    }
            }
        }
    }
};

double GB(uint64_t b) { return b / (1024.0 * 1024.0 * 1024.0); }

void Build(Layout& L, const SysInfo& sys, float W, float H) {
    const int mode = g_cfg.mode;
    const float fps = ShownFps();
    const bool have = F.cur.ok || F.cur.fg;

    Row& r0 = L.NewRow();
    if (have) L.Add(r0, FpsColor(fps), mode == MODE_COMPACT ? 22.0f : 30.0f, L"%.0f", fps);
    else L.Add(r0, C_DIM, mode == MODE_COMPACT ? 22.0f : 30.0f, L"--");
    L.Add(r0, C_DIM, mode == MODE_COMPACT ? 13.0f : 15.0f, L"FPS");
    if (mode == MODE_COMPACT) {
        if (F.cur.fg) L.Add(r0, C_ACCENT2, 13, L"%s %.0f", Tr(T_BASE), F.cur.fgReal);
        return;
    }
    if (F.cur.ok) L.Add(r0, C_TEXT, 17, L"%.1f ms", F.cur.ms);

    if (F.cur.fg) {
        Row& r1 = L.NewRow();
        L.Add(r1, C_ACCENT2, 14, L"FRAME GEN");
        L.Add(r1, C_DIM, 14, L"%s", Tr(T_BASE));
        L.Add(r1, FpsColor(F.cur.fgReal), 16, L"%.0f", F.cur.fgReal);
        L.Add(r1, C_DIM, 14, L"%s", Tr(T_GENERATED));
        L.Add(r1, C_TEXT, 16, L"%.0f", std::max(0.0f, F.cur.fgOut - F.cur.fgReal));
        if (F.cur.fgReal > 0) L.Add(r1, C_DIM, 14, L"%.1fx", F.cur.fgOut / F.cur.fgReal);
    }
    if (mode == MODE_NORMAL) return;

    L.NewRow(ROW_GRAPH);
    Row& r2 = L.NewRow();
    L.Add(r2, C_DIM, 13, L"%s", Tr(T_MIN));
    L.Add(r2, C_TEXT, 15, L"%.0f", F.minFps);
    L.Add(r2, C_DIM, 13, L"%s", Tr(T_AVG));
    L.Add(r2, C_TEXT, 15, L"%.0f", F.n ? F.sum / F.n : 0.0);
    L.Add(r2, C_DIM, 13, L"%s", Tr(T_MAX));
    L.Add(r2, C_TEXT, 15, L"%.0f", F.maxFps);
    if (mode == MODE_DETAILED) return;

    L.NewRow(ROW_SEP);
    Row& g = L.NewRow();
    L.Add(g, C_ACCENT, 14, L"GPU");
    if (sys.gpuOk) {
        L.Add(g, LoadColor((float)sys.gpuUtil), 15, L"%u%%", sys.gpuUtil);
        L.Add(g, TempColor(sys.gpuTemp), 15, L"%u°C", sys.gpuTemp);
        L.Add(g, C_TEXT, 15, L"%u MHz", sys.gpuClock);
        if (sys.gpuPowerW > 0) L.Add(g, C_TEXT, 15, L"%.0f W", sys.gpuPowerW);
        Row& gn = L.NewRow();
        L.Add(gn, C_DIM, 12, L"%hs", sys.gpuName.c_str());
        if (sys.gpuFan) L.Add(gn, C_DIM, 12, L"fan %u%%", sys.gpuFan);
    } else {
        L.Add(g, C_DIM, 14, L"%s", Tr(T_NO_NVML));
    }
    Row& v = L.NewRow();
    L.Add(v, C_ACCENT, 14, L"VRAM");
    if (sys.vramNvml) {
        L.Add(v, LoadColor(100.0f * sys.vramUsed / std::max<uint64_t>(1, sys.vramTotal)), 15, L"%.1f / %.1f GB",
              GB(sys.vramUsed), GB(sys.vramTotal));
    } else {
        L.Add(v, C_DIM, 14, L"%s", Tr(T_NA));
    }
    Row& c = L.NewRow();
    L.Add(c, C_ACCENT, 14, L"CPU");
    if (sys.cpuOk) {
        L.Add(c, LoadColor(sys.cpuUtil), 15, L"%.0f%%", sys.cpuUtil);
        if (sys.cpuMHz > 0) L.Add(c, C_TEXT, 15, L"%.2f GHz", sys.cpuMHz / 1000.0f);
        L.Add(c, C_DIM, 12, L"%zu threads", sys.cores.size());
    } else {
        L.Add(c, C_DIM, 14, L"%s", Tr(T_NA));
    }
    if (!sys.cores.empty()) L.NewRow(ROW_CORES);
    Row& m = L.NewRow();
    L.Add(m, C_ACCENT, 14, L"RAM");
    L.Add(m, LoadColor(100.0f * sys.ramUsed / std::max<uint64_t>(1, sys.ramTotal)), 15, L"%.1f / %.1f GB", GB(sys.ramUsed),
          GB(sys.ramTotal));
    L.Add(m, C_DIM, 13, L"%s %.1f", Tr(T_GAME), GB(sys.ramProc));
    L.NewRow(ROW_SEP);
    Row& f = L.NewRow();
    L.Add(f, C_DIM, 13, L"%.0f×%.0f", W, H);
    if (g_cfg.showClock) {
        static const ULONGLONG t0 = GetTickCount64();
        int sec = (int)((GetTickCount64() - t0) / 1000);
        L.Add(f, C_DIM, 13, L"%s %d:%02d:%02d", Tr(T_SESSION), sec / 3600, sec / 60 % 60, sec % 60);
        SYSTEMTIME t;
        GetLocalTime(&t);
        L.Add(f, C_TEXT, 13, L"%02d:%02d", t.wHour, t.wMinute);
    }
}

void DrawGraph(float x, float y, float w, float h, float s, bool panel) {
    G.FillRound(x, y, w, h, 4 * s, {0, 0, 0, panel ? 0.28f : 0.47f});
    const int n = (int)F.hist.size();
    if (n < 2) return;
    float mx = 0;
    for (float v : F.hist) mx = std::max(mx, v);
    const float top = std::max(mx, g_cfg.fpsGood) * 1.15f;
    const float ry = y + h - (g_cfg.fpsGood / top) * h;  // linha de referencia: FpsGood
    G.Line(x, ry, x + w, ry, {0.38f, 0.89f, 0.50f, 0.3f}, 1.0f * s);
    for (int i = 1; i < n; ++i) {
        float x0 = x + w * (i - 1) / (n - 1), x1 = x + w * i / (n - 1);
        float y0 = y + h - std::min(F.hist[i - 1] / top, 1.0f) * h, y1 = y + h - std::min(F.hist[i] / top, 1.0f) * h;
        G.Line(x0, y0, x1, y1, C_ACCENT2, 1.6f * s);
    }
    wchar_t b[24];
    swprintf(b, 24, L"%s %.0f", Tr(T_MAX), mx);
    G.Text(b, 11 * s, x + 4 * s, y + 1 * s, C_DIM, !panel);
}

void DrawCores(float x, float y, float h, float s, const std::vector<float>& cores) {
    const float bw = cores.size() > 24 ? 5 * s : 7 * s;
    for (size_t i = 0; i < cores.size(); ++i) {
        float cx = x + i * (bw + 2 * s);
        G.FillRound(cx, y, bw, h, 1.5f * s, {1, 1, 1, 0.11f});
        float v = std::clamp(cores[i], 0.0f, 100.0f) / 100.0f;
        if (v > 0.01f) G.FillRound(cx, y + h * (1 - v), bw, h * v, 1.5f * s, cores[i] >= 95 ? C_BAD : (cores[i] >= 80 ? C_WARN : C_ACCENT2));
    }
}

// ---------- hotkeys e edicao ----------
bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

bool dragging = false;
float dragOffX = 0, dragOffY = 0;
float lastX = 0, lastY = 0, lastW = 0, lastH = 0;  // retangulo do HUD em coordenadas do cliente do jogo

bool OurProcessFocused() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// ---------- menu (F1) ----------
enum Item { IT_ENABLED, IT_MODE, IT_POS, IT_MOVE, IT_OPACITY, IT_BG, IT_SCALE, IT_LANG, IT_CLOSE, IT_COUNT };  // ordem de Text
struct MenuState {
    int sel = IT_MODE;
    bool wasOpen = false, dragBar = false, dirty = false;
    bool moving = false;                   // "mover com o mouse": menu some, so o HUD e uma faixa de ajuda
    float mx = 0, my = 0;                  // cursor do menu, no cliente do jogo
    float x = 0, y = 0, w = 0, h = 0, s = 1;
} M;
// Medidas do menu em px de 1080p.
constexpr float M_W = 470, M_HEAD = 58, M_ROW = 42, M_FOOT = 54, M_VAL = 190, M_PAD = 20, M_ARROW = 30;
constexpr float OPACITY_MIN = 0.10f;

float RowY(int i) { return M.y + (M_HEAD + i * M_ROW) * M.s; }
float BarX() { return M.x + (M_VAL + M_ARROW) * M.s; }
float BarW() { return (M_W - M_VAL - M_PAD - M_ARROW - 60) * M.s; }
void SetAnchor(int a, float W, float H) {
    if (a == ANCHOR_CUSTOM && g_cfg.anchor != ANCHOR_CUSTOM && W > 0 && H > 0) { g_cfg.customX = lastX / W; g_cfg.customY = lastY / H; }
    g_cfg.anchor = a;
}
void StartMove(float W, float H) {
    g_cfg.enabled = true;
    SetAnchor(ANCHOR_CUSTOM, W, H);
    M.mx = lastX + lastW / 2;
    M.my = lastY + lastH / 2;
    M.moving = M.dirty = true;
    dragging = M.dragBar = false;
}
void MoveTo(float x, float y, float W, float H) {
    g_cfg.anchor = ANCHOR_CUSTOM;
    g_cfg.customX = std::clamp(x, 0.0f, std::max(0.0f, W - lastW)) / W;
    g_cfg.customY = std::clamp(y, 0.0f, std::max(0.0f, H - lastH)) / H;
    M.dirty = true;
}
void Change(int item, int d, float W, float H) {
    switch (item) {
        case IT_LANG: g_cfg.lang = (g_cfg.lang + d + LANG_COUNT) % LANG_COUNT; break;
        case IT_ENABLED: g_cfg.enabled = !g_cfg.enabled; break;
        case IT_MODE: g_cfg.mode = (g_cfg.mode + d + MODE_COUNT) % MODE_COUNT; break;
        case IT_POS: SetAnchor((g_cfg.anchor + d + ANCHOR_COUNT) % ANCHOR_COUNT, W, H); break;
        case IT_OPACITY: g_cfg.opacity = std::clamp(std::round(g_cfg.opacity * 20 + d) / 20, OPACITY_MIN, 1.0f); break;
        case IT_BG: g_cfg.background = !g_cfg.background; break;
        case IT_SCALE: g_cfg.scale = std::clamp(std::round(g_cfg.scale * 10 + d) / 10, 0.5f, 3.0f); break;
        default: return;
    }
    M.dirty = true;
}
void OpacityFromMouse() {
    float v = OPACITY_MIN + (1 - OPACITY_MIN) * std::clamp((M.mx - BarX()) / BarW(), 0.0f, 1.0f);
    g_cfg.opacity = std::round(v * 100) / 100;
    M.dirty = true;
}
int RowAt(float x, float y) {
    if (x < M.x || x > M.x + M.w) return -1;
    for (int i = 0; i < IT_COUNT; ++i) if (y >= RowY(i) && y < RowY(i) + M_ROW * M.s) return i;
    return -1;
}
void GrabHud() {
    if (!g_cfg.enabled || M.mx < lastX || M.my < lastY || M.mx > lastX + lastW || M.my > lastY + lastH) return;
    dragging = true;
    dragOffX = M.mx - lastX;
    dragOffY = M.my - lastY;
}
void MoveCursor(const InputEvent& e, float W, float H) {
    M.mx = std::clamp(M.mx + e.x, 0.0f, W - 1);
    M.my = std::clamp(M.my + e.y, 0.0f, H - 1);
    if (dragging) MoveTo(M.mx - dragOffX, M.my - dragOffY, W, H);
}
void MoveEvent(const InputEvent& e, float W, float H) {
    switch (e.type) {
        case InputEvent::Key: {
            if (e.code == VK_RETURN || e.code == VK_SPACE) { M.moving = dragging = false; M.mx = M.x + M.w / 2; M.my = M.y + 30 * M.s; break; }
            const float px = Held(VK_SHIFT) ? 10.0f : 1.0f;
            const float dx = e.code == VK_RIGHT ? px : (e.code == VK_LEFT ? -px : 0), dy = e.code == VK_DOWN ? px : (e.code == VK_UP ? -px : 0);
            if (dx || dy) MoveTo(std::round(g_cfg.customX * W) + dx, std::round(g_cfg.customY * H) + dy, W, H);
            break;
        }
        case InputEvent::Move: MoveCursor(e, W, H); break;
        case InputEvent::LDown: GrabHud(); break;
        case InputEvent::LUp: dragging = false; break;
        case InputEvent::Wheel: Change(IT_SCALE, e.code, W, H); break;
    }
}
void MenuEvent(const InputEvent& e, float W, float H) {
    if (M.moving) { MoveEvent(e, W, H); return; }
    switch (e.type) {
        case InputEvent::Key:
            if (e.code == VK_UP) M.sel = (M.sel + IT_COUNT - 1) % IT_COUNT;
            else if (e.code == VK_DOWN) M.sel = (M.sel + 1) % IT_COUNT;
            else if (e.code == VK_LEFT) Change(M.sel, -1, W, H);
            else if (e.code == VK_RIGHT) Change(M.sel, 1, W, H);
            else if (e.code == VK_RETURN || e.code == VK_SPACE) {
                if (M.sel == IT_CLOSE) Input::SetMenuOpen(false);
                else if (M.sel == IT_MOVE) StartMove(W, H);
                else Change(M.sel, 1, W, H);
            }
            break;
        case InputEvent::Move:
            MoveCursor(e, W, H);
            if (M.dragBar) OpacityFromMouse();
            else if (dragging) break;
            else if (int r = RowAt(M.mx, M.my); r >= 0) M.sel = r;
            break;
        case InputEvent::LDown: {
            const bool inMenu = M.mx >= M.x && M.mx <= M.x + M.w && M.my >= M.y && M.my <= M.y + M.h;
            if (!inMenu) { GrabHud(); break; }  // fora do menu: arrasta o HUD
            const int r = RowAt(M.mx, M.my);
            if (r < 0) break;
            M.sel = r;
            if (r == IT_CLOSE) { Input::SetMenuOpen(false); break; }
            if (r == IT_MOVE) { StartMove(W, H); break; }
            if (M.mx < M.x + M_VAL * M.s) break;  // clique no nome so seleciona
            if (r == IT_OPACITY && M.mx >= BarX() - 4 * M.s && M.mx <= BarX() + BarW() + 4 * M.s) { M.dragBar = true; OpacityFromMouse(); break; }
            Change(r, M.mx < M.x + (M_VAL + M_ARROW) * M.s ? -1 : 1, W, H);
            break;
        }
        case InputEvent::LUp: M.dragBar = dragging = false; break;
        case InputEvent::Wheel: if (M.sel != IT_ENABLED && M.sel != IT_BG) Change(M.sel, e.code, W, H); break;
    }
}

void LayoutMenu(float W, float H) {
    M.s = std::max(0.5f, H / 1080.0f);
    M.w = std::round(M_W * M.s);
    M.h = std::round((M_HEAD + IT_COUNT * M_ROW + M_FOOT) * M.s);
    M.x = std::round((W - M.w) / 2);
    M.y = std::round((H - M.h) / 2);
}

// Desenha em (0,0); o chamador posiciona a janela em (M.x, M.y).
void DrawMenu() {
    const float s = M.s, rnd = 12 * s;
    G.FillRound(0, 0, M.w, M.h, rnd, {0.047f, 0.039f, 0.086f, 0.96f});
    G.StrokeRound(1, 1, M.w - 2, M.h - 2, rnd, {1.0f, 0.36f, 0.67f, 0.55f}, 1.5f * s);
    G.Text(L"ViceFPS", 22 * s, M_PAD * s, 14 * s, C_TEXT, false);
    for (int i = 0; i < IT_COUNT; ++i) {
        const float y = RowY(i) - M.y, rh = M_ROW * s;
        const bool sel = i == M.sel;
        if (sel) {
            G.FillRound(8 * s, y + 2 * s, M.w - 16 * s, rh - 4 * s, 7 * s, {1.0f, 0.36f, 0.67f, 0.20f});
            G.FillRound(8 * s, y + 9 * s, 3 * s, rh - 18 * s, 1.5f * s, C_ACCENT);
        }
        auto Mid = [&](const wchar_t* t, float size, float x0, float x1, Col c) {  // centrado em [x0, x1]
            D2D1_SIZE_F z = G.Measure(t, size);
            G.Text(t, size, x0 + (x1 - x0 - z.width) / 2, y + (rh - z.height) / 2, c, false);
        };
        const wchar_t* name = Tr((Text)(T_OVERLAY + i));
        D2D1_SIZE_F nz = G.Measure(name, 16 * s);
        G.Text(name, 16 * s, M_PAD * s, y + (rh - nz.height) / 2, sel ? C_TEXT : C_DIM, false);
        if (i == IT_CLOSE || i == IT_MOVE) continue;
        const float vx = M_VAL * s, ve = M.w - M_PAD * s, aw = M_ARROW * s;
        const Col ac = sel ? C_ACCENT : C_DIM;
        if (i != IT_OPACITY) Mid(L"‹", 22 * s, vx, vx + aw, ac);
        wchar_t b[32];
        if (i == IT_OPACITY) {
            const float bx = BarX() - M.x, bw = BarW(), bh = 6 * s, by = y + (rh - bh) / 2;
            const float k = (g_cfg.opacity - OPACITY_MIN) / (1 - OPACITY_MIN);
            G.FillRound(bx, by, bw, bh, bh / 2, {1, 1, 1, 0.16f});
            G.FillRound(bx, by, std::max(bh, bw * k), bh, bh / 2, C_ACCENT);
            G.FillRound(bx + bw * k - 7 * s, y + rh / 2 - 7 * s, 14 * s, 14 * s, 7 * s, C_TEXT);
            swprintf(b, 32, L"%.0f%%", g_cfg.opacity * 100);
            Mid(b, 15 * s, bx + bw + 8 * s, ve - 8 * s, C_TEXT);
            continue;
        }
        const wchar_t* v = b;
        switch (i) {
            case IT_ENABLED: v = Tr(g_cfg.enabled ? T_ON : T_OFF); break;
            case IT_MODE: v = Tr((Text)(T_MODE0 + g_cfg.mode)); break;
            case IT_POS: v = Tr((Text)(T_ANCHOR0 + g_cfg.anchor)); break;
            case IT_BG: v = Tr(g_cfg.background ? T_BG_ON : T_BG_OFF); break;
            case IT_LANG: v = LangName(g_cfg.lang); break;
            default: swprintf(b, 32, L"%.0f%%", g_cfg.scale * 100); break;
        }
        Mid(v, 16 * s, vx + aw, ve - aw, C_TEXT);
        Mid(L"›", 22 * s, ve - aw, ve, ac);
    }
    const float fy = M.h - M_FOOT * s;
    G.Line(M_PAD * s, fy + 5 * s, M.w - M_PAD * s, fy + 5 * s, {1, 1, 1, 0.14f}, 1 * s);
    G.Text(Tr(T_HELP_KEYS), 12 * s, M_PAD * s, fy + 10 * s, C_DIM, false);
    G.Text(Tr(T_HELP_MOUSE), 12 * s, M_PAD * s, fy + 28 * s, C_DIM, false);
}

void HandleKeys(HWND game, float W, float H, float dt) {
    static std::vector<InputEvent> events;
    Input::Take(events);
    if (!OurProcessFocused()) { dragging = M.dragBar = false; return; }
    bool changed = false;
    const bool open = Input::MenuOpen();
    if (open) {
        LayoutMenu(W, H);
        if (!M.wasOpen) { M.mx = M.x + M.w * 0.5f; M.my = M.y + 30 * M.s; M.moving = dragging = false; }
    }
    auto Hot = [&](int vk) {
        for (const auto& e : events) if (vk && e.type == InputEvent::Key && e.code == vk) return true;
        return false;
    };
    if (Hot(g_cfg.keyEdit) && !M.moving) {
        if (!open) { Input::SetMenuOpen(true); LayoutMenu(W, H); M.wasOpen = true; }
        StartMove(W, H);
    } else if (open) {
        for (const auto& e : events) MenuEvent(e, W, H);
    }
    // Grava ao fechar, nao a cada passo do controle.
    if (!Input::MenuOpen()) {
        if (M.dirty) { M.dirty = false; changed = true; }
        dragging = M.dragBar = M.moving = false;
    }
    M.wasOpen = Input::MenuOpen();
    if (Hot(g_cfg.keyToggle)) { g_cfg.enabled = !g_cfg.enabled; changed = true; }
    if (Hot(g_cfg.keyMode)) { g_cfg.mode = (g_cfg.mode + 1) % MODE_COUNT; changed = true; }
    if (Hot(g_cfg.keyPos)) { g_cfg.anchor = (g_cfg.anchor + 1) % ANCHOR_COUNT; changed = true; }
    if (Hot(g_cfg.keyBg)) { g_cfg.background = !g_cfg.background; changed = true; }
    if (Hot(g_cfg.keyReset)) ResetStats();
    if (changed) SaveConfig();
}

// ---------- janela ----------
HWND wnd = nullptr, menuWnd = nullptr, cursorWnd = nullptr;
bool shown = false, menuShown = false;

void HideMenu() {
    if (menuShown) { ShowWindow(menuWnd, SW_HIDE); ShowWindow(cursorWnd, SW_HIDE); menuShown = false; }
}

// Manda o bitmap atual para a janela em camadas, em (x, y) do cliente do jogo.
void Push(HWND w, HWND game, float x, float y, int bw, int bh, float opacity) {
    POINT dst{(LONG)x, (LONG)y}, src{0, 0};
    ClientToScreen(game, &dst);
    SIZE sz{bw, bh};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, (BYTE)std::lround(std::clamp(opacity, 0.0f, 1.0f) * 255), AC_SRC_ALPHA};
    GdiFlush();
    if (!UpdateLayeredWindow(w, nullptr, &dst, &sz, G.memDC, &src, 0, &bf, ULW_ALPHA)) {
        static int fails = 0;
        if (fails++ < 5) Log("UpdateLayeredWindow falhou: %lu", GetLastError());
    }
}
void BeginBitmap(int bw, int bh) {
    G.EnsureBitmap(bw, bh);
    RECT bind{0, 0, bw, bh};
    G.rt->BindDC(G.memDC, &bind);
    G.rt->BeginDraw();
    G.rt->Clear(D2D1::ColorF(0, 0, 0, 0));
}
void EndBitmap() { if (G.rt->EndDraw() == D2DERR_RECREATE_TARGET) Log("D2D: RECREATE_TARGET"); }

void ShowMenu(HWND game) {
    if (!menuWnd || !cursorWnd) return;
    if (M.moving) {
        // Faixa de ajuda no centro embaixo, ou em cima se o HUD estiver la.
        RECT cr;
        GetClientRect(game, &cr);
        const float s = M.s, pad = 14 * s;
        wchar_t title[128];
        swprintf(title, 128, L"%s     X %.0f  Y %.0f", Tr(T_MOVE_TITLE), lastX, lastY);
        const wchar_t* help = Tr(T_MOVE_HELP);
        const D2D1_SIZE_F a = G.Measure(title, 16 * s), b = G.Measure(help, 13 * s);
        const int bw = (int)std::ceil(std::max(a.width, b.width) + pad * 2), bh = (int)std::ceil(a.height + b.height + pad * 2);
        BeginBitmap(bw, bh);
        G.FillRound(0, 0, (float)bw, (float)bh, 10 * s, {0.047f, 0.039f, 0.086f, 0.92f});
        G.Text(title, 16 * s, (bw - a.width) / 2, pad, C_TEXT, false);
        G.Text(help, 13 * s, (bw - b.width) / 2, pad + a.height, C_DIM, false);
        EndBitmap();
        const float x = (cr.right - bw) / 2.0f;
        float y = cr.bottom - bh - 40 * s;
        if (lastY + lastH > y && lastX < x + bw && lastX + lastW > x) y = 40 * s;
        Push(menuWnd, game, x, y, bw, bh, 1);
    } else {
        const int bw = (int)std::ceil(M.w), bh = (int)std::ceil(M.h);
        BeginBitmap(bw, bh);
        DrawMenu();
        EndBitmap();
        Push(menuWnd, game, M.x, M.y, bw, bh, 1);
    }
    // Cursor proprio (o do sistema fica parado com o menu aberto).
    const int cs = (int)std::ceil(16 * M.s);
    BeginBitmap(cs, cs);
    G.FillRound(1, 1, cs - 2.0f, cs - 2.0f, cs / 2.0f, {0, 0, 0, 0.75f});
    G.FillRound(3, 3, cs - 6.0f, cs - 6.0f, cs / 2.0f, C_TEXT);
    EndBitmap();
    Push(cursorWnd, game, M.mx - cs / 2.0f, M.my - cs / 2.0f, cs, cs, 1);
    if (!menuShown) {
        ShowWindow(menuWnd, SW_SHOWNOACTIVATE);
        ShowWindow(cursorWnd, SW_SHOWNOACTIVATE);
        menuShown = true;
        Log("Menu aberto");
    }
}

void Hide() { if (shown) { ShowWindow(wnd, SW_HIDE); shown = false; } }

HWND CreateOverlay(HWND owner) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"ViceFPSOverlay";
        RegisterClassExW(&wc);
        reg = true;
    }
    // WS_EX_TRANSPARENT + LAYERED: cliques passam para o jogo. NOACTIVATE: nunca rouba o foco.
    return CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ViceFPSOverlay", L"ViceFPS",
                           WS_POPUP, 0, 0, 1, 1, owner, nullptr, GetModuleHandleW(nullptr), nullptr);
}

void Frame(HWND game, float dt) {
    RECT cr;
    GetClientRect(game, &cr);
    const float W = (float)cr.right, H = (float)cr.bottom;
    HandleKeys(game, W, H, dt);
    const bool visible = W >= 16 && H >= 16 && !IsIconic(game) && IsWindowVisible(game) && OurProcessFocused();
    struct MenuLast {  // depois do HUD, em qualquer saida da funcao
        HWND g; bool on;
        ~MenuLast() { if (on) ShowMenu(g); else HideMenu(); }
    } menuLast{game, visible && M.wasOpen};
    if (!g_cfg.enabled || W < 16 || H < 16 || IsIconic(game) || !IsWindowVisible(game) || !OurProcessFocused()) { Hide(); return; }

    static SysInfo sys;
    if (g_cfg.mode == MODE_FULL) Telemetry::Get(sys);

    Layout L;
    L.s = g_cfg.scale * std::max(0.5f, H / 1080.0f);
    L.sys = &sys;
    Build(L, sys, W, H);
    L.Measure();

    const float s = L.s;
    const bool panel = g_cfg.background;
    const float pad = (g_cfg.mode == MODE_COMPACT ? 7 : 11) * s, lineGap = 3 * s;
    float cw = 0, ch = 0;
    for (size_t i = 0; i < L.rows.size(); ++i) { cw = std::max(cw, L.rows[i].w); ch += L.rows[i].h + (i ? lineGap : 0); }
    const float hw = std::ceil(cw + pad * 2), hh = std::ceil(ch + pad * 2);

    const float m = g_cfg.margin * s;
    float x, y;
    switch (g_cfg.anchor) {
        case ANCHOR_TL: x = m; y = m; break;
        case ANCHOR_TC: x = (W - hw) / 2; y = m; break;
        case ANCHOR_TR: x = W - hw - m; y = m; break;
        case ANCHOR_BL: x = m; y = H - hh - m; break;
        case ANCHOR_BC: x = (W - hw) / 2; y = H - hh - m; break;
        case ANCHOR_BR: x = W - hw - m; y = H - hh - m; break;
        default: x = g_cfg.customX * W; y = g_cfg.customY * H; break;
    }
    x = std::round(std::clamp(x, 0.0f, std::max(0.0f, W - hw)));
    y = std::round(std::clamp(y, 0.0f, std::max(0.0f, H - hh)));
    lastX = x; lastY = y; lastW = hw; lastH = hh;

    // Bitmap = HUD + borda de edicao + dica (no modo de edicao).
    const float border = 4 * s;
    const int bw = (int)std::ceil(hw + border * 2), bh = (int)std::ceil(hh + border * 2);
    BeginBitmap(bw, bh);
    const float ox = border, oy = border;  // origem do HUD no bitmap
    const float rnd = 8 * s;
    if (panel) {
        G.FillRound(ox, oy, hw, hh, rnd, {0.047f, 0.039f, 0.086f, 0.94f});
        G.FillRound(ox, oy + rnd * 0.5f, 3 * s, hh - rnd, 1.5f * s, C_ACCENT);
    }
    float cy = oy + pad;
    for (const Row& r : L.rows) {
        const float x0 = ox + pad;
        switch (r.kind) {
            case ROW_GRAPH: DrawGraph(x0, cy, cw, r.h, s, panel); break;
            case ROW_CORES: DrawCores(x0, cy, r.h, s, sys.cores); break;
            case ROW_SEP: G.Line(x0, cy + r.h / 2, x0 + cw, cy + r.h / 2, {1, 1, 1, panel ? 0.16f : 0.35f}, 1.0f * s); break;
            default: {
                float tx = x0;
                for (int k = 0; k < r.n; ++k) {
                    const Seg& g = r.segs[k];
                    G.Text(g.t, g.size, tx, cy + r.h - g.h, g.c, !panel);  // alinha pela base
                    tx += g.w + L.Gap();
                }
            }
        }
        cy += r.h + lineGap;
    }
    if (M.moving) G.StrokeRound(ox - 2, oy - 2, hw + 4, hh + 4, rnd, C_ACCENT, 2.0f * s);
    EndBitmap();
    Push(wnd, game, x - ox, y - oy, bw, bh, g_cfg.opacity);
    if (!shown) { ShowWindow(wnd, SW_SHOWNOACTIVATE); shown = true; }
}

DWORD WINAPI Thread(LPVOID) {
    if (!G.Init()) { Log("Direct2D falhou ao iniciar"); return 0; }
    HWND game = nullptr;
    ULONGLONG lastFind = 0, lastSample = 0, lastLog = 0;
    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    F.resetAt = GetTickCount64();
    for (;;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        const ULONGLONG t = GetTickCount64();
        if (!game || !IsWindow(game)) {
            for (HWND* w : {&menuWnd, &cursorWnd}) if (*w) { DestroyWindow(*w); *w = nullptr; }
            menuShown = false;
            Input::SetMenuOpen(false);
            if (wnd) { DestroyWindow(wnd); wnd = nullptr; shown = false; }
            game = nullptr;
            if (t - lastFind > 1000) {
                lastFind = t;
                if ((game = FindGameWindow())) {
                    wnd = CreateOverlay(game);
                    menuWnd = CreateOverlay(game);
                    cursorWnd = CreateOverlay(game);
                    wchar_t title[128]{};
                    GetClassNameW(game, title, 128);
                    Log("Janela do jogo: %p classe '%ls', overlay %p", game, title, wnd);
                    if (!wnd) game = nullptr;
                }
            }
            Sleep(100);
            continue;
        }
        if (t - lastSample >= (ULONGLONG)g_cfg.updateMs) {
            lastSample = t;
            Sample(game);
            if (t - lastLog > 30000) {
                lastLog = t;
                Log("fps: titulo ok=%d %.1f fps %.1f ms | fg=%d base %.1f saida %.1f", F.cur.ok, F.cur.fps, F.cur.ms, F.cur.fg,
                    F.cur.fgReal, F.cur.fgOut);
            }
        }
        QueryPerformanceCounter(&now);
        const float dt = (float)((now.QuadPart - prev.QuadPart) / (double)freq.QuadPart);
        prev = now;
        Frame(game, std::min(dt, 0.1f));
        Sleep(Input::MenuOpen() ? 16 : 50);  // 20 Hz parado, 60 Hz editando
    }
}

}  // namespace

void Overlay::Start() {
    if (HANDLE h = CreateThread(nullptr, 0, Thread, nullptr, 0, nullptr)) CloseHandle(h);
}
