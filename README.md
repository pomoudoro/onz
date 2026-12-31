<p align="center">
  <img src="hub/app-icon.png" alt="ONZ" width="132">
</p>

<h1 align="center">ONZ / CS2</h1>

<p align="center"><strong>de primeira.</strong></p>

<p align="center">
  Cheat externo <strong>read-only</strong> para CS2 no Windows x64: leitura por <code>ReadProcessMemory</code> e mira por input humanizado.
</p>

<p align="center">
  <a href="https://github.com/pomoudoro/onz/actions/workflows/ci.yml"><img src="https://github.com/pomoudoro/onz/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <a href="https://github.com/pomoudoro/onz/releases/latest"><img src="https://img.shields.io/github/v/release/pomoudoro/onz?label=release" alt="Release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licen%C3%A7a-GPL--3.0-blue" alt="Licença GPL-3.0"></a>
  <img src="https://img.shields.io/badge/Windows-10%2B%20x64-0078d4" alt="Windows 10+ x64">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599c" alt="C++20">
  <img src="https://img.shields.io/badge/Rust-Tauri%202-1f2937" alt="Rust e Tauri 2">
</p>

<p align="center">
  <a href="#capacidades">Capacidades</a> ·
  <a href="#showcase">Showcase</a> ·
  <a href="#arquitetura">Arquitetura</a> ·
  <a href="#instalação">Instalação</a> ·
  <a href="#estado">Estado</a> ·
  <a href="#testes-e-validação">Testes e validação</a> ·
  <a href="#roadmap">Roadmap</a> ·
  <a href="#documentação-complementar">Documentação</a>
</p>

## Visão geral

O ONZ lê o estado do CS2 com acesso somente leitura, decide alvo e assistência fora do jogo e devolve movimento e disparo apenas como input de mouse via `SendInput`. Não escreve na memória do jogo, não injeta código, não usa hooks nem driver. A versão **v0.2.0** entrega o core `onz-core`, o painel `onz-panel`, o hub `onz-hub` e um instalador per-user.

Build alvo: `27459479` (Patch 1.42.0.2, 16/12/2026) · release atual: [v0.2.0](https://github.com/pomoudoro/onz/releases/tag/v0.2.0) · licença: GPL-3.0.

| Nível | Onde olhar |
|---|---|
| Visão rápida | [Capacidades](#capacidades), [Showcase](#showcase) e [Changelog](docs/changelog.md) |
| Visão técnica | [Arquitetura](#arquitetura), [Instalação](#instalação), [Estado](#estado) e [Testes e validação](#testes-e-validação) |
| Documentação profunda | [docs/](docs/) — um documento por componente, com método, evidências e limites |

## Capacidades

| Frente | O que faz |
|---|---|
| **Mira humanizada** | Alvo por FOV com histerese, seleção por mira/distância/HP, ossos `head`/`neck`/`chest` com mix, visibilidade por `m_bSpottedByMask`, lead pela velocidade real e humanizer v5 com perfis por arma (reação, envelope em sino, tremor, arco e override humano). |
| **Assistência** | RCS por delta do view punch, auto-scope para AWP/SSG com respeito ao zoom manual e triggerbot com hitchance e distância que cede ao disparo do jogador. |
| **Teclas e controle** | Binds configuráveis (`hold`/`toggle`/`always`), captura de tecla no hub e panic que fecha os gates e solta os botões. |
| **Painel e overlay** | `onz-panel` em Dear ImGui + Direct3D 11: menu de 6 abas (AIM/VISUAL/WORLD/CONFIG/AC/INFO), HUD de sessão, overlay visual (caixas, HP, esqueleto, snaplines, alvo, armadura) e stream-proof por F8 (`WDA_EXCLUDEFROMCAPTURE`). |
| **WORLD** | C4 (timer, defuse, site), granadas/projéteis, armas no chão e regras da rodada lidos do jogo e desenhados no overlay e na aba WORLD. |
| **Hub e distribuição** | `onz-hub` em Tauri 2: onboarding 01–05, tray, presets `casual`/`pro`/`streamer`/`rage`, updater assinado (minisign) pelo GitHub Releases, feed de offsets Ed25519 e instalador per-user em Inno Setup. |
| **Base read-only** | Gate de build em disco + runtime, offsets derivados por pattern único (19 globais + 71 campos na build `27459479`), config v5 com hot-swap via IPC e estatísticas de sessão. |

## Showcase

### Hub

<p align="center">
  <a href="docs/validation/hub-v0.2-inicio.png"><img src="docs/validation/hub-v0.2-inicio.png" alt="Hub — Início com CS2 aberto" width="720"></a><br>
  <em>Início: CS2 aberto, cards recolhidos por estado e log de atividade.</em>
</p>

| Configuração (config v5) | Diagnóstico |
|---|---|
| <a href="docs/validation/hub-v0.2-v5-config.png"><img src="docs/validation/hub-v0.2-v5-config.png" alt="Hub — Configuração" width="420"></a> | <a href="docs/validation/hub-v0.2-v5-diag.png"><img src="docs/validation/hub-v0.2-v5-diag.png" alt="Hub — Diagnóstico" width="420"></a> |
| Mira, humanizer, presets, scope, triggerbot, teclas e mouse. | Última sessão, caminhos do pacote e log do core. |

| Teclas & panic | Instalado: build e offsets |
|---|---|
| <a href="docs/validation/hub-v0.2-teclas.png"><img src="docs/validation/hub-v0.2-teclas.png" alt="Hub — Teclas e panic" width="420"></a> | <a href="docs/validation/hub-s2.3-installed-build.png"><img src="docs/validation/hub-s2.3-installed-build.png" alt="Hub instalado — Checar build" width="420"></a> |
| Captura de tecla pelo backend Rust, com Restaurar padrão e alterações não salvas. | Hub instalado rodando `Checar build` e sincronização de offsets. |

Mais capturas do hub (link para a imagem original): [confirmação de preset](docs/validation/hub-v0.2-confirm.png) · [hub instalado](docs/validation/hub-v0.2-installed.png) · [instalado v5](docs/validation/hub-v0.2-v5-installed.png) · [sessão anexada](docs/validation/hub-s2.3-attached.png) · [instalado](docs/validation/hub-s2.3-installed.png).

### Painel

<p align="center">
  <a href="docs/validation/panel-s21-overlay.png"><img src="docs/validation/panel-s21-overlay.png" alt="Painel — overlay em jogo" width="720"></a><br>
  <em>Overlay em jogo: caixas, esqueleto, snaplines, alvo e HUD de sessão.</em>
</p>

| AIM | VISUAL |
|---|---|
| <a href="docs/validation/panel-s21-aim.png"><img src="docs/validation/panel-s21-aim.png" alt="Painel — aba AIM" width="420"></a> | <a href="docs/validation/panel-s21-visual.png"><img src="docs/validation/panel-s21-visual.png" alt="Painel — aba VISUAL" width="420"></a> |
| Parâmetros da mira, humanizer e seleção de alvo. | Camadas do overlay, HUD e stream-proof. |

| CONFIG | AC |
|---|---|
| <a href="docs/validation/panel-s21-config.png"><img src="docs/validation/panel-s21-config.png" alt="Painel — aba CONFIG" width="420"></a> | <a href="docs/validation/panel-s21-ac.png"><img src="docs/validation/panel-s21-ac.png" alt="Painel — aba AC" width="420"></a> |
| Edição do config do core via IPC, presets e hotkeys. | Contrato somente leitura e hashes do build. |

| WORLD (captura S2.1) | INFO |
|---|---|
| <a href="docs/validation/panel-s21-world.png"><img src="docs/validation/panel-s21-world.png" alt="Painel — aba WORLD" width="420"></a> | <a href="docs/validation/panel-s21-info.png"><img src="docs/validation/panel-s21-info.png" alt="Painel — aba INFO" width="420"></a> |
| Aba WORLD na S2.1, antes do preenchimento com os dados ao vivo do lote S2.2. | Versões, caminhos e resumo do contrato. |

> Capturas do painel de 30/12/2026 (validação S2.1). A aba WORLD passou a receber C4, granadas, armas e regras no lote S2.2 — ver [docs/validation.md](docs/validation.md).

## Arquitetura

```text
cs2.exe (build 27459479)
   ▲  0x1010 + ReadProcessMemory (somente leitura)
   │
onz-core.exe  ── named pipe JSON ──▶  onz-panel.exe
   │  \\.\pipe\onz-core                Dear ImGui + D3D11 · overlay · 6 abas
   │
   └─ SendInput relativo ─▶ mouse do Windows ─▶ câmera do jogo

onz-hub.exe (Tauri 2 / Rust) — onboarding, tray, presets, updater, feed de offsets
```

- **Somente leitura:** processo aberto com `PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION` (`0x1010`) e leitura só com `ReadProcessMemory`; sem `WriteProcessMemory`, injeção, hook ou driver.
- **Gate em duas pontas:** disco (tamanho + sha256 de `cs2.exe`, `client.dll`, `engine2.dll` e `csgo/steam.inf`) e runtime (`dwBuildNumber` = `14202` nesta build + `signOnState`). Divergência recusa antes de ler entidades.
- **Mira é mouse:** nenhuma escrita em ângulo de visão; o movimento sai por `SendInput` relativo com humanizer, acumulador fracionário e guarda de foco.
- **Core dono do loop e do config:** o painel lê status e envia comandos pelo pipe; o core valida, grava `config/local.json` e aplica em runtime. O hub só orquestra processos, arquivos e atualizações.
- **Offsets derivados:** `tools/build_offsets.py` exige match único de cada pattern (0 ou >1 falha a derivação); na build atual são 19 globais + 71 campos verificados.

Componentes, protocolo IPC, contratos e layout do repositório em [docs/architecture.md](docs/architecture.md).

## Instalação

### Release (Windows 10+ x64)

1. Baixe o instalador em [GitHub Releases](https://github.com/pomoudoro/onz/releases/latest).
2. Execute `ONZ-Setup-0.2.0.exe`: instalação per-user em `%LOCALAPPDATA%\Programs\ONZ`, sem admin.
3. Abra o **ONZ Hub**, confira **Instalação → Checar build → Sincronizar offsets** e, com o CS2 aberto em partida, clique em **Jogar agora (anexar)**.

Assets da release `v0.2.0`: `ONZ-Setup-0.2.0.exe` (5 882 291 bytes, sha256 `828677c576fb43e8b19881a07b93a79aa3728bae56447e86de11e0c661ed3965`), `ONZ-Setup-0.2.0.exe.sig` e `latest.json` (manifesto do updater, UTF-8 sem BOM). O hub requer WebView2 Runtime.

### Compilar do código

**C++ (core, painel e testes)** — Build Tools 2022 (MSVC x64), `cmake` e `ninja`:

```powershell
python -m pip install --user cmake ninja
# Windows SDK via NuGet sem admin (pule se já houver Windows Kits\10):
powershell -ExecutionPolicy Bypass -File tools\bootstrap_sdk.ps1
. .\tools\devshell.ps1
cmake --preset x64-release
cmake --build --preset x64-release
.\build\x64-release\bin\onz-core.exe --version
```

`tools\devshell.ps1` detecta o Windows SDK pelo registro; o `bootstrap_sdk.ps1` só é necessário sem SDK instalado. Testes: `ctest --test-dir build\x64-release --output-on-failure`.

**Hub, updater e instalador** — Node/npm, Rust (`%USERPROFILE%\.cargo\bin`), WebView2 Runtime e Inno Setup 6 (`winget install --id JRSoftware.InnoSetup --scope user`):

```powershell
# build C++ + hub (Tauri 2) + stage + instalador dist\ONZ-Setup-0.2.0.exe
.\tools\package_release.ps1

# com updater assinado (.sig + dist\latest.json; chaves ficam fora do repo)
$env:TAURI_SIGNING_PRIVATE_KEY_PATH = "$env:LOCALAPPDATA\onz\keys\hub_updater.key"
$env:TAURI_SIGNING_PRIVATE_KEY_PASSWORD = "<senha>"
.\tools\package_release.ps1 -SignUpdate

# testes do backend Rust (feed Ed25519, HTTP local, path traversal)
cargo test --release --manifest-path hub\src-tauri\Cargo.toml
```

Detalhes de arquitetura, feed de offsets assinado, chaves, flags do instalador e limites em [docs/hub.md](docs/hub.md).

### Uso rápido pela CLI

```powershell
.\build\x64-release\bin\onz-core.exe --version
.\build\x64-release\bin\onz-core.exe --dry-run --preset casual --duration 3
.\build\x64-release\bin\onz-core.exe --run --config config\local.json
.\build\x64-release\bin\onz-panel.exe
```

No painel, **Insert** ou **Ctrl+M** abre/fecha o menu (útil em teclados 60% sem Insert) e **F8** alterna o stream-proof; no topo do menu, **DM: todos os lados (aim + ESP)** liga mira e ESP nos dois lados de uma vez (o card equivalente fica na aba Configuração do hub). Teclas padrão do core: mira `xbutton2` (`hold`), triggerbot `xbutton1` (`hold`) e panic `end`. CLI completa, config v5, presets e regras do humanizer em [docs/config.md](docs/config.md); abas e IPC do painel em [docs/panel.md](docs/panel.md).

## Estado

A **v0.2.0** conclui o escopo S2. Build alvo: `27459479` (Patch 1.42.0.2, 16/12/2026, `dwBuildNumber=14202`).

| Etapa | Estado |
|---|---|
| S0 — toolchain, build e `build.json` | Concluído |
| S1 — v0.1: core read-only, offsets, alvo, mira e humanizer v1 | Concluído |
| S2 — v0.2.0: perfis/RCS/scope/triggerbot, painel, WORLD, refinamentos v4/v5, hub, instalador, hardening | Concluído |
| S3 — research (raycast/visibilidade, KMDF, HID, DMA, FACEIT/GC) | Planejado, não iniciado |

**Limites e validação pendente**

- Validação ao vivo com input físico (Tier S #2) ainda não automatizada; as sessões de mira/triggerbot foram offline em bots `cs2_aim`.
- `onz-core --verify --soak 1` passou 7/7 (`SMOKE OK`) em rodadas com partida/bots ativos; na rodada final de publicação o CS2 aberto estava sem bots/pawns válidos (`controller ou pawn nulo/invalido`) e o smoke falhou — estado do jogo, não regressão. O dry-run no pacote instalado passou 250 ticks / 0 falhas / 0 sends.
- C4 plantada, granadas e `dormant=1` não apareceram na partida observada ao vivo; foram cobertos por schema e teste sintético `world`.
- Inventário, economia e radar não foram implementados.
- O canal público do updater, o `latest.json` sem BOM e a assinatura minisign foram validados, mas o download/instalação de uma versão futura pela UI não foi exercitado ponta a ponta; cliques no tray também não foram automatizados.
- As capturas do painel são da S2.1, anteriores ao preenchimento da aba WORLD no lote S2.2.

**Fora do contrato B1 (não faz parte desta versão):** silent aim, resolver, anti-aim, chams, glow, no flash/smoke, third person, no zoom, skin changer. A auditoria S2.4 verificou os artefatos do produto (imports, APIs, strings, handles, telemetria) e está documentada em [docs/hardening.md](docs/hardening.md); ela não afirma invisibilidade nem indetecção.

## Testes e validação

Resultados **offline** em bots (`cs2_aim`) e checagens locais/CI. Eles não são garantia de desempenho em partidas reais.

### Offline em bots (`cs2_aim`)

| Rodada | Escopo | Resultado |
|---|---|---|
| S1.10 | 3 × 30 s, AK-47, config calibrada | 21 engajamentos · 15/21 hits (71,4%) · 10 kills HS · reação 186 ms · aquisição 351 ms · erro final 0,382° · 0 falhas de leitura |
| S2.2 | 3 × 20 s, humanizer v2 + lead, config v2 | 28 engajamentos · 27/28 hits (96,4%) · 27 kills (26 HS) · reação 184,6 ms · erro final 0,052° · 0 falhas |
| S2.3 | 6 armas + triggerbot, config v3 | 54 tiros de mira / 53 hits (98,1%) · triggerbot AK 23/22 hits e AWP 7/6 · total 84 tiros / 81 hits (96,4%) · scope AWP 15/15 e SSG 9/9 |

### Automatizado e auditoria

| Checagem | Resultado |
|---|---|
| `ctest` / `onz_tests` | 1/1 · 10 grupos PASS (`keys`, `config`, `humanizer`, `override`, `bones`, `target`, `world`, `scope`, `ipc`, `stats`) |
| `cargo test --release` (hub) | 8/8 PASS |
| `node --check hub/ui/app.js` | exit 0 |
| Offsets (`build_offsets.py --verify`) | 19 globais + 71 campos verificados |
| Hardening estático (`hardening_audit.py --static-only --no-net`) | clean · 51 fontes · 0 imports/APIs proibidos · 0 URLs desconhecidas |
| Instalador e layout instalado | instalação silenciosa e desinstalação OK · `onz-core 0.2.0` · `--dry-run --preset casual` 250 ticks / 0 falhas / 0 sends |
| Canal público do updater | HTTP 200 anônimo · sha256 dos assets idênticos aos locais · `latest.json` sem BOM · `.sig` confere com o manifesto |
| CI (GitHub Actions) | jobs `C++ build, tests and hardening` e `Hub Rust tests and UI syntax` verdes em `main` |

Metodologia, tabelas por sessão, evidências brutas, hashes e limites completos em [docs/validation.md](docs/validation.md).

## Roadmap

- **Concluído:** S0, S1 (v0.1) e S2 (v0.2.0).
- **Validação em aberto:** sessão ao vivo com input físico (Tier S #2); observação ao vivo de C4 plantada, granadas e `dormant=1`; atualização de versão futura pela UI e cliques no tray; inventário/economia/radar.
- **S3 — research (planejado, fora da v0.2.0):** raycast/visibilidade (wall check), KMDF em VM, HID, DMA e leaked certs (FACEIT/GC). Research não é compromisso de entrega nem promessa de bypass ou indetecção. Regras, requisitos, gaps e runbook em [docs/faceit-gc.md](docs/faceit-gc.md).

## Documentação complementar

| Documento | Conteúdo |
|---|---|
| [docs/architecture.md](docs/architecture.md) | Componentes, contratos B1, pipeline de offsets, IPC e estrutura do repositório |
| [docs/config.md](docs/config.md) | CLI do core, config v5, humanizer, assistência, presets e estatísticas |
| [docs/hub.md](docs/hub.md) | Hub Tauri 2, onboarding, feed Ed25519, updater, instalador e evidências |
| [docs/panel.md](docs/panel.md) | Painel ImGui/D3D11, 6 abas, protocolo IPC e limites |
| [docs/offsets.md](docs/offsets.md) | Contrato, REA, pipeline e tabela de offsets da build `27459479` |
| [docs/validation.md](docs/validation.md) | Sessões offline, refinamentos v4/v5, painel, WORLD, hardening e publicação |
| [docs/hardening.md](docs/hardening.md) | Auditoria S2.4: metodologia, contrato read-only, saídas reais e limites |
| [docs/faceit-gc.md](docs/faceit-gc.md) | Research FACEIT/GC (S3, planejado): regras, requisitos, superfície do ONZ, gaps e runbook |
| [docs/checklist-melhorias.md](docs/checklist-melhorias.md) | Checklist dos lotes v0.2 e limites de cada entrega |
| [docs/changelog.md](docs/changelog.md) | Histórico de versões e marcos |
| [LICENSE](LICENSE) | Licença GPL-3.0 |

## Licença e créditos

Distribuído sob **GPL-3.0** — veja [LICENSE](LICENSE).

- [nlohmann/json](https://github.com/nlohmann/json) — MIT (`third_party/nlohmann/`)
- [Dear ImGui](https://github.com/ocornut/imgui) v1.93.1 — MIT (`third_party/imgui/`)
- [Tauri 2](https://tauri.app/) e crates Rust listados em `hub/src-tauri/Cargo.toml`
- [Inno Setup 6](https://jrsoftware.org/isinfo.php) — instalador per-user
