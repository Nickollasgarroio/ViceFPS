# ViceFPS

Overlay de FPS e telemetria para o **VODKA**, carregado como plugin `.asi` pelo **VISE**.

> 🇬🇧 English summary [below](#english).

O HUD é desenhado numa **janela própria** (Direct2D), transparente e que deixa o clique passar. Ele **não mexe na swapchain do jogo**, então convive com DLSS-G / Streamline, XeSS-FG e RTXMFG sem conflito.

## Prints

| HUD com frame generation (modo Detalhado) | Menu in-game (F1) |
|---|---|
| ![HUD com frame generation](docs/img/hud-frame-gen.png) | ![Menu do ViceFPS](docs/img/menu.png) |

## Recursos

- FPS e frametime, com cores (verde / amarelo / vermelho) por limites configuráveis
- Mín / média / máx, 1% low e 0,1% low numa janela de tempo configurável
- Gráfico de FPS
- **Frame generation**: mostra FPS base e FPS gerado (DLSS-G, XeSS-FG, RTXMFG)
- GPU (NVIDIA, via NVML): uso, temperatura, clock, clock de memória, fan, consumo, VRAM total
- VRAM do processo e orçamento (DXGI)
- CPU: nome, uso geral, uso por núcleo, clock
- RAM do sistema e do processo
- Relógio e tempo de sessão
- Menu in-game (**F1**) com mouse: modo, posição, opacidade, fundo, escala, idioma, mover com o mouse
- 4 modos: **Compacto** (só FPS), **Normal**, **Detalhado** (gráfico), **Completo** (toda a telemetria)
- 7 posições: cantos, centros superior/inferior ou livre
- Idiomas: Português, English, Español, Italiano, Русский (`auto` segue o Windows)
- Sem dependência do VC++ Redistributable

## Requisitos

- Windows 10/11 x64
- VODKA com **VISE** instalado
- GPU NVIDIA para a telemetria completa de GPU (em outras placas o resto funciona; a GPU aparece como indisponível)

## Instalação

1. Baixe o `ViceFPS.zip` em [Releases](../../releases).
2. Copie `ViceFPS.asi` para a pasta `plugins` do VISE (a pasta que tem o `vise.ini`).
3. Abra o jogo. Na primeira execução é criado o `ViceFPS.ini` ao lado do `.asi`.
4. Aperte **F1** para abrir o menu.

Para desativar: renomeie para `ViceFPS.asi.disabled` (ou use o Mod Manager do VODKA).

## Configuração (`ViceFPS.ini`)

O arquivo é UTF-8 e pode ser editado pelo menu, à mão ou pelo Mod Manager. Comentários são preservados.

### `[ViceFPS]`

| Chave | Padrão | Descrição |
|---|---|---|
| `Language` | `auto` | `auto`, `pt`, `en`, `es`, `it`, `ru` |
| `Enabled` | `1` | HUD visível ao abrir o jogo |
| `Mode` | `1` | `0` Compacto, `1` Normal, `2` Detalhado, `3` Completo |
| `Position` | `0` | `0` sup. esq., `1` sup. centro, `2` sup. dir., `3` inf. esq., `4` inf. centro, `5` inf. dir., `6` livre |
| `CustomX` / `CustomY` | `0.020` | Posição livre, fração da tela (0.0–1.0) |
| `Margin` | `16` | Distância da borda (px em 1080p) |
| `Background` | `1` | Painel com fundo (`0` = só texto com contorno) |
| `Opacity` | `0.80` | Opacidade do overlay (0.10–1.00) |
| `Scale` | `1.00` | Escala do HUD (0.5–3.0); já se ajusta à resolução |
| `FpsGood` / `FpsWarn` | `60` / `30` | Limites das cores do FPS |
| `GraphFrames` | `120` | Amostras no gráfico (30–1000) |
| `StatsWindowSec` | `10` | Janela (s) de 1% low, 0,1% low e média (1–60) |
| `UpdateMs` | `500` | Intervalo de leitura do FPS em ms (50–2000) |
| `ShowClock` | `1` | Relógio e tempo de sessão no modo Completo |

### `[Keys]`

Aceitam nome (`F1`..`F12`) ou [código virtual](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes) (ex.: `0x70`). `0` = sem atalho.

| Chave | Padrão | Ação |
|---|---|---|
| `Menu` | `F1` | Abre/fecha o menu |
| `ToggleHud` | `0` | Liga/desliga o HUD |
| `CycleMode` | `0` | Próximo modo |
| `CyclePosition` | `0` | Próxima posição |
| `ToggleBackground` | `0` | Com/sem fundo |
| `EditPosition` | `0` | Mover com o mouse |
| `ResetStats` | `0` | Zera mín/méd/máx e o gráfico |

## Como funciona

| Dado | Fonte |
|---|---|
| FPS / frametime | Título da janela do VODKA (sem hook) |
| Quadros gerados | Hook (MinHook) só de **leitura** em `slDLSSGGetState` / `xefgSwapChainGetLastPresentStatus`, que o VODKA já chama a cada quadro; ou `RTXMFG-Universal.status.json` |
| GPU | NVML (`nvml.dll` do driver NVIDIA) |
| VRAM do processo | DXGI `QueryVideoMemoryInfo` |
| CPU / RAM | PDH e PSAPI |

Log em `ViceFPS.log`, ao lado do `.asi`.

## Compilar

Requer Visual Studio 2022 (C++ desktop) e CMake ≥ 3.20. Clone com submódulos:

```powershell
git clone --recursive https://github.com/Nickollasgarroio/ViceFPS.git
```

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target ViceFPS
# saída: build/Release/ViceFPS.asi
```

Alvos de teste (fora do jogo): `vicefps_host` (carrega o `.asi` numa janela), `menu_test` + `fake_sl` (menu e frame generation com um Streamline falso).

O CI ([`.github/workflows/build.yml`](.github/workflows/build.yml)) compila a cada push e publica o `ViceFPS.zip` como Release ao criar uma tag `v*`.

## Estrutura

```
src/
  main.cpp       entrada do .asi, log, thread de inicialização
  config.cpp     leitura/gravação do ViceFPS.ini (UTF-8)
  fpssource.cpp  FPS pelo título da janela + status do RTXMFG
  fgcount.cpp    contagem de quadros gerados (DLSS-G / XeSS-FG)
  telemetry.cpp  GPU, CPU, RAM, VRAM
  input.cpp      teclado e mouse
  overlay.cpp    janelas do HUD e do menu (Direct2D / DirectWrite)
  lang.cpp       traduções
test/            programas de teste
third_party/minhook
```

## Licença

[MIT](LICENSE). MinHook: BSD 2-Clause.

Projeto independente; não contém arquivos do jogo e não é afiliado ao desenvolvedor ou à publicadora.

---

## English

**ViceFPS** is an FPS and telemetry overlay for **VODKA**, loaded as a `.asi` plugin by **VISE**. It draws in its own transparent, click-through Direct2D window and never touches the game's swapchain, so it works alongside DLSS-G / Streamline, XeSS-FG and RTXMFG.

![HUD](docs/img/hud-frame-gen.png)

**Features:** FPS/frametime with color thresholds, min/avg/max, 1% and 0.1% lows, FPS graph, base vs. generated FPS with frame generation, NVIDIA GPU stats (NVML), process VRAM (DXGI), CPU per-core usage, RAM, clock and session time. In-game menu on **F1** (mouse driven). 4 modes, 7 positions, 5 languages (PT, EN, ES, IT, RU).

**Install:** download `ViceFPS.zip` from [Releases](../../releases), copy `ViceFPS.asi` into VISE's `plugins` folder (next to `vise.ini`), start the game and press **F1**. `ViceFPS.ini` is created on first run; see the tables above for every key.

**Build:** VS 2022 + CMake 3.20 — `cmake -S . -B build -A x64 && cmake --build build --config Release --target ViceFPS`.

**License:** MIT.
