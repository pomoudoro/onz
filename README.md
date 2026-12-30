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
| **S1** — v0.1 só mira (`onz-core`) | 🚧 em construção — S1.1–S1.5 ok (smoke 7/7 + 10/10 players em bots) |
| **S2** — v0.2 cara de produto (`onz-panel`, `onz-hub`) | ⏳ |
| **S3** — v1.0 público + research | ⏳ |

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
src/core/                            onz-core.exe (C++20, Win32, namespace onz::)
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
onz-core --verify [--soak 60]     smoke S1.4: gate em 2 pontas + 7 passos do games/cs2.md §8
onz-core --attach --dry-run       (S1.5+) lê, escolhe alvo, loga FOV/ângulo (não move o mouse)
onz-core --calibrate              (S1.7) mede counts/grau da sua sensibilidade e grava no config
onz-core --stats                  (S1.9) última sessão (aquisição, hit rate, reação)
```

Contrato do gate: **disco** = tamanho + sha256 de `cs2.exe`, `client.dll`,
`engine2.dll` e `csgo/steam.inf` contra `offsets/builds/27459479/build.json` +
valores do `steam.inf`; **runtime** = `dwBuildNumber` (contador interno do
engine, `14202` nesta build — não é o buildid do Steam) e
`dwNetworkGameClient`/`signOnState`. Divergência = recusa antes de ler entidade.
Detalhes em [docs/offsets.md](docs/offsets.md).

## Pipeline de offsets

`tools/build_offsets.py` varre `client.dll`/`engine2.dll` em disco com patterns derivados do REA da build, resolve referências RIP-relativas e grava `offsets/builds/<buildid>/offsets.json`. Contrato: **0 ou >1 match = ausência, nunca "o primeiro"**. O core só usa offsets com `verified: true` e hash de build batendo.

## Escopo

- **v0.1 (S1):** leitura + alvo + humanizer + calibração + validação offline em bots.
- **v0.2 (S2):** `onz-panel` (ImGui/D3D11, stream proof), triggerbot, RCS, ESP do recorte, bomb, hub/onboarding/updater.
- **Fora do B1:** silent aim, resolver, anti-aim, chams, glow, no flash/smoke, third person, no zoom, skin changer.
- **Research S3:** KMDF em VM, HID, DMA, leaked certs (FACEIT/GC) — sem promessa de bypass.

## Referência de builds

| build | patch | data | status |
|---|---|---|---|
| `27459479` | 1.42.0.2 | 16/12/2026 | alvo atual |

## Licença

GPL-3.0 — veja [LICENSE](LICENSE).
