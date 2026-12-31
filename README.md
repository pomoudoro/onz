```text
 ██████╗ ███╗   ██╗███████╗
██╔═══██╗████╗  ██║╚══███╔╝
██║   ██║██╔██╗ ██║  ███╔╝
██║   ██║██║╚██╗██║ ███╔╝
╚██████╔╝██║ ╚████║███████╗
 ╚═════╝ ╚═╝  ╚═══╝╚══════╝
```

**ONZ / CS2** · `de primeira.` · cheat externo **read-only** com mira por input humanizado.

[![CI](https://github.com/pomoudoro/onz/actions/workflows/ci.yml/badge.svg)](https://github.com/pomoudoro/onz/actions/workflows/ci.yml)

> Licença: **GPL-3.0** · build alvo: `27459479` (Patch 1.42.0.2, 16/12/2026)
> Escopo v0.2 (S2): leitura externa read-only + mira humanizada + RCS/scope/triggerbot + hub/instalador. Sem escrita em memória, sem injeção, sem hook, sem driver.

## Estado

| Etapa | Estado |
|---|---|
| **S0** — destravar (toolchain, repo, `build.json`) | ✅ concluído |
| **S1** — v0.1 só mira (`onz-core`) | ✅ concluído — S1.1–S1.10: gate 2 pontas + smoke 7/7, offsets 19 globais/39 campos, alvo/FOV/histerese, ossos, mira `SendInput` calibrada, humanizer v1, config/stats e 3 sessões offline (71.4% hits, 10 kills HS, reação 186 ms, aquisição 351 ms, erro 0.38°) |
| **S2** — v0.2 cara de produto (`onz-panel`, `onz-hub`, RCS/spray, triggerbot, perfis finos por arma, AWP scope/noscope, ESP/skeleton) | 🔄 em andamento — S2.1 `onz-panel` reescrito em Dear ImGui + D3D11 com 6 abas (AIM/VISUAL/WORLD/CONFIG/AC/INFO), editor de config/presets/hotkeys via named pipe `\\.\pipe\onz-core` (core dono do config, hot-swap em runtime), HUD stats, ESP e toggle stream-proof F8 — [docs/panel.md](docs/panel.md); S2.2 mira precisa (humanizer v2 + lead + config v2); S2.3 perfis por arma (AK/M4/AWP/SSG/pistol/Deagle) + RCS + scope auto + triggerbot validados offline (config v3) + `onz-hub` Tauri 2 (onboarding, tray, updater assinado, feed de offsets Ed25519) + instalador Inno Setup `ONZ-Setup-0.2.0.exe` validado; refinamentos v0.2/config v4 (keybinds/panic, override humano, visibilidade, mix de ossos, lead por velocidade real, presets casual/pro/streamer/rage, testes C++ e hub 8/8) e refinamentos v5 (suavidade da mira: QPC, perfil em sino, envelope dos desvios, tremor senoidal, feedforward, override por janela acumulada 2,5°/80 ms, config v5 com migração v4→v5, hub v5, presets v5, pacote `ONZ-Setup-0.2.0.exe` reassinado) e S2.4 hardening/auditoria estilo-VAC (scanner próprio read-only `tools/hardening_audit.py`, strings neutras, zero telemetria — [docs/hardening.md](docs/hardening.md)) concluídos; S2.2 WORLD concluído (C4/timer/defuse/site, granadas e armas no chão, regras da rodada no core/status/painel + overlay, VISUAL com armadura/skip dormant/estilo e cor da caixa/distância máxima; offsets 19 globais + 71 campos) — ver [docs/checklist-melhorias.md](docs/checklist-melhorias.md); falta a validação ao vivo com input físico |
| **S3** — v1.0 público + research (raycast/visibilidade, ...) | ⏳ |

## Começar aqui

1. Baixe o instalador na página de [Releases](https://github.com/pomoudoro/onz/releases/latest) (per-user em `%LOCALAPPDATA%\Programs\ONZ`, sem admin) — ou compile com `.\tools\package_release.ps1` e rode `dist\ONZ-Setup-0.2.0.exe`; também é possível rodar `hub\src-tauri\target\release\onz-hub.exe` após o build.
2. Abra o **ONZ Hub**: na aba **Início** só fica expandido o passo ativo; cards concluídos, parados ou offline viram uma linha compacta (título + resumo + badge) e expandem com um clique — ou sozinhos quando o estado muda (CS2 aberto, sessão anexada, atualização disponível).
3. Abra o CS2 e clique em **Jogar agora (anexar)** no hero. Em **Configuração** ajuste mira/humanizer/RCS/scope/triggerbot, escolha um preset e configure as teclas em **Teclas & panic**.
4. Teclas padrão: mira `xbutton2` (`hold`), triggerbot `xbutton1` (`hold`) e panic `end`. Em **Teclas & panic**, clique em **Capturar** e aperte a tecla/botão (o backend Rust lê `GetAsyncKeyState`; os botões laterais `XButton1`/`XButton2` do mouse funcionam); `Esc` ou **Cancelar** cancela, e clique esquerdo/direito do mouse são reservados. Também dá para digitar direto: `xbutton1/2` (`x1/x2/mouse4/mouse5`), `mbutton`, `end/home/insert/delete/pgup/pgdn/pause/scroll/capslock/numlock/tab/space/enter/esc/backspace`, setas (`up/down` e `up_arrow/down_arrow/left_arrow/right_arrow`), `shift/ctrl/alt` (+ `l/r`), `f1..f16`, letras e dígitos; `always` só vale em modo `always` (e não no panic). **Restaurar padrão** repõe as binds do `default.json` no formulário; **Salvar e aplicar** grava em `config\local.json`.

## Arquitetura (B1)

```text
        ┌──────────────────────────── cs2.exe ────────────────────────────┐
        │  VAC usermode (scanner in-process) · VAC Live/VACnet (servidor) │
        └───────────────▲─────────────────────────────────────────────────┘
                        │ PROCESS_VM_READ + ReadProcessMemory (SÓ leitura)
        ┌───────────────┴──────────────┐        ┌───────────────────────────┐
        │ onz-core.exe (C++20 x64)     │◄──────►│ onz-panel.exe             │
        │ proc → build gate → offsets  │ pipe   │ ImGui + D3D11: 6 abas,    │
        │ → entities → alvo → humanizer│ status │ editor/presets, HUD, ESP, │
        │ RCS · scope · triggerbot     │ config │ F8 stream-proof (read-only)│
        └───────────────┬──────────────┘        └───────────────────────────┘
                        │ SendInput relativo              ▲
                        ▼                                 │ spawn + --stop-event
                   mouse do Windows ──► câmera do jogo   │
                                  ┌──────────────────────┴────────────────┐
                                  │ onz-hub.exe (Tauri 2, Rust)           │
                                  │ onboarding · tray · updater assinado  │
                                  │ feed de offsets Ed25519 · check_build │
                                  └───────────────────────────────────────┘
```

Contratos invioláveis:

- nunca abrir `PROCESS_VM_WRITE` / `VM_OPERATION`; sem `WriteProcessMemory`, sem injeção, sem hook;
- build gate em duas pontas: **disco** (sha256 de `cs2.exe`/`client.dll`/`engine2.dll` + `csgo/steam.inf`) e **runtime** (`dwBuildNumber` + `signOnState`); divergência = não anexa;
- nenhuma escrita de `dwViewAngles`; a mira é sempre mouse;
- `IMemoryReader` plugável (`UsermodeReader` no v0.1; driver é research de S3);
- painel ↔ core: **o core é dono** do loop e do `config/default.json`; o painel lê status e edita config por named pipe `\\.\pipe\onz-core` (S2).

## Estrutura

```text
CMakeLists.txt / CMakePresets.json   build x64 (Ninja + MSVC 14.44, /MT)
offsets/builds/27459479/build.json   build alvo: hashes, steam.inf, manifest
config/default.json                  config versionada v5 (mira, humanizer, RCS/scope/triggerbot, keys)
config/presets/*.json                presets v5: casual, pro, streamer, rage
tools/devshell.ps1                   inicializa MSVC + Windows SDK na sessão
tools/bootstrap_sdk.ps1              Windows SDK C++ via NuGet (sem admin)
tools/build_offsets.py               pipeline de offsets (S1.3b)
tools/validate_offline.py            harness externo de validação em bots (fora do produto)
tools/hardening_audit.py             auditoria S2.4 read-only (módulos, RX, IAT, handles, telemetria)
src/core/                            onz-core.exe (C++20, Win32, namespace onz::)
  mem/ proc/ gate/ offsets/          leitura read-only, gate de disco + runtime
  entities/ target/ aim/ human/      pawns/ossos/armas, seleção, SendInput, humanizer
  input/                             keybinds (hold/toggle/always) + panic
  assist/                            RCS, scope controller (AWP/SSG) e triggerbot
  config/ stats/                     config JSON e estatísticas de sessão
src/panel/                            onz-panel.exe (overlay Dear ImGui + D3D11, menu 6 abas, IPC)
src/core/ipc/                        named pipe JSON core ↔ painel (CoreIpcServer/IpcClient)
tests/core_tests.cpp                 testes C++ do core (10 grupos, registrado no CTest)
hub/                                 onz-hub (Tauri 2): UI estática + backend Rust + tray/updater
installer/onz.iss                     instalador Inno Setup per-user (sem admin)
tools/package_release.ps1             build + stage + ISCC + assinatura minisign/latest.json
tools/sign_offsets_feed.py            manifesto Ed25519 do feed de offsets
.github/workflows/ci.yml              CI (Windows): build C++, testes C++, testes Rust do hub e hardening estático
docs/offsets.md                      pipeline/REA dos offsets da build
docs/hub.md                          arquitetura do hub, feed assinado, updater, instalador e evidências
docs/panel.md                        arquitetura do painel ImGui/D3D11, abas, protocolo IPC e limites (S2.1)
docs/validation.md                   evidência das sessões offline (S1.10, S2.2, S2.3), hub, refinamentos v4/v5, S2.4 e S2.1
docs/hardening.md                    auditoria S2.4 (metodologia, contrato read-only, saídas reais e limites)
docs/checklist-melhorias.md          checklist dos lotes de refinamentos v0.2 (config v4/v5/S2.4/S2.1) e limites
third_party/nlohmann/                JSON (MIT)
third_party/imgui/                   Dear ImGui v1.93.1 vendorizado (MIT)
```

## Build

```powershell
# 1) toolchain: Build Tools 2022 (MSVC x64) + cmake/ninja
python -m pip install --user cmake ninja
# 2) Windows SDK sem admin (se não houver Windows Kits\10 instalado)
powershell -ExecutionPolicy Bypass -File tools\bootstrap_sdk.ps1
# 3) ambiente + build
. .\tools\devshell.ps1
cmake --preset x64-release
cmake --build --preset x64-release
.\build\x64-release\bin\onz-core.exe --version
```

Quem já tem o Windows SDK instalado (`Windows Kits\10`) não precisa do passo 2 — o `devshell.ps1` detecta pelo registro.

### Hub, updater e instalador (S2.3)

Requisitos: Node/npm, Rust (`%USERPROFILE%\.cargo\bin`), WebView2 Runtime e Inno Setup 6
(`winget install --id JRSoftware.InnoSetup --scope user`).

```powershell
# build C++ + hub (Tauri 2) + stage + instalador dist\ONZ-Setup-0.2.0.exe
.\tools\package_release.ps1
# com updater assinado (.sig + dist\latest.json; chaves ficam fora do repo)
$env:TAURI_SIGNING_PRIVATE_KEY_PATH = "$env:LOCALAPPDATA\onz\keys\hub_updater.key"
$env:TAURI_SIGNING_PRIVATE_KEY_PASSWORD = "<senha>"
.\tools\package_release.ps1 -SignUpdate
# testes do backend Rust (feed Ed25519 + HTTP local + path traversal)
cargo test --release --manifest-path hub\src-tauri\Cargo.toml
```

Detalhes de arquitetura, feed de offsets assinado, chaves, flags do instalador e
limitações em [docs/hub.md](docs/hub.md).

## Uso (v0.2)

### Hub e instalador

Instale o pacote da página de [Releases](https://github.com/pomoudoro/onz/releases/latest)
(per-user em `%LOCALAPPDATA%\Programs\ONZ`, sem admin) ou rode
`hub\src-tauri\target\release\onz-hub.exe` após o build. Fluxo da UI:
**01 Instalação** (detecta `bin\onz-core.exe`/`bin\onz-panel.exe`/offsets) →
**02 Checar build** (`onz-core --version` + `--attach` read-only; gate de disco +
runtime) → **Sincronizar offsets** (incluídos da build 27459479 ou feed Ed25519) →
**03 CS2** → **04 Jogar agora** (anexa core + overlay; desanexar/fechar pelo
tray sinaliza `--stop-event` e solta os botões). **05 Atualizações** consulta o
updater assinado do Tauri 2 no canal público do GitHub Releases
(`releases/latest/download/latest.json`), em UTF-8 sem BOM; a release `v0.2.0`
publica o instalador, `.sig` e o manifesto assinado, e o canal fica pronto para
as próximas versões. Se o endpoint falhar, a UI informa "sem canal" e os offsets
incluídos seguem funcionando.

Na aba **Início**, os cards 01–05 usam divulgação progressiva: instalação ok,
build ok, sessão parada e atualizações sem canal ficam recolhidos numa linha
(título, resumo e badge); CS2 em execução e sessão anexada expandem sozinhos, e
qualquer card expande/recolhe com clique no cabeçalho. Em **Configuração**, o card
**Teclas & panic** tem chips das binds ativas, captura de tecla pelo backend Rust
(`capture_next_key`/`cancel_key_capture`, polling de `GetAsyncKeyState` com foco
conferido pelo PID do hub), validação espelhada do parser do core, **Restaurar
padrão** e indicador de alterações não salvas; aplicar preset, descartar mudanças
e carregar padrão/preset passam por modal de confirmação.

### Painel (S2.1)

Rode o core com `--run` e o painel na mesma sessão (`--pipe` igual nos dois;
default `\\.\pipe\onz-core`):

```powershell
.\build\x64-release\bin\onz-core.exe --run --config config\local.json
.\build\x64-release\bin\onz-panel.exe
```

**Insert** abre/fecha o menu com 6 abas (AIM/VISUAL/WORLD/CONFIG/AC/INFO);
**F8** alterna o stream-proof (`WDA_EXCLUDEFROMCAPTURE`). A aba **CONFIG** edita
o config do core (Aplicar/Descartar com validação, presets
`casual/pro/streamer/rage`, reset defaults v5, hotkeys, mouse/sensibilidade e
Panic/Rearmar/Parar core); o core valida, grava `config/local.json` e aplica em
runtime (hot-swap) pelo pipe. Com o core offline o painel mostra o config local
em leitura. Flags: `--pid`, `--offsets-dir`, `--config`, `--pipe`, `--duration`,
`--fps`, `--all`, `--no-fov`, `--no-box`, `--no-skeleton`, `--no-snaplines`,
`--no-target`, `--capture-visible`. O painel não envia input; lê o CS2 só com
`0x1010` + `ReadProcessMemory`. A aba **WORLD** (S2.2) mostra regras da rodada,
C4 (site, timer, defuse, flags, defuser), granadas/projéteis e armas no chão
(origem/label/def_index) lidos do bloco `world` do core (ou direto do CS2 sem
core); o overlay desenha marcador/HUD do timer da bomba, marcadores de granadas
e armas; o **VISUAL** ganhou armadura, skip dormant, distância máxima, 3 estilos
de caixa e cor personalizada (runtime-only). Arquitetura, protocolo IPC e
limites em [docs/panel.md](docs/panel.md).

### CLI do core

```text
onz-core --version                versão e build alvo
onz-core --attach                 anexa read-only; processo, módulos, gate de disco + runtime
onz-core --verify [--soak 60]     smoke: gate em 2 pontas + 7 passos do games/cs2.md §8
                                    (inclui lado T/CT, aliados/inimigos, spotted e soak)
onz-core --dry-run [--duration 5] lê, escolhe alvo, loga FOV/ângulo/osso; NÃO chama SendInput
onz-core --run [--duration 30]    loop de mira ao vivo (SendInput relativo + humanizer);
                                    alias: --live; Ctrl+C encerra
onz-core --calibrate              mede counts/grau da sensibilidade no jogo em foco e grava
                                    no config de escrita (nunca no default.json versionado)
onz-core --stats [--json]         resumo da última sessão (stats/last-session.json)

Opções: --pid <pid>  --offsets-dir <dir>  --config <arquivo>  --duration <seg>
        --pipe <nome>                 named pipe do painel (default \\.\pipe\onz-core)
        --preset <nome|arquivo>       usa config/presets/<nome>.json (casual, pro,
                                      streamer, rage) ou um caminho direto
        --seed <n>   --soak <segundos>    --json
        --stop-event <nome>           (--run/--dry-run) evento Win32 que encerra o
                                      loop com release de botões; usado pelo hub
```

### Config, times e presets

Precedência de leitura: `--config` > `ONZ_CONFIG` > `config/local.json`
(gitignored, criado pelo `--calibrate`) > `config/default.json` (versionado).
O `--calibrate` grava no override/`ONZ_CONFIG` ou em `config/local.json`.
`--preset <nome>` tem prioridade sobre essas fontes e resolve
`config/presets/<nome>.json` (diretório do executável, depois diretório atual)
ou aceita um caminho direto de arquivo.

- **Times:** o core lê `m_iTeamNum` do pawn local (`2=T`, `3=CT`; espectador/sem
  time não mira), só considera alvos em time de jogo e, com
  `aim.ignore_teammates=true` (default), **nunca mira/gruda em aliado**. O smoke
  `--verify` passo 6 mostra `lado`, `aliados` e `inimigos`.
- **Mira e visibilidade:** FOV 8° com histerese `1.35×` e margem de troca `0.75°`
  (modos `crosshair`, `distance`, `lowest_hp`), `tick_hz=125`, acumulador
  fracionário de mouse e guarda de foco (PID em primeiro plano; `SendInput`
  suprimido se o CS2 perder o foco). `aim.visible_only=true` exige
  `m_bSpottedByMask` do jogador local (alvo travado ganha `visibility_grace_ms=100`
  antes de cair; candidatos não vistos contam em `visibility_negados`);
  `aim.max_distance_m=0` (sem limite). O osso é sorteado por engajamento entre
  `head`/`neck`/`chest` (`BoneMixer`, pesos por classe de arma, trava de
  repetição, fallback em cadeia; `bone_mix=true`, `bone_mix_distance_bias=false`).
  O lead usa a velocidade real do alvo (`m_vecAbsVelocity`, EMA por entidade,
  `aim.lead_ms=20`; alvo parado não desloca).
- **Humanizer v5 (legit):** perfis por classe de arma (`ak`, `m4`, `awp`, `ssg`,
  `pistol`, `deagle`, `other`) com reação 160–225 ms (faixa 150–300 ms),
  **perfil de velocidade em sino** (min-jerk com aceleração e desaceleração;
  `ease` da arma só desloca o pico), jitter inicial + overshoot + arco lateral
  (`arc_pct=10`) aplicados como desvio multiplicado por `sin(pi*p)` (zero nas
  duas pontas), tremor senoidal de 4,5–8,5 Hz modulado pelo mesmo envelope em
  vez de ruído por tick, variação de duração (`duration_jitter_pct=12`), stop
  radius 0.08–0.13°, `miss_pct=0`, correção exponencial com `dt` real do QPC
  (`correction_tau_ms=35`, alpha máx. 0,35) e `lock_stop_only=true` (Locked sem
  micro-tracking). O objetivo é recalculado a cada tick (alvo em movimento não
  congela o endpoint) e `Correcting`/`Locked` somam feedforward do deslocamento
  do alvo ao ganho proporcional. O detector de override humano
  (`override_enabled=true`, `override_residual_deg=2.5` **acumulado** dentro de
  `override_window_ms=80`, `override_pause_ms=300`) ignora micro-ajustes e só
  pausa quando o deslocamento manual somado na janela passa do resíduo; o gate
  fica fechado durante `Reacting`. Timestamps do loop/humanizer/RCS/scope/
  triggerbot/lead usam `monotonic_ms()` (QueryPerformanceCounter), não
  `GetTickCount64` (granularidade medida de 15–16 ms neste PC).
  `aim.enabled=false` desliga de fato o movimento (modo triggerbot-only).
- **Teclas e panic (config v4):** `keys.aim` (default `xbutton2`, `hold`),
  `keys.triggerbot` (`xbutton1`, `hold`) e `keys.panic` (`end`); modos
  `hold`/`toggle`/`always` (`always` só para mira/triggerbot). O panic fecha os
  dois gates, solta botões e zera os toggles; depois de desarmar é preciso
  pressionar de novo. Nomes aceitos: botões laterais (`xbutton1/2`, `x1/x2`,
  `mouse4/5`), `mbutton`, `end/home/insert/delete/pgup/pgdn/pause/scroll/capslock/
  numlock/tab/space/enter/esc/backspace`, setas (`up/down` e
  `up_arrow`/`down_arrow`/`left_arrow`/`right_arrow` — normalizadas para
  `uparrow`/etc. antes de casar), `shift/ctrl/alt`(+l/r), `f1..f16`,
  letras, dígitos, `` ` ``/`~`; `lbutton`/`rbutton` são rejeitados.
- **RCS, scope e triggerbot (config v4):**
  - **RCS:** compensa `m_vecCsViewPunchAngle` por delta (`-Δpunch × strength`,
    `k=1.00`, passo máx. 15°), com cauda `tail_ms=400`, cpd escalado pelo zoom e
    armas por classe (`rcs.weapons.ak/m4=true` por default; AWP/SSG/pistol/deagle
    desligados). Stats registram eventos, sends, ticks ativos e graus compensados.
  - **Scope auto (AWP/SSG):** `scope.mode=auto|scope|noscope`, `zoom=1`,
    `toggle_cooldown_ms=300`, `hold_ms=50`, `release_ms=250`,
    `respect_manual=true` (`manual_override_ms=1500`); o `ScopeController` só
    clica quando o estado observado pede troca (`is_scoped ? zoom != desejado :
    desejado > 0 && zoom == 0`), espera mudança de `m_zoomLevel` (timeout 450 ms),
    solta o botão direito em perda de foco/saída e só inicia clique com alguma
    assistência armada (`assist_armed`). Em auto, mudança de zoom que não veio do
    controller é tratada como escolha manual e respeitada por
    `manual_override_ms`. No AWP/SSG, desfoçar de zoom=1 exige 2 cliques válidos
    (1→2→0). A mira em sniper é gateada por `ScopeStep.allowed`.
  - **Triggerbot:** `triggerbot.enabled=false` por default; exige tecla do
    triggerbot aberta (sem panic/override) e arma de fogo ativa (`denied_weapon`),
    valida `m_iIDEntIndex` resolvido para pawn inimigo vivo, distância
    (`max_distance_m=60`), hitchance por `m_fAccuracyPenalty` (`min_hitchance=0.70`,
    `accuracy_zero=0.25`) e `scope_allowed`; atraso 35 ms → botão esquerdo down →
    hold 25 ms → up, cooldown 120 ms. `defer_when_user_firing=true` não injeta
    clique enquanto o botão esquerdo físico está pressionado (`denied_user`).
    Release forçado em perda de foco, desligamento e saída.
- **Config v5:** `version: 4` adicionou `keys` e os campos de visibilidade/mix de
  ossos, override humano, scope manual e `defer_when_user_firing`; `version: 5`
  muda o sentido de `humanizer.override_residual_deg` (de resíduo por tick 0,25°
  para deslocamento acumulado na janela, default 2,5°, range 0,5–15°). Migração:
  `local.json` v1/v2/v3 herda os defaults v4/v5; `v4` eleva
  `override_residual_deg` para pelo menos 2,5° (preserva valores mais altos);
  `mouse`/calibração são preservados em todas. O hub lê `local.json` antigo,
  mescla sobre os defaults v5 e migra o residual em memória. `stats` schema 3
  inclui `assist` (RCS/scope/triggerbot), `weapon_ticks[7]`, `bone_ticks[3]`,
  contadores de tecla/foco/panic/override/visibilidade e
  `trigger_denied_{weapon,user}`. A validação de ranges do hub espelha o core.

### Presets (config v5)

| Preset | Público | FOV | Tick | Lead | Visível | Mix ossos | RCS | Scope | Triggerbot | Teclas |
|---|---|---:|---:|---:|---|---|---|---|---|---|
| `casual` | usuário comum | 9.0° | 125 Hz | 20 ms | sim | sim | k=1.0 | auto | off | xbutton2/xbutton1 hold, panic end |
| `pro` | competitivo | 5.0° | 160 Hz | 25 ms | sim | sim + viés dist. | k=1.0 | auto | on (delay 45, hold 25, cd 140, dist 45, hitchance 0.8) | xbutton2/xbutton1 hold, panic end |
| `streamer` | conteúdo sem vazar | 6.5° | 125 Hz | 18 ms | sim | sim | k=0.95 | auto | off | xbutton2/xbutton1 hold, panic end |
| `rage` | "xitar no talo" | 45.0° | 250 Hz | 60 ms | não | sim | k=2.0 | auto zoom 2 | on (delay 0, hold 5, cd 0, dist 500, hitchance 0) | aim/triggerbot `always`, panic end |

Uso: `onz-core --dry-run --preset pro --duration 3` ou `--run --preset casual`;
no hub, a aba **Configuração → Presets** carrega no formulário ou aplica direto
em `config/local.json` (backup `.bak`). Detalhes em
[docs/checklist-melhorias.md](docs/checklist-melhorias.md).

## Capturas

| Início (cards recolhidos + CS2 ativo) | Configuração · Teclas & panic |
|---|---|
| ![Início](docs/validation/hub-v0.2-inicio.png) | ![Teclas & panic](docs/validation/hub-v0.2-teclas.png) |

- Diagnóstico: [hub-v0.2-diag.png](docs/validation/hub-v0.2-diag.png)
- Modal de confirmação de preset: [hub-v0.2-confirm.png](docs/validation/hub-v0.2-confirm.png)
- Hub instalado (`%LOCALAPPDATA%\Programs\ONZ`): [hub-v0.2-installed.png](docs/validation/hub-v0.2-installed.png)
- Evidências S2.3 da UI instalada: `docs/validation/hub-s2.3-*.png`
- Painel S2.1: overlay [panel-s21-overlay.png](docs/validation/panel-s21-overlay.png) · abas [AIM](docs/validation/panel-s21-aim.png) · [VISUAL](docs/validation/panel-s21-visual.png) · [WORLD](docs/validation/panel-s21-world.png) · [CONFIG](docs/validation/panel-s21-config.png) · [AC](docs/validation/panel-s21-ac.png) · [INFO](docs/validation/panel-s21-info.png)

## Estatísticas e validação

Cada sessão grava `stats/last-session.json` e `stats/session-<AAAAMMDD-HHMMSS>.json`:
engajamentos, reação, aquisição, erro final, trajetória, overshoot,
FOV, arma, sends/falhas/suprimidos e leituras. `onz-core --stats` formata o
resumo.

Validação S1.10 (3 × 30 s no `cs2_aim` offline, AK-47, config calibrada):
**21 engajamentos, 15/21 hits (71.4%), 10 kills todas HS, reação média 186 ms,
aquisição média 351 ms (p95 406), erro final médio 0.382°, 0 falhas de leitura,
0 crashes**.

Validação S2.2 (3 × 20 s, `cs2_aim` offline, AK-47 em 100% dos ticks, humanizer v2 +
`lead_ms=20`, config v2): **28 engajamentos, 27/28 hits (96.4%), 27 kills (26 HS),
reação média 184.6 ms (156–234), aquisição média 365.4 ms, erro final médio 0.052°
(máx 0.114°), 0 falhas de leitura, 0 sends falhos**. O único miss (22.6 m, erro de
mira 0.070°) ficou dentro da dispersão intrínseca do primeiro tiro da AK.

Validação S2.3 (config v3, `cs2_aim` offline, painel conferido antes de cada
sessão, 6 armas + 2 sessões triggerbot): **54 tiros de mira com 53 hits (98,1%)**
— AWP 5/5 (5 HS, scope auto 15/15 cliques), SSG 08 6/6 (6 HS, 9/9), AK-47 burst
900 ms 15/15 (RCS 7 eventos/24,18°), M4A1-S burst 900 ms 14/14 (RCS 5 eventos/9,27°),
USP-S 9/9 (8 HS), Deagle 5/4 (4 HS, 1 miss atribuído à penalidade pós-tiro);
**triggerbot: AK 23 disparos/22 hits/7 kills (RCS 4 eventos/10,36°), AWP+autoscope
7 disparos/6 hits/6 kills HS**, 0 falhas de leitura/sends, 0 suprimidos, 0 cliques
de scope engolidos; total S2.3 **84 tiros/81 hits (96,4%)**. Metodologia, tabelas
por sessão e limites em [docs/validation.md](docs/validation.md); evidência bruta
em `docs/validation/`.

Validação S2.3 — hub/instalador (30/12/2026): backend Rust com 5 testes na S2.3 e **8/8 no lote final** (ver refinamentos v0.2)
(manifesto Ed25519 válido/adulterado/chave errada, feed HTTP local baixando e
validando sha256 antes de gravar, path traversal recusado, build alvo e assinatura
real conferida contra a pubkey embutida); `ONZ-Setup-0.2.0.exe` (5,2 MB) instalado
silenciosamente em diretório temp; `onz-core 0.2.0` e `--verify --soak 1` com
**7/7 PASS/SMOKE OK** a partir do layout instalado; reinstalação preservou stats;
hub instalado: `check_build` **runtime ok**, anexar deixou core+panel vivos
(`attach ok`, `acesso 0x1010`, `signOnState=6`), desanexar logou
`parada ........ solicitada pelo hub; soltando botoes` e encerrou a sessão com
0 falhas de leitura; desinstalação silenciosa removeu o diretório por completo.
O endpoint público do updater, o `latest.json` sem BOM e a assinatura minisign
foram conferidos na publicação; o download/instalação automática de uma versão
futura pela UI e cliques no tray não foram automatizados; detalhes, capturas e
limites em [docs/hub.md](docs/hub.md).

Validação dos refinamentos v0.2/config v4 (30/12/2026, detalhes em
[docs/checklist-melhorias.md](docs/checklist-melhorias.md)): testes C++ **9
grupos PASS** (`ctest` 1/1: keys, config, humanizer, override, bones, target,
scope, ipc, stats); backend do hub **8/8** (`cargo test --release`, inclui validação v4,
presets/migração e escrita atômica com backup); offsets `--verify` **19 globais
+ 51 campos**; `onz-core --verify --soak 2` 7/7 PASS `SMOKE OK`; dry-run CLI 2 s
em default/local, casual, pro, streamer e rage com exit 0 e 0 falhas de leitura;
pacote `-SignUpdate` (stage 14 arquivos/15,0 MB, instalador 5,3 MB, `.sig` +
`latest.json`) e instalação silenciosa em diretório temp com
`config\presets\*`, `onz-core 0.2.0`, `--verify --soak 1` 7/7 PASS e
`--dry-run --preset casual` 245 ticks/0 falhas; desinstalação removeu o
diretório. O lote não repetiu sessões offline com input real nem executou o
hardening S2.4.

Validação do hub v0.2 — UX/keybinds (30/12/2026): captura de teclas pelo backend
Rust conferida com input sintético (`mouse_event`/`keybd_event`) no hub em foco —
`xbutton2` manteve o campo, `h` capturou no triggerbot, `Esc` cancelou sem
alterar, clique esquerdo em área neutra devolveu `reserved` com toast, **Restaurar
padrão** voltou `xbutton1` e **Descartar mudanças** abriu o modal e restaurou o
formulário; parser de setas corrigido em `keys.cpp`, validador Rust e espelho JS
(`up_arrow`/`down_arrow`/`left_arrow`/`right_arrow`) com testes novos; cards do
Início recolhidos/expandidos por estado conferidos em tela
(`docs/validation/hub-v0.2-*.png`). Input físico e clique no tray seguem não
automatizados; detalhes em [docs/hub.md](docs/hub.md).

Pacote v0.2 reempacotado com UX/keybinds (30/12/2026): `tools\package_release.ps1
-SignUpdate` gerou stage com 14 arquivos/15,1 MB, `ONZ-Setup-0.2.0.exe`
(5,3 MB), `.sig` e `dist\latest.json` com assinatura idêntica ao
`.sig`; instalação silenciosa em diretório temp (exit 0, 15 arquivos, presets,
hub instalado com sha256 igual ao stage, `onz-core --version` 0.2.0 e `--verify
--soak 1` 7/7 PASS `SMOKE OK`, desinstalação removeu o diretório) e instalação
silenciosa sobre `%LOCALAPPDATA%\Programs\ONZ` (exit 0) preservaram
`config\local.json` e `stats\last-session.json` (sha256 idênticos) e deixaram o
hub novo instalado (`hub-v0.2-installed.png`).

Diagnóstico e correção da suavidade da mira / config v5 (30/12/2026): causas
medidas em código e no log real (71 engajamentos e 71 overrides na sessão de
Deagle) — `GetTickCount64` com granularidade de 15–16 ms mesmo com
`timeBeginPeriod(1)` (124 ticks a 125 Hz → 62 timestamps repetidos), perfil
ease-out puro (pico de 17–39% do erro no 1º passo e cauda longa), jitter
gaussiano por tick inclusive em ticks repetidos, endpoint congelado durante
`Moving` com correção em V na saída, e `HumanOverrideDetector` comparando
resíduo por tick (0,25° ≈ 16–31°/s) contra a referência do tick anterior —
micro-ajuste manual de ~0,26° ou movimento durante `Reacting` disparava takeover,
pausa de 300 ms e re-engajamento. O lote troca o relógio do loop/humanizer/
assist/target/calibração por QPC (`monotonic_ms()`), adota perfil em sino
(min-jerk com aceleração e desaceleração), aplica arco/overshoot/jitter inicial
como desvio multiplicado por `sin(pi*p)` (zero nas pontas), tremor senoidal de
4,5–8,5 Hz modulado pelo envelope, objetivo dinâmico com feedforward do alvo em
`Correcting`/`Locked`, detector de override por janela deslizante acumulada
(2,5°/80 ms, pausa 300 ms) com gate fechado durante `Reacting` e config v5 com
migração v4→v5. Probe determinístico (Deagle, 125 Hz, 5°): QPC — passo máximo
1,133° → 0,605°, pico 142 → 76°/s, 1º passo 22,7% → 1,2% do erro, path 1,14x →
1,01x, overshoot 0,170° → 0,005°, aquisição 440 → 360 ms; quantizado — passo
máximo 2,042° → 1,183°, pico 255 → 148°/s, aquisição 448 → 368 ms; alvo a
40°/s — antes nunca travava (473 passos, path 32,9x), agora trava (247 ms após
o movimento, 472 ms de aquisição); detector — movimento próprio com 0–2 ticks de
latência, jitter e 250 Hz = 0 disparos, micro-ajustes (0,4° + 0,2°/tick por 1 s)
= 0, takeover a 40°/s dispara em 64 ms (2,56° acumulados) e 10–20°/s nunca
disparam. `ctest` 1/1 PASS (9 grupos), `cargo test --release` 8/8, dry-run com o
`local.json` v4 real migrou em memória (`override=sim(acum 2.5deg/80ms pausa
300ms)`). Pacote `-SignUpdate`: `ONZ-Setup-0.2.0.exe` 5.531.315 bytes (sha256
`D47E100944DF00D47F2115DF286CC24DB7B1AF1B49F986F3379AD2BE2667F728`), stage 14
arquivos/15,1 MB, hub do stage == release (sha256 `A3CAEB06…`), instalação temp
(15 arquivos, `--verify --soak 1` 7/7 PASS, dry-run casual 250 ticks/0 falhas) e
sobre-instalação preservando `config\local.json` (v4/0,25 em disco, migrado para
2,50° em memória pelo hub) e `stats\last-session.json`; capturas
`hub-v0.2-v5-installed.png`, `hub-v0.2-v5-config.png` (resíduo 2,50°/janela 80
ms/pausa 300 ms) e `hub-v0.2-v5-diag.png`. Não houve sessão ao vivo com input
físico nesta rodada.

Hardening / auditoria estilo-VAC S2.4 (30/12/2026): `tools\hardening_audit.py`
(scanner próprio read-only, só `0x1010` + `ReadProcessMemory`) rodou no CS2 em
partida (pid 17320, `signOnState=6`) com veredito `clean`/0 achados — 3 binários
sem imports proibidos/telemetria (só o hub tem rede, para updater/feed; 0 URLs
desconhecidas), fonte 39 arquivos limpa, 191 módulos (0 `onz-*`, 0 raiz
desconhecida), 200 regiões executáveis/108 666 páginas, 17 DLLs de sistema com
101 hooks inline todos atribuídos a `gameoverlayrenderer64.dll` (Steam overlay),
IAT 45 484/45 484 resolvida, 19 handles para o CS2 (1 da auditoria + 18 de
sistema/allowlist; 0 do ONZ), 0 processos/conexões ONZ. Com o `onz-core`
anexado em paralelo (`--dry-run`, 5 000 ticks, 0 falhas, 0 sends): 20 handles,
+1 apenas `onz-core.exe 0x1010`; módulos/regiões/integridade/IAT idênticos ao
baseline; 0 conexões. `onz-panel` e `onz-hub` rodando: 0 conexões; "ESP"
removido do painel/UI (0 ocorrências por palavra nos binários novos). `ctest`
1/1, `cargo test --release` 8/8, `node --check` exit 0. Pacote `-SignUpdate`
refeito: `ONZ-Setup-0.2.0.exe` 5 530 635 bytes (sha256
`CB56B34BE2F5476ABE2D1A03EB6E2439B756BEE94E13BAD6D9AF033B15F02B07`), `.sig` +
`latest.json` com assinatura idêntica, hub do stage == release (sha256
`B9DCF5F4…`), instalação temp validada (15 arquivos, `--verify --soak 1` 7/7
PASS, dry-run 250 ticks/0 falhas) e sobre-instalação preservou
`config\local.json` e `stats\last-session.json`. Detalhes, achados e limites em
[docs/hardening.md](docs/hardening.md). A validação ao vivo com input físico
segue pendente.

Painel Dear ImGui/D3D11 + IPC S2.1 (30/12/2026): `onz-panel` reescrito com
overlay ImGui v1.93.1 + D3D11, menu de 6 abas, editor/presets/hotkeys via named
pipe `\\.\pipe\onz-core` (core dono do config, hot-swap em runtime), HUD de
sessão, ESP e stream-proof por F8 — detalhes em [docs/panel.md](docs/panel.md).
`ctest` 1/1 e `onz_tests` 9 grupos PASS (`keys, config, humanizer, override,
bones, target, scope, ipc, stats`); hardening `--static-only` **clean** (fonte 51
arquivos, core/panel 0 URLs/imports proibidos). IPC real com CS2 em partida
(pid 17320, `signOnState=6`): `set_config` válido persistido + hot-swap
(`fov=4.2`, `visibility_grace_ms=140`, tau 44, override 3.3°, deagle RCS on, aim
toggle), rejeições sem alterar disco, preset `casual` (fov 9.0), reset defaults
v5, reconexão, panic (contador+log) → rearm e stop gracioso com stats (3352 B).
Painel + core ao vivo: attach `0x1010`, `ipc core online`, overlay em tela
1920×1080 e 6 abas renderizadas; clique sintético em CONFIG → preset `streamer`
→ hot-swap no core (fov 6.5/tau 40.0) e disco atualizado; Insert fecha o menu,
foco volta ao CS2 e o overlay continua visível após reafirmar `HWND_TOPMOST` a
cada frame visível; F8 alternou `stream-proof ON/OFF` no log. Pacote `-SignUpdate`:
stage 14 arquivos/15,87 MB, `ONZ-Setup-0.2.0.exe` 5 838 274 B (sha256
`6BD5A1AF522DB2A107A506516BBEA26F37D9C023E9AA50121F69468CB04A5B2C`), `.sig` +
`latest.json` com assinatura idêntica; temp install 15 arquivos, `--verify --soak
1` 7/7 PASS `SMOKE OK`, dry-run 250 ticks/0 falhas, uninstall ok; sobre-instalação
preservou `config\local.json` e `stats\last-session.json`. A release GitHub
`v0.2.0` foi republicada a partir de `main` com o instalador, `.sig` e
`latest.json` UTF-8 sem BOM (digests conferem com os locais); o endpoint público
responde 200 e o updater usa esse canal. Limites: WORLD é placeholder do S2.2;
UI testada com input sintético (sem sessão física).

Correções S2.1.1 pós-revisão (30/12/2026): `latest.json` passou a ser gravado em
UTF-8 sem BOM (conferido em Windows PowerShell 5.1: início `7B 0D 0A`, sem
`EF BB BF`); hub prende `onz-core`/`onz-panel` em Job Object
`KILL_ON_JOB_CLOSE` (sem órfãos se o hub cair); panic/rearm locais atualizam
`kf`/`status_kf`; status IPC inicializado com `config` sem corrida na thread IPC;
`finished_` drenado a cada tick; `miss_rate` = `misses_settled/settled` com cap
de 1000 engajamentos no JSON (`engagements_truncated`/`engagements_limit`,
totais sobre todos), leitura tolerante de stats antigos e cópia carimbada
best-effort; rebuild pós-bone-mix revalida distância/FOV e reverte o osso em
falha; `enum_modules_psapi` realoca em `ERROR_INSUFFICIENT_BUFFER`; clamps C++ e
validação Rust espelhados para `aim`, `mouse` e `humanizer.base`/`weapons.*`;
UI classifica `updater indisponível`/`falha ao consultar atualização` como
`unreachable`. Verificação: `cmake --build --preset x64-release` ok; `ctest`
1/1 e `onz_tests` **9 grupos PASS** (`keys, config, humanizer, override, bones,
target, scope, ipc, stats`); `cargo test --release` **8/8**; `npm run build`
(Tauri `--no-bundle`) ok; hardening `--static-only` **clean** (51 fontes);
offsets `--verify` OK (19 globais + 51 campos); `onz-core --verify --soak 1`
7/7 PASS `SMOKE OK`. O asset `latest.json` e o instalador da release `v0.2.0`
foram republicados a partir de `main` com estas correções e sem BOM; o canal
público do updater está ativo. Detalhes em [docs/validation.md](docs/validation.md).

S2.2 WORLD (30/12/2026): offsets WORLD promovidos pelo pipeline
(`GlobalVars.curtime` 0x30 e `CEntityIdentity.m_designerName` 0x20 manuais +
20 campos client.dll de `C_PlantedC4`/`C_BaseGrenade`/`C_CSGameRules`/dormant;
`--verify` 19 globais + 71 campos); `EntityReader::scan_world` lê C4, granadas
(itens no chão/projéteis), armas no chão (`weapon_*` com `m_hOwnerEntity`
inválido), regras e `curtime`, e `read_pawn` expõe `armor`/`dormant`; o core
publica `world` no `status` IPC (~200 ms) e o painel desenha WORLD no overlay
(C4/timer/defuse/site, HUD da bomba, granadas, armas) e na aba WORLD, com
VISUAL novo (armadura, skip dormant, distância máxima, estilo/cor da caixa).
Verificação: `ctest` 1/1 e `onz_tests` **10 grupos PASS** (novo grupo `world`);
`cargo test --release` 8/8; `npm run build` ok; `node --check` exit 0; hardening
`--static-only` **clean** (51 fontes); offsets `--verify` **19 globais + 71
campos**; `onz-core --verify --soak 1` 7/7 PASS `SMOKE OK`; dry-run ao vivo em
CS2 real (pid 17320, `signOnState=6`) publicou `world` via pipe com `curtime`
avançando, 542 entidades varridas, 22 armas no chão com label/def_index
coerentes (`AWP=9`, `SSG 08=40`, `AK-47=7`), regras lidas e 0 falhas em 500
ticks. Limites: a partida observada não tinha C4 plantada nem granadas/dormant=1
(validados por schema + teste sintético `world`); input físico (Tier S #2)
segue pendente. Detalhes em [docs/validation.md](docs/validation.md) seção S2.2
WORLD.

Contrato do gate: **disco** = tamanho + sha256 de `cs2.exe`, `client.dll`,
`engine2.dll` e `csgo/steam.inf` contra `offsets/builds/27459479/build.json` +
valores do `steam.inf`; **runtime** = `dwBuildNumber` (contador interno do
engine, `14202` nesta build — não é o buildid do Steam) e
`dwNetworkGameClient`/`signOnState`. Divergência = recusa antes de ler entidade.
Detalhes em [docs/offsets.md](docs/offsets.md).

## Pipeline de offsets

`tools/build_offsets.py` varre `client.dll`/`engine2.dll` em disco com patterns derivados do REA da build, resolve referências RIP-relativas e grava `offsets/builds/<buildid>/offsets.json` (19 globais + 71 campos nesta build, todos `verified: true`, conferidos por `--verify`). Contrato: **0 ou >1 match = ausência, nunca "o primeiro"**. O core só usa offsets com `verified: true` e hash de build batendo.

## Escopo

- **v0.1 (S1):** leitura + alvo + ossos + humanizer + calibração + stats + validação offline em bots (concluído).
- **v0.2 (S2):** polimento de HS por arma (spray/recuo/RCS, perfis finos, AWP com scope e noscope), triggerbot, `onz-panel` completo (Dear ImGui + D3D11, 6 abas, editor de config/presets/hotkeys via IPC com core dono do config, HUD/ESP, stream-proof F8 — [docs/panel.md](docs/panel.md)), hub/onboarding/updater/instalador (S2.3 concluído), refinamentos v4 (keybinds/panic, override humano, visibilidade, mix de ossos, lead real, presets) e refinamentos v5 (suavidade da mira: QPC, perfil sino, envelope dos desvios, tremor senoidal, feedforward, override por janela acumulada) hardening/auditoria S2.4 (scanner read-only próprio, strings neutras, zero telemetria — [docs/hardening.md](docs/hardening.md)) e S2.2 WORLD (C4/timer/defuse/site, granadas/armas no chão, regras, VISUAL armadura/skip dormant/estilo-caixa/cor/distância) concluídos; a validação ao vivo com input físico segue pendente.
- **Fora do B1:** silent aim, resolver, anti-aim, chams, glow, no flash/smoke, third person, no zoom, skin changer.
- **Research S3:** raycast/visibilidade (wall check), KMDF em VM, HID, DMA, leaked certs (FACEIT/GC) — sem promessa de bypass.

## Referência de builds

| build | patch | data | status |
|---|---|---|---|
| `27459479` | 1.42.0.2 | 16/12/2026 | alvo atual |

## Licença

GPL-3.0 — veja [LICENSE](LICENSE).
