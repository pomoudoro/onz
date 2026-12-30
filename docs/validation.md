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
