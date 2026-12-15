// Telemetria do sistema numa thread separada (500 ms), para nao pesar no frame:
// GPU via NVML (NVIDIA, carregado dinamicamente), VRAM via DXGI, CPU via PDH, RAM via Win32.
#include "vicefps.h"
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <algorithm>
#include <mutex>

namespace {

// --- NVML (assinaturas minimas, sem depender do SDK) ---
typedef int nvmlReturn_t;
typedef struct nvmlDevice_st* nvmlDevice_t;
struct nvmlUtilization_t { unsigned gpu, memory; };
struct nvmlMemory_t { unsigned long long total, free, used; };

struct Nvml {
    HMODULE dll = nullptr;
    nvmlDevice_t dev = nullptr;
    nvmlReturn_t (*Init)() = nullptr;
    nvmlReturn_t (*GetCount)(unsigned*) = nullptr;
    nvmlReturn_t (*GetHandle)(unsigned, nvmlDevice_t*) = nullptr;
    nvmlReturn_t (*GetName)(nvmlDevice_t, char*, unsigned) = nullptr;
    nvmlReturn_t (*GetUtil)(nvmlDevice_t, nvmlUtilization_t*) = nullptr;
    nvmlReturn_t (*GetTemp)(nvmlDevice_t, int, unsigned*) = nullptr;
    nvmlReturn_t (*GetClock)(nvmlDevice_t, int, unsigned*) = nullptr;
    nvmlReturn_t (*GetPower)(nvmlDevice_t, unsigned*) = nullptr;
    nvmlReturn_t (*GetFan)(nvmlDevice_t, unsigned*) = nullptr;
    nvmlReturn_t (*GetMem)(nvmlDevice_t, nvmlMemory_t*) = nullptr;
    std::string name;
} nv;

template <class F> static bool Bind(F& fn, const char* name) {
    fn = reinterpret_cast<F>(GetProcAddress(nv.dll, name));
    return fn != nullptr;
}

bool InitNvml(const std::wstring& adapterDesc) {
    nv.dll = LoadLibraryW(L"nvml.dll");
    if (!nv.dll) nv.dll = LoadLibraryW(L"C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
    if (!nv.dll) { Log("NVML nao encontrado (GPU nao NVIDIA?)"); return false; }
    bool ok = Bind(nv.Init, "nvmlInit_v2") && Bind(nv.GetCount, "nvmlDeviceGetCount_v2") &&
              Bind(nv.GetHandle, "nvmlDeviceGetHandleByIndex_v2") && Bind(nv.GetName, "nvmlDeviceGetName") &&
              Bind(nv.GetUtil, "nvmlDeviceGetUtilizationRates") && Bind(nv.GetTemp, "nvmlDeviceGetTemperature") &&
              Bind(nv.GetClock, "nvmlDeviceGetClockInfo");
    Bind(nv.GetPower, "nvmlDeviceGetPowerUsage");
    Bind(nv.GetFan, "nvmlDeviceGetFanSpeed");
    Bind(nv.GetMem, "nvmlDeviceGetMemoryInfo");
    if (!ok || nv.Init() != 0) { Log("NVML falhou ao iniciar"); return false; }
    unsigned count = 0;
    nv.GetCount(&count);
    // Mais de uma GPU NVIDIA: escolhe a que tem o mesmo nome do adaptador do jogo.
    for (unsigned i = 0; i < count; ++i) {
        nvmlDevice_t d;
        if (nv.GetHandle(i, &d) != 0) continue;
        char n[96]{};
        nv.GetName(d, n, sizeof(n));
        std::wstring wn(n, n + strlen(n));
        if (!nv.dev || (!adapterDesc.empty() && adapterDesc.find(wn) != std::wstring::npos)) { nv.dev = d; nv.name = n; }
    }
    Log("NVML ok: %s", nv.name.c_str());
    return nv.dev != nullptr;
}

// --- PDH (CPU) ---
PDH_HQUERY q = nullptr;
PDH_HCOUNTER cTotal = nullptr, cCores = nullptr, cPerf = nullptr;
float baseMHz = 0;

void InitPdh() {
    if (PdhOpenQueryW(nullptr, 0, &q) != ERROR_SUCCESS) return;
    // "% Processor Utility" e o que o Gerenciador de Tarefas mostra; "% Processor Time" e o fallback.
    if (PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Utility", 0, &cTotal) != ERROR_SUCCESS)
        PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Time", 0, &cTotal);
    if (PdhAddEnglishCounterW(q, L"\\Processor Information(*)\\% Processor Utility", 0, &cCores) != ERROR_SUCCESS)
        PdhAddEnglishCounterW(q, L"\\Processor Information(*)\\% Processor Time", 0, &cCores);
    PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Performance", 0, &cPerf);
    PdhCollectQueryData(q);
}

std::string CpuName() {
    HKEY k;
    std::string out;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        char buf[128]{};
        DWORD sz = sizeof(buf);
        if (RegQueryValueExA(k, "ProcessorNameString", nullptr, nullptr, (BYTE*)buf, &sz) == ERROR_SUCCESS) out = buf;
        DWORD mhz = 0;
        sz = sizeof(mhz);
        if (RegQueryValueExW(k, L"~MHz", nullptr, nullptr, (BYTE*)&mhz, &sz) == ERROR_SUCCESS) baseMHz = (float)mhz;
        RegCloseKey(k);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    size_t s = out.find_first_not_of(' ');
    return s == std::string::npos ? out : out.substr(s);
}

double Fmt(PDH_HCOUNTER c) {
    PDH_FMT_COUNTERVALUE v{};
    if (!c || PdhGetFormattedCounterValue(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &v) != ERROR_SUCCESS) return -1;
    return v.doubleValue;
}

void ReadCores(std::vector<float>& out) {
    out.clear();
    if (!cCores) return;
    DWORD bytes = 0, n = 0;
    if (PdhGetFormattedCounterArrayW(cCores, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bytes, &n, nullptr) != PDH_MORE_DATA) return;
    std::vector<BYTE> buf(bytes);
    auto* items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
    if (PdhGetFormattedCounterArrayW(cCores, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &bytes, &n, items) != ERROR_SUCCESS) return;
    // Instancias "grupo,nucleo" (ex: "0,12"); ignora os totais e ordena pelo indice numerico.
    std::vector<std::pair<int, float>> v;
    for (DWORD i = 0; i < n; ++i) {
        const wchar_t* name = items[i].szName;
        if (wcsstr(name, L"_Total")) continue;
        const wchar_t* comma = wcschr(name, L',');
        int g = _wtoi(name), c = comma ? _wtoi(comma + 1) : 0;
        v.push_back({g * 1024 + c, (float)std::clamp(items[i].FmtValue.doubleValue, 0.0, 100.0)});
    }
    std::sort(v.begin(), v.end());
    for (auto& p : v) out.push_back(p.second);
}

// --- DXGI (VRAM do processo) ---
IDXGIAdapter3* adapter = nullptr;
std::mutex mtx;
SysInfo info;
LUID pendingLuid{};
bool luidChanged = false;

void OpenAdapter(const LUID* luid, std::wstring* descOut) {
    IDXGIFactory4* f = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) return;
    IDXGIAdapter3* a = nullptr;
    if (luid) f->EnumAdapterByLuid(*luid, IID_PPV_ARGS(&a));
    if (!a) {
        IDXGIAdapter1* a1 = nullptr;
        if (SUCCEEDED(f->EnumAdapters1(0, &a1))) { a1->QueryInterface(IID_PPV_ARGS(&a)); a1->Release(); }
    }
    f->Release();
    if (!a) return;
    if (adapter) adapter->Release();
    adapter = a;
    DXGI_ADAPTER_DESC1 d{};
    if (descOut && SUCCEEDED(a->GetDesc1(&d))) *descOut = d.Description;
}

DWORD WINAPI Thread(LPVOID) {
    std::wstring desc;
    OpenAdapter(nullptr, &desc);
    bool nvOk = InitNvml(desc);
    InitPdh();
    std::string cpu = CpuName();
    for (;;) {
        Sleep(500);
        SysInfo s;
        {
            std::lock_guard<std::mutex> lk(mtx);
            if (luidChanged) { luidChanged = false; LUID l = pendingLuid; OpenAdapter(&l, nullptr); }
        }
        if (nvOk) {
            s.gpuOk = true;
            s.gpuName = nv.name;
            nvmlUtilization_t u{};
            if (nv.GetUtil(nv.dev, &u) == 0) s.gpuUtil = u.gpu;
            nv.GetTemp(nv.dev, 0, &s.gpuTemp);
            nv.GetClock(nv.dev, 0, &s.gpuClock);
            nv.GetClock(nv.dev, 2, &s.gpuMemClock);
            unsigned mw = 0;
            if (nv.GetPower && nv.GetPower(nv.dev, &mw) == 0) s.gpuPowerW = mw / 1000.0f;
            if (nv.GetFan) nv.GetFan(nv.dev, &s.gpuFan);
            nvmlMemory_t m{};
            if (nv.GetMem && nv.GetMem(nv.dev, &m) == 0) { s.vramNvml = true; s.vramUsed = m.used; s.vramTotal = m.total; }
        }
        if (adapter) {
            DXGI_QUERY_VIDEO_MEMORY_INFO vi{};
            if (SUCCEEDED(adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vi))) {
                s.vramDxgi = true; s.vramProc = vi.CurrentUsage; s.vramBudget = vi.Budget;
            }
        }
        if (q && PdhCollectQueryData(q) == ERROR_SUCCESS) {
            double t = Fmt(cTotal), p = Fmt(cPerf);
            if (t >= 0) { s.cpuOk = true; s.cpuUtil = (float)std::clamp(t, 0.0, 100.0); }
            if (p > 0 && baseMHz > 0) s.cpuMHz = (float)(baseMHz * p / 100.0);
            ReadCores(s.cores);
        }
        s.cpuName = cpu;
        MEMORYSTATUSEX ms{sizeof(ms)};
        if (GlobalMemoryStatusEx(&ms)) { s.ramTotal = ms.ullTotalPhys; s.ramUsed = ms.ullTotalPhys - ms.ullAvailPhys; }
        PROCESS_MEMORY_COUNTERS_EX pm{};
        if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof(pm))) s.ramProc = pm.WorkingSetSize;
        std::lock_guard<std::mutex> lk(mtx);
        info = std::move(s);
    }
}

}  // namespace

void Telemetry::Start() {
    if (HANDLE h = CreateThread(nullptr, 0, Thread, nullptr, 0, nullptr)) {
        SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL);
        CloseHandle(h);
    }
}

void Telemetry::SetAdapter(LUID luid) {
    std::lock_guard<std::mutex> lk(mtx);
    pendingLuid = luid;
    luidChanged = true;
}

void Telemetry::Get(SysInfo& out) {
    std::lock_guard<std::mutex> lk(mtx);
    out = info;
}
