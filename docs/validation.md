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
[docs/hub.md](docs/hub.md).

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
- **Limites:** não houve release pública no repo privado, então o check do updater
  retornou a mensagem honesta `sem atualização acessível no canal de releases:
  Could not fetch a valid release JSON from the remote`; o fluxo real
  `latest.json → download verificado → Inno silencioso` não foi exercitado ponta a
  ponta (só as peças: assinatura, `latest.json`, instalador silencioso). Cliques
  no tray e input ao vivo via hub (CS2 focado) não foram exercitados nesta rodada.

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
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 passed (`onz_core_tests`): 7 grupos PASS — `keys` (inclui `up_arrow`/`down_arrow`/`left_arrow`/`right_arrow`), `config`, `humanizer`, `override`, `bones`, `target`, `scope` |
| `cargo test --release` com `ONZ_TEST_SIGNED_MANIFEST` | 8/8 passed (5 testes S2.3 + validação v4 com setas underscore, presets/migração, escrita atômica com backup) |
| `python tools\build_offsets.py --verify` | `VERIFY OK: 19 globais + 51 campos conferem` (`m_vecAbsVelocity` incluído: offset 1016, rva 0x3F8, size 12, Vector) |
| `onz-core --verify --soak 2` (repo, build 0.2.0) | gate disco/runtime ok; 7/7 PASS; `SMOKE OK`; runtime `Build 27459479` (`dwBuildNumber=14202`), `signOnState=6` |
| Dry-run CLI 2 s por preset (sem `SendInput`) | default/local, casual, pro, streamer e rage: exit 0, 0 falhas de leitura; rage com `visibilidade_negados=0`; 497 ticks no rage |
| `node --check hub\ui\app.js` + `npm run build` | exit 0; hub Tauri 2 release reconstruído com o novo frontend/backend |
| `tools/package_release.ps1 -SignUpdate` | build C++ + hub OK; stage 14 arquivos/15,1 MB com `config\presets\*.json`; `ONZ-Setup-0.2.0.exe` 5,3 MB (sha256 `0C430BF7…`) assinado; `dist\latest.json` com assinatura idêntica ao `.sig`; `dist\stage\onz-hub.exe` == `hub\src-tauri\target\release\onz-hub.exe` (sha256 `A56DB09B…`) |
| Instalação silenciosa em dir temp | exit 0; 15 arquivos com `config\presets\{casual,pro,streamer,rage}.json`; `onz-hub.exe` instalado com sha256 == stage; `onz-core.exe --version` → `onz-core 0.2.0`; `--verify --soak 1` → 7/7 PASS `SMOKE OK`; desinstalação silenciosa exit 0 removeu o diretório |
| Instalação silenciosa sobre `%LOCALAPPDATA%\Programs\ONZ` | exit 0; `config\local.json` e `stats\last-session.json` preservados (sha256 idênticos antes/depois); `config\presets\{casual,pro,streamer,rage}.json` presentes; hub instalado == stage (sha256); `local.json` continua v3 calibrado (`fov=8.0`), mesclado para v4 em memória pelo hub |
| Hub instalado (`%LOCALAPPDATA%\Programs\ONZ\onz-hub.exe`) | abriu em `Início` com os cards do v0.2 (01/02 recolhidos, 03 CS2 expandido, 04/05 recolhidos) — ver `docs/validation/hub-v0.2-installed.png` |
| QA visual da UI v0.2 (capturas arquivadas) | `hub-v0.2-inicio.png` (cards recolhidos + CS2 ativo + check de update offline `sem canal`), `hub-v0.2-teclas.png` (Teclas & panic, chips, Capturar, cards v4), `hub-v0.2-diag.png` (tiles + log) e `hub-v0.2-confirm.png` (modal de aplicar preset) |
| Captura de teclas (input sintético `mouse_event`/`keybd_event`/`SendKeys` com o hub em foco) | `xbutton2` manteve o campo e marcou dirty; `h` capturou no triggerbot (resumo/chip atualizados); `Esc` cancelou sem alterar; clique esquerdo em área neutra devolveu `reserved` com toast; **Restaurar padrão** voltou `xbutton1`; **Descartar mudanças** abriu o modal e restaurou o formulário |
| Cards do Início (QA ao vivo) | 01/02 recolhidos com pacote/build ok; 03 expandido com CS2 aberto; 04 recolhido (`parada · CS2 aberto, pronto para anexar`) e expandido/recolhido por clique no cabeçalho; 05 recolhido em `não checado` e depois do check offline em `sem canal` + `canal offline · offsets locais seguem valendo` |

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
- **Updater/tray:** mesmos limites da S2.3 (repositório privado sem release
  pública; clique no tray não automatizado).
