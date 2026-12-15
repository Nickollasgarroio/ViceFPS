cmake_minimum_required(VERSION 3.20)
project(ViceFPS C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")  # sem dependencia do VC++ redist

# v2: HUD numa janela propria (Direct2D), sem hooks na swapchain do jogo. MinHook: so para observar a contagem do frame generation.
add_library(ViceFPS MODULE src/main.cpp src/config.cpp src/telemetry.cpp src/fpssource.cpp src/overlay.cpp
    src/fgcount.cpp src/input.cpp src/lang.cpp third_party/minhook/src/buffer.c third_party/minhook/src/hook.c
    third_party/minhook/src/trampoline.c third_party/minhook/src/hde/hde64.c)
set_target_properties(ViceFPS PROPERTIES PREFIX "" SUFFIX ".asi")
target_include_directories(ViceFPS PRIVATE src)
target_compile_definitions(ViceFPS PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
target_compile_options(ViceFPS PRIVATE /utf-8 /W3 /EHsc)
target_link_libraries(ViceFPS PRIVATE d2d1 dwrite dxgi pdh psapi user32 gdi32)

add_executable(vicefps_host test/host.cpp)  # teste fora do jogo
target_compile_definitions(vicefps_host PRIVATE UNICODE _UNICODE)

# Teste do menu (F1) e do frame gen com um Streamline falso.
add_library(fake_sl SHARED test/fake_sl.cpp)
set_target_properties(fake_sl PROPERTIES OUTPUT_NAME "sl.interposer")
add_executable(menu_test test/menu_test.cpp)
target_compile_definitions(menu_test PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(menu_test PRIVATE user32 gdi32)
