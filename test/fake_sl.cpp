// Streamline falso para o teste: cada quadro do "jogo" vira 2 na tela.
#include <windows.h>
#include <cstdint>
extern "C" __declspec(noinline) int FakeGetState(const void*, void* st, const void*) { *(volatile uint32_t*)((char*)st + 48) = 2; return 0; }
extern "C" __declspec(dllexport) int slGetFeatureFunction(uint32_t f, const char*, void** out) { if (f != 1000) return 1; *out = (void*)&FakeGetState; return 0; }
