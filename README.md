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
> Escopo v0.1: **100% mira** — leitura externa + humanizer. Sem escrita em memória, sem injeção, sem hook, sem driver.

## Estado

| Etapa | Estado |
|---|---|
| **S0** — destravar (toolchain, repo, `build.json`) | ✅ concluído |
| **S1** — v0.1 só mira (`onz-core`) | ✅ concluído — S1.1–S1.10: gate 2 pontas + smoke 7/7, offsets 19 globais/39 campos, alvo/FOV/histerese, ossos, mira `SendInput` calibrada, humanizer v1, config/stats e 3 sessões offline (71.4% hits, 10 kills HS, reação 186 ms, aquisição 351 ms, erro 0.38°) |
| **S2** — v0.2 cara de produto (`onz-panel`, `onz-hub`, RCS/spray, triggerbot, perfis finos por arma, AWP scope/noscope, ESP/skeleton) | 🔄 em andamento — S2.1 `onz-panel` ESP/skeleton validado; S2.2 mira precisa (humanizer v2 + lead + config v2) |
| **S3** — v1.0 público + research (raycast/visibilidade, ...) | ⏳ |

## Arquitetura (B1)

```text
        ┌──────────────────────────── cs2.exe ────────────────────────────┐
        │  VAC usermode (scanner in-process) · VAC Live/VACnet (servidor) │
        └───────────────▲─────────────────────────────────────────────────┘
                        │ PROCESS_VM_READ + ReadProcessMemory (SÓ leitura)
        ┌───────────────┴──────────────┐        ┌───────────────────────────┐
        │ onz-core.exe (C++20 x64)     │◄──────►│ onz-panel (S2)            │
        │ proc → build gate → offsets  │  pipe  │ FOV circle · HUD · status │
        │ → entities → alvo → humanizer│ config │ abas · config · hotkeys   │
        └───────────────┬──────────────┘        └───────────────────────────┘
                        │ SendInput relativo
                        ▼
                   mouse do Windows ──► câmera do jogo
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
config/default.json                  config versionada (perfis, humanizer)
tools/devshell.ps1                   inicializa MSVC + Windows SDK na sessão
tools/bootstrap_sdk.ps1              Windows SDK C++ via NuGet (sem admin)
tools/build_offsets.py               pipeline de offsets (S1.3b)
tools/validate_offline.py            harness externo de validação em bots (fora do produto)
src/core/                            onz-core.exe (C++20, Win32, namespace onz::)
  mem/ proc/ gate/ offsets/          leitura read-only, gate de disco + runtime
  entities/ target/ aim/ human/      pawns/ossos/armas, seleção, SendInput, humanizer
  config/ stats/                     config JSON e estatísticas de sessão
docs/offsets.md                      pipeline/REA dos offsets da build
docs/validation.md                   evidência das sessões offline (S1.10 e S2.2)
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

## Uso (v0.1)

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
  `ssg`, `pistol`) com reação 150–300 ms, ease-out, jitter inicial que decai a
  zero, overshoot, stop radius apertado (0.10–0.15°), `miss_pct=0` e tempo de
  movimento; estados Idle/Reacting/Moving/Correcting/Locked com correção
  proporcional (`correction_gain=0.55`) e tracking fino contínuo no lock.
- **Mira:** FOV 8° com histerese `1.35×` e margem de troca `0.75°` (modos
  `crosshair`, `distance`, `lowest_hp`), osso `head`/`neck`/`chest` com fallback
  pela origem, `tick_hz=125`, `aim.lead_ms=20` (predição de velocidade angular
  do alvo com EMA; alvo parado não desloca), acumulador fracionário de mouse e
  guarda de foco (PID em primeiro plano; SendInput suprimido se o CS2 perder o
  foco).
- **Config v2:** `version: 2` adiciona `aim.lead_ms` e os perfis de precisão.
  Um `local.json` antigo (`version: 1`) tem o bloco `humanizer` v1 descartado
  no load (mantendo mouse/calibração e `aim`) e herda os defaults v2.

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
Metodologia, tabelas por sessão e limites em [docs/validation.md](docs/validation.md);
evidência bruta em `docs/validation/`.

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
- **v0.2 (S2):** polimento de HS por arma (spray/recuo/RCS, perfis finos, AWP com scope e noscope), triggerbot, `onz-panel` (ImGui/D3D11, stream proof), ESP/skeleton do recorte, bomb, hub/onboarding/updater.
- **Fora do B1:** silent aim, resolver, anti-aim, chams, glow, no flash/smoke, third person, no zoom, skin changer.
- **Research S3:** raycast/visibilidade (wall check), KMDF em VM, HID, DMA, leaked certs (FACEIT/GC) — sem promessa de bypass.

## Referência de builds

| build | patch | data | status |
|---|---|---|---|
| `27459479` | 1.42.0.2 | 16/12/2026 | alvo atual |

## Licença

GPL-3.0 — veja [LICENSE](LICENSE).
