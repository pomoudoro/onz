# Validação offline — S1 (v0.1)

Data: 2026-12-30 · alvo: CS2 build `27459479` (Patch 1.42.0.2, `dwBuildNumber=14202`)
Core: `onz-core 0.1.0` · SO: Windows x64

## Condições

- **Mapa:** `cs2_aim` offline (workshop), 10 bots (5 T × 5 CT), jogador local no lado T (`team=2`), inimigos CT (`team=3`).
- **Arma:** AK-47 (100% dos ticks em todas as sessões).
- **Resolução:** 1920×1080 · CS2 em foco durante as 3 sessões (`fg_fail=0`, `inputs_suppressed=0`).
- **Config:** `config/local.json` (gerado pelo `--calibrate`, fora do git):
  - `counts_per_degree = (-36.364, +36.364)` calibrado na build 27459479 (erro de predição de 10°: 0.01°);
  - `fov_deg=8.0`, `bone=head`, `target=crosshair`, histerese `1.35×` com margem `0.75°`, `tick_hz=125`;
  - aliados ignorados (`ignore_teammates=true`): alvo só com `m_iTeamNum` 2 (T) ou 3 (CT) e diferente do time local;
  - humanizer v1: perfil `ak` (reação 180 ms em [150, 300], ease 4, jitter 0.5°, overshoot 2%, stop radius 0.4°, miss 3%, movimento 60 ms + 14 ms/° com clamp 70–220 ms).
- **Harness externo:** `tools/validate_offline.py` (fora do produto) lança `onz-core --run --duration 30`, dispara **1 clique por engajamento** no instante do primeiro `travado` (S1 não tem RCS/triggerbot, então rajada fica para S2), lê HP/`lifeState` do bot via `ReadProcessMemory` read-only e varre o mouse em passos relativos quando não há alvo. `respawn_guard=6 s` por índice no `cs2_aim` (bot recém-respawnado fica invulnerável por alguns segundos).
- **Evidência:** `docs/validation/session-{1,2,3}.stats.json` (stats oficiais do core) e `docs/validation/bench-shots.json` (21 tiros com HP antes/depois, dano, kill e HS).

## Sessões (3 × 30 s, sem crash)

| Sessão | Seed | Engaj. / travados | Tiros | Hits | Misses | Hit rate | Kills | HS kills | Body hits | Reação média (min–max) | Aquisição média / mediana / p95 | Erro final médio | Trajetória média | Overshoot médio | Sends / falhas / suprim. |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---|---|---:|---:|---|
| 1 | `15531483378204834612` | 7 / 7 | 7 | 5 | 2 | 71.4% | 2 | 2 | 3 | 183.1 ms (156–204) | 348.4 / 360 / 386.2 ms | 0.413° | 7.29° | 0.125° | 135 / 0 / 0 |
| 2 | `13036899035292769667` | 6 / 6 | 6 | 5 | 1 | 83.3% | 3 | 3 | 2 | 195.5 ms (172–234) | 369.5 / 367 / 402 ms | 0.354° | 8.57° | 0.151° | 127 / 0 / 0 |
| 3 | `14327389134630494005` | 8 / 8 | 8 | 5 | 3 | 62.5% | 5 | 5 | 0 | 181.6 ms (156–219) | 339.8 / 336 / 406 ms | 0.376° | 6.77° | 0.118° | 148 / 0 / 0 |

Leitura/processo em todas: 0 falhas de leitura, 0 `send_failures`, 0 `inputs_suppressed`, 0 abortos, 3.749–3.750 ticks por sessão (≈125 Hz), processo vivo ao fim.

## Agregado (21 engajamentos)

| Métrica | Resultado |
|---|---|
| Engajamentos / travados / abortados | 21 / 21 / 0 (`on_target=100%`) |
| Tiros / hits / misses | 21 / 15 (71.4%) / 6 (28.6%) |
| Kills / HS kills / body hits não letais | 10 / 10 (100% das kills) / 5 |
| Kill rate por tiro | 47.6% |
| Reação (n=21) | média 186.1 ms · mediana 187 · min 156 · max 234 · p95 219 |
| Aquisição (n=21) | média 351.1 ms · mediana 359 · min 250 · max 406 · p95 406 |
| Erro final (n=21) | média 0.382° · mediana 0.365 · max 0.668 |
| Erro inicial / trajetória / overshoot | 6.48° / 7.46° / 0.130° |
| Sends / falhas / suprimidos | 410 / 0 / 0 |
| Falhas de leitura / crashes | 0 / 0 |

Hit rate por sessão: 71.4% / 83.3% / 62.5%. Todos os 21 engajamentos são "primeiro tiro" (1 clique por engajamento).

## Comparação com faixa humana (plano v1.3)

| Critério S1.10 (plano) | Alvo humano | Medido |
|---|---|---|
| Reação | 150–300 ms | 186.1 ms médio (156–234) |
| Aquisição do primeiro alvo | ~250–400 ms | 351.1 ms médio (mediana 359, p95 406) |
| Erro final | abaixo de ~0.5° | 0.382° médio (máx 0.668) |
| Estabilidade | 3 sessões sem crash | 3/3, 0 falhas de leitura, 0 sends falhos |
| Acerto | hits coerentes com mira humana (não 100%) | 15/21 (71.4%); 10 kills, todas HS |

## Observações e limites do S1

- **6 misses com erro final baixo (0.20–0.67°):** o humanizer v1 ainda tem jitter de 0.5° e o harness clica no fim do settle; a 18 m isso desloca a mira alguns centímetros e o tiro passa raspando/corpo. O `miss_pct=3%` do core não previu nenhum desses 6 (0/21 marcados).
- **Sem checagem de visibilidade:** S1 não faz raycast; o scanner de 360° pode engajar alvo atrás de parede. O `cs2_aim` é arena aberta e os bots ficam expostos, então isso não contaminou as sessões, mas é limite conhecido (raycast/visibilidade = S3).
- **Sem RCS/triggerbot/spray:** S1 é só mira + 1 clique por engajamento; recuo, spray e perfis finos por arma (AWP scope/noscope etc.) são o próximo bloco.
- **Bots estáticos do `cs2_aim`:** não representa alvo em strafe/peek; números de hit rate não devem ser extrapolados para partida real.
- **Alvos:** os índices engajados (226, 351, 373, 394, 463) foram conferidos em memória como `team=3` (CT), com local `team=2` (T); nenhum aliado foi engajado.
- O log `travado` arredonda o erro do instante do settle e os stats consolidam o `final_error_deg` do fim do engajamento; a diferença entre os dois é de centésimos de grau (ex.: 0.401° vs 0.413° de média na sessão 1). A tabela usa os stats oficiais (`--stats`).

---

# Validação offline — S2.2 (humanizer v2 / mira precisa)

Data: 2026-12-30 · alvo: CS2 build `27459479` (Patch 1.42.0.2, `dwBuildNumber=14202`)
Core: `onz-core 0.1.0` · config `version: 2` · SO: Windows x64

## Mudanças avaliadas

- **Jitter inicial decai a zero:** o disco uniforme do perfil (0.35° no AK) só entra no
  movement; em `Correcting`/`Locked` o jitter é 0 e a mira converge no ponto real do osso.
- **Stop radius apertado + tracking fino:** stop 0.12° (AK/M4), 0.10° (AWP/SSG), 0.15°
  (pistola), deadband de tracking `0.45 × stop`, ganho proporcional `correction_gain=0.55`
  a 125 Hz. O estado `Locked` corrige continuamente o erro residual em vez de só
  re-corrigir acima de `2 × stop`.
- **Sem miss artificial:** `miss_pct=0` em todos os perfis (o deslocamento de 1.8–3.2°
  do v1 saiu dos defaults).
- **Lead de movimento:** `aim.lead_ms=20` com `TargetLead` (EMA da velocidade angular
  yaw/pitch entre ticks; alvo parado não desloca; clamp de segurança em 150 ms).
- **Config v2:** load de um `local.json` `version: 1` descarta o bloco `humanizer` v1
  e herda os defaults v2, preservando `mouse` (calibração) e `aim`.

## Condições

- **Mapa:** `cs2_aim` offline, 10 bots (5 T × 5 CT), local no lado T (`team=2`),
  inimigos CT (`team=3`), 1920×1080, CS2 em foco (`fg_fail=0`, `inputs_suppressed=0`).
- **Arma:** AK-47 em **100% dos ticks** nas 3 sessões (`weapon_ticks.ak=2499/2499`).
  O mapa troca a primária automaticamente ao longo de muitas kills (jogador fica com
  SSG 08); antes das sessões a AK foi re-equipada via console offline (`give
  weapon_ak47`). Um lote anterior contaminado por SSG 08 sem luneta foi descartado:
  com 8 tiros SSG não-scoped houve 5 misses com erro de mira de 0.02–0.09°, atribuídos
  à dispersão intrínseca da arma sem scope (tratamento de scope fica para o S2.4).
- **Config:** `config/local.json` v2 (mesma calibração de mouse do S1:
  `counts_per_degree = (-36.364, +36.364)`; `fov_deg=8.0`, `bone=head`,
  `target=crosshair`, `tick_hz=125`, `lead_ms=20`, `ignore_teammates=true`).
- **Harness:** `tools/validate_offline.py` (1 clique por engajamento no primeiro
  `travado`, leitura read-only de HP/`lifeState`, scanner 360°, `respawn_guard=6 s`).
- **Evidência:** `docs/validation/v2-session-{1,2,3}.stats.json` (stats oficiais) e
  `docs/validation/v2-session-{1,2,3}.shots.json` (28 tiros com HP antes/depois, dano,
  kill, HS, erro no travamento e timestamps).

## Sessões (3 × 20 s, sem crash)

| Sessão | Seed | Engaj. / travados | Tiros | Hits | Misses | Hit rate | Kills | HS kills | Body hits | Reação média (min–max) | Aquisição média / mediana / p95 | Erro final médio (stats) | Erro no travamento (médio / máx) | Trajetória média | Sends / falhas / suprim. |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---|---|---:|---:|---|
| 1 | `1747985138446900980` | 8 / 8 | 8 | 8 | 0 | 100% | 8 | 7 | 1 | 171.6 ms (156–187) | 345.6 / 351.5 / 375 ms | 0.062° | 0.066° / 0.101° | 6.90° | 156 / 0 / 0 |
| 2 | `118421342499556373` | 11 / 11 | 11 | 11 | 0 | 100% | 11 | 11 | 0 | 186.1 ms (156–234) | 372.0 / 359 / 422 ms | 0.046° | 0.068° / 0.099° | 8.16° | 207 / 0 / 0 |
| 3 | `1079346690489578682` | 9 / 9 | 9 | 8 | 1 | 88.9% | 8 | 8 | 0 | 194.3 ms (172–219) | 374.8 / 375 / 406 ms | 0.050° | 0.078° / 0.114° | 7.83° | 170 / 0 / 0 |

Leitura/processo em todas: 0 falhas de leitura, 0 `send_failures`, 0 `inputs_suppressed`,
0 abortos, 2.499 ticks por sessão (≈125 Hz), processo vivo ao fim. O único miss da
sessão 3 foi idx 226 a 22.6 m com erro de mira de 0.070° (≈2.8 cm lateral) — dentro da
dispersão intrínseca do primeiro tiro da AK (`m_fAccuracyPenalty≈0.0064 rad≈0.37°`),
não erro de tracking. A kill não-HS da sessão 1 foi um finish em bot com 20 HP
(dano 20); as demais 26 kills foram HS.

## Agregado (28 engajamentos)

| Métrica | S1.10 (v0.1) | S2.2 (humanizer v2) |
|---|---|---|
| Engajamentos / travados / abortados | 21 / 21 / 0 | 28 / 28 / 0 (`on_target=100%`) |
| Tiros / hits / misses | 21 / 15 (71.4%) / 6 (28.6%) | 28 / 27 (96.4%) / 1 (3.6%) |
| Kills / HS kills / body hits | 10 / 10 (100%) / 5 | 27 / 26 (96.3%) / 1 |
| Kill rate por tiro | 47.6% | 96.4% |
| Reação (n=28) | média 186.1 ms · min 156 · max 234 | média 184.6 ms · mediana 187 · min 156 · max 234 |
| Aquisição (n=28) | média 351.1 ms · p95 406 | média 365.4 ms · mediana 359 · min 281 · max 422 |
| Erro final (stats) | média 0.382° · máx 0.668 | média 0.052° · mediana 0.046 · máx 0.114 |
| Erro no travamento (log) | — | média 0.071° · mediana 0.071 · máx 0.114 |
| Erro inicial / trajetória / overshoot | 6.48° / 7.46° / 0.130° | — / 7.63° / 0.140° |
| Sends / falhas / suprimidos | 410 / 0 / 0 | 533 / 0 / 0 |
| Falhas de leitura / crashes | 0 / 0 | 0 / 0 |

Hit rate por sessão: 100% / 100% / 88.9%. A aquisição subiu ~4% (365 ms vs 351 ms)
porque o stop radius caiu de 0.4° para 0.12° e exige mais ticks de correção fina;
em troca o erro final caiu ~7× e a taxa de acerto subiu de 71.4% para 96.4% com o
mesmo perfil humano de reação (156–234 ms).

## Observações e limites do S2.2

- **Um miss em 28** (22.6 m) é compatível com a dispersão do primeiro tiro da AK,
  que o harness não consegue eliminar (não há controle de recuo/triggerbot ainda).
- **Bots estáticos do `cs2_aim`:** o lead de 20 ms não é exercitado de forma
  significativa nessas sessões (alvos praticamente parados); alvos em strafe/peek
  ficam para validação em partida real/casual e para o S2.3+ (RCS/spray).
- **Armas de precisão sem luneta:** o mapa troca a primária ao longo do tempo; com
  SSG 08 sem scope a dispersão domina e o acerto não mede o humanizer. O modo
  AWP/SSG (auto/scope/noscope) é o próximo bloco do S2.
- **Sem RCS/triggers:** continua 1 clique por engajamento no primeiro `travado`; o
  automatismo de tiro/recuperação de recuo ainda não existe nesta etapa.

---

# Validação offline — S2.3 (perfis por arma, RCS, scope e triggerbot)

Data: 2026-12-30 · alvo: CS2 build `27459479` (Patch 1.42.0.2, `dwBuildNumber=14202`)
Core: `onz-core 0.1.0` · config `version: 3` · SO: Windows x64

## Mudanças avaliadas

- **Perfis por classe de arma:** `humanizer` v2 ganhou perfil `deagle` e perfis
  finos por classe (`ak`, `m4`, `awp`, `ssg`, `pistol`, `deagle` + `other`), com
  stop radius 0.10° (AK/M4/AWP/Deagle), 0.09° (SSG) e 0.13° (pistola), jitter
  decaindo a zero em `Correcting`/`Locked`, `miss_pct=0` e `lead_ms=20`. O stats
  passou a registrar `weapon_ticks[7]`.
- **RCS:** lê `m_vecCsViewPunchAngle` (`CPlayer_CameraServices` +0x48) e compensa
  por delta (`-Δpunch × strength`, `k=1.00`, passo máximo 15°), apenas na classe
  armada (`rcs.weapons.ak/m4=true` por default), com cauda `tail_ms=400` e cpd
  escalado pelo zoom; envia passo próprio (`rcs_sends`) antes do humanizer e mede
  `compensated_deg`.
- **Scope mode (auto):** `ScopeController` para AWP/SSG com zoom desejado 1,
  `toggle_cooldown_ms=300`, `hold_ms=50`, `release_ms=250`, `pending_` aguardando
  mudança observada de `m_zoomLevel` (timeout 450 ms). O clique só ocorre quando
  `ws.is_scoped ? (zoom != desejado) : (desejado > 0 && zoom == 0)`, evitando
  cliques engolidos durante o bolt/re-scope automático do jogo; desfoque a partir
  de zoom=1 usa 2 cliques válidos (1→2→0). A mira em sniper só é liberada quando
  `ScopeStep.allowed` está ativo (modos Auto/Scope) e `aim.enabled` gateia de fato
  o movimento da mira.
- **Triggerbot:** default **desligado**; valida `m_iIDEntIndex` resolvido para pawn
  inimigo vivo (`team != local`, `alive`, `health > 0`), distância ≤60 m e
  hitchance `clamp(1 − accuracy_penalty/0.25, 0, 1)` ≥0.70; atraso 35 ms → botão
  esquerdo down → hold 25 ms → up, cooldown 120 ms. O `scope_allowed` do modo
  sniper também gateia o disparo (`denied_scope`). Releases forçados em perda de
  foco, desligamento, saída do loop e no `--stats`.
- **Config v3:** seções novas `rcs`, `scope` e `triggerbot`; migração v2→v3
  preserva `mouse`/calibração e `aim` e herda os defaults v3. `default.json` v3:
  RCS ligado em AK/M4, scope auto com cooldown 300 ms, triggerbot desligado.
- **Harness e painel:** `validate_offline.py` subiu `respawn_guard` de 6 s para 9 s
  (proteção de spawn do `cs2_aim` causou um tiro sem dano a 7,25 s pós-kill) e o
  modo `trigger` ganhou pan anti-stall quando não há evento por 1,2 s. O
  `onz-panel` passou a reafirmar `HWND_TOPMOST` ao transicionar para visível
  (`overlay.cpp`): como o CS2 também é topmost, ao voltar para o primeiro plano o
  jogo subia por cima do overlay e escondia o HUD; a correção foi validada nas
  capturas de painel usadas antes das sessões.

## Condições

- **Mapa:** `cs2_aim` offline, 5×5 bots, local no lado T (`team=2`), inimigos CT
  (`team=3`), 1920×1080, CS2 em foco (`fg_fail=0`, `inputs_suppressed=0`). Antes de
  cada sessão de tiro o painel foi aberto com `--capture-visible` para conferir
  arma/def, FOV, alvo/alcance e HP, e fechado em seguida.
- **Armas:** trocadas via console offline (`give weapon_*` + `slot`/`use`) e
  confirmadas por `weapon_probe.py` e pelo painel; AWP/SSG iniciadas em zoom=0 e
  unscoped. A execução usa `config/local.json` v3 (cpd calibrado `(-36.364,+36.364)`,
  `fov_deg=8.0`, `bone=head`, `target=crosshair`, `tick_hz=125`, `lead_ms=20`,
  `scope.toggle_cooldown_ms=300`, RCS AK/M4 ligado, triggerbot desligado).
- **Sessões triggerbot:** configs de bancada em `$env:TEMP\opencode\onz-trigger.json`
  e `onz-trigger-scope.json` (`triggerbot.enabled=true`, delay 35 ms, hold 25 ms,
  cooldown 120 ms, `max_distance_m=60`, `min_hitchance=0.70`, `accuracy_zero=0.25`,
  scope auto); nos demais lotes `triggerbot.armed_ticks=0`.
- **Harness:** `single` (1 clique no primeiro `travado`), `burst` (`--burst-ms 900`,
  segurando LMB) e `trigger` (sem cliques; cada linha `trigger ...... disparo` é
  resolvida por HP/`lifeState`).
- **Evidência:** `docs/validation/v3-{awp,ssg,ak,m4,pistol,deagle}-session-1.{stats,shots}.json`
  e `docs/validation/v3-trigger-{ak,awp}-session-1.{stats,shots}.json`.

## Sessões de mira por arma

| Arma (def) | Sessão | Modo | Dur. | Engaj. / travados | Tiros / hits / misses | Kills (HS) | Reação média (min–max) | Aquisição média / mediana / p95 | Erro final médio / máx (stats) | RCS (eventos / sends / graus) | Scope (cliques / releases) | Sends / falhas / suprim. |
|---|---|---|---:|---|---:|---:|---|---|---|---|---|---|
| AWP (9) | `v3-awp-session-1` | single | 20 s | 5 / 5 | 5 / 5 / 0 | 5 (5) | 228.2 ms (203–250) | 415.6 / 407 / 458.8 ms | 0.056° / 0.080° | — | 15 / 15 | 90 / 0 / 0 |
| SSG 08 (40) | `v3-ssg-session-1` | single | 20 s | 6 / 6 | 6 / 6 / 0 | 6 (6) | 216.2 ms (172–250) | 403.5 / 429 / 461.3 ms | 0.053° / 0.084° | — | 9 / 9 | 117 / 0 / 0 |
| AK-47 (7) | `v3-ak-session-1` | burst 900 ms | 20 s | 7 / 7 | 15 / 15 / 0 | 5 (2) | 169.7 ms (157–172) | 332.4 / 344 / 359.0 ms | 0.123° / 0.393° | 7 / 33 / 24.18° | — | 275 / 0 / 0 |
| M4A1-S (60) | `v3-m4-session-1` | burst 900 ms | 20 s | 7 / 7 | 14 / 14 / 0 | 6 (3) | 187.6 ms (156–219) | 368.4 / 360 / 406.0 ms | 0.138° / 0.302° | 5 / 20 / 9.27° | — | 227 / 0 / 0 |
| USP-S (61) | `v3-pistol-session-1` | single | 20 s | 9 / 9 | 9 / 9 / 0 | 9 (8) | 175.2 ms (156–203) | 340.4 / 344 / 360.0 ms | 0.067° / 0.123° | — | — | 165 / 0 / 0 |
| Desert Eagle (1) | `v3-deagle-session-1` | single | 8 s | 5 / 5 | 5 / 4 / 1 | 4 (4) | 187.6 ms (172–203) | 327.8 / 312 / 396.6 ms | 0.049° / 0.111° | — | — | 64 / 0 / 0 |

Leitura/processo em todas: 0 falhas de leitura, 0 `send_failures`, 0
`inputs_suppressed`, 0 abortos; 2.499–2.500 ticks por sessão de 20 s (1.000 ticks
na de 8 s), com `weapon_ticks` em 100% dos ticks na classe armada
(`ak=2499`, `m4=2500`, `awp=2500`, `ssg=2500`, `pistol=2500`, `deagle=1000`).

- **AWP/SSG (scope auto):** 15 cliques/15 releases para 5 kills no AWP (1 clique
  para entrar em zoom=1 + 2 cliques 1→2→0 para desfoçar a cada kill) e 9/9 no SSG
  08 (alguns ciclos são reaproveitados pelo re-scope automático entre kills). Em
  todos os cliques houve mudança observada de `m_zoomLevel`; não houve clique
  engolido. Um lote anterior de AWP (3 kills, `scope_cliques=11` com 3–4 cliques
  por desfoque) motivou o gating por `m_bIsScoped` e foi descartado da evidência.
- **AK/M4 (burst 900 ms + RCS):** RCS atuou na cauda de todas as rajadas (7
  eventos/33 sends/24,18° no AK; 5/20/9,27° no M4; 680 e 488 ticks ativos). Todos
  os tiros acertaram; 5 kills no AK (2 HS, 13 hits de corpo) e 6 no M4 (3 HS, 11
  de corpo). O erro final médio sobe para 0,12–0,14° (máx 0,39°) porque a janela
  inclui a cauda de RCS/spray, contra 0,05–0,07° das sessões single.
- **USP-S:** 9 tiros/9 kills (8 HS e 1 finish de 47 HP); perfil `pistol` com stop
  0.13°, 9 engajamentos todos travados.
- **Desert Eagle:** 4 kills HS de 100 de dano; o único miss foi o 2º tiro (alvo
  463, erro de tracking 0,019°) disparado 0,33 s após o 1º — compatível com a
  penalidade de precisão pós-tiro da Deagle (o harness single clica no `travado`
  sem consultar `accuracy_penalty`), não com erro de mira. Uma sessão anterior de
  14 s foi descartada porque o mapa trocou a primária para SSG 08 no meio
  (`weapon_ticks`: deagle 560 / ssg 1190); o lote oficial de 8 s manteve Deagle em
  100% dos ticks.

## Sessões triggerbot (sem clique do harness)

| Sessão | Config | Arma | Dur. | Disparos / releases | Hits / misses | Kills (HS) | Dist. média | Hitchance médio | RCS (eventos / sends / graus) | Scope (cliques / releases) | Negados (cooldown / dist / hitchance / scope) |
|---|---|---|---:|---:|---:|---:|---:|---:|---|---|---|
| `v3-trigger-ak-session-1` | `onz-trigger.json` | AK-47 | 20 s | 23 / 23 | 22 / 1 | 7 (3) | 12.3 m | 0.97 (0.96–0.97) | 4 / 20 / 10.36° | — | 251 / 0 / 0 / 0 |
| `v3-trigger-awp-session-1` | `onz-trigger-scope.json` | AWP | 20 s | 7 / 7 | 6 / 1 | 6 (6) | 11.9 m | 0.94 (0.78–0.97) | — | 12 / 12 | 0 / 0 / 33 / 33 |

- **AK triggerbot:** 7 engajamentos travados (todos com humanizer atingindo
  `Locked`), 23 disparos automáticos com 22 hits (95,7%) e 7 kills; RCS seguiu
  ativo no spray (4 eventos, 10,36° em 748 ticks). `denied_cooldown=251` mostra o
  cooldown de 120 ms segurando o ritmo (~0,20–0,33 s entre disparos). O único miss
  (idx 394, 15,9 m, terceiro tiro da rajada, erro de lock 0,020°) é compatível com
  dispersão de spray da AK; 0 denies de distância/hitchance/scope.
- **AWP + autoscope + triggerbot:** o scope auto entrou e saiu 12/12 cliques sem
  perda; o triggerbot disparou 7 vezes e matou 6 com HS de 100 (1 miss a 22,7 m).
  `denied_scope=33` e `denied_hitchance=33` mostram o gating impedindo disparo
  antes do scope/penalidade; um disparo passou com hitchance 0,78 e acertou. Como o
  triggerbot mata o alvo antes de o humanizer atingir `Locked`, o stats marca os 7
  engajamentos como `aborted` (settled=0) — as métricas de mira single não se
  aplicam aqui; valem os contadores `assist.triggerbot`/`assist.scope`.
- **Default desligado:** nos seis lotes de mira acima `triggerbot.armed_ticks=0`
  com `config/local.json` v3 e `default.json` v3 (`triggerbot.enabled=false`).

## Observações e limites do S2.3

- **Bots do `cs2_aim`:** alvos majoritariamente parados; triggerbot e RCS foram
  exercitados em alvos de distância curta/média (4,8–22,7 m) e rajadas curtas
  (900 ms). Strafe/peek de jogador real, spray longo e troca de alvo sob fogo
  ficam para validação em partida casual/comunidade VAC e para o S2.4/S3.
- **Tiros e misses:** nos 54 tiros de mira (single/burst) foram 53 hits (98,1%)
  e 1 miss (Deagle); nos 30 disparos de triggerbot, 28 hits (93,3%) e 2 misses
  (1 AK, 1 AWP). Total S2.3: 84 tiros, 81 hits (96,4%), 3 misses. O miss da
  Deagle (0,019°) e o da AK trigger (0,020°) ocorreram com erro de tracking
  desprezível, atribuídos a dispersão/penalidade de tiro; o miss da AWP a 22,7 m
  ocorreu com hitchance 0,96 logo após o ciclo de scope (erro de 0,137° no fim do
  engajamento, dentro do hitbox da cabeça na distância) e também não indica erro
  de tracking — a causa exata (dispersão pós-scope/movimento do alvo) não foi
  isolada.
- **RCS:** a primeira leitura ancora o punch corrente sem compensar o salto
  inicial; há punch residual em repouso no mapa (observado entre −1° e −3° de
  pitch em probes, variando com o estado da sessão). A compensação por delta e a
  cauda de 400 ms funcionaram em AK/M4; não foi medida a precisão de spray em
  rajadas longas (>1 s).
- **Release em perda de foco/saída:** implementado por código e compilação —
  `release_all()` no loop quando `!focused && mouse.any_down()`, releases dos
  controllers `Triggerbot`/`ScopeController` quando `!ctx.focused`/desligados,
  `reset()` e `release_all()` no encerramento; nos lotes gravados não houve perda
  de foco (`fg_fail=0`, `suprimidos=0`), então o release em focus-loss não foi
  exercitado como evidência ao vivo nesta rodada.
- **Oclusão:** continua sem raycast real (S3); o triggerbot só dispara quando o
  `m_iIDEntIndex` resolvido é o pawn inimigo vivo, o que naturalmente não ocorre
  com cobertura entre a mira e o alvo; o harness ganhou pan anti-stall para não
  travar quando um bot fica atrás de cobertura.
- **Painel:** a correção de z-order em `overlay.cpp` só altera a exibição do
  overlay; não toca leitura de memória, mira ou inputs.

## S2.3 — Hub, onboarding, updater e instalador (30/12/2026)

Entrega `onz-hub` (Tauri 2 + UI estática), parada graciosa por `--stop-event` no
core, feed de offsets Ed25519, updater Tauri assinado (minisign) e instalador
Inno Setup per-user `ONZ-Setup-0.2.0.exe`. Arquitetura, comandos e limites em
[hub.md](hub.md).

- **Core/parada graciosa:** `--verify --soak 2` no build 0.2.0 → gate disco/runtime
  ok, 7/7 PASS, `SMOKE OK`. Evento nomeado sinalizado em `--dry-run --duration 20
  --stop-event <nome>` → saída em ~14 ms, sem travar.
- **Backend do hub (`cargo test --release`):** 5/5 PASS — verificação Ed25519
  (válido, adulterado, chave errada), feed HTTP local (download do manifesto +
  2 arquivos, sha256 conferido, gravação no layout), path traversal recusado,
  build 27459479 detectada no repo e manifesto assinado pela chave privada real
  (`ONZ_TEST_SIGNED_MANIFEST`) aceito pela pubkey embutida. `tools/sign_offsets_feed.py`
  gerou o feed de teste (pubkey `6d92ad40…`, 3 arquivos).
- **Pacote/assinatura:** `tools/package_release.ps1 -SignUpdate` → stage com 10
  arquivos (14,7 MB) e `dist\ONZ-Setup-0.2.0.exe` (5,2 MB); `.sig` minisign com
  `--app-version 0.2.0`; `dist\latest.json` com `signature` idêntica ao `.sig` e
  pubkey do `tauri.conf.json` idêntica ao `.pub` do par de chaves local.
- **Instalador Inno Setup (silencioso, sem admin):** instalação em diretório temp
  exit 0 com layout completo (`onz-hub.exe`, `bin\onz-core.exe`, `bin\onz-panel.exe`,
  `config\default.json`, `offsets\builds\27459479\*.json`, LICENSE, README,
  unins000). `onz-core.exe --version` → `onz-core 0.2.0`; `--verify --soak 1` pelo
  layout instalado → gate + offsets resolvidos na instalação, 7/7 PASS,
  `SMOKE OK`. Reinstalação silenciosa sobre a instalação existente exit 0 e
  preservou `stats\last-session.json`. Desinstalação silenciosa exit 0 e removeu
  o diretório por completo.
- **Hub instalado (UI):** `check_build` com CS2 em partida (pid 17320) mostrou
  `build validada em runtime: Build 27459479 validada em disco + runtime (attach
  read-only ok)` (`hub-s2.3-installed-build.png`). Anexar pela UI deixou
  `onz-core` (pid 14852) e `onz-panel` (pid 33724) vivos; log do core:
  `attach ....... ok pid 17320`, `acesso 0x1010`, `runtime gate . build ok
  signOnState=6 (em partida)`, `modo=live`, com guarda de foco
  (`hub-s2.3-attached.png`). Desanexar logou `parada ........ solicitada pelo hub;
  soltando botoes`, encerrou a sessão em 24,6 s/3070 ticks/0 falhas de leitura,
  0 sends (CS2 desfocado/minimizado; guarda de foco suprimiu input), gravou stats e
  encerrou core+panel; o hub seguiu vivo.
- **Onboarding/instalação visual:** `hub-s2.3-installed.png` mostra o hub
  instalado com raiz temp, CS2 aberto, build 27459479 e config v3 resumida
  (`fov 8° · rcs on · scope auto · trigger off`).
- **Limites (estado da S2.3):** na S2.3 o repositório ainda era privado e não
  havia release pública, então o check do updater retornou a mensagem honesta
  `sem atualização acessível no canal de releases: Could not fetch a valid
  release JSON from the remote`; a release `v0.2.0` foi republicada depois no
  repositório público (ver seção Publicação no fim deste documento). O fluxo
  real `latest.json → download verificado → Inno silencioso` não foi exercitado
  ponta a ponta (só as peças: assinatura, `latest.json`, instalador silencioso).
  Cliques no tray e input ao vivo via hub (CS2 focado) não foram exercitados
  nesta rodada.

---

# Refinamentos v0.2 / config v4 + hub UX/keybinds (30/12/2026)

Lote de melhorias de mira legit + config v4 + presets + testes, detalhado em
[checklist-melhorias.md](checklist-melhorias.md): keybinds/panic, override
humano, scope manual, triggerbot seguro, visibilidade/anti-parede, mix de ossos,
lead por velocidade real, humanizer v4, config v4, presets `casual`/`pro`/
`streamer`/`rage`, UX do hub (cards recolhíveis por estado) e captura de teclas
pelo backend Rust.

## Verificações executadas

| Checagem | Resultado |
|---|---|
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 passed (`onz_core_tests`): 9 grupos PASS — `keys` (inclui `up_arrow`/`down_arrow`/`left_arrow`/`right_arrow`), `config`, `humanizer`, `override`, `bones`, `target`, `scope`, `ipc`, `stats` (contagem atual; na rodada v0.2 eram 7 grupos) |
| `cargo test --release` com `ONZ_TEST_SIGNED_MANIFEST` | 8/8 passed (5 testes S2.3 + validação v4 com setas underscore, presets/migração, escrita atômica com backup) |
| `python tools\build_offsets.py --verify` | `VERIFY OK: 19 globais + 51 campos conferem` (`m_vecAbsVelocity` incluído: offset 1016, rva 0x3F8, size 12, Vector) |
| `onz-core --verify --soak 2` (repo, build 0.2.0) | gate disco/runtime ok; 7/7 PASS; `SMOKE OK`; runtime `Build 27459479` (`dwBuildNumber=14202`), `signOnState=6` |
| Dry-run CLI 2 s por preset (sem `SendInput`) | default/local, casual, pro, streamer e rage: exit 0, 0 falhas de leitura; rage com `visibilidade_negados=0`; 497 ticks no rage |
| `node --check hub\ui\app.js` + `npm run build` | exit 0; hub Tauri 2 release reconstruído com o novo frontend/backend |
| `tools/package_release.ps1 -SignUpdate` | build C++ + hub OK; stage 14 arquivos/15,1 MB com `config\presets\*.json`; `ONZ-Setup-0.2.0.exe` 5,3 MB (sha256 `0C430BF7…`) assinado; `dist\latest.json` com assinatura idêntica ao `.sig`; `dist\stage\onz-hub.exe` == `hub\src-tauri\target\release\onz-hub.exe` (sha256 `A56DB09B…`) |
| Instalação silenciosa em dir temp | exit 0; 15 arquivos com `config\presets\{casual,pro,streamer,rage}.json`; `onz-hub.exe` instalado com sha256 == stage; `onz-core.exe --version` → `onz-core 0.2.0`; `--verify --soak 1` → 7/7 PASS `SMOKE OK`; desinstalação silenciosa exit 0 removeu o diretório |
| Instalação silenciosa sobre `%LOCALAPPDATA%\Programs\ONZ` | exit 0; `config\local.json` e `stats\last-session.json` preservados (sha256 idênticos antes/depois); `config\presets\{casual,pro,streamer,rage}.json` presentes; hub instalado == stage (sha256); `local.json` continua v3 calibrado (`fov=8.0`), mesclado para v4 em memória pelo hub |
| Hub instalado (`%LOCALAPPDATA%\Programs\ONZ\onz-hub.exe`) | abriu em `Início` com os cards do v0.2 (01/02 recolhidos, 03 CS2 expandido, 04/05 recolhidos) — ver `docs/validation/hub-v0.2-installed.png` |
| QA visual da UI v0.2 (capturas arquivadas) | `hub-v0.2-inicio.png` (cards recolhidos + CS2 ativo + check de update offline `sem canal`), `hub-v0.2-teclas.png` (Teclas & panic, chips, Capturar, cards v4), `hub-v0.2-diag.png` (tiles + log) e `hub-v0.2-confirm.png` (modal de aplicar preset); no S2.1.1 o estado `unreachable` passou a cobrir também `updater indisponível`/`falha ao consultar atualização` |
| Captura de teclas (input sintético `mouse_event`/`keybd_event`/`SendKeys` com o hub em foco) | `xbutton2` manteve o campo e marcou dirty; `h` capturou no triggerbot (resumo/chip atualizados); `Esc` cancelou sem alterar; clique esquerdo em área neutra devolveu `reserved` com toast; **Restaurar padrão** voltou `xbutton1`; **Descartar mudanças** abriu o modal e restaurou o formulário |
| Cards do Início (QA ao vivo) | 01/02 recolhidos com pacote/build ok; 03 expandido com CS2 aberto; 04 recolhido (`parada · CS2 aberto, pronto para anexar`) e expandido/recolhido por clique no cabeçalho; 05 recolhido em `não checado` e depois do check offline em `sem canal` + `canal offline · offsets locais seguem valendo` (estado `unreachable`; após S2.1.1 inclui `updater indisponível`/`falha ao consultar atualização`) |

## Limites

- **Sem sessão com input físico neste lote:** gates de tecla, panic, override
  humano, scope manual, `defer_when_user_firing` e visibilidade foram exercitados
  por testes unitários C++ (`keys`, `override`, `target`, `scope`) e pelo dry-run;
  a mira/RCS/scope/triggerbot com cliques reais segue a evidência S2.3 acima.
- **Captura de teclas física:** o QA de captura usou input sintético
  (`mouse_event`/`keybd_event`/`SendKeys`), não mouse/teclado de hardware; valida
  o polling de `GetAsyncKeyState`, o filtro de foreground por PID e o fluxo de UI,
  não o clique físico de `XButton1`/`XButton2` em hardware real.
- **Bots do `cs2_aim`:** a validação ao vivo em partida (casual/community VAC)
  continua pendente; o dry-run foi feito com o CS2 em partida (pid 17320,
  `signOnState=6`) sem envio de input.
- **S2.4 do plano (hardening/auditoria estilo-VAC)** não foi executado neste lote.
- **Updater/tray:** o endpoint público, o `latest.json` sem BOM e a assinatura
  foram conferidos na publicação (seção Publicação); o update automático para
  uma versão futura pela UI e o clique no tray não foram automatizados.

---

# Refinamentos de suavidade da mira / config v5 (30/12/2026)

Lote motivado pelo pedido "a correção/puxada da mira não está tão suave e
humana". Diagnóstico feito em código + log real do hub (`%LOCALAPPDATA%\onz\logs\
core.out.log`, sessão Deagle com 71 engajamentos, 71 overrides, 14 `solta`, 37
`move`, 23 `travado`; 30 overrides após `engaja` sem `move` ainda) + probes
determinísticos. Detalhes de mudança em
[checklist-melhorias.md](checklist-melhorias.md).

## Causas medidas

1. **Timestamps quantizados:** `GetTickCount64` neste PC avança em 15–16 ms
   mesmo com `timeBeginPeriod(1)` (probe: 8,3 M amostras em 400 ms, 26 mudanças,
   dist 15 ms:10 / 16 ms:16; QPC máx. 1,697 ms). Loop a 125 Hz → 124 iterações, 62
   timestamps repetidos; 160 Hz → 96; 250 Hz → 186. Todo deadline do loop e
   timestamp de `Humanizer`, detector, lead, scope, triggerbot, RCS e seleção de
   alvo derivava de `now` (uint64) quantizado. Efeito no probe baseline: `quant`
   a 5° tinha `max_step=2,042°` (pico 255°/s, 0% no 1º passo, `dir=180°` entre
   passos, `accel=31901°/s²`).
2. **Perfil ease-out puro:** `s = 1-(1-p)^ease` colocava a velocidade máxima no
   primeiro tick (17–39% do erro) e deixava cauda longa — robótico.
3. **Ruído por tick e endpoint congelado:** tremor gaussiano `jitter*0,04` somava
   em todo tick `Moving` (inclusive `frac=0`), o `jitter` inicial sorteado
   entrava em `goal_for(1)` e sumia em `goal_for(0)` na fase `Correcting`, e
   arco/overshoot deslocavam um `endpoint` congelado no fim de `Reacting`;
   `Correcting` puxava de volta em linha reta (V) e ignorava o alvo em movimento
   durante todo `Moving`.
4. **Falso-positivo de override por design:** o detector antigo comparava o
   resíduo por tick (limiar 0,25° ≈ 16–31°/s) contra a referência do tick
   anterior; micro-ajuste manual de ~0,26° (6 counts) ou movimento manual durante
   `Reacting` (150–300 ms sem envio) disparava takeover → pausa de 300 ms,
   release de botões e re-engajamento com nova reação. No log real: aquisição
   mediana 406 ms (média 436, máx. 797) e razão passos/erro inicial mediana 1,18
   (máx. 3,43).

## Correções aplicadas

- **Relógio:** `monotonic_ms()` em `src/core/common.{hpp,cpp}` (QPC); loop,
  deadlines/sleep, humanizer, detector, lead, RCS/scope/triggerbot, calibração
  (`aim.cpp`) e overlay (`panel/main.cpp:423`) usam `double` em ms. O sleep do
  loop dorme `remain` em µs e faz yield até `monotonic_ms() >= next_tick`.
- **Humanizer (`human.cpp`):** perfil em sino min-jerk `q^3(10+q(-15+6q))` com
  `q=p^gamma` (`gamma = clamp(1+(ease-4)*0,08, 0,85..1,35)`); arco/overshoot/
  jitter inicial como desvios multiplicados por `sin(pi*p)` (zero nas pontas);
  tremor senoidal 4,5–8,5 Hz com fase aleatória e envelope; passo absoluto
  integrado sobre `commanded_` (independe de atraso/arredondamento); `goal_`
  recalculado a cada tick; `Correcting`/`Locked` usam `alpha = 1-exp(-dt/tau)`
  com `dt` real (clamp 0,25–50 ms, alpha máx. 0,35) + feedforward do
  deslocamento do alvo entre ticks (clamp 2,5°).
- **Override detector:** janela deslizante real de `override_window_ms` com
  soma vetorial do resíduo assinado (após casar prefixos de envios pendentes);
  limiar padrão `override_residual_deg=2.5` (range 0,5–15), `window=80 ms`,
  `pause=300 ms`; `main.cpp` fecha o gate do detector durante `Reacting`.
- **Config v5:** `version=5`, defaults atualizados; migração v4→v5 eleva
  `override_residual_deg` para ≥2,5° (preserva maiores); v1–v4 preservam
  `mouse`/calibração; presets `casual`/`pro`/`rage` 2,5°, `streamer` 3,0°; hub
  valida v5/range 0,5–15, migra `local.json` antigo em memória e tem slider
  0,5–15° (passo 0,5).

## Probe determinístico do Humanizer (Deagle, 125 Hz, jitter de timing 0,35 ms, mouse arredondado em counts)

Baseline = código anterior (`HEAD c4c772f`); novo = v5. `quant` simula o
timestamp quantizado antigo; `qpc` é o cenário real após a correção.

| Erro | Cenário | Passo máx. (°) | Pico (°/s) | 1º passo (% do erro) | Path | Overshoot (°) | Settle (ms) | Aquisição (ms) |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 1° | antigo quant | 0,665 | 83 | 0,0% | 1,29x | 0,100 | 112 | 352 |
| 1° | **novo qpc** | **0,220** | **28** | **6,1%** | **1,07x** | **0,018** | **80** | **304** |
| 1° | antigo qpc | 0,389 | 49 | 38,9% | 1,23x | 0,100 | 111 | 336 |
| 3° | antigo quant | 1,491 | 186 | 0,0% | 1,17x | 0,135 | 176 | 416 |
| 3° | **novo qpc** | **0,495** | **62** | **2,0%** | **1,03x** | **0,025** | **104** | **328** |
| 3° | antigo qpc | 0,829 | 104 | 27,6% | 1,14x | 0,107 | 160 | 384 |
| 5° | antigo quant | 2,042 | 255 | 0,0% | 1,15x | 0,143 | 208 | 448 |
| 5° | **novo qpc** | **0,605** | **76** | **1,2%** | **1,01x** | **0,005** | **136** | **360** |
| 5° | antigo qpc | 1,133 | 142 | 22,7% | 1,14x | 0,170 | 216 | 440 |
| 8° | antigo quant | 2,567 | 321 | 0,0% | 1,15x | 0,195 | 272 | 512 |
| 8° | **novo qpc** | **0,770** | **96** | **0,5%** | **1,02x** | **0,030** | **176** | **400** |
| 8° | antigo qpc | 1,379 | 172 | 17,2% | 1,13x | 0,195 | 272 | 496 |

Outras métricas do probe (novo): `quant` 5° max_step 1,183°/pico 148°/s/primeiro
passo 3,0%/settle 128/aquisição 368; `quant` 8° 1,458°/182°/s/1,5%/176/416;
`dir` (maior mudança de direção entre passos consecutivos) caiu de 180° para
11–90° (qpc 5°: 63°; quant 5°: 15°); `accel` máx. 5° qpc 3543 → 2614°/s² (quant
31901 → 7317). Traços de passos a 5° qpc:

- antigo: `1.133 0.909 0.692 0.662 0.498 0.359 0.276 ...` (pico no 1º passo)
- novo: `0.061 0.087 0.194 0.331 0.441 0.523 0.605 0.578 0.605 0.551 0.468 0.303 0.227 0.061 0.028 0.000`
  (acelera até o meio, desacelera até zero)

Casos especiais: alvo a 40°/s com 5° iniciais — antigo nunca travava (473
passos, path 32,88x, maxerr 13,974°); novo trava em 247 ms após o início do
movimento (aquisição 472 ms, 43 passos, passo máx. 1,650°, path 5,75x — o path
inclui o deslocamento do próprio alvo, ~19° em 472 ms). Drift humano de -8°/s por
200 ms — path 1,38x → 1,31x, aquisição 480 → 496 ms, sem overshoot.

## Probe determinístico do `HumanOverrideDetector` v5

| Cenário | Resultado |
|---|---|
| Movimento próprio do assist com latência 0, 1, 2 ticks; latência 1 + jitter de timing; 250 Hz latência 1 | 0 disparos em todos |
| Micro-ajustes: spike único de 0,4° + 0,2°/tick por 1 s (25°/s contínuo) | 0 disparos |
| Takeover sustentado 10°/s e 20°/s | nunca dispara |
| Takeover 30°/s | dispara em 88 ms (2,64° acumulados) |
| Takeover 40°/s | dispara em 64 ms (2,56°) |
| Takeover 60°/s | dispara em 48 ms (2,88°) |
| Takeover 120°/s | dispara em 24 ms (2,88°) |
| Takeover somado ao envio próprio (0,3°/tick) com latência 1 tick | detectado no tick 15 |
| Ciclo pausa 300 ms → resync → resíduo pequeno | ok, 1 pausa; sem vazamento entre engajamentos |

## Verificações executadas

| Checagem | Resultado |
|---|---|
| Build C++ limpo (`cmake --build --preset x64-release --clean-first`) | 0 warnings, 0 erros |
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 passed — 7 grupos PASS: `keys`, `config` (v5 + migração v3→v5/v4→v5 0,25→2,5 e 3,0 preservado + presets v5), `humanizer` (inclui perfil em sino: 1º passo < 5% do erro, pico > 2x o 1º passo e depois do início; alvo 40°/s trava com erro ≤0,2°), `override` (micro-ajustes 0,2°/tick não disparam, acumulado > 2,5° em 80 ms dispara, pausa 300 ms expira, envio pendente não dispara, resíduo não vaza), `bones`, `target`, `scope` |
| `cargo test --release` (hub, com `ONZ_TEST_SIGNED_MANIFEST`) | 8/8 passed — validação v5 rejeita residual 0,25 e 20; migração v3→v5 e v4→v5 (0,25→2,5; 3,0 preservado); presets v5 |
| `node --check hub\ui\app.js` | exit 0 |
| Dry-run CLI (repo) com `local.json` v4 real do He | migrou em memória; `--run --config` logou `humanizer .... tau=35ms duracao_jitter=12% arco=10% lock_stop_only=sim override=sim(acum 2.5deg/80ms pausa 300ms) graca=100ms`; dry-run 125 ticks/0 falhas |
| `tools/package_release.ps1 -SignUpdate` | build C++ + hub OK; stage 14 arquivos/15,11 MB; `ONZ-Setup-0.2.0.exe` 5.531.315 bytes (5,3 MB, sha256 `D47E100944DF00D47F2115DF286CC24DB7B1AF1B49F986F3379AD2BE2667F728`); `.sig` + `latest.json` com assinatura idêntica (`platforms.windows-x86_64.signature == .sig`); hub do stage == `target\release\onz-hub.exe` (sha256 `A3CAEB061A396278B70B7AD5F4E16A26538AD4AC3B96AB44AD6EE31367BFF071`); stage default/presets v5 (casual/pro/rage 2,5; streamer 3,0) |
| Instalação silenciosa em dir temp | exit 0; 15 arquivos; 4 presets v5; `onz-hub.exe` == stage; `onz-core --version` 0.2.0; `--verify --soak 1` 7/7 PASS `SMOKE OK`; `--dry-run --preset casual --duration 2` 250 ticks/0 falhas/0 sends; desinstalação removeu o diretório |
| Sobre-instalação em `%LOCALAPPDATA%\Programs\ONZ` | exit 0; `config\local.json` (v4, residual 0,25 em disco) e `stats\last-session.json` preservados (sha256 idênticos); `config/default.json` e presets atualizados para v5; hub instalado == stage |
| Hub instalado v5 + `local.json` v4 real | abriu; Configuração exibiu `Resíduo takeover 2.50°` / `Janela takeover 80 ms` / `Pausa takeover 300 ms` (origem `config/local.json`, estado `SALVO`) — `docs/validation/hub-v0.2-v5-{installed,config,diag}.png` |

## Limites

- **Sem sessão ao vivo com input físico:** a suavidade foi medida por simulação
  determinística do `Humanizer` real (perfil Deagle, counts/grau calibrados,
  arredondamento de mouse, jitter de timing, latência de 0–3 ticks) e o detector
  por probe próprio; não houve partida com cliques/hotkeys físicos nesta rodada.
  A validação ao vivo com input real continua a evidência S2.3/offline.
- **Probe de alvo em movimento:** `over`/`maxerr` do probe foram definidos para
  alvo parado; para alvo a 40°/s valem settle/aquisição/path e o teste C++ de
  erro ≤0,2° após travar.
- **Persistência do v5:** a config v4 instalada foi migrada em memória pelo core
  e pelo hub; o arquivo em disco só é regravado quando o He clicar **Salvar** no
  hub (ou aplicar um preset). Presets e `default.json` instalados já são v5.
- **S2.4 / updater / tray / FACEIT/GC:** mesmos limites dos lotes anteriores.

---

# Hardening / auditoria estilo-VAC — S2.4 (30/12/2026)

Scanner próprio `tools/hardening_audit.py` (Python/ctypes + pefile), somente
leitura: abre `cs2.exe` com `0x1010`
(`PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION`), lê por
`ReadProcessMemory`, mapeia páginas com `VirtualQueryEx`, valida integridade RX
contra o disco (com relocações e hooks inline), resolve a IAT pela EAT crua,
enumera handles ao `cs2.exe` via `NtQuerySystemInformation` e checa
superfície estática/fonte/telemetria. Metodologia completa, comandos e limites
em [hardening.md](hardening.md).

CS2 em partida: pid `17320`, `signOnState=6`, build `27459479`.

## Baseline

| Checagem | Resultado |
|---|---|
| Veredito | `clean`, 0 achados, 13,44 s |
| Estático — `onz-core.exe` | 752 640 B, sha256 `cd61ced2…`; 0 imports proibidos, 0 rede, 0 URLs |
| Estático — `onz-panel.exe` | 583 168 B, sha256 `782d7522…`; 0 imports proibidos, 0 rede, 0 URLs; 0 ocorrências de "ESP" por palavra |
| Estático — `onz-hub.exe` | 14 384 640 B, sha256 `b9dcf5f4…`; 0 imports proibidos; rede só `ws2_32.dll` (updater/feed); 54 URLs (9 conhecidas, 45 ruído, 0 desconhecidas); 0 ocorrências de "ESP" por palavra |
| Fonte | 39 arquivos (`src/`, `hub/src-tauri/src/`, `hub/ui/`); 0 APIs proibidas, 0 telemetria, 0 nomes legados |
| Módulos | 191 (`jogo` 61, `windows` 124, `steam` 5, `defender` 1); 0 `onz-*`; 0 raiz desconhecida |
| Páginas executáveis | 200 regiões / 108 666 páginas (`IMAGE` 108 636, `PRIVATE` 30; `XR` 108 643, `XRW` 23); 2 regiões RWX atribuídas a `gameoverlayrenderer64.dll`; 7 páginas privadas XR pré-existentes sem atribuição registradas em `unattributed_exec_regions` |
| Integridade RX × disco | 191 módulos; 17 DLLs divergentes com 101 hooks inline, todos para regiões RWX de `gameoverlayrenderer64.dll`; 0 hooks desconhecidos |
| IAT | 188 módulos, 45 484 slots, 45 484 resolvidos, 0 zero/fora/sem-export/erro |
| Handles para `cs2.exe` | 19 (1 da auditoria `python.exe 0x1010` + 18 de `audiodg`/`cs2`/`csrss`/`nvcontainer`/`steam`/`svchost`/`System`, sistema/allowlist); 0 do ONZ; 0 achados |
| Telemetria runtime | 0 processos `onz-*`, 0 conexões |

DLLs com hooks do Steam overlay: `USER32.dll` 30, `DXGI.DLL` 14, `HID.DLL`
11, `AUDIOSES.DLL` 10, `KERNEL32.DLL` 7, `SETUPAPI.dll` 6, `WINMM.dll` 4,
`MMDevApi.dll` 4, `KERNELBASE.dll` 4, `d3d9.dll` 2, `combase.dll` 2,
`SHELL32.dll` 2, `ntdll.dll` 1, `d3d11.dll` 1, `fastprox.dll` 1,
`IMM32.DLL` 1, `GDI32.dll` 1.

## Com `onz-core` anexado

`onz-core --dry-run --pid 17320 --preset casual --duration 40` (pid 17428) em
paralelo à segunda auditoria: 5 000 ticks, 0 falhas de leitura, 0 sends,
`quedas=0`, attach `0x1010`, gates de disco/runtime ok.

| Comparação baseline → com core | Resultado |
|---|---|
| Módulos / regiões executáveis | +0 / -0 |
| Integridade RX / IAT | iguais |
| Handles | +1: apenas `onz-core.exe` pid 17428 `0x1010` (`VM_READ\|QUERY_LIMITED_INFORMATION`) |
| Processos `onz-*` / conexões | 1 (`onz-core.exe`) / 0 |
| Veredito | `clean`, 0 achados, 13,56 s |

## Runtime e testes

| Checagem | Resultado |
|---|---|
| `onz-panel.exe --pid 17320 --duration 5` | anexou `0x1010`, gates ok, overlay ativo (`fps=60`, `stream-proof=on`); `runtime_net_check` viu `onz-panel.exe` pid 5596, 0 conexões |
| `dist\stage\onz-hub.exe` (5 s, janela oculta) | `runtime_net_check` viu `onz-hub.exe` pid 3392, 0 conexões; encerrado depois |
| Rebuild C++/hub com strings neutras | `cmake --build --preset x64-release` ok; `npm run build` (Tauri `--no-bundle`) ok; `\bESP\b` = 0 em `onz-panel.exe`, `onz-hub.exe` e `hub/ui/index.html` |
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 PASS (`onz_core_tests`, 7 grupos) |
| `cargo test --release --manifest-path hub\src-tauri\Cargo.toml` | 8/8 PASS |
| `node --check hub\ui\app.js` | exit 0 |
| `tools/package_release.ps1 -SignUpdate` | stage 14 arquivos/15,11 MB; `ONZ-Setup-0.2.0.exe` 5 530 635 B (sha256 `CB56B34BE2F5476ABE2D1A03EB6E2439B756BEE94E13BAD6D9AF033B15F02B07`); `.sig` + `latest.json` com assinatura idêntica; hub do stage == release (`b9dcf5f4…`), painel do stage == build (`782d7522…`) |
| Instalação silenciosa em dir temp | exit 0; 15 arquivos; 4 presets; hub e painel == stage; `onz-core --version` 0.2.0; `--verify --soak 1` 7/7 PASS `SMOKE OK`; `--dry-run --preset casual --duration 2` 250 ticks/0 falhas/0 sends; desinstalação exit 0 removeu o diretório |
| Sobre-instalação em `%LOCALAPPDATA%\Programs\ONZ` | exit 0; `config\local.json` (ainda v4 em disco) e `stats\last-session.json` preservados com sha256 idênticos; binários/default/presets iguais ao stage |

## Limites

- **Visão usermode:** não cobre callbacks de kernel, ETW/serviços do Windows,
  outros processos além do `cs2.exe` nem VAC Live/VACnet no servidor; `clean`
  vale para as superfícies auditadas nesta sessão, não é prova de
  indetectabilidade.
- **Pré-existentes do ambiente:** 101 hooks inline/2 regiões RWX do
  `gameoverlayrenderer64.dll` (Steam overlay) e 7 páginas privadas XR sem
  atribuição (uma com trampolim `LoadLibraryW`) já estavam no processo antes do
  ONZ; o snapshot baseline registra tudo para comparação futura.
- **Amostragem de rede:** `netstat -ano` num instante com o processo vivo; o hub
  só conecta sob demanda (updater/feed) e não foi clicado no teste de runtime —
  URLs/APIs e domínios de telemetria são cobertos pela checagem estática.
- **Sem input físico:** continua pendente a validação ao vivo com mouse/teclado
  físicos (item seguinte da fila S2); esta rodada usou `--dry-run` e overlay
  temporário com CS2 em partida e sem cliques.

---

# Painel Dear ImGui/D3D11 + IPC — S2.1 (30/12/2026)

`onz-panel` reescrito como overlay **Dear ImGui v1.93.1 + Direct3D 11** (janela
layered topmost click-through, `UpdateLayeredWindow` com alpha por pixel) com 6
abas (AIM/VISUAL/WORLD/CONFIG/AC/INFO), editor de config/presets/hotkeys via
named pipe (core dono do config), HUD com stats da sessão, ESP e toggle
on-air/stream-proof por F8. Arquitetura, abas, protocolo IPC e comandos em
[docs/panel.md](panel.md). CS2 em partida durante a validação: pid `17320`,
`signOnState=6`, build `27459479`, `dwBuildNumber=14202`.

## Implementação

- **Overlay/ImGui:** `src/panel/overlay.{hpp,cpp}` (D3D11 + ImGui Win32/DX11,
  fonte Segoe UI 17 px com fallback, `WDA_EXCLUDEFROMCAPTURE` em runtime) e
  `src/panel/main.cpp` (args/help, DPI per-monitor v2, attach read-only com
  retry 2 s, loop, IPC, HUD/menu/ESP, deadline/fps, fallback offline lendo
  `stats/last-session.json`). `request_focus()` usa `AttachThreadInput` com a
  thread em foco para ativar o overlay sobre o CS2 sem depender do foreground
  lock; `show(true)` reafirma `HWND_TOPMOST` com `SWP_NOACTIVATE` a cada frame
  visível.
- **Menu:** `src/panel/menu.cpp` (tema ONZ, abas AIM/VISUAL/WORLD),
  `menu_config.cpp` (CONFIG: Aplicar/Descartar com validação
  `parse_key_bindings` + `config_from_json`, presets, reset defaults v5,
  hotkeys, mouse/sensibilidade, Panic/Rearmar/Parar core),
  `menu_info.cpp` (AC/INFO) e `esp.{hpp,cpp}` (FOV/crosshair/ESP caixas/HP/
  esqueleto/snaplines/labels/alvo + HUD/toasts).
- **IPC:** `src/core/ipc/ipc.{hpp,cpp}` (`CoreIpcServer`/`IpcClient`, uma linha
  JSON por request/resposta, timeout, reconexão), `src/panel/panel_ipc.{hpp,cpp}`
  (thread própria: poll de `status` 200 ms, fila de requests, reconexão ~1 s) e
  `src/core/main.cpp` (`handle_ipc`, `publish_ipc_status`, hot-swap no loop,
  `--pipe`). `config_to_json`/`config_from_json` exportados em
  `src/core/config/config.{hpp,cpp}`.
- **Testes:** `tests/core_tests.cpp` ganhou roundtrip JSON v5 (weapons, keys,
  clamps, parcial, rejeita não-objeto, keybinds inválidas) e o grupo `ipc`
  (ping/erro/reconexão/pipe inexistente/stop em pipe
  `\\.\pipe\onz-core-test-<pid>`); `CMakeLists.txt` inclui ImGui, IPC, ESP e
  `menu_*`; `third_party/imgui/imgui.cpp` com URL do FAQ neutralizada (patch
  local) e `third_party/imconfig.h`.

## Verificações executadas

| Checagem | Resultado |
|---|---|
| Build C++ (`cmake --build --preset x64-release`) | exit 0, sem warnings nos arquivos novos; `onz-core.exe` 835 072 B (sha256 `A90D85BE…`), `onz-panel.exe` 1 285 120 B (sha256 `1DE905FE…`) |
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 PASS (`onz_core_tests`) |
| `build\x64-release\bin\onz_tests.exe` | `ONZ core tests: PASS` — 8 grupos: `keys`, `config`, `humanizer`, `override`, `bones`, `target`, `scope`, `ipc` |
| `python tools\hardening_audit.py --static-only` | **clean** em 0.68 s: core/panel 0 URLs e 0 imports proibidos; fonte 51 arquivos, 0 APIs proibidas/telemetria/nomes legados; 0 processos ONZ |
| IPC real (core ao vivo, pipe `\\.\pipe\onz-s21-test`, config temp) | `ping` ok; `status` com `phase=running`, gates disco/runtime/em partida OK, `keys` default, `status.config` v5; `get_config` fov 8.0/tau 35.0; `set_config` válido (fov 4.2, `visibility_grace_ms=140`, tau 44, `override_residual_deg=3.3`, `rcs.weapons.deagle=true`, `keys.aim_mode=toggle`) → `ok/applied`, persistiu em disco, `status.config` atualizado, 3× `config ....... atualizado em runtime via painel (...)`, `status.keys.aim_mode=toggle` reparseado; rejeições (`lbutton`, `always`+hold, config ausente, não-objeto) não alteraram o disco; `apply_preset casual` (fov 9.0) persistido; preset inexistente rejeitado; `reset_config` → defaults v5 (fov 8.0, aim `xbutton2`, triggerbot `false`) persistidos + `status.keys` de volta; reconexão de cliente ok; `panic` → `panic_active=true` + `counters.safety.panic_events` incrementado + log `panic ........ ativado pelo painel`; `rearm` → `panic_active=false`; `stop` → saída graciosa (`parada ........ solicitada pelo painel`), resumo e stats `stats\last-session.json` + `session-20261230-090428.json` (3352 B cada), sessão 3.7 s / 462 ticks |
| Painel + core ao vivo (fase A) | `onz-panel --duration 6 --capture-visible --pipe onz-s21-panel --config <temp>`: log `ipc .......... core online`, attach read-only ao pid 17320 (`acesso 0x1010`), `jogo ......... cs2 pid 17320 build 27459479`, `painel ....... encerrado`, stderr vazio |
| Overlay em tela real (1920×1080, CS2 em foco) | Captura `panel-s21-overlay.png`: HUD `ONZ / CS2 | painel | build 27459479` com core online/pid/uptime/gates/teclas/sessão/overlay fps/stream-proof OFF, ESP com caixas, barra HP, esqueletos, snaplines, labels (`CS2_40 [CT] 100`, `11m other VIS`), círculo FOV tracejado e crosshair; alvo destacado em amarelo no HUD |
| Menu aberto (Insert) e 6 abas | `Insert` abriu o menu (log `painel ...... menu aberto (interativo; Insert fecha e devolve o foco ao CS2)`), janela ImGui ~900×700 centrada com título `ONZ / CS2 - painel`, versão v0.2.0 e 6 abas; capturas arquivadas `panel-s21-{aim,visual,world,config,ac,info}.png` mostram cada aba renderizada (WORLD com dados reais do core e aviso de S2.2; AC com gates/checks/contrato; INFO com produto/sessão/caminhos) |
| Clique sintético em CONFIG → preset `streamer` | Toast `config aplicada no core (hot-swap em runtime)`; log do core `config ....... atualizado em runtime via painel (fov=6.5deg osso=head tick=125Hz rcs=sim scope=auto triggerbot=nao)`; disco atualizado (`fov=6.5`, `tau=40.0`); `panel-s21-config.png` |
| Fechar menu (Insert) e retorno de foco | Log `painel ...... menu fechado (click-through)`, foreground volta ao `cs2` (pid 17320) e o overlay continua visível com ESP/HUD (`panel-s21-overlay.png`) após a correção do z-order (ambos são topmost; o CS2 subia por cima ao recuperar foco) |
| F8 stream-proof | Log `overlay ...... stream-proof ON` e depois `overlay ...... stream-proof OFF` (toggle aplicado no overlay e refletido no HUD) |
| Pacote (`package_release.ps1 -SignUpdate`) | build C++ + hub OK; stage 14 arquivos/15,87 MB; `ONZ-Setup-0.2.0.exe` 5 838 274 B (sha256 `6BD5A1AF522DB2A107A506516BBEA26F37D9C023E9AA50121F69468CB04A5B2C`); `.sig` + `dist\latest.json` com assinatura idêntica; hub do stage == release (`B9DCF5F4…`, inalterado); core/panel do stage == build (sha256 acima) |
| Instalação silenciosa em diretório temp | exit 0; 15 arquivos; 4 presets; hub e painel == stage; `onz-core --version` 0.2.0; `--verify --soak 1` 7/7 PASS `SMOKE OK`; `--dry-run --preset casual --duration 2` 250 ticks/0 falhas/0 sends; desinstalação exit 0 removeu o diretório |
| Sobre-instalação em `%LOCALAPPDATA%\Programs\ONZ` | exit 0; `config\local.json` (ainda v4 em disco) e `stats\last-session.json` preservados (sha256 `4E2D1E6D…` / `00C93FFA…` idênticos); binários, default e presets iguais ao stage; `onz-core --version` 0.2.0 |
| Release GitHub v0.2.0 (estado S2.1) | publicada em `https://github.com/pomoudoro/onz/releases/tag/v0.2.0` (tag `v0.2.0` → `6363843` após reescrita do histórico; depois movida para `2cc5c90` na republicação) com `ONZ-Setup-0.2.0.exe` (5 838 274 B, digest sha256 `6bd5a1af…` = local), `ONZ-Setup-0.2.0.exe.sig` (424 B, sha256 `95aee300…`) e `latest.json` (926 B, sha256 `12c818a0…`); naquele momento o repo era privado e o GET anônimo retornava 404. A release foi republicada a partir de `main` na publicação pública (ver seção Publicação) |

## Correções achadas na validação

- **Foco do menu:** `SetForegroundWindow` sozinho era bloqueado pelo foreground
  lock com o CS2 em primeiro plano; `request_focus()` passou a anexar a fila de
  input à thread em foco (`AttachThreadInput`) e ativar o overlay, permitindo
  clicar nas abas e preset.
- **Z-order ao fechar o menu:** CS2 e overlay são `HWND_TOPMOST`; ao devolver o
  foco ao CS2, o jogo subia acima do overlay e o HUD/ESP sumia da captura.
  `OverlayWindow::show(true)` agora reafirma `HWND_TOPMOST` em todo frame visível
  com `SWP_NOACTIVATE` (sem roubar foco); revalidado com menu aberto → fechado →
  overlay visível e `cs2` em foreground.

## Limites

- **Sem input físico:** a interação do menu (cliques/Insert) e o toggle F8
  usaram input sintético (`SetCursorPos`/`mouse_event`/`keybd_event`) apenas como
  smoke de UI/hot-swap; gates de tecla, panic, override v5, scope manual,
  `defer_when_user_firing` e a suavidade real da mira em partida com mouse e
  teclado físicos seguem sendo o item Tier S #2.
- **WORLD:** a aba existe no layout mas é placeholder do S2.2 (sem dados
  simulados); bomb timer/defuse, granadas, inventário/economia ficam para o
  próximo lote.
- **Visibilidade:** continua via `m_bSpottedByMask` + graça; raycast/oclusão
  real é S3.
- **Config instalado:** `local.json` v4 em disco migra para v5 em memória até
  salvar/aplicar pelo hub ou pelo painel.
- **Stream-proof:** cobre captura por APIs do Windows (`WDA_EXCLUDEFROMCAPTURE`);
  captura por hardware externo não é coberta.
- **Release/updater:** na publicação o repo ficou público, a release `v0.2.0`
  foi republicada a partir de `main` com `latest.json` UTF-8 sem BOM e o
  endpoint passou a responder 200 (ver seção Publicação). O fluxo
  `latest.json → download → Inno` pela UI segue não exercitado ponta a ponta
  contra uma versão futura.

---

# Correções S2.1.1 pós-revisão (30/12/2026)

Correções dos achados da revisão do S2.1 sem mudar escopo/contrato B1
(read-only `0x1010` + `ReadProcessMemory`; input `SendInput` relativo só em foco).

## Implementação

- **`tools/package_release.ps1`:** `latest.json` escrito via
  `[System.IO.File]::WriteAllText(..., UTF8Encoding($false))`, sem BOM.
- **`src/core/main.cpp`:** panic/rearm locais atualizam `kf` e `status_kf`
  (mira/triggerbot desarmados no panic); `ipc_shared.status` inicializado com
  `config` antes das threads e removida a escrita concorrente
  `status["config"]` na thread IPC; `finished_` drenado por tick (`sleep_tick`)
  e no encerramento; `cmd_stats` com `try/catch` retornando exit 1; removido
  contador morto `tick_failures`.
- **`src/core/stats/stats.cpp`:** `miss_rate = misses_settled / settled` com
  `misses_settled` exposto; cap de 1000 registros em `engagements` com
  `engagements_truncated`/`engagements_limit` (totais sobre todos); `write_one`
  separa falha fatal de `last-session.json` da cópia carimbada (best-effort,
  `log_warn`); `print_stats_json`/`format_stats_line` tolerantes a JSON
  parcial/antigo via `object_or_empty`/`field_or_null`.
- **`src/core/target/target.cpp`:** rebuild pós-bone-mix revalida
  `max_distance_m` e FOV (`extended_fov` se veio de `locked`); falha mantém o
  alvo anterior e reverte o osso registrado.
- **`src/core/proc/proc.cpp`:** `enum_modules_psapi` realoca em
  `ERROR_INSUFFICIENT_BUFFER`/excedente (limite 100000, crescimento 2x) e limita
  `name`/`path` a `MAX_PATH - 1`.
- **`src/core/config/config.cpp`:** clamps para `humanizer.base` e 6
  `per_weapon` (`reaction_ms` 10..1000, min/max 0..1000 com swap, ease 1..10,
  jitter 0..5, overshoot 0..25, stop 0.03..2.0, miss 0..100, move_time base
  0..500/por grau 0..100/min 0..1000/max 0..2000 com swap), `aim`
  (`hysteresis` 1..3, margem 0..10, ratio 0.1..1.0, hp margin 0..100), `mouse`
  (sensibilidade 0.1..10, yaw/pitch 0.005..0.1, cpd 0..100000, `calibrated`
  desligado se cpd <= 0), `lost_grace_ms` 0..2000, `correction_gain` 0.05..0.9.
- **`hub/src-tauri/src/lib.rs` + `Cargo.toml`:** `validate_config` espelha os
  ranges acima (inclui `seed`, `calibrated_at`/`calibration_build`, min <= max
  em `base`/`weapons.*`, `stats.dir` não vazio); Job Object
  `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` (`Win32_System_JobObjects`) prendendo
  `onz-core`/`onz-panel` ao hub (fim de órfãos se o hub morrer).
- **`hub/ui/app.js`:** `unreachable` (toast warn + estado `sem canal`) também
  para `updater indisponível` e `falha ao consultar atualização`.

## Verificação

| Checagem | Resultado |
|---|---|
| `cmake --build --preset x64-release` | exit 0 (MSVC 14.44 / SDK 10.0.26100) |
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 PASS (`onz_core_tests`) |
| `build\x64-release\bin\onz_tests.exe` | `ONZ core tests: PASS` — 9 grupos (`keys, config, humanizer, override, bones, target, scope, ipc, stats`); novos testes de clamps aim/mouse/base/weapons, rebuild pós-bone-mix, stats (`miss_rate`, cap 1000/truncated, tolerância a JSON parcial, `write_session_stats`) |
| `cargo test --release --manifest-path hub\src-tauri\Cargo.toml` | 8/8 PASS (validação Rust estendida com rejeições de `aim.hysteresis`, `mouse.counts_per_degree_*`, `humanizer.base.reaction_min_ms`, `humanizer.weapons.awp.ease`, `stats.dir` vazio) |
| `npm run build` em `hub/` (Tauri `--no-bundle`) | exit 0; `target\release\onz-hub.exe` reconstruído |
| `node --check hub\ui\app.js` | exit 0 |
| `python tools\hardening_audit.py --static-only` | `clean` — 51 fontes, core/panel 0 imports proibidos/URLs, hub 54 URLs/0 desconhecidas, 0 processos onz-* |
| `python tools\build_offsets.py --verify` | `VERIFY OK: 19 globais + 51 campos` |
| `onz-core --verify --soak 1` | gate disco/runtime ok, 7/7 PASS, `SMOKE OK` |
| Escrita do `latest.json` em Windows PowerShell 5.1 | `PSVersion=5.1.19041.6456`, início `7B 0D 0A 20` (sem `EF BB BF`), JSON relido ok |

## Limites

- Resolvido na publicação pública (31/12/2026): a release `v0.2.0` foi
  republicada a partir de `main` com `latest.json` UTF-8 sem BOM e instalador
  posterior às correções; o endpoint público está ativo (ver seção Publicação).
- Sem validação ao vivo com mouse/teclado físicos (Tier S #2) nesta rodada; o
  smoke de UI/updater não foi repetido com clique no tray.

---

# S2.2 WORLD (30/12/2026)

Lote WORLD do `onz-panel`/`onz-core`: bomba (C4/timer/defuse/site), granadas
(itens no chão e projéteis), armas no chão, regras da rodada e opções VISUAL
(armadura, skip dormant, estilo/cor da caixa, distância máxima), mantendo o
contrato B1 read-only (`OpenProcess 0x1010` + `ReadProcessMemory`; sem
write/inject/hook; `SendInput` inalterado).

## Implementação

- **Offsets (`offsets/builds/27459479/schema_fields.json` + pipeline):** 2
  novos `manual` (`GlobalVars.curtime` 0x30 e `CEntityIdentity.m_designerName`
  0x20) e 20 campos `client.dll` promovidos (`CGameSceneNode.m_bDormant 0x103`,
  `C_PlantedC4.*`, `C_BaseGrenade.*`, `C_BaseCSGrenadeProjectile.*`,
  `C_SmokeGrenadeProjectile.m_bDidSmokeEffect`, `C_CSGameRules.*`). Regenerado
  `offsets.json` pelo pipeline (`build_offsets.py --verify`: 19 globais + 71
  campos).
- **`src/core/entities/entities.{hpp,cpp}`:** `EntityEntry.designer_name`
  preenchido no `walk_all`; `PawnEntity` recebe `armor`/`has_armor` (via
  `C_CSPlayerPawn.m_ArmorValue`) e `dormant`/`has_dormant` (via
  `CGameSceneNode.m_bDormant`); structs e JSON `WorldRules`/`WorldC4`/
  `WorldGrenade`/`WorldWeapon`/`WorldSnapshot`; `world_offsets_ok()`,
  `read_curtime()`, `read_designer_name()`, `read_c4()`, `read_game_rules()`,
  `scan_world()` (classificação por `designerName`, C4 por `dwPlantedC4`,
  regras pelo ponteiro `dwGameRules`, armas no chão com `m_hOwnerEntity`
  inválido, projéteis sempre, itens com owner válido ignorados). `offsets_ok()`
  legado continua aceitando offsets sem o bloco WORLD.
- **`src/core/main.cpp`:** varre `scan_world` a cada 200 ms quando os offsets
  WORLD existem e publica `world` no `status` IPC (nulo no fim da sessão);
  `local` inclui `armor`/`has_armor`/`dormant`.
- **Painel (`src/panel/*`):** `VisualConfig` ganha opções VISUAL (armadura, skip
  dormant, distância máxima, 3 estilos de caixa, cor personalizada) e toggles
  WORLD (C4, HUD do timer, granadas, armas no chão); `EspFrame`/`draw_esp`
  desenham marcadores WORLD (C4 + timer/defuse/site, HUD da bomba no topo,
  granadas com countdown, armas com label/distância), barra/label de armadura e
  caixa por estilo/cor; aba WORLD mostra regras, C4, granadas, armas e sessão
  lendo o bloco `world` do IPC ou a leitura local read-only do painel
  (`scan_world` a cada 250 ms) quando o core não publica; HUD inclui linha
  `world:`.
- **Testes:** grupo `world` em `tests/core_tests.cpp` (classificação por nomes
  reais/variantes, C4 ticking/defusing/site/timers/defuser, graceful degradation
  com `dwPlantedC4`/`dwGlobalVars` nulos, `read_game_rules`, granadas projétil
  e item, armas no chão inclusive chunk 1 e dormant, armas carregadas/entidades
  de mapa ignoradas, JSON com/sem curtime, armor/dormant em `read_pawn`,
  `world_offsets_ok`/`scan_world` sem offsets WORLD).

## Verificação

| Checagem | Resultado |
|---|---|
| `cmake --build --preset x64-release` | exit 0 (MSVC 14.44 / SDK 10.0.26100) |
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 PASS (`onz_core_tests`) |
| `build\x64-release\bin\onz_tests.exe` | `ONZ core tests: PASS` — 10 grupos (`keys, config, humanizer, override, bones, target, world, scope, ipc, stats`) |
| `cargo test --release --manifest-path hub\src-tauri\Cargo.toml` | 8/8 PASS |
| `npm run build` em `hub/` (Tauri `--no-bundle`) | exit 0; `target\release\onz-hub.exe` reconstruído |
| `node --check hub\ui\app.js` | exit 0 |
| `python tools\hardening_audit.py --static-only` | `clean` — 51 fontes, core/panel 0 imports proibidos/URLs, hub 54 URLs/0 desconhecidas |
| `python tools\build_offsets.py --verify --quiet` | `VERIFY OK: 19 globais + 71 campos conferem` |
| `onz-core --verify --soak 1 --json` | gate disco/runtime ok, 7/7 PASS, `SMOKE OK` |
| `onz-core --dry-run --duration 4 --pipe onz-world-livetest` + `{"cmd":"status"}` no pipe | CS2 real em partida (pid 17320, build 27459479, `signOnState=6`): `world` publicado no IPC; `curtime` 41908.0508→41908.8672 em amostras consecutivas; `entities_scanned=542`; `rules` válidas (`freeze_period=false`, `round_time=3600`, `game_phase=1`, `map_has_bomb_target=false`, `bomb_planted=false`, `bomb_dropped=false`); `ground_weapons=22` com `designer_name`/`label`/`def_index` coerentes (AWP=9, SSG 08=40, AK-47=7) e `owner_handle=0xFFFFFFFF`; `c4=null` e `grenades=[]` na partida observada; `local` com `armor=0`, `has_armor=true`, `dormant=false`; 500 ticks dry-run com 0 falhas de leitura |

## Limites

- **C4 plantada e granadas ao vivo:** a partida observada não tinha bomb
  target/C4 plantada (`dwPlantedC4` nulo, `m_bMapHasBombTarget=0`) nem granadas
  em voo/no chão; timers de C4/defuse/detonação, site A/B, defuser, projéteis e
  `smoke_effect` foram validados por schema + teste sintético `world`, não por
  observação em partida com plantio/lançamento.
- **Dormant:** `m_bDormant` foi lido em runtime como `false` nas entidades
  ativas; não houve observação de `dormant=1` em entidade fora do PVS. O filtro
  "ocultar dormant" e o campo no JSON foram testados sinteticamente.
- **Granadas itens/projéteis:** a classificação cobre os nomes conhecidos
  (`weapon_hegrenade/flashbang/smokegrenade/molotov/incgrenade/decoy` e
  `*_projectile`) por substring tolerante; nomes novos de update futuro caem em
  `Unknown` sem quebrar o scan.
- **Fora do lote:** inventário/economia do time, radar/mini-mapa, labels de
  utilidade (área de fumaça/molotov) e validação ao vivo com input físico
  (Tier S #2) seguem pendentes. A release `v0.2.0` foi republicada a partir de
  `main` na publicação pública (ver seção Publicação).

---

## Publicação pública (31/12/2026)

Higiene e republicação antes de abrir o repositório:

- **Histórico reescrito:** `git filter-repo --replace-text` substituiu o nome de
  usuário local do Windows pelo placeholder `user` nos 11
  `docs/validation/*.shots.json` em todos os 23 commits; varredura de
  `git log --all -p --binary` e da árvore de `main` resultou em 0 ocorrências;
  os SHAs de `main` e `feat/internal-addons` mudaram. A branch
  `feat/internal-addons` (addons internos F0–F3) foi removida do remoto público
  e mantida apenas local; o remoto agora expõe `main` e a tag `v0.2.0`.
- **Tag/release:** a release `v0.2.0` anterior (tag original `f8d73cd` →
  `6363843` após a reescrita; `latest.json` de 926 B com BOM UTF-8; instalador
  anterior ao S2.1.1) foi apagada e recriada a partir de `main` em `2cc5c90`
  (tag `v0.2.0`, objeto de tag `dacd3cd`) com `ONZ-Setup-0.2.0.exe`, `.sig` e
  `latest.json` novos. `main` inclui também `c3148ae` (docs/CI/higiene:
  `.github/workflows/ci.yml`, `.gitignore` com padrões de segredos/configs
  locais, docs de release/updater atualizadas).
- **Chave do updater rotacionada:** a senha da chave minisign anterior não
  estava disponível; novo par foi gerado com a pubkey embutida em
  `hub/src-tauri/tauri.conf.json` (key id `6150F60FC6D1E4E3`; `pubkey` do
  config == `hub_updater.key.pub`). Chave privada criptografada e senha ficam em
  `%LOCALAPPDATA%\onz\keys\` fora do repo; as chaves antigas ficaram como `.old`
  apenas localmente. Instalações da release anterior (privada) precisam usar
  este instalador para receber updates futuros.
- **Pacote `-SignUpdate` (31/12):** build C++ + hub (`npm run build` Tauri
  `--no-bundle`) + stage + ISCC OK; `ONZ-Setup-0.2.0.exe` 5 882 291 B sha256
  `828677C576FB43E8B19881A07B93A79AA3728BAE56447E86DE11E0C661ED3965`;
  `.sig` 424 B sha256
  `166837A77536AF51B4B6A53F9A2FCBE3AA2585C644215B65082827279C2B811F`;
  `latest.json` 922 B sha256
  `86B2671DEE454DF2AD88FA837BEAF39CC0945F9BABEF1D0CEB015656F9871D97`,
  UTF-8 sem BOM (`7B 0D 0A`), `version=0.2.0`, URL
  `https://github.com/pomoudoro/onz/releases/download/v0.2.0/ONZ-Setup-0.2.0.exe`;
  assinatura do manifesto == `.sig`; assinatura minisign verificada
  criptograficamente (Ed25519 sobre Blake2b-512 do instalador) contra a pubkey
  embutida; key id `e3e4d1c60ff65061` == pubkey.
- **Repositório público novo:** o remoto `pomoudoro/onz` anterior (que ainda
  servia objetos antigos por SHA após a reescrita, incluindo o raw de
  `docs/validation/v3-ak-session-1.shots.json`) foi tornado privado e renomeado;
  um `pomoudoro/onz` novo e vazio foi criado público (`has_issues=true`,
  `has_projects=true`, `has_wiki=false`, `has_downloads=false`,
  `has_discussions=false`, default `main`), recebeu `main` (`733bb9d`) e a tag
  `v0.2.0` (`dacd3cd` → `2cc5c90`), e teve a release recriada com os três
  assets. Verificação anônima no repo novo: commits antigos
  (`4ac2927…`, `4d85269…`, `f8d73cd…`) → API 422 `No commit found for SHA`;
  raw antigo → HTTP 404; raw de `main` novo não contém o nome de usuário local.
- **Canal público anônimo:** com o repo público, `GET` anônimo (sem token) de
  `https://github.com/pomoudoro/onz/releases/latest/download/{latest.json,ONZ-Setup-0.2.0.exe.sig,ONZ-Setup-0.2.0.exe}`
  → HTTP 200; digests baixados == locais; `latest.json` sem BOM (início
  `7B 0D 0A`). O endpoint está ativo para o updater Tauri; o download/instalação
  automática de uma versão futura pela UI não foi exercitado (versão atual
  `0.2.0` == manifesto).
- **Instalação silenciosa:** `ONZ-Setup-0.2.0.exe /VERYSILENT ... /DIR=<temp>
  /CURRENTUSER` exit 0; 13 arquivos instalados (+ `unins000.dat`/`.exe`),
  `onz-core 0.2.0`, `onz-hub.exe` == stage == `target\release` (sha256
  `A3E7A15D…`), `--dry-run --preset casual --duration 2` no instalado 250
  ticks/0 falhas/0 sends (attach ok pid 36528, acesso 0x1010); desinstalação
  exit 0 removeu o diretório.
- **Verificação final (`main` `2cc5c90`):** `cmake --build --preset
  x64-release` exit 0; `ctest` 1/1 PASS; `onz_tests.exe` PASS; `cargo test
  --release` 8/8 PASS; `node --check hub/ui/app.js` exit 0; `python
  tools\hardening_audit.py --static-only --no-net` **clean** (core 892 416 B
  sha256 `579fa745…`, panel 1 398 272 B `08045768…`, hub 14 342 144 B
  `a3e7a15d…`, 51 fontes, 0 imports/APIs proibidos, 0 URLs desconhecidas);
  `build_offsets.py --verify --quiet` OK (19 globais + 71 campos).
- **CI (GitHub Actions):** workflow `CI` em `.github/workflows/ci.yml`
  (`push` em `main` e `pull_request`;
  `https://github.com/pomoudoro/onz/actions/workflows/ci.yml`) — jobs
  `C++ build, tests and hardening` e `Hub Rust tests and UI syntax` concluíram
  com `success` no repo novo (run `52987917789`, `main` `733bb9d`: 2m5s e
  4m12s); o badge do README aponta para esse workflow.
- **Limite desta rodada:** `onz-core --verify --soak 1` não passou no CS2 aberto
  (pid 36528): gate de disco/runtime OK (build 27459479, `signOnState=6`), mas o
  smoke S1.4 falhou nos itens 2/4/5/6 (`controller ou pawn nulo/invalido`, sem
  pawns válidos — jogo sem bots/partida ativa no momento); o dry-run de 2 s no
  pacote instalado passou 250 ticks/0 falhas. A validação ao vivo de
  mira/triggerbot segue a da S2.3.
