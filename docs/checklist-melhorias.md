# Checklist de melhorias — refinamentos v0.2 (config v4/v5)

Data: 30/12/2026 · alvo: CS2 build `27459479` (Patch 1.42.0.2, `dwBuildNumber=14202`)
Base: revisão de humanizer/legit do plano v1.3 + pedido de presets por público.
Escopo: `onz-core`, `onz-hub`, `onz-panel`, config/presets, testes, docs e pacote.
Fora do lote: hardening/auditoria estilo-VAC (S2.4 do plano) e pesquisa S3.

## Itens

| # | Item | Estado | Onde | Verificação |
|---|---|---|---|---|
| 1 | Keybinds por ação + panic | feito | `src/core/input/keys.{hpp,cpp}`, `src/core/config/config.{hpp,cpp}`, `src/core/main.cpp` | `core_tests` grupo `keys`; `config` valida bindings; log `teclas .......` |
| 2 | Anti-briga / override humano | feito | `src/core/human/human.{hpp,cpp}`, `src/core/main.cpp` | `core_tests` grupo `override`; `humanizer` testa pausa/retomada |
| 3 | Scope manual respeitado | feito | `src/core/assist/assist.{hpp,cpp}`, `src/core/main.cpp` | `core_tests` grupo `scope`; stats `scope_manual_overrides` |
| 4 | Triggerbot seguro | feito | `src/core/assist/assist.{hpp,cpp}`, `src/core/main.cpp` | `core_tests` grupo `scope`; gates e releases no loop |
| 5 | Visibilidade / anti-parede | feito | `src/core/target/target.{hpp,cpp}`, `src/core/main.cpp` | `core_tests` grupo `target`; dry-run `visivel=sim`/`visibilidade_negados` |
| 6 | Variação de ossos (cabeça/pescoço/peito) | feito | `src/core/target/target.{hpp,cpp}`, `src/core/main.cpp` | `core_tests` grupo `bones`; stats `bone_ticks` |
| 7 | Lead por velocidade real | feito | `src/core/entities/entities.{hpp,cpp}`, `src/core/target/target.{hpp,cpp}` | `core_tests` grupo `target`; offset `m_vecAbsVelocity` verificado |
| 8 | Refinos de humanizer e perfis | feito | `src/core/human/human.{hpp,cpp}`, `config/default.json` | `core_tests` grupos `humanizer`/`config` |
| 9 | Config v4 + migração + validação | feito | `src/core/config/config.{hpp,cpp}`, `hub/src-tauri/src/lib.rs` | `core_tests` grupo `config`; teste Rust `presets_validate_and_migrate_old_local_config` |
| 10 | Presets por público | feito | `config/presets/{casual,pro,streamer,rage}.json` | teste Rust de presets; dry-run CLI nos 4 + default/local |
| 11 | Testes C++ do core | feito | `tests/core_tests.cpp`, `CMakeLists.txt` | `ctest` 1/1; 9 grupos PASS |
| 12 | Hub: editor v4, presets, stats v3 | feito | `hub/src-tauri/src/lib.rs`, `hub/ui/{index.html,app.js,styles.css}` | `cargo test --release` 8/8; `node --check hub/ui/app.js`; QA visual |
| 13 | Instalador/pacote com presets | feito | `tools/package_release.ps1`, `installer/onz.iss` | `package_release.ps1 -SignUpdate`; instalação silenciosa em dir temp |
| 14 | Docs (checklist, README, hub, validation, offsets) | feito | `docs/` | revisão neste lote |

## Detalhes por item

### 1. Keybinds e panic

- `keys` no config v4: `aim` (default `xbutton2`, modo `hold`), `triggerbot`
  (default `xbutton1`, modo `hold`), `panic` (default `end`).
- `parse_key_name` aceita botões laterais (`xbutton1`/`xbutton2`/`x1`/`x2`/
  `mouse4`/`mouse5`), `mbutton`, `end/home/insert/delete/pgup/pgdn/pause/scroll/
  capslock/numlock/tab/space/enter/esc/backspace`, setas, `shift/ctrl/alt` (+l/r),
  `f1..f16`, letras, dígitos, `` ` ``/`~` e `always`/`none`; rejeita
  `lbutton`/`rbutton` (reservados para tiro/mira).
- Modos `hold`/`toggle`/`always`; `always` só para mira/triggerbot — o panic exige
  tecla física. O panic fecha os dois gates, solta botões e zera os toggles;
  depois de desarmar é preciso pressionar de novo para rearmar.
- `KeyGate` é lógica pura testável (`tests/core_tests.cpp` grupo `keys`); a sonda
  física (`GetAsyncKeyState`) fica separada em `poll_keys`.

### 2. Anti-briga / override humano

- `HumanOverrideDetector` (`human.cpp`): enquanto o humanizer controla a mira, se
  o cursor desviar do ponto previsto além de `override_residual_deg` (0.25°) por
  mais de `override_window_ms` (80 ms), assume que o jogador está puxando o mouse
  e pausa a mira por `override_pause_ms` (300 ms); o engajamento continua e é
  marcado com `paused_by_override`/`override_pauses`.
- Config: `humanizer.override_enabled` (default `true`), `override_residual_deg`
  0.05..5, `override_window_ms` 10..500, `override_pause_ms` 50..2000.
- Stats: contador `override_pauses` e aborto com motivo (`AbortReason::Override`).

### 3. Scope manual (AWP/SSG)

- `scope.respect_manual=true`: em modo auto, se o `m_zoomLevel` mudar sem ter sido
  clique do controller, o controller trata como escolha manual do jogador e não
  briga por `scope.manual_override_ms` (default 1500 ms). Contador
  `scope_manual_overrides`.
- `ScopeController::tick` só clica com `assist_armed` (tecla de mira ou triggerbot
  aberta); sem assistência armada o autoscope não inicia clique.
- Mantém o comportamento S2.3: clique só quando o estado observado pede troca,
  espera mudança de `m_zoomLevel` (timeout 450 ms), segura 50 ms, solta 250 ms,
  cooldown 300 ms, release do botão direito em perda de foco/saída.

### 4. Triggerbot seguro

- Default `triggerbot.enabled=false`; exige tecla do triggerbot aberta e sem
  panic/override; `gate_open=false` quando a tecla está solta.
- `defer_when_user_firing=true` (default): não injeta clique enquanto o botão
  esquerdo físico está pressionado — o jogador manda. Stats: `denied_user`.
- Só atira com arma de fogo ativa (`weapon_def_is_firearm`), negando faca,
  granada, C4 e taser — stats: `denied_weapon`.
- Mantém distância (`max_distance_m`), hitchance por `m_fAccuracyPenalty`
  (`min_hitchance`, `accuracy_zero`), `scope_allowed`, delay/hold/cooldown e
  release forçado em perda de foco, desligamento e saída.

### 5. Visibilidade / anti-parede

- `aim.visible_only=true` (default): alvo precisa de `m_bSpottedByMask` do jogador
  local. Alvo travado que sai de vista é mantido por `visibility_grace_ms`
  (default 100 ms) e então derrubado; candidatos não vistos contam em
  `visibility_denials` (`unseen_skipped` por tick).
- `aim.max_distance_m` (0 = sem limite) descarta alvos distantes (`far_skipped`).
- Stats: `visibility_denials`, `visibility_grace_ticks`, `visibility_drops`;
  aborto `AbortReason::Visibility`.

### 6. Variação de ossos

- `BoneMixer` sorteia `head`/`neck`/`chest` no início de cada engajamento e mantém
  o osso fixo até o fim; pesos por classe de arma (AK/M4 65/15/20, AWP/SSG
  80/10/10, pistola 35/20/45, Deagle 55/15/30, outras/SMG 30/25/45), trava de
  repetição contra o último osso e `bone_mix_distance_bias` opcional
  (≥30 m empurra peso do peito para a cabeça; ≤12 m o contrário).
- `kBoneChest` corrigido para `23` (o `4` anterior era `spine2`); fallback em
  cadeia quando o osso pedido não está disponível. Config: `aim.bone_mix`,
  `aim.bone_mix_distance_bias`; stats `bone_ticks[3]` e `bone` por engajamento.

### 7. Lead por velocidade real

- `m_vecAbsVelocity` (`C_BaseEntity`, offset `1016`, RVA `0x3F8`, Vector) passa a
  alimentar `TargetLead::predict_point`: a predição desloca o ponto de mira por
  `velocity × lead_ms` com EMA por entidade; alvo parado não desloca.
  `aim.lead_ms` default 20 ms (range 0..150).

### 8. Humanizer v4 e perfis

- Correção por constante de tempo (`correction_tau_ms=35`), variação percentual
  do tempo de movimento (`duration_jitter_pct=12`), arco lateral
  (`arc_pct=10`), `lock_stop_only=true` (Locked sem micro-tracking).
- Reação por perfil: AK 175, M4 170, AWP 225, SSG 205, pistola 160, Deagle 190,
  Other 180 ms (faixa mínima 150–300 ms nos perfis legit).
- Stop radius: AK/M4/Deagle 0.10°, AWP 0.08°, SSG 0.09°, pistola 0.13°;
  `miss_pct=0` em todos.

### 9–10. Config v4 e presets

- Seções novas: `keys`; campos novos em `aim` (`visible_only`,
  `visibility_grace_ms`, `max_distance_m`, `bone_mix`, `bone_mix_distance_bias`),
  `humanizer` (`correction_tau_ms`, `duration_jitter_pct`, `arc_pct`,
  `lock_stop_only`, bloco `override_*`), `scope` (`respect_manual`,
  `manual_override_ms`) e `triggerbot` (`defer_when_user_firing`).
- `version: 4`; migração preserva `mouse`/calibração e `aim` anteriores e herda os
  defaults v4; o hub valida os mesmos ranges do core.
- Presets em `config/presets/` (todos v4, mesma calibração de mouse):

| Preset | Público | FOV | Tick | Lead | Visível | Mix ossos | RCS | Scope | Triggerbot | Teclas |
|---|---|---:|---:|---:|---|---|---|---|---|---|
| `casual` | usuário comum | 9.0° | 125 Hz | 20 ms | sim | sim | k=1.0 | auto | off | xbutton2/xbutton1 hold, panic end |
| `pro` | jogador competitivo | 5.0° | 160 Hz | 25 ms | sim | sim + viés dist. | k=1.0 | auto | on (delay 45, hold 25, cd 140) | xbutton2/xbutton1 hold, panic end |
| `streamer` | conteúdo sem vazar | 6.5° | 125 Hz | 18 ms | sim | sim | k=0.95 | auto | off | xbutton2/xbutton1 hold, panic end |
| `rage` | "xitar no talo" | 45.0° | 250 Hz | 60 ms | não | sim | k=2.0 | auto zoom 2 | on (delay 0, hold 5, cd 0, dist 500, hitchance 0) | aim/triggerbot `always`, panic end |

- `onz-core --preset <nome>` resolve `config/presets/<nome>.json` primeiro no
  diretório do executável e depois no diretório atual (ou aceita caminho de
  arquivo); o hub lista presets em `get_config` e aplica via `apply_preset`
  (grava `config/local.json` atomicamente com backup `.bak`).

### 11–13. Testes, hub e pacote

- `tests/core_tests.cpp` — 9 grupos: `keys`, `config`, `humanizer`, `override`,
  `bones`, `target`, `scope`, `ipc`, `stats`; registrado no CTest como
  `onz_core_tests` (1/1).
- Hub: `validate_config` v4, `validate_key_bindings`, `PresetView`/`read_presets`/
  `apply_preset`, `SessionSummary`/stats v3 com os novos contadores, UI com 3 abas
  (Início, Configuração, Diagnóstico), cards de Mira/Humanizer/RCS/Scope/
  Triggerbot/Teclas & panic/Presets/Arquivo/Mouse.
- `tools/package_release.ps1` copia `config/presets/*.json` para o stage;
  `installer/onz.iss` instala `config\presets` e remove `config\local.json.bak`
  no desinstalador.

### 14. Hub UX e captura de teclas

- **Cards do Início recolhíveis:** 01 Instalação, 02 Build & offsets, 03 CS2,
  04 Sessão e 05 Atualizações viram uma linha compacta (título + resumo + badge)
  quando estão ok, parados ou offline; expandem sozinhos no estado ativo (CS2
  aberto, sessão anexada, atualização disponível) e aceitam expandir/recolher
  manual por clique no cabeçalho (transições de estado descartam o override
  manual). O check de atualização offline colapsa o card 05 em `sem canal` +
  `canal offline · offsets locais seguem valendo` (o estado `unreachable`
  também reconhece `updater indisponível` e `falha ao consultar atualização`
  após o S2.1.1).
- **Teclas & panic:** chips das binds ativas, botão **Capturar** por campo
  (backend Rust `capture_next_key`/`cancel_key_capture` com polling de
  `GetAsyncKeyState` a cada 6 ms e `GetForegroundWindow` conferido pelo PID do
  hub; `CaptureResult { reason, key }` com `key/cancel/timeout/blur/reserved`;
  `CAPTURE_GEN` invalida capturas antigas; `Esc` e o botão **Cancelar**
  cancelam), validação client-side espelhando o parser, **Restaurar padrão**,
  indicador `tab.dirty` e modais `#confirm-modal` para aplicar preset, descartar
  mudanças, carregar padrão e carregar preset.
- **Setas no parser:** `up_arrow`/`down_arrow`/`left_arrow`/`right_arrow` eram
  rejeitadas porque `norm_key` remove `_`; corrigido para `uparrow`/`downarrow`/
  `leftarrow`/`rightarrow` em `src/core/input/keys.cpp`, `hub/src-tauri/src/lib.rs`
  e no espelho `hub/ui/app.js`, com testes C++ (`keys`) e Rust (`validate_config`).
- **Capturas:** `docs/validation/hub-v0.2-inicio.png` (cards recolhidos, CS2
  ativo, update offline), `hub-v0.2-teclas.png` (Teclas & panic + cards v4),
  `hub-v0.2-diag.png` e `hub-v0.2-confirm.png` (modal de preset).

## Evidência deste lote (30/12/2026)

| Checagem | Resultado |
|---|---|
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 passed (`onz_core_tests`, 9 grupos atuais; na rodada v0.2 eram 7; `keys` inclui setas com underscore) |
| `cargo test --release` com `ONZ_TEST_SIGNED_MANIFEST` | 8/8 passed (inclui validação v4 com `left_arrow`/`up_arrow`) |
| `python tools\build_offsets.py --verify` | `VERIFY OK: 19 globais + 51 campos` |
| `onz-core --verify --soak 2` (repo) | gate ok, 7/7 PASS, `SMOKE OK` |
| Dry-run CLI 2 s por preset | default/local, casual, pro, streamer e rage: exit 0, 0 falhas de leitura; rage com `visibilidade_negados=0` |
| `package_release.ps1 -SignUpdate` (reempacote 30/12) | build C++ + hub OK; stage 14 arquivos/15,1 MB; `ONZ-Setup-0.2.0.exe` 5,3 MB (sha256 `0C430BF7…`); `.sig` + `latest.json`; assinatura do manifesto == `.sig`; hub do stage == target release |
| Instalação silenciosa em dir temp | exit 0; 15 arquivos; layout com `config\presets\{casual,pro,streamer,rage}.json`; `onz-hub.exe` == stage (sha256); `onz-core 0.2.0`; `--verify --soak 1` 7/7 PASS `SMOKE OK`; desinstalação exit 0 e removeu o diretório |
| Instalação silenciosa sobre `%LOCALAPPDATA%\Programs\ONZ` | exit 0; `config\local.json` e `stats\last-session.json` preservados (sha256 idênticos); presets e hub novo instalados; hub abriu com cards v0.2 (`docs/validation/hub-v0.2-installed.png`) |
| QA de captura de teclas (input sintético) | `xbutton2` capturado e dirty; `h` no triggerbot; `Esc` cancela; esquerdo em área neutra devolve `reserved` com toast; **Restaurar padrão** volta `xbutton1`; **Descartar mudanças** abre modal e restaura |
| QA visual dos cards do Início | 01/02 recolhidos, 03 expandido com CS2 aberto, 04 recolhido e alternável por clique, 05 recolhido em `não checado` e depois `sem canal` offline (estado `unreachable`, ampliado no S2.1.1); capturas `docs/validation/hub-v0.2-*.png` |

## Limites (o que não foi verificado neste lote)

- **Input ao vivo com teclado/mouse físicos:** gates de tecla, panic, override
  humano, scope manual e `defer_when_user_firing` foram cobertos por testes
  unitários C++ e pelo dry-run (sem `SendInput`); não houve nova sessão offline
  com cliques reais nesta rodada. A validação ao vivo de mira/RCS/scope/
  triggerbot continua sendo a S2.3 em [validation.md](validation.md).
- **S2.4 do plano (hardening/auditoria estilo-VAC):** executado no lote S2.4
  (seção abaixo).
- **Updater ponta a ponta / tray:** na publicação o endpoint público passou a
  responder 200 com `latest.json` UTF-8 sem BOM e o instalador foi republicado a
  partir de `main`; o download/instalação automática pela UI e o clique no tray
  seguem não automatizados (detalhes em [hub.md](hub.md) e na seção Publicação
  de [validation.md](validation.md)).
- **FACEIT/GC:** fora do B1 usermode; regras, requisitos, gaps e runbook em [faceit-gc.md](faceit-gc.md) (S3, planejado).

---

# Lote v5 — suavidade da mira / override humano por janela (30/12/2026)

Pedido: "a correção/puxada da mira não está tão suave e humana". Diagnóstico
completo e evidências antes/depois em [validation.md](validation.md).

| # | Item | Estado | Onde | Verificação |
|---|---|---|---|---|
| 1 | Relógio monotônico QPC no loop e em todo timestamp (double ms) | feito | `src/core/common.{hpp,cpp}`, `src/core/main.cpp`, `human/`, `assist/`, `target/`, `aim/aim.cpp`, `panel/main.cpp` | probe de granularidade (GetTickCount64 15–16 ms vs QPC <1,7 ms); loop 125 Hz sem timestamps repetidos; `ctest` |
| 2 | Perfil de movimento em sino (min-jerk com aceleração/desaceleração) | feito | `src/core/human/human.cpp` (`bell_profile`) | probe 1/3/5/8°: 1º passo 0,5–6% do erro, pico no meio; teste C++ `humanizer` |
| 3 | Arco/overshoot/jitter inicial como desvios com envelope `sin(pi*p)` | feito | `src/core/human/human.cpp` (`Moving`) | probe: overshoot 0,170°→0,005° (5° qpc), path 1,14x→1,01x |
| 4 | Tremor senoidal 4,5–8,5 Hz modulado (substitui ruído gaussiano por tick) | feito | `src/core/human/human.cpp` | passos consecutivos suaves no traço do probe |
| 5 | Objetivo dinâmico + passo absoluto integrado em `commanded_` | feito | `src/core/human/human.cpp` (`Moving`) | alvo 40°/s: antes nunca travava; agora trava (247 ms) |
| 6 | `Correcting`/`Locked` com `alpha` pelo `dt` real + feedforward do alvo | feito | `src/core/human/human.cpp` | `correction_alpha` clamp 0,25–50 ms/0,35; alvo 40°/s erro ≤0,2° no teste |
| 7 | Override detector por janela deslizante acumulada + gate fora de `Reacting` | feito | `src/core/human/human.{hpp,cpp}`, `src/core/main.cpp` | probe do detector: 0 disparos com movimento próprio (0–2 ticks latência/jitter/250 Hz) e micro-ajustes; takeover 40°/s em 64 ms; teste C++ `override` |
| 8 | Config v5 + migração v4→v5 + presets + hub | feito | `src/core/config/config.{hpp,cpp}`, `config/default.json`, `config/presets/*.json`, `hub/src-tauri/src/lib.rs`, `hub/ui/index.html` | `ctest` `config` (v3/v4→v5, presets v5); `cargo test --release` 8/8; migração real em memória validada no core e no hub instalado |
| 9 | Documentação + pacote assinado + QA de instalação | feito | `README.md`, `docs/validation.md`, `docs/hub.md`, `docs/checklist-melhorias.md`, `dist/ONZ-Setup-0.2.0.exe` | hashes e capturas em [validation.md](validation.md); sobre-instalação preservou `config\local.json` e `stats\last-session.json` |

## Notas do lote v5

- **Causas (medidas):** `GetTickCount64` quantizado em 15–16 ms (62 de 124
  timestamps repetidos a 125 Hz); ease-out puro com pico no 1º tick; jitter
  gaussiano por tick inclusive em ticks repetidos; `endpoint` congelado em
  `Moving` com correção em V; detector de override comparando resíduo por tick
  (0,25° ≈ 16–31°/s) — micro-ajuste manual de ~0,26° disparava takeover. Log
  real: 71 engajamentos / 71 overrides; aquisição mediana 406 ms.
- **Semântica nova do override:** `override_residual_deg` (default 2,5°, range
  0,5–15°) é o deslocamento manual **acumulado vetorialmente** dentro de
  `override_window_ms` (80 ms). Taxas sustentadas ≥ ~30°/s disparam em poucos
  ticks; 10–20°/s e micro-ajustes não. Takeover pausa por `override_pause_ms`
  (300 ms) e limpa o histórico; resíduo não vaza para o próximo engajamento.
- **Migração v4→v5:** eleva `override_residual_deg` para pelo menos 2,5°
  (preserva valores maiores); `local.json` v1/v2/v3 herdam os defaults v5. O hub
  mescla e migra em memória; o arquivo em disco só é regravado ao salvar/aplicar
  preset. `config/local.json` do repo (ignorado pelo git) foi atualizado para v5.
- **Timestamps double:** `Humanizer::tick|finish|abort|finalize|begin_engagement|
  correction_alpha`, `HumanOverrideDetector::update|active|until_ms`,
  `RcsController`, `ScopeController`, `Triggerbot`, `TargetLead`,
  `TargetSelector` passam a usar `double now_ms`.
- **Probe:** `%TEMP%\opencode\onz_human_probe_baseline.cpp` (antigo) vs
  `onz_human_probe_new.cpp` (novo, inclui lat1/lat2/lat3) e
  `onz_override_probe.cpp`; saídas `onz_baseline_out.txt` / `onz_new_out.txt`.
- **Limites:** sem sessão ao vivo com input físico; `onz-panel` segue overlay ESP
  GDI+; S2.4/updater/tray/FACEIT-GC inalterados.

---

# Lote S2.4 — hardening/auditoria estilo-VAC (30/12/2026)

Pedido: S2.4 do plano v1.3 — scanner próprio estilo-VAC no `cs2.exe` (módulos,
páginas RX, IAT, handles) provando zero artefato; strings/nomes neutros; zero
telemetria; auditoria documentada em `docs/`. Metodologia, saídas reais e
limites completos em [hardening.md](hardening.md).

| # | Item | Estado | Onde | Verificação |
|---|---|---|---|---|
| 1 | Scanner read-only próprio | feito | `tools/hardening_audit.py` | abre `cs2.exe` só com `0x1010` + `ReadProcessMemory`; módulos, páginas executáveis, integridade RX × disco, IAT, handles (`NtQuerySystemInformation`), estático/fonte, telemetria runtime, snapshot/`--compare` |
| 2 | Strings/nomes neutros | feito | `src/panel/main.cpp`, `hub/ui/index.html`, binários rebuildados | "ESP" removido do painel (5 pontos) e da UI; `\bESP\b` = 0 em `onz-panel.exe`, `onz-hub.exe` e `hub/ui/index.html`; scanner estático 0 termos banidos/legados |
| 3 | Baseline no CS2 em partida | feito | `%TEMP%\opencode\hardening_baseline_s24.{json,log}` | pid 17320 `signOnState=6`; `clean`/0 achados; 191 módulos (0 `onz-*`), 200 regiões exec/108 666 páginas, 17 DLLs/101 hooks todos do `gameoverlayrenderer64.dll`, IAT 45 484/45 484, 19 handles de sistema/auditoria (0 ONZ), 0 processos/conexões ONZ |
| 4 | Prova com `onz-core` anexado | feito | `%TEMP%\opencode\hardening_with_core_s24.{json,log}`, `core_attached_s24.log` | `--dry-run --pid 17320 --preset casual --duration 40`: 5 000 ticks/0 falhas/0 sends; auditoria `clean`; +1 handle apenas `onz-core.exe 0x1010`; módulos/regiões/integridade/IAT idênticos; 0 conexões |
| 5 | Runtime `onz-panel`/`onz-hub` | feito | `panel_s24.log`; `runtime_net_check` | painel `--pid 17320 --duration 5` anexou `0x1010`, overlay ativo, 0 conexões (pid 5596); hub do stage rodou 5 s com 0 conexões (pid 3392) |
| 6 | Testes/rebuild | feito | `ctest`, `cargo test`, `npm run build`, `node --check` | `ctest` 1/1 PASS (9 grupos atuais; 7 na rodada S2.4); `cargo test --release` 8/8 PASS; hub rebuildado (`--no-bundle`); `node --check hub/ui/app.js` exit 0 |
| 7 | Pacote assinado + instalação | feito | `dist/ONZ-Setup-0.2.0.exe`, `docs/validation.md`, `docs/hub.md` | `-SignUpdate`: stage 14 arquivos/15,11 MB; instalador 5 530 635 B sha256 `CB56B34B…`; `.sig` + `latest.json` idênticos; temp install 15 arquivos, `--verify --soak 1` 7/7 PASS, dry-run casual 250 ticks/0 falhas, uninstall ok; sobre-instalação preservou `config\local.json` e `stats\last-session.json` (sha256 idênticos) |
| 8 | Documentação | feito | `docs/hardening.md`, `README.md`, `docs/validation.md`, `docs/hub.md`, este checklist | saídas reais, hashes, achados do ambiente, limites e comandos |

## Notas do lote S2.4

- **Contrato read-only:** o scanner repete o mesmo contrato do core (`0x1010`)
  e nunca abre `PROCESS_VM_WRITE`/`VM_OPERATION`; handles perigosos de
  `onz-*`/auditoria ou de terceiro fora da allowlist viram achado, e
  `onz-core.exe` tem de aparecer exatamente com `0x1010`.
- **Achados do ambiente (não do ONZ):** 17 DLLs de sistema com 101 hooks inline
  apontando para as duas regiões RWX do `gameoverlayrenderer64.dll` (Steam
  overlay); 7 páginas privadas `XR` pré-existentes sem atribuição (uma com
  trampolim `LoadLibraryW`) registradas em `unattributed_exec_regions`; handles
  de `cs2`/`csrss`/`steam`/`svchost`/`System`/`audiodg` cobertos pela allowlist
  de sistema.
- **`hub` e rede:** é o único binário com `ws2_32.dll` (updater assinado + feed
  de offsets); 54 URLs, 0 desconhecidas, 0 domínios de telemetria. `core` e
  `panel` não importam rede nem contêm URLs.
- **Limites:** visão usermode (não cobre kernel/ETW/VAC Live no servidor);
  `netstat` pontual com hub sem clique; `clean` vale para as superfícies
  auditadas nesta sessão, não é prova de indetectabilidade. A validação ao vivo
  com input físico (item seguinte da fila S2) não foi feita nesta rodada.

---

# Lote S2.1 — onz-panel Dear ImGui/D3D11 + IPC (30/12/2026)

Pedido: Tier A #4 — `onz-panel` completo com Dear ImGui + D3D11, 6 abas
(AIM/VISUAL/WORLD/CONFIG/AC/INFO), editor de config/presets/hotkeys runtime,
session stats no HUD, toggle on-air/stream-proof por tecla e IPC named pipe
`\\.\pipe\onz-core` com o core dono do config. Arquitetura e comandos em
[docs/panel.md](panel.md); evidências em [validation.md](validation.md).

| # | Item | Estado | Onde | Verificação |
|---|---|---|---|---|
| 1 | Overlay Dear ImGui v1.93.1 + D3D11 (layered topmost, click-through, alpha por pixel) | feito | `src/panel/overlay.{hpp,cpp}`, `third_party/imgui/` | build exit 0; overlay ao vivo em tela 1920×1080 (`panel-s21-overlay.png`); `WDA_EXCLUDEFROMCAPTURE` dinâmico (F8) |
| 2 | Menu com 6 abas + tema ONZ (Insert abre/fecha, janela interativa) | feito | `src/panel/menu.cpp`, `menu.hpp`, `menu_helpers.hpp` | capturas `panel-s21-{aim,visual,world,config,ac,info}.png`; foco via `AttachThreadInput`; retorno ao CS2 e z-order reafirmado |
| 3 | Aba CONFIG: editor validado, presets, reset v5, hotkeys, mouse/stats, Panic/Rearmar/Parar core | feito | `src/panel/menu_config.cpp` | clique sintético em preset `streamer` → hot-swap no core (fov 6.5/tau 40.0), toast e disco atualizado; validações espelhadas do core |
| 4 | IPC named pipe JSON (`\\.\pipe\onz-core`), core dono do config, hot-swap, status ~200 ms, reconexão | feito | `src/core/ipc/ipc.{hpp,cpp}`, `src/panel/panel_ipc.{hpp,cpp}`, `src/core/main.cpp` | IPC real com CS2 em partida: ping/status/get/set válido→aplicado+persistido+log hot-swap; rejeições sem tocar disco; preset/reset/reconexão/panic/rearm/stop com stats |
| 5 | HUD com stats da sessão, ESP (caixas/HP/esqueleto/snaplines/labels/FOV/crosshair) e aba VISUAL runtime | feito | `src/panel/esp.{hpp,cpp}`, `main.cpp`, `panel_state.hpp` | HUD online/pid/uptime/gates/teclas/sessão/fps/stream-proof; cores por visibilidade/aliado/alvo; flags `--no-*`/`--all` |
| 6 | Toggle on-air/stream-proof (F8 + VISUAL), fallback offline e aba AC/INFO | feito | `overlay.cpp`, `menu.cpp`, `menu_info.cpp`, `main.cpp` | log `overlay ...... stream-proof ON/OFF`; fallback `stats/last-session.json`; AC com gates/checks/hardening; INFO com produto/sessão/caminhos |
| 7 | Config JSON exportado/testado + testes IPC C++ | feito | `src/core/config/config.{hpp,cpp}`, `tests/core_tests.cpp`, `CMakeLists.txt` | `ctest` 1/1; `onz_tests` 9 grupos PASS (`keys, config, humanizer, override, bones, target, scope, ipc, stats`) |
| 8 | Hardening estático + pacote assinado + instalação/sobre-instalação | feito | `tools/hardening_audit.py`, `dist/ONZ-Setup-0.2.0.exe`, `docs/panel.md` | `--static-only` **clean** (51 arquivos, core/panel 0 URLs/imports proibidos); instalador 5 838 274 B sha256 `6BD5A1AF…`; temp install 15 arquivos, `--verify --soak 1` 7/7 PASS, dry-run 250 ticks; sobre-instalação preservou `local.json`/`last-session.json` |

## Notas do lote S2.1

- **Core dono do config:** o painel nunca grava config por conta própria com o
  core conectado; envia `set_config`/`apply_preset`/`reset_config` pelo pipe e
  o core valida (`parse_key_bindings` + `config_from_json`), grava no caminho de
  escrita e aplica no loop no próximo tick (log `config ....... atualizado em
  runtime via painel`). Offline, o painel só lê o config local e desabilita
  aplicar/presets com mensagem clara.
- **Dois bugs de janela achados e corrigidos na validação real:** o
  `SetForegroundWindow` sozinho não vencia o foreground lock sobre o CS2
  (`AttachThreadInput` resolveu); e, ao fechar o menu, o CS2 (também topmost)
  subia por cima do overlay — `show(true)` agora reafirma `HWND_TOPMOST` com
  `SWP_NOACTIVATE` a cada frame visível.
- **WORLD:** a aba existe no layout com os dados reais que o core já publica
  (fase/local/alvo) e o escopo do S2.2; nenhum dado ou botão é simulado.
  Bomb timer/defuse, granadas, inventário e economia continuam no S2.2.
- **Release GitHub:** `v0.2.0` republicada na publicação pública com
  `ONZ-Setup-0.2.0.exe`, `.sig` e `latest.json` UTF-8 sem BOM (digests conferem);
  o endpoint público responde 200 e o repo é público.
- **Limites:** validação de UI usou input sintético (Insert/clique/F8) apenas
  como smoke; a sessão ao vivo com mouse/teclado físicos (Tier S #2) segue
  pendente. `local.json` instalado continua v4 em disco (migra em memória).

---

# Correções S2.1.1 pós-revisão (30/12/2026)

Achados da revisão do S2.1 corrigidos sem mudar o contrato B1: `latest.json`
UTF-8 sem BOM (testado em Windows PowerShell 5.1), Job Object
`KILL_ON_JOB_CLOSE` para `onz-core`/`onz-panel` no hub, `validate_config` Rust e
clamps C++ espelhados (`aim`, `mouse`, `humanizer.base`/`weapons.*`), panic/rearm
locais atualizando `kf`/`status_kf`, status IPC inicializado sem corrida,
drenagem de `finished_` por tick, `miss_rate` sobre `misses_settled` + cap de
1000 engajamentos (`engagements_truncated`/`engagements_limit`), leitura
tolerante de stats antigos, rebuild pós-bone-mix revalidando distância/FOV com
rollback, `enum_modules_psapi` com realocação/clamps, `cmd_stats` com
`try/catch` e badging `unreachable` no updater da UI.

Verificação: `ctest` 1/1 (9 grupos PASS, inclui `stats` e novos clamps/rebuild),
`cargo test --release` 8/8, `npm run build` ok, `node --check` exit 0, hardening
`--static-only` clean, offsets `--verify` OK (19+51) e `onz-core --verify
--soak 1` 7/7 PASS `SMOKE OK`. Evidência completa em
[validation.md](validation.md) seção S2.1.1.

Resolvido na publicação pública: a release `v0.2.0` foi republicada a partir de
`main` com `latest.json` UTF-8 sem BOM e instalador pós-correções; sem validação
ao vivo com input físico nesta rodada.

---

# Lote S2.2 — WORLD + VISUAL (30/12/2026)

Pedido: Tier A #5 — preencher o WORLD do `onz-panel`/`onz-core` com dados reais
(C4/timer/defuse/site, granadas/armas no chão, regras da rodada) e ampliar o
VISUAL (armadura, skip dormant, estilo/cor da caixa, distância máxima), mantendo
o contrato B1 read-only. Detalhes em [docs/panel.md](panel.md) e
[docs/offsets.md](offsets.md); evidências em [validation.md](validation.md).

| # | Item | Estado | Onde | Verificação |
|---|---|---|---|---|
| 1 | Offsets WORLD via pipeline (`GlobalVars.curtime`, `m_designerName` manual; 20 campos client.dll de C4/granadas/gamerules/dormant) | feito | `offsets/builds/27459479/schema_fields.json`, `offsets.json`, `tools/build_offsets.py` | `build_offsets.py --verify --quiet`: 19 globais + 71 campos OK |
| 2 | Leitura WORLD no core (`WorldSnapshot`, `read_curtime`, `read_c4`, `read_game_rules`, `scan_world`, `designer_name` no walk, armor/dormant em `read_pawn`) | feito | `src/core/entities/entities.{hpp,cpp}` | grupo `world` em `onz_tests`; dry-run ao vivo (542 entidades, 22 armas no chão, curtime avançando, 0 falhas) |
| 3 | Status IPC publica `world` (200 ms) e `local.armor/dormant`; offsets WORLD ausentes degradam sem quebrar o core | feito | `src/core/main.cpp` | `status` via pipe em CS2 real; `world: null` no fim da sessão; teste de fallback sem offsets WORLD |
| 4 | Aba WORLD real no painel (regras, C4/timer/defuse/site, granadas, armas no chão, sessão), fonte IPC ou leitura local read-only | feito | `src/panel/menu.cpp`, `src/panel/main.cpp`, `src/panel/panel_state.hpp` | build + fallback `local_world`; sem dados simulados |
| 5 | Overlay WORLD (marcador C4, HUD do timer no topo, granadas/projéteis com countdown, armas com label/distância) e HUD `world:` | feito | `src/panel/esp.{hpp,cpp}`, `src/panel/main.cpp` | `draw_esp` com `EspFrame.world`; toggles runtime-only na aba WORLD |
| 6 | VISUAL: barra/label de armadura, ocultar dormant, distância máxima, 3 estilos de caixa, cor personalizada | feito | `src/panel/panel_state.hpp`, `esp.{hpp,cpp}`, `menu.cpp` | `box_style` 0/1/2 e `corner_box`/`dashed_rect`; armadura por `C_CSPlayerPawn.m_ArmorValue` |
| 7 | Testes, docs e hardening | feito | `tests/core_tests.cpp`, `docs/{panel,offsets,validation,checklist-melhorias}.md`, `README.md` | `ctest` 1/1; `onz_tests` 10 grupos PASS; hardening `--static-only` **clean** (51 fontes) |

## Notas do lote S2.2

- **Read-only mantido:** nenhum novo import/API de escrita; o WORLD só usa
  `ReadProcessMemory` sobre `dwEntityList` (walk em bloco), `dwGlobalVars`,
  `dwGameRules`, `dwPlantedC4` e campos promovidos no `offsets.json`.
- **C4/timer:** `curtime` vem de `dwGlobalVars+0x30`; `time_left`/`defuse_left`
  viram `null` no JSON se `curtime`/campos faltarem. `dwGameRules` é lido sempre
  pelo ponteiro global; `dwPlantedC4` nulo = sem C4.
- **Granadas/armas:** classificadas por `m_designerName`; armas no chão exigem
  `weapon_*` e `m_hOwnerEntity` inválido; projéteis entram sempre; itens com
  owner válido são ignorados.
- **Limites:** a partida observada não tinha C4 plantada (`m_bMapHasBombTarget=0`,
  `dwPlantedC4` nulo) nem granadas/dormant=1; C4/defuse/granadas/dormant foram
  validados por schema + teste sintético `world`. Input físico (Tier S #2) e
  inventário/economia/radar seguem pendentes; a release `v0.2.0` foi republicada
  na publicação pública (31/12/2026).
