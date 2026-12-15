// ViceFPS.ini: criado com valores padrao e comentarios na primeira execucao.
#include "vicefps.h"
#include <vector>
#include <cstdio>
#include <cwchar>

Config g_cfg;

static std::wstring IniPath() { return ModuleDir() + L"\\ViceFPS.ini"; }

static const wchar_t* kTemplate =
    L"; ViceFPS.ini - configuração do overlay\r\n"
    L"; Teclas aceitam nome (F1..F12) ou código virtual (ex: 0x70). Lista: https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes\r\n"
    L"\r\n"
    L"[ViceFPS]\r\n"
    L"; Idioma / language: auto, pt, en, es, it, ru\r\n"
    L"Language=auto\r\n"
    L"; 1 = HUD visível ao abrir o jogo\r\n"
    L"Enabled=1\r\n"
    L"; Modo: 0 = Compacto (só FPS), 1 = Normal, 2 = Detalhado (gráfico), 3 = Completo (toda a telemetria)\r\n"
    L"Mode=1\r\n"
    L"; Posição: 0 = Sup. esq., 1 = Sup. centro, 2 = Sup. dir., 3 = Inf. esq., 4 = Inf. centro, 5 = Inf. dir., 6 = Livre (CustomX/CustomY)\r\n"
    L"Position=0\r\n"
    L"; Posição livre, em fração da tela (0.0 a 1.0). Ajuste pelo menu: Mover com o mouse.\r\n"
    L"CustomX=0.020\r\n"
    L"CustomY=0.020\r\n"
    L"; Distância da borda nas posições fixas (px em 1080p)\r\n"
    L"Margin=16\r\n"
    L"; 1 = painel com fundo, 0 = sem fundo (texto com contorno)\r\n"
    L"Background=1\r\n"
    L"; Opacidade do overlay inteiro: 0.10 a 1.00\r\n"
    L"Opacity=0.80\r\n"
    L"; Escala do HUD (já se ajusta à resolução; 1.0 = padrão)\r\n"
    L"Scale=1.00\r\n"
    L"; Cores do FPS: verde acima de FpsGood, amarelo acima de FpsWarn, vermelho abaixo\r\n"
    L"FpsGood=60\r\n"
    L"FpsWarn=30\r\n"
    L"; Quantas amostras o gráfico de FPS mostra (uma a cada UpdateMs)\r\n"
    L"GraphFrames=120\r\n"
        L"; Intervalo de leitura do FPS (ms)\r\n"
    L"UpdateMs=500\r\n"
    L"; Mostrar relógio e tempo de sessão no modo Completo\r\n"
    L"ShowClock=1\r\n"
    L"\r\n"
    L"[Keys]\r\n"
    L"; Abre o menu do overlay (modo, posição, opacidade...)\r\n"
    L"Menu=F1\r\n"
    L"; Atalhos diretos, opcionais (0 = sem atalho)\r\n"
    L"; Liga/desliga o HUD\r\n"
    L"ToggleHud=0\r\n"
    L"; Troca o modo (Compacto > Normal > Detalhado > Completo)\r\n"
    L"CycleMode=0\r\n"
    L"; Troca a posição\r\n"
    L"CyclePosition=0\r\n"
    L"; Com fundo / sem fundo\r\n"
    L"ToggleBackground=0\r\n"
    L"; Mover com o mouse (o mesmo do menu)\r\n"
    L"EditPosition=0\r\n"
    L"; Zera mín/méd/máx e o gráfico\r\n"
    L"ResetStats=0\r\n";

// ---------- .ini em UTF-8 (o mod manager edita como texto UTF-8) ----------
// As APIs *PrivateProfileString so leem acentos em UTF-16; aqui lemos e gravamos linhas UTF-8,
// mexendo so nas chaves alteradas para preservar os comentarios. .ini antigo em UTF-16 e convertido.
static std::wstring FromUtf8(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size());
    return w;
}
static std::string ToUtf8(const std::wstring& w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr);
    return s;
}
static std::vector<std::wstring> ReadLines(const std::wstring& path, bool* wasUtf16 = nullptr) {
    std::string raw;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        char buf[4096];
        for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) raw.append(buf, n);
        fclose(f);
    }
    std::wstring text;
    const bool u16 = raw.size() >= 2 && (unsigned char)raw[0] == 0xFF && (unsigned char)raw[1] == 0xFE;
    if (u16) text.assign((const wchar_t*)(raw.data() + 2), (raw.size() - 2) / 2);
    else text = FromUtf8(raw.compare(0, 3, "\xEF\xBB\xBF") == 0 ? raw.substr(3) : raw);
    if (wasUtf16) *wasUtf16 = u16;
    std::vector<std::wstring> lines;
    for (size_t i = 0; i <= text.size();) {
        size_t j = text.find(L'\n', i);
        if (j == std::wstring::npos) j = text.size();
        std::wstring l = text.substr(i, j - i);
        if (!l.empty() && l.back() == L'\r') l.pop_back();
        if (j < text.size() || !l.empty()) lines.push_back(l);
        i = j + 1;
    }
    return lines;
}
static bool WriteLines(const std::wstring& path, const std::vector<std::wstring>& lines) {
    std::wstring text;
    for (const auto& l : lines) text += l + L"\r\n";
    const std::string out = ToUtf8(text);
    const std::wstring tmp = path + L".tmp";  // troca atomica: o mod manager nunca le um arquivo pela metade
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    if (fclose(f) != 0 || !ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        Log("Falha ao gravar %ls", path.c_str());
        return false;
    }
    return true;
}
static std::wstring Trim(const std::wstring& s) {
    const size_t a = s.find_first_not_of(L" \t"), b = s.find_last_not_of(L" \t");
    return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1);
}
// Linha de "key" dentro de [sec]; -1 se nao existe. *end = onde inserir na secao (ou -1 sem a secao).
static int FindKey(const std::vector<std::wstring>& lines, const wchar_t* sec, const wchar_t* key, int* end = nullptr) {
    bool in = false;
    int last = -1;
    for (int i = 0; i < (int)lines.size(); ++i) {
        const std::wstring t = Trim(lines[i]);
        if (t.size() >= 2 && t[0] == L'[') {
            in = _wcsicmp(Trim(t.substr(1, t.find(L']') - 1)).c_str(), sec) == 0;
            if (in) last = i;
            continue;
        }
        if (!in || t.empty() || t[0] == L';' || t[0] == L'#') continue;
        last = i;
        const size_t eq = t.find(L'=');
        if (eq != std::wstring::npos && _wcsicmp(Trim(t.substr(0, eq)).c_str(), key) == 0) return i;
    }
    if (end) *end = last;
    return -1;
}

static std::vector<std::wstring> g_ini;  // linhas lidas em LoadConfig

static void WriteTemplate(const std::wstring& path) {
    std::vector<std::wstring> lines;
    std::wstring t = kTemplate;
    for (size_t i = 0, j; (j = t.find(L"\r\n", i)) != std::wstring::npos; i = j + 2) lines.push_back(t.substr(i, j - i));
    WriteLines(path, lines);
}

static std::wstring ReadStr(const wchar_t* sec, const wchar_t* key, const wchar_t* def) {
    const int i = FindKey(g_ini, sec, key);
    if (i < 0) return def;
    std::wstring v = Trim(g_ini[i].substr(g_ini[i].find(L'=') + 1));
    if (v.size() >= 2 && v.front() == L'"' && v.back() == L'"') v = v.substr(1, v.size() - 2);
    return v;
}
static float ReadF(const wchar_t* sec, const wchar_t* key, float def) {
    std::wstring s = ReadStr(sec, key, L"");
    return s.empty() ? def : (float)_wtof(s.c_str());
}
static int ReadI(const wchar_t* sec, const wchar_t* key, int def) {
    std::wstring s = ReadStr(sec, key, L"");
    return s.empty() ? def : (int)wcstol(s.c_str(), nullptr, 0);
}
static int ReadKey(const wchar_t* key, int def) {
    std::wstring s = ReadStr(L"Keys", key, L"");
    if (s.empty()) return def;
    if ((s[0] == L'F' || s[0] == L'f') && s.size() > 1 && iswdigit(s[1])) {
        int n = _wtoi(s.c_str() + 1);
        if (n >= 1 && n <= 24) return VK_F1 + n - 1;
    }
    int v = (int)wcstol(s.c_str(), nullptr, 0);
    return (v >= 0 && v < 256) ? v : def;
}
template <class T> static T Clamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

void LoadConfig() {
    const std::wstring path = IniPath();
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) WriteTemplate(path);
    bool wasUtf16 = false;
    g_ini = ReadLines(path, &wasUtf16);
    if (wasUtf16 && WriteLines(path, g_ini)) Log("ViceFPS.ini convertido de UTF-16 para UTF-8");
    const wchar_t* S = L"ViceFPS";
    Config c;
    c.lang = LangFromCode(ReadStr(S, L"Language", L"auto").c_str());
    c.enabled = ReadI(S, L"Enabled", 1) != 0;
    c.mode = Clamp(ReadI(S, L"Mode", c.mode), 0, MODE_COUNT - 1);
    c.anchor = Clamp(ReadI(S, L"Position", c.anchor), 0, ANCHOR_COUNT - 1);
    c.customX = Clamp(ReadF(S, L"CustomX", c.customX), 0.0f, 1.0f);
    c.customY = Clamp(ReadF(S, L"CustomY", c.customY), 0.0f, 1.0f);
    c.margin = Clamp(ReadF(S, L"Margin", c.margin), 0.0f, 400.0f);
    c.background = ReadI(S, L"Background", 1) != 0;
    c.opacity = Clamp(ReadF(S, L"Opacity", c.opacity), 0.1f, 1.0f);
    c.scale = Clamp(ReadF(S, L"Scale", c.scale), 0.5f, 3.0f);
    c.fpsGood = ReadF(S, L"FpsGood", c.fpsGood);
    c.fpsWarn = ReadF(S, L"FpsWarn", c.fpsWarn);
    c.graphFrames = Clamp(ReadI(S, L"GraphFrames", c.graphFrames), 30, 1000);
    c.statsWindowSec = Clamp(ReadF(S, L"StatsWindowSec", c.statsWindowSec), 1.0f, 60.0f);
    c.updateMs = Clamp(ReadI(S, L"UpdateMs", c.updateMs), 50, 2000);
    c.showClock = ReadI(S, L"ShowClock", 1) != 0;
    c.keyMenu = ReadKey(L"Menu", c.keyMenu);
    if (!c.keyMenu) c.keyMenu = VK_F1;
    c.keyToggle = ReadKey(L"ToggleHud", c.keyToggle);
    if (c.keyToggle == c.keyMenu) c.keyToggle = 0;  // .ini antigo: F1 ligava/desligava o HUD
    c.keyMode = ReadKey(L"CycleMode", c.keyMode);
    c.keyPos = ReadKey(L"CyclePosition", c.keyPos);
    c.keyBg = ReadKey(L"ToggleBackground", c.keyBg);
    c.keyEdit = ReadKey(L"EditPosition", c.keyEdit);
    c.keyReset = ReadKey(L"ResetStats", c.keyReset);
    g_cfg = c;
    Log("Config: modo=%d posicao=%d fundo=%d escala=%.2f", c.mode, c.anchor, c.background, c.scale);
}

// Grava so o que muda pelo jogo, relendo o arquivo antes (pode ter sido editado pelo mod manager).
void SaveConfig() {
    const std::wstring path = IniPath();
    const wchar_t* S = L"ViceFPS";
    wchar_t b[32];
    std::vector<std::wstring> lines = ReadLines(path);
    auto W = [&](const wchar_t* k, const wchar_t* v) {
        int end = -1;
        const int i = FindKey(lines, S, k, &end);
        const std::wstring l = std::wstring(k) + L"=" + v;
        if (i >= 0) lines[i] = l;
        else if (end >= 0) lines.insert(lines.begin() + end + 1, l);
        else { lines.push_back(std::wstring(L"[") + S + L"]"); lines.push_back(l); }
    };
    W(L"Language", LangCode(g_cfg.lang));
    swprintf(b, 32, L"%d", g_cfg.enabled ? 1 : 0); W(L"Enabled", b);
    swprintf(b, 32, L"%d", g_cfg.mode); W(L"Mode", b);
    swprintf(b, 32, L"%d", g_cfg.anchor); W(L"Position", b);
    swprintf(b, 32, L"%.5f", g_cfg.customX); W(L"CustomX", b);
    swprintf(b, 32, L"%.5f", g_cfg.customY); W(L"CustomY", b);
    swprintf(b, 32, L"%d", g_cfg.background ? 1 : 0); W(L"Background", b);
    swprintf(b, 32, L"%.2f", g_cfg.opacity); W(L"Opacity", b);
    swprintf(b, 32, L"%.2f", g_cfg.scale); W(L"Scale", b);
    WriteLines(path, lines);
    g_ini = std::move(lines);
}
