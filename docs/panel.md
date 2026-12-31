# onz-panel — overlay ImGui/D3D11 + editor via IPC (S2.1)

Data: 2026-12-30 · versão `0.2.0` · build alvo `27459479` (`dwBuildNumber=14202`)
Arquivos: `src/panel/*`, `src/core/ipc/*`, `third_party/imgui/` (v1.93.1 vendorizado, patch local em `imgui.cpp` neutralizando a URL do FAQ)

## O que é

`onz-panel.exe` é o overlay e o editor de runtime do ONZ:

- janela translúcida **topmost**, layered, **click-through** por padrão, desenhada com
  **Dear ImGui + Direct3D 11** (textura offscreen BGRA8 → staging → DIB 32bpp →
  `UpdateLayeredWindow` com alpha por pixel);
- **somente leitura** no jogo: anexa ao `cs2.exe` com
  `PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION` (`0x1010`) e usa
  `ReadProcessMemory` para o ESP; **nunca envia input** (`SendInput`/`mouse_event`
  não existem no painel);
- **o core é o dono do config** (`config/local.json`): o painel é cliente do named
  pipe `\\.\pipe\onz-core` e pede `get_config`/`set_config`/`apply_preset`/
  `reset_config`/`panic`/`rearm`/`stop`; o core valida, grava e aplica em runtime
  (hot-swap) sem reiniciar o loop;
- **stream-proof** dinâmico: `WDA_EXCLUDEFROMCAPTURE` (`0x11`) ligado por padrão
  (invisível em capturas/stream), alternável por **F8** ou pela aba VISUAL; o log
  registra `overlay ...... stream-proof ON/OFF`;
- **menu interativo** com **Insert** ou **Ctrl+M**: alterna a janela entre click-through e
  interativa (recebe mouse/teclado do ImGui), devolve o foco ao CS2 ao fechar e
  reafirma `HWND_TOPMOST` a cada frame visível (`SWP_NOACTIVATE`) para continuar
  acima do CS2, que também é topmost.

O overlay só aparece com o CS2 em foco (ou com o menu aberto); perdeu o foco do
jogo, o `panel` esconde a janela e para de desenhar.

## Como rodar

```powershell
# core dono do config no pipe default \\.\pipe\onz-core
.\build\x64-release\bin\onz-core.exe --run --config config\local.json
# painel na mesma sessão (outro terminal)
.\build\x64-release\bin\onz-panel.exe

# pipe isolado para teste/bancada
.\build\x64-release\bin\onz-core.exe --run --config <cfg> --duration 60 --pipe onz-test
.\build\x64-release\bin\onz-panel.exe --duration 50 --capture-visible --pipe onz-test --config <cfg>
```

| Opção | Efeito |
|---|---|
| `--pid <pid>` | alvo específico (default: primeiro `cs2.exe`) |
| `--offsets-dir <dir>` | raiz `offsets/` (default: sobe a partir do exe / `ONZ_OFFSETS_DIR`) |
| `--config <arquivo>` | config alternativo para o fallback offline e stats |
| `--pipe <nome>` | named pipe do core (default `\\.\pipe\onz-core`; aceita `onz-core` ou nome completo) |
| `--duration <seg>` | duração da sessão; default até Ctrl+C/fechar |
| `--fps <n>` | taxa do overlay (default 60, clamp 10–240) |
| `--all` | inicia mostrando aliados (ciano) |
| `--no-fov` / `--no-box` / `--no-skeleton` / `--no-snaplines` / `--no-target` | desliga cada camada do desenho |
| `--capture-visible` | inicia com stream-proof OFF (`WDA_EXCLUDEFROMCAPTURE` desligado; para screenshot) |
| `--help` | ajuda completa |

Teclas globais do painel: **Insert** ou **Ctrl+M** abre/fecha o menu (Ctrl+M cobre teclados 60% sem Insert); **F8** alterna stream-proof.
As teclas de mira/triggerbot/panic continuam sendo lidas e aplicadas pelo core
(`keys.*` no config), não pelo painel.

No topo do menu, o toggle **DM: todos os lados (aim + ESP)** aplica de uma vez
`aim.ignore_teammates=false`, `aim.visible_only=false` (via `set_config` no core,
hot-swap + gravação em `local.json`) e `show_allies=true` no overlay. As
preferências visuais e `stream_proof` são persistidas em `config/overlay.json`,
carregadas ao iniciar (flags CLI sobrescrevem) e recarregadas
em runtime quando o hub altera `show_allies`; na aba AIM, os checkboxes
`ignore_teammates` e `visible_only` também aplicam na hora.

## Abas do menu (6)

| Aba | Conteúdo |
|---|---|
| **AIM** | Mira (FOV, seleção de alvo, osso, histerese/margem, troca por distância/HP, ignorar aliados, somente visíveis + graça, distância máxima, mix de ossos, tick, lead), Humanizador base v5 (reação, ease, jitter, overshoot, stop radius, miss, tempos, tau, jitter de duração, arco, lock stop-only, graça de alvo perdido, override acumulado 2,5°/80 ms/pausa 300 ms, seed), Humanizador por arma (`ak/m4/awp/ssg/pistol/deagle` + copiar da base), RCS (força, cauda, armas), Scope (modo, zoom, cooldown, hold/release, manual), Triggerbot (enabled, delay, hold, cooldown, distância, hitchance, `defer_when_user_firing`) |
| **VISUAL** | Stream-proof (F8), círculo de FOV, crosshair, caixas (estilo contorno/cantos/preenchida + cor personalizada), barra de HP, **armadura**, esqueleto, snaplines, textos, destaque do alvo, aliados, **ocultar dormant**, **distância máxima**, HUD, marca-d'água e legenda de cores. Preferências salvas em `config/overlay.json` (não vão para o config do core; sobrevivem a reinícios do painel) |
| **WORLD** | Dados reais de `C_CSGameRules` (freeze/round_time/game_phase/bomb target/planted/dropped/win), **C4** (`dwPlantedC4`: estado, site A/B, timer `m_flC4Blow - curtime`, defuse `m_flDefuseCountDown - curtime`, flags `cannot_be_defused`/`c4_activated`/`ten_sec_warning`/dormant, defuser), **granadas** (itens no chão e projéteis por `m_designerName`, live/detonate/bounces/thrower/smoke), **armas no chão** (`weapon_*` com `m_hOwnerEntity` inválido, label/def_index), origem em `m_vecAbsOrigin`, e sessão (fase/local/alvo). Lê do bloco `world` do IPC do core ou, sem ele, direto do CS2 (read-only). Toggles WORLD no overlay são runtime-only |
| **CONFIG** | Editor sincronizado com o core (fonte de verdade quando conectado; fallback offline em leitura). **Aplicar e salvar (core)** valida keybinds (`parse_key_bindings`) e config (`config_from_json`) antes de enviar `set_config`; **Descartar alterações**; presets `casual/pro/streamer/rage` (`apply_preset`); **Resetar defaults (v5)** (`reset_config`); hotkeys (aim/triggerbot/panic + modos); mouse/sensibilidade (sensibilidade CS, `m_yaw`, `m_pitch`); stats dir; atalhos de sessão (Panic, Rearmar, Parar core) |
| **AC** | Contrato read-only, gates reportados pelo core (disco/runtime/`dwNetworkGameClient`/em partida) com checks de disco/runtime, hardening S2.4 (resumo do scanner/auditoria), escopo B1 (roda só com build 27459479 e gates OK; não roda em FACEIT/GC 2.0) |
| **INFO** | Produto (`ONZ / CS2 - de primeira.`, versão, build alvo), sessão (pids, pipe, fase, uptime, anexo local, overlay fps/stream-proof/menu), caminhos (offsets, config, stats) e resumo de `stats/last-session.json` |

O editor de config carrega o snapshot `status.config` do core; enquanto houver
edição pendente ele não é sobrescrito pelo poll. Alterações locais não enviadas
são descartadas quando um preset é aplicado. Com o core offline, a aba CONFIG
mostra o config local em modo leitura e falha com mensagem clara ao tentar
aplicar/presetar.

## Painel ↔ core: named pipe JSON

- **Protocolo:** uma linha JSON por request, uma linha JSON por resposta, no
  pipe nomeado (default `\\.\pipe\onz-core`). O `CoreIpcServer` roda em thread
  própria, atende um cliente por vez e aceita reconexão.
- **`PanelIpc` (cliente no painel):** thread própria; reconecta a cada ~1 s
  quando o core está offline; faz poll de `status` a cada ~200 ms e guarda o
  último snapshot; enfileira pedidos da UI com timeout de 2 s e devolve os
  resultados para o loop drenar.
- **Comandos do core:** `ping`, `status`, `get_config`, `set_config`,
  `apply_preset {name}`, `reset_config`, `panic`, `rearm`, `stop`.
- **Validação no core:** `set_config` rejeita config não-objeto/campos ausentes,
  valida keybinds (`lbutton`/`rbutton` reservados; `always` inválido para
  triggerbot/panic) e passa por `config_from_json` (clamps e ranges v5);
  `apply_preset` resolve `config/presets/<nome>.json` (ou caminho direto) e
  rejeita preset ausente; `reset_config` usa `make_default_config()` (v5).
  Em sucesso o core grava `save_config` no caminho de escrita
  (`--config` > `ONZ_CONFIG` > `config/local.json`), responde `ok/applied/saved/config`
  e enfileira o hot-swap para o loop.
- **Hot-swap no loop:** o core aplica o config pendente entre ticks, reparseia
  keybinds, atualiza `status.config` e loga
  `config ....... atualizado em runtime via painel (...)`.
- **Panic/rearm/stop:** `panic` liga o panic do core (solta botões, desarma
  mira/triggerbot/scope; incrementa `counters.safety.panic_events` e loga
  `panic ........ ativado pelo painel`); `rearm` desarma o panic; `stop` encerra
  o loop graciosamente (`parada ........ solicitada pelo painel`), grava stats
  (`stats/last-session.json` + `session-<AAAAMMDD-HHMMSS>.json`) e sai.
- **`status` publicado (~200 ms):** `product`, `version`, `mode`, `phase`, `pid`,
  `game_pid`, `build`, `patch_version`, `dw_build_number`, `offsets_root`,
  `config_path`, `stats_dir`, `uptime_s`, `disk_ok`, `runtime_ok`, `focused`,
  `sign_on_state`, `gates{disk,runtime,build_in_memory,net_client_ok,in_match}`,
  `keys{aim,aim_mode,triggerbot,triggerbot_mode,panic,aim_open,trigger_open,panic_active}`,
  `target`, `local` (inclui `armor`/`has_armor`/`dormant`), `world` (curtime,
  `rules`, `c4`, `grenades[]`, `ground_weapons[]`, `counts`, `entities_scanned`;
  varrido a cada 200 ms quando os offsets WORLD existem), `counters`,
  `disk_checks`, `runtime_checks`, `config` (v5).

## Desenho: HUD e ESP

- **HUD** (canto superior esquerdo, dentro do overlay): marca `ONZ / CS2 | painel |
  build`, estado do CS2 (pid/vivos/aliados/inimigos/visíveis/foco), local
  (HP/armadura/arma/def/scope/zoom/shots/RCS/accuracy), linha `world:` (C4
  estado/site/timer/defuse ou contagem de granadas/armas/entidades), alvo
  selecionado, status do core (online/offline, pid, fase, uptime, gates, teclas,
  sessão, overlay fps, menu, stream-proof), última sessão e toasts de ação.
- **ESP:** caixas com barra de HP e **barra de armadura** (3 estilos: contorno,
  cantos ou preenchida + contorno; cor personalizada opcional para inimigos),
  esqueleto, snaplines, textos (nome/time/HP/armadura, arma/def, distância,
  visibilidade), círculo de FOV tracejado e crosshair. **Skip dormant** e
  **distância máxima** filtram jogadores e marcadores WORLD. Cores: vermelho
  sólido = inimigo visível (`m_bSpottedByMask`); rosa tracejado = sem
  visibilidade confirmada; ciano = aliado; amarelo = alvo do seletor; azul =
  armadura. A visibilidade continua aproximada por `m_bSpottedByMask` (raycast
  real é S3).
- **WORLD no overlay:** marcador de C4 (losango + site/estado/timer/defuse),
  **HUD do timer da bomba** no topo central (barra de progresso, aviso de 10 s,
  defuse em andamento, desarmada/explodiu), marcadores de granadas/projéteis
  (cor por tipo, distância, countdown de detonação) e armas no chão (label +
  distância), todos filtrados por skip dormant/distância máxima e projetados
  pela `dwViewMatrix`.

## Arquivos

```text
src/panel/main.cpp          args, DPI, attach read-only 2 s, loop D3D11/ImGui, IPC, HUD/menu/ESP
src/panel/overlay.{hpp,cpp}  janela layered/topmost, D3D11+ImGui, UpdateLayeredWindow, foco, stream-proof
src/panel/menu.cpp          tema ONZ, janela do menu, abas AIM/VISUAL/WORLD
src/panel/menu_config.cpp   aba CONFIG (editor, presets, hotkeys, sessão/panic)
src/panel/menu_info.cpp     abas AC e INFO
src/panel/esp.{hpp,cpp}     ESP/HUD/toasts via ImDrawList
src/panel/panel_ipc.{hpp,cpp} cliente IPC em thread própria
src/panel/panel_state.hpp   estado da UI (VisualConfig, editor, toasts)
src/core/ipc/ipc.{hpp,cpp}  CoreIpcServer (servidor) e IpcClient (testes/cliente síncrono)
src/core/main.cpp           handle_ipc, publish_ipc_status, hot-swap, panic/rearm/stop
src/core/config/config.*    config_to_json/config_from_json v5 (exportados/testados)
third_party/imgui/          Dear ImGui v1.93.1 vendorizado (MIT)
```

## Validação (30/12/2026)

Evidências completas e limites em [validation.md](validation.md) (seção S2.1) e
capturas em `docs/validation/panel-s21-*.png`:

- `ctest` 1/1 e `onz_tests`: 10 grupos PASS — `keys`, `config` (roundtrip JSON v5,
  clamps, config parcial, rejeita não-objeto, keybinds inválidas), `humanizer`,
  `override`, `bones`, `target`, **`world`** (classificação por designer name,
  C4/timers/defuse/site, granadas/projéteis/armas no chão, rules, armor/dormant,
  JSON e fallback sem offsets WORLD), `scope`, `ipc` (`CoreIpcServer`/`ping`/erro/
  reconexão/pipe inexistente/stop) em pipe temporário, `stats`;
- `python tools\hardening_audit.py --static-only`: **clean** — core/panel 0 URLs,
  0 imports proibidos; fonte 51 arquivos, 0 violações;
- IPC real com core ao vivo no CS2 em partida (pid 17320, build 27459479,
  `signOnState=6`): ping/status/get/set válido persistido e aplicado com hot-swap
  (fov 4.2, graça 140 ms, tau 44, override 3.3°, deagle RCS on, aim toggle →
  `status.keys.aim_mode=toggle`); rejeições (lbutton, always+hold, config ausente,
  não-objeto) sem alterar disco; preset `casual` (fov 9.0) persistido; preset
  inexistente rejeitado; `reset_config` → defaults v5; reconexão; panic (contador
  e log) → rearm; stop gracioso com stats gravados (3352 B);
- painel real com core ao vivo: attach `0x1010`, build 27459479, `ipc ... core
  online`, overlay ESP/HUD em tela (1920×1080) e menu aberto por Insert com as 6
  abas renderizadas; clique sintético em CONFIG → preset `streamer` → toast
  "config aplicada no core (hot-swap em runtime)", log do core
  `config ....... atualizado em runtime via painel (fov=6.5deg ...)` e disco
  atualizado (fov 6.5, tau 40.0); Insert fecha o menu, foco volta ao CS2
  (`painel ...... menu fechado (click-through)`) e o overlay continua visível
  após a correção de z-order (reafirmar `HWND_TOPMOST` a cada frame visível);
  F8 alternou `stream-proof ON/OFF` no log;
- pacote reassinado e instalador validados (ver [validation.md](validation.md)).

## Limites

- **Input físico:** os testes de UI usaram cliques/teclas sintéticos
  (`SetCursorPos`/`mouse_event`/`keybd_event`) só para smoke de interação e
  hot-swap; não são evidência de sessão ao vivo com mouse/teclado físicos (item
  Tier S #2).
- **WORLD/C4/granadas ao vivo:** o scan WORLD foi validado ao vivo em partida
  real (curtime, rules, 22 armas no chão com label/def_index/origem e
  `armor`/`dormant` no local) mas a sessão observada não tinha C4 plantada nem
  granadas/dormant=1; C4/timer/defuse/site e projéteis foram validados por
  schema + teste sintético `world`. Inventário/economia/radar e labels de
  utilidade (smoke/molotov) não fazem parte deste lote.
- **Armadura:** usa só `C_CSPlayerPawn.m_ArmorValue` (0x1F00); os campos de
  `CCSPlayerController` vieram inconsistentes em runtime e não são usados.
- **Visibilidade:** `m_bSpottedByMask` + graça; raycast/oclusão real é S3.
- **Config instalado:** `local.json` v4 em disco migra para v5 em memória no core
  e no hub; o arquivo só é regravado ao aplicar/salvar pelo hub ou pelo painel.
- **Stream-proof:** `WDA_EXCLUDEFROMCAPTURE` vale para captura/stream via APIs do
  Windows; câmera externa/captura por hardware não é coberta.
