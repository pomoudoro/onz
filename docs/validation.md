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
