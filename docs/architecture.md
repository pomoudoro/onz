# Arquitetura — ONZ

Documento central da arquitetura da versão `0.2.0` (build alvo `27459479`,
Patch 1.42.0.2, `dwBuildNumber=14202`). Cada componente tem documento próprio;
aqui ficam o desenho geral, os contratos B1 e o layout do repositório.

## Visão de componentes

```text
                    ┌──────────────────────────────┐
                    │           cs2.exe            │
                    │      build 27459479          │
                    └─────────────▲────────────────┘
                                  │ 0x1010 + ReadProcessMemory
                                  │ somente leitura
      ┌───────────────────────────┴───────────────────────────┐
      │                      onz-core.exe                      │
      │ C++20 x64 · gate → offsets → entidades → alvo → mira   │
      │ humanizer · RCS · scope · triggerbot · config · stats  │
      └─────────────┬────────────────────────────┬─────────────┘
                    │ named pipe JSON            │ SendInput (mouse)
                    │ \\.\pipe\onz-core          ▼
      ┌─────────────▼─────────────┐        câmera do jogo
      │        onz-panel.exe      │
      │ Dear ImGui + Direct3D 11  │
      │ overlay · menu de 6 abas  │
      └───────────────────────────┘

      onz-hub.exe · Tauri 2 (Rust)
      onboarding → check build → offsets → jogar (spawn core + painel) → tray · updater
```

| Componente | Responsabilidade | Documento |
|---|---|---|
| `onz-core.exe` | Motor C++20 x64: processo/gate, offsets, entidades, alvo, humanizer, RCS, scope, triggerbot, config, stats e IPC. É o dono do loop e do config. | [config.md](config.md) · [offsets.md](offsets.md) |
| `onz-panel.exe` | Overlay Dear ImGui + D3D11: menu de 6 abas, HUD, overlay visual, WORLD no overlay, stream-proof e editor de config via IPC. | [panel.md](panel.md) |
| `onz-hub.exe` | Launcher Tauri 2 (Rust): onboarding 01–05, tray, presets, captura de teclas, updater minisign, feed de offsets Ed25519 e ciclo de vida de core/panel. | [hub.md](hub.md) |
| `tools/` + `offsets/` | Pipeline de offsets (`build_offsets.py`), auditoria de hardening, validação offline (harness externo, fora do produto), assinatura do feed de offsets e empacotamento. | [offsets.md](offsets.md) · [hardening.md](hardening.md) |

## Contratos B1

Contratos invioláveis do produto atual:

- **Somente leitura:** nunca abrir `PROCESS_VM_WRITE` / `VM_OPERATION`; sem
  `WriteProcessMemory`, sem injeção, sem hook e sem driver. O processo do jogo é
  aberto com `PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION` (`0x1010`) e
  lido só com `ReadProcessMemory`.
- **Gate de build em duas pontas:** **disco** (tamanho + sha256 de `cs2.exe`,
  `client.dll`, `engine2.dll` e `csgo/steam.inf` contra
  `offsets/builds/27459479/build.json` + valores do `steam.inf`) e **runtime**
  (`dwBuildNumber` — contador interno do engine, `14202` nesta build, não é o
  buildid do Steam — e `dwNetworkGameClient`/`signOnState`). Divergência =
  recusa antes de ler entidade.
- **Mira sempre pelo mouse:** nenhuma escrita de `dwViewAngles`; o movimento sai
  por `SendInput` relativo com humanizer, acumulador fracionário e guarda de
  foco (PID em primeiro plano).
- **Leitor plugável:** `IMemoryReader` (`mem.hpp`); `UsermodeReader` é a
  implementação desta versão (driver é pesquisa de S3, fora do produto atual).
- **Core dono do loop e do config:** o painel lê `status` e edita config pelo
  named pipe `\\.\pipe\onz-core`; o core valida, grava `config/local.json`
  (precedência `--config` > `ONZ_CONFIG` > `config/local.json`) e aplica em
  runtime (hot-swap) sem reiniciar o loop.
- **Hub só orquestra:** o hub não abre o jogo, não lê memória e não envia
  input; ele lança core/panel, sinaliza o evento de parada e gerencia arquivos e
  atualizações.

## Pipeline de offsets

O `onz-core` nunca chuta offset. Todo global e campo usado em runtime vem de
`offsets/builds/27459479/offsets.json`, gerado por `tools/build_offsets.py` a
partir dos binários em disco. Contrato: **pattern único** — cada pattern precisa
casar exatamente 1 vez em `.text`; 0 ou >1 match significa ausência e falha a
derivação inteira (nunca "pega o primeiro"). Globais só são aceitos se o alvo
RIP-relativo cair em seção de dados; campos sem pattern estável vêm de
`schema_fields.json` (schema declarado + confirmação em runtime) ou entram como
`runtime+manual`. `--verify` re-deriva tudo e compara com o `offsets.json` em
disco; o core só usa offsets com `verified: true` e hash de build batendo.

Na build `27459479`: **19 globais + 71 campos**, todos verificados. REA,
patterns, offsets e método em [offsets.md](offsets.md).

## Core ↔ painel (IPC)

Named pipe `\\.\pipe\onz-core` (ou nome escolhido por `--pipe`), uma linha JSON
por request e uma por resposta; o `CoreIpcServer` roda em thread própria e aceita
reconexão. O `PanelIpc` faz poll de `status` a cada ~200 ms (inclui sessão,
gates, alvo, local, `world` e config) e enfileira comandos da UI com timeout de
2 s: `ping`, `status`, `get_config`, `set_config`, `apply_preset`, `reset_config`,
`panic`, `rearm` e `stop`. Validação, persistência, hot-swap e detalhamento do
protocolo em [panel.md](panel.md) e [config.md](config.md).

O `world` é publicado no `status` (~200 ms) quando os offsets WORLD existem:
`curtime`, `rules` (C4 plantada/defuse/round), `c4`, `grenades[]`,
`ground_weapons[]`, contagens e entidades varridas; `local` inclui
`armor`/`dormant`.

## Estrutura do repositório

```text
CMakeLists.txt / CMakePresets.json   build x64 (Ninja + MSVC)
offsets/builds/27459479/build.json   build alvo: hashes, steam.inf, manifest
config/default.json                  config versionada v5 (mira, humanizer, RCS/scope/triggerbot, keys)
config/presets/*.json                presets v5: casual, pro, streamer, rage
tools/devshell.ps1                   inicializa MSVC + Windows SDK na sessão
tools/bootstrap_sdk.ps1              Windows SDK C++ via NuGet (sem admin)
tools/build_offsets.py               pipeline de offsets (S1.3b)
tools/validate_offline.py            harness externo de validação em bots (fora do produto)
tools/hardening_audit.py             auditoria S2.4 read-only (módulos, RX, IAT, handles, telemetria)
tools/package_release.ps1            build + stage + ISCC + assinatura minisign/latest.json
tools/sign_offsets_feed.py           manifesto Ed25519 do feed de offsets
src/core/                            onz-core.exe (C++20, Win32, namespace onz::)
  mem/ proc/ gate/ offsets/          leitura read-only, gate de disco + runtime
  entities/ target/ aim/ human/      pawns/ossos/armas, seleção, SendInput, humanizer
  input/                             keybinds (hold/toggle/always) + panic
  assist/                            RCS, scope controller (AWP/SSG) e triggerbot
  config/ stats/ session/            config JSON, estatísticas de sessão e sessão
  ipc/                               named pipe JSON core ↔ painel (CoreIpcServer/IpcClient)
src/panel/                           onz-panel.exe (overlay Dear ImGui + D3D11, menu 6 abas, IPC)
tests/core_tests.cpp                 testes C++ do core (10 grupos, registrado no CTest)
hub/                                 onz-hub (Tauri 2): UI estática + backend Rust + tray/updater
installer/onz.iss                    instalador Inno Setup per-user (sem admin)
.github/workflows/ci.yml             CI (Windows): build/testes C++, hardening estático, Rust/UI do hub
docs/architecture.md                 este documento: componentes, contratos e estrutura
docs/config.md                       CLI, config v5, humanizer, assistência e presets
docs/offsets.md                      pipeline/REA dos offsets da build
docs/hub.md                          arquitetura do hub, feed assinado, updater, instalador e evidências
docs/panel.md                        arquitetura do painel ImGui/D3D11, abas, protocolo IPC e limites
docs/validation.md                   evidência das sessões offline, refinamentos, hardening, painel, WORLD e publicação
docs/hardening.md                    auditoria S2.4 (metodologia, contrato read-only, saídas reais e limites)
docs/checklist-melhorias.md          checklist dos lotes de refinamentos v0.2 (config v4/v5/S2.4/S2.1/WORLD) e limites
docs/faceit-gc.md                    research FACEIT/GC (S3, planejado): regras, requisitos, gaps e runbook
docs/changelog.md                    histórico de versões e marcos
third_party/nlohmann/                JSON (MIT)
third_party/imgui/                   Dear ImGui v1.93.1 vendorizado (MIT)
```

## Referências

- [config.md](config.md) — CLI do core, precedência, humanizer, assistência, presets e stats.
- [panel.md](panel.md) — overlay, abas, IPC, HUD/overlay e limites.
- [hub.md](hub.md) — onboarding, comandos Tauri, updater, feed de offsets e instalador.
- [offsets.md](offsets.md) — contrato, REA e tabela de offsets da build 27459479.
- [hardening.md](hardening.md) — auditoria S2.4 e limites do que foi observado.
- [validation.md](validation.md) — evidências, metodologia e limites de validação.
- [faceit-gc.md](faceit-gc.md) — research e plano de construção para FACEIT e Gamers Club (S3, planejado).
- [changelog.md](changelog.md) — versões e marcos.
