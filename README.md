```text
 ██████╗ ███╗   ██╗███████╗
██╔═══██╗████╗  ██║╚══███╔╝
██║   ██║██╔██╗ ██║  ███╔╝
██║   ██║██║╚██╗██║ ███╔╝
╚██████╔╝██║ ╚████║███████╗
 ╚═════╝ ╚═╝  ╚═══╝╚══════╝
```

**ONZ / CS2** · `de primeira.` · cheat externo **read-only** com mira por input humanizado.

> Licença: **GPL-3.0** · build alvo: `27459479` (Patch 1.42.0.2, 16/12/2026)
> Escopo v0.2 (S2): leitura externa read-only + mira humanizada + RCS/scope/triggerbot + hub/instalador. Sem escrita em memória, sem injeção, sem hook, sem driver.

## Estado

| Etapa | Estado |
|---|---|
| **S0** — destravar (toolchain, repo, `build.json`) | ✅ concluído |
| **S1** — v0.1 só mira (`onz-core`) | ✅ concluído — S1.1–S1.10: gate 2 pontas + smoke 7/7, offsets 19 globais/39 campos, alvo/FOV/histerese, ossos, mira `SendInput` calibrada, humanizer v1, config/stats e 3 sessões offline (71.4% hits, 10 kills HS, reação 186 ms, aquisição 351 ms, erro 0.38°) |
| **S2** — v0.2 cara de produto (`onz-panel`, `onz-hub`, RCS/spray, triggerbot, perfis finos por arma, AWP scope/noscope, ESP/skeleton) | 🔄 em andamento — S2.1 `onz-panel` ESP/skeleton validado; S2.2 mira precisa (humanizer v2 + lead + config v2); S2.3 perfis por arma (AK/M4/AWP/SSG/pistol/Deagle) + RCS + scope auto + triggerbot validados offline (config v3) + `onz-hub` Tauri 2 (onboarding, tray, updater assinado, feed de offsets Ed25519) + instalador Inno Setup `ONZ-Setup-0.2.0.exe` validado; S2.4 pendente |
| **S3** — v1.0 público + research (raycast/visibilidade, ...) | ⏳ |

## Arquitetura (B1)

```text
        ┌──────────────────────────── cs2.exe ────────────────────────────┐
        │  VAC usermode (scanner in-process) · VAC Live/VACnet (servidor) │
        └───────────────▲─────────────────────────────────────────────────┘
                        │ PROCESS_VM_READ + ReadProcessMemory (SÓ leitura)
        ┌───────────────┴──────────────┐        ┌───────────────────────────┐
        │ onz-core.exe (C++20 x64)     │◄──────►│ onz-panel.exe             │
        │ proc → build gate → offsets  │ status │ overlay ESP (S2.1):       │
        │ → entities → alvo → humanizer│ config │ FOV circle · HUD · status │
        │ RCS · scope · triggerbot     │        │                           │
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
config/default.json                  config versionada (perfis, humanizer, RCS/scope/triggerbot)
tools/devshell.ps1                   inicializa MSVC + Windows SDK na sessão
tools/bootstrap_sdk.ps1              Windows SDK C++ via NuGet (sem admin)
tools/build_offsets.py               pipeline de offsets (S1.3b)
tools/validate_offline.py            harness externo de validação em bots (fora do produto)
src/core/                            onz-core.exe (C++20, Win32, namespace onz::)
  mem/ proc/ gate/ offsets/          leitura read-only, gate de disco + runtime
  entities/ target/ aim/ human/      pawns/ossos/armas, seleção, SendInput, humanizer
  assist/                            RCS, scope controller (AWP/SSG) e triggerbot
  config/ stats/                     config JSON e estatísticas de sessão
src/panel/                            onz-panel.exe (overlay ESP Win32/GDI+)
hub/                                 onz-hub (Tauri 2): UI estática + backend Rust + tray/updater
installer/onz.iss                     instalador Inno Setup per-user (sem admin)
tools/package_release.ps1             build + stage + ISCC + assinatura minisign/latest.json
tools/sign_offsets_feed.py            manifesto Ed25519 do feed de offsets
docs/offsets.md                      pipeline/REA dos offsets da build
docs/hub.md                          arquitetura do hub, feed assinado, updater, instalador e evidências
docs/validation.md                   evidência das sessões offline (S1.10, S2.2, S2.3) e hub
third_party/nlohmann/                JSON (MIT)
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

Instale `dist\ONZ-Setup-0.2.0.exe` (per-user em `%LOCALAPPDATA%\Programs\ONZ`, sem
admin) ou rode `hub\src-tauri\target\release\onz-hub.exe` após o build. Fluxo da UI:
**01 Instalação** (detecta `bin\onz-core.exe`/`bin\onz-panel.exe`/offsets) →
**02 Checar build** (`onz-core --version` + `--attach` read-only; gate de disco +
runtime) → **Sincronizar offsets** (incluídos da build 27459479 ou feed Ed25519) →
**03 Iniciar CS2** → **04 Jogar agora** (anexa core + overlay; desanexar/fechar pelo
tray sinaliza `--stop-event` e solta os botões). **05 Atualizações** consulta o
updater assinado do Tauri 2 (GitHub Releases `latest.json`; o repo privado ainda
não tem release pública, então a UI informa "sem canal" e os offsets incluídos
seguem funcionando).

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
        --seed <n>   --soak <segundos>    --json
        --stop-event <nome>           (--run/--dry-run) evento Win32 que encerra o
                                      loop com release de botões; usado pelo hub
```

### Config e times

Precedência de leitura: `--config` > `ONZ_CONFIG` > `config/local.json`
(gitignored, criado pelo `--calibrate`) > `config/default.json` (versionado).
O `--calibrate` grava no override/`ONZ_CONFIG` ou em `config/local.json`.

- **Times:** o core lê `m_iTeamNum` do pawn local (`2=T`, `3=CT`; espectador/sem
  time não mira), só considera alvos em time de jogo e, com
  `aim.ignore_teammates=true` (default), **nunca mira/gruda em aliado**. O smoke
  `--verify` passo 6 mostra `lado`, `aliados` e `inimigos`.
- **Humanizer v2 (precisão):** perfis por classe de arma (`ak`, `m4`, `awp`,
  `ssg`, `pistol`, `deagle`, `other`) com reação 150–300 ms, ease-out, jitter
  inicial que decai a zero, overshoot, stop radius apertado (0.09–0.13°),
  `miss_pct=0` e tempo de movimento; estados Idle/Reacting/Moving/Correcting/Locked
  com correção proporcional (`correction_gain=0.55`) e tracking fino contínuo no
  lock. `aim.enabled=false` desliga de fato o movimento (modo triggerbot-only).
- **Mira:** FOV 8° com histerese `1.35×` e margem de troca `0.75°` (modos
  `crosshair`, `distance`, `lowest_hp`), osso `head`/`neck`/`chest` com fallback
  pela origem, `tick_hz=125`, `aim.lead_ms=20` (predição de velocidade angular
  do alvo com EMA; alvo parado não desloca), acumulador fracionário de mouse e
  guarda de foco (PID em primeiro plano; SendInput suprimido se o CS2 perder o
  foco).
- **RCS, scope e triggerbot (config v3):**
  - **RCS:** compensa `m_vecCsViewPunchAngle` por delta (`-Δpunch × strength`,
    `k=1.00`, passo máx. 15°), com cauda `tail_ms=400`, cpd escalado pelo zoom e
    armas por classe (`rcs.weapons.ak/m4=true` por default; AWP/SSG/pistol/deagle
    desligados). Stats registram eventos, sends, ticks ativos e graus compensados.
  - **Scope auto (AWP/SSG):** `scope.mode=auto|scope|noscope`, `zoom=1`,
    `toggle_cooldown_ms=300`, `hold_ms=50`, `release_ms=250`; o `ScopeController`
    só clica quando o estado observado pede troca (`is_scoped ? zoom != desejado :
    desejado > 0 && zoom == 0`), espera mudança de `m_zoomLevel` (timeout 450 ms)
    e solta o botão direito em perda de foco/saída. No AWP/SSG, desfoçar de zoom=1
    exige 2 cliques válidos (1→2→0). A mira em sniper é gateada por
    `ScopeStep.allowed`.
  - **Triggerbot:** `triggerbot.enabled=false` por default; quando ligado valida
    `m_iIDEntIndex` resolvido para pawn inimigo vivo, distância (`max_distance_m=60`),
    hitchance por `m_fAccuracyPenalty` (`min_hitchance=0.70`, `accuracy_zero=0.25`)
    e `scope_allowed`; atraso 35 ms → botão esquerdo down → hold 25 ms → up,
    cooldown 120 ms, com release forçado em perda de foco, desligamento e saída.
- **Config v3:** `version: 3` adiciona `rcs`, `scope` e `triggerbot` e o perfil
  `deagle`. Migração v2→v3 preserva `mouse`/calibração e `aim` e herda os
  defaults v3; `local.json` v1/v2 continua compatível. `stats` schema 2 inclui
  `assist` (RCS/scope/triggerbot) e `weapon_ticks[7]`.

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

Validação S2.3 — hub/instalador (30/12/2026): backend Rust **5/5 testes**
(manifesto Ed25519 válido/adulterado/chave errada, feed HTTP local baixando e
validando sha256 antes de gravar, path traversal recusado, build alvo e assinatura
real conferida contra a pubkey embutida); `ONZ-Setup-0.2.0.exe` (5,2 MB) instalado
silenciosamente em diretório temp; `onz-core 0.2.0` e `--verify --soak 1` com
**7/7 PASS/SMOKE OK** a partir do layout instalado; reinstalação preservou stats;
hub instalado: `check_build` **runtime ok**, anexar deixou core+panel vivos
(`attach ok`, `acesso 0x1010`, `signOnState=6`), desanexar logou
`parada ........ solicitada pelo hub; soltando botoes` e encerrou a sessão com
0 falhas de leitura; desinstalação silenciosa removeu o diretório por completo.
O updater contra release pública e cliques no tray não foram exercitados (repo
privado sem release); detalhes, capturas e limites em [docs/hub.md](docs/hub.md).

Contrato do gate: **disco** = tamanho + sha256 de `cs2.exe`, `client.dll`,
`engine2.dll` e `csgo/steam.inf` contra `offsets/builds/27459479/build.json` +
valores do `steam.inf`; **runtime** = `dwBuildNumber` (contador interno do
engine, `14202` nesta build — não é o buildid do Steam) e
`dwNetworkGameClient`/`signOnState`. Divergência = recusa antes de ler entidade.
Detalhes em [docs/offsets.md](docs/offsets.md).

## Pipeline de offsets

`tools/build_offsets.py` varre `client.dll`/`engine2.dll` em disco com patterns derivados do REA da build, resolve referências RIP-relativas e grava `offsets/builds/<buildid>/offsets.json` (19 globais + 39 campos nesta build, todos `verified: true`, conferidos por `--verify`). Contrato: **0 ou >1 match = ausência, nunca "o primeiro"**. O core só usa offsets com `verified: true` e hash de build batendo.

## Escopo

- **v0.1 (S1):** leitura + alvo + ossos + humanizer + calibração + stats + validação offline em bots (concluído).
- **v0.2 (S2):** polimento de HS por arma (spray/recuo/RCS, perfis finos, AWP com scope e noscope), triggerbot, `onz-panel` (overlay ESP atual; abas ImGui/D3D11 completas pendentes), ESP/skeleton do recorte, bomb, hub/onboarding/updater/instalador (S2.3 concluído).
- **Fora do B1:** silent aim, resolver, anti-aim, chams, glow, no flash/smoke, third person, no zoom, skin changer.
- **Research S3:** raycast/visibilidade (wall check), KMDF em VM, HID, DMA, leaked certs (FACEIT/GC) — sem promessa de bypass.

## Referência de builds

| build | patch | data | status |
|---|---|---|---|
| `27459479` | 1.42.0.2 | 16/12/2026 | alvo atual |

## Licença

GPL-3.0 — veja [LICENSE](LICENSE).
