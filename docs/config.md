# Configuração, presets e CLI — onz-core

Referência da versão `0.2.0` (config v5, build alvo `27459479`, `dwBuildNumber=14202`).
Este documento preserva o detalhamento técnico de CLI, regras de configuração,
humanizer, assistência e presets. Para a UI do hub e do painel, ver
[hub.md](hub.md) e [panel.md](panel.md); para o racional dos lotes v4/v5, ver
[checklist-melhorias.md](checklist-melhorias.md).

## CLI do core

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
        --pipe <nome>                 named pipe do painel (default \\.\pipe\onz-core)
        --preset <nome|arquivo>       usa config/presets/<nome>.json (casual, pro,
                                      streamer, rage) ou um caminho direto
        --seed <n>   --soak <segundos>    --json
        --stop-event <nome>           (--run/--dry-run) evento Win32 que encerra o
                                      loop com release de botões; usado pelo hub
```

## Precedência, times e mira

Precedência de leitura: `--config` > `ONZ_CONFIG` > `config/local.json`
(gitignored, criado pelo `--calibrate`) > `config/default.json` (versionado).
O `--calibrate` grava no override/`ONZ_CONFIG` ou em `config/local.json`.
`--preset <nome>` tem prioridade sobre essas fontes e resolve
`config/presets/<nome>.json` (diretório do executável, depois diretório atual)
ou aceita um caminho direto de arquivo.

- **Times:** o core lê `m_iTeamNum` do pawn local (`2=T`, `3=CT`; espectador/sem
  time não mira), só considera alvos em time de jogo e, com
  `aim.ignore_teammates=true` (default), **nunca mira/gruda em aliado**. O smoke
  `--verify` passo 6 mostra `lado`, `aliados` e `inimigos`.
- **Mira e visibilidade:** FOV 8° com histerese `1.35×` e margem de troca `0.75°`
  (modos `crosshair`, `distance`, `lowest_hp`), `tick_hz=125`, acumulador
  fracionário de mouse e guarda de foco (PID em primeiro plano; `SendInput`
  suprimido se o CS2 perder o foco). `aim.visible_only=true` exige
  `m_bSpottedByMask` do jogador local (alvo travado ganha `visibility_grace_ms=100`
  antes de cair; candidatos não vistos contam em `visibility_negados`);
  `aim.max_distance_m=0` (sem limite). O osso é sorteado por engajamento entre
  `head`/`neck`/`chest` (`BoneMixer`, pesos por classe de arma, trava de
  repetição, fallback em cadeia; `bone_mix=true`, `bone_mix_distance_bias=false`).
  O lead usa a velocidade real do alvo (`m_vecAbsVelocity`, EMA por entidade,
  `aim.lead_ms=20`; alvo parado não desloca).
- **Humanizer v5 (legit):** perfis por classe de arma (`ak`, `m4`, `awp`, `ssg`,
  `pistol`, `deagle`, `other`) com reação 160–225 ms (faixa 150–300 ms),
  **perfil de velocidade em sino** (min-jerk com aceleração e desaceleração;
  `ease` da arma só desloca o pico), jitter inicial + overshoot + arco lateral
  (`arc_pct=10`) aplicados como desvio multiplicado por `sin(pi*p)` (zero nas
  duas pontas), tremor senoidal de 4,5–8,5 Hz modulado pelo mesmo envelope em
  vez de ruído por tick, variação de duração (`duration_jitter_pct=12`), stop
  radius 0.08–0.13°, `miss_pct=0`, correção exponencial com `dt` real do QPC
  (`correction_tau_ms=35`, alpha máx. 0,35) e `lock_stop_only=true` (Locked sem
  micro-tracking). O objetivo é recalculado a cada tick (alvo em movimento não
  congela o endpoint) e `Correcting`/`Locked` somam feedforward do deslocamento
  do alvo ao ganho proporcional. O detector de override humano
  (`override_enabled=true`, `override_residual_deg=2.5` **acumulado** dentro de
  `override_window_ms=80`, `override_pause_ms=300`) ignora micro-ajustes e só
  pausa quando o deslocamento manual somado na janela passa do resíduo; o gate
  fica fechado durante `Reacting`. Timestamps do loop/humanizer/RCS/scope/
  triggerbot/lead usam `monotonic_ms()` (QueryPerformanceCounter), não
  `GetTickCount64` (granularidade medida de 15–16 ms neste PC).
  `aim.enabled=false` desliga de fato o movimento (modo triggerbot-only).
- **Teclas e panic (config v4):** `keys.aim` (default `xbutton2`, `hold`),
  `keys.triggerbot` (`xbutton1`, `hold`) e `keys.panic` (`end`); modos
  `hold`/`toggle`/`always` (`always` só para mira/triggerbot). O panic fecha os
  dois gates, solta botões e zera os toggles; depois de desarmar é preciso
  pressionar de novo. Nomes aceitos: botões laterais (`xbutton1/2`, `x1/x2`,
  `mouse4/5`), `mbutton`, `end/home/insert/delete/pgup/pgdn/pause/scroll/capslock/
  numlock/tab/space/enter/esc/backspace`, setas (`up/down` e
  `up_arrow`/`down_arrow`/`left_arrow`/`right_arrow` — normalizadas para
  `uparrow`/etc. antes de casar), `shift/ctrl/alt`(+l/r), `f1..f16`,
  letras, dígitos, `` ` ``/`~`; `lbutton`/`rbutton` são rejeitados.
- **RCS, scope e triggerbot (config v4):**
  - **RCS:** compensa `m_vecCsViewPunchAngle` por delta (`-Δpunch × strength`,
    `k=1.00`, passo máx. 15°), com cauda `tail_ms=400`, cpd escalado pelo zoom e
    armas por classe (`rcs.weapons.ak/m4=true` por default; AWP/SSG/pistol/deagle
    desligados). Stats registram eventos, sends, ticks ativos e graus compensados.
  - **Scope auto (AWP/SSG):** `scope.mode=auto|scope|noscope`, `zoom=1`,
    `toggle_cooldown_ms=300`, `hold_ms=50`, `release_ms=250`,
    `respect_manual=true` (`manual_override_ms=1500`); o `ScopeController` só
    clica quando o estado observado pede troca (`is_scoped ? zoom != desejado :
    desejado > 0 && zoom == 0`), espera mudança de `m_zoomLevel` (timeout 450 ms),
    solta o botão direito em perda de foco/saída e só inicia clique com alguma
    assistência armada (`assist_armed`). Em auto, mudança de zoom que não veio do
    controller é tratada como escolha manual e respeitada por
    `manual_override_ms`. No AWP/SSG, desfoçar de zoom=1 exige 2 cliques válidos
    (1→2→0). A mira em sniper é gateada por `ScopeStep.allowed`.
  - **Triggerbot:** `triggerbot.enabled=false` por default; exige tecla do
    triggerbot aberta (sem panic/override) e arma de fogo ativa (`denied_weapon`),
    valida `m_iIDEntIndex` resolvido para pawn inimigo vivo, distância
    (`max_distance_m=60`), hitchance por `m_fAccuracyPenalty` (`min_hitchance=0.70`,
    `accuracy_zero=0.25`) e `scope_allowed`; atraso 35 ms → botão esquerdo down →
    hold 25 ms → up, cooldown 120 ms. `defer_when_user_firing=true` não injeta
    clique enquanto o botão esquerdo físico está pressionado (`denied_user`).
    Release forçado em perda de foco, desligamento e saída.
- **Config v5:** `version: 4` adicionou `keys` e os campos de visibilidade/mix de
  ossos, override humano, scope manual e `defer_when_user_firing`; `version: 5`
  muda o sentido de `humanizer.override_residual_deg` (de resíduo por tick 0,25°
  para deslocamento acumulado na janela, default 2,5°, range 0,5–15°). Migração:
  `local.json` v1/v2/v3 herda os defaults v4/v5; `v4` eleva
  `override_residual_deg` para pelo menos 2,5° (preserva valores mais altos);
  `mouse`/calibração são preservados em todas. O hub lê `local.json` antigo,
  mescla sobre os defaults v5 e migra o residual em memória. `stats` schema 3
  inclui `assist` (RCS/scope/triggerbot), `weapon_ticks[7]`, `bone_ticks[3]`,
  contadores de tecla/foco/panic/override/visibilidade e
  `trigger_denied_{weapon,user}`. A validação de ranges do hub espelha o core.

## Presets (config v5)

| Preset | Público | FOV | Tick | Lead | Visível | Mix ossos | RCS | Scope | Triggerbot | Teclas |
|---|---|---:|---:|---:|---|---|---|---|---|---|
| `casual` | usuário comum | 9.0° | 125 Hz | 20 ms | sim | sim | k=1.0 | auto | off | xbutton2/xbutton1 hold, panic end |
| `pro` | competitivo | 5.0° | 160 Hz | 25 ms | sim | sim + viés dist. | k=1.0 | auto | on (delay 45, hold 25, cd 140, dist 45, hitchance 0.8) | xbutton2/xbutton1 hold, panic end |
| `streamer` | conteúdo sem vazar | 6.5° | 125 Hz | 18 ms | sim | sim | k=0.95 | auto | off | xbutton2/xbutton1 hold, panic end |
| `rage` | "xitar no talo" | 45.0° | 250 Hz | 60 ms | não | sim | k=2.0 | auto zoom 2 | on (delay 0, hold 5, cd 0, dist 500, hitchance 0) | aim/triggerbot `always`, panic end |

Uso: `onz-core --dry-run --preset pro --duration 3` ou `--run --preset casual`;
no hub, a aba **Configuração → Presets** carrega no formulário ou aplica direto
em `config/local.json` (backup `.bak`). Detalhes em
[checklist-melhorias.md](checklist-melhorias.md).

## Estatísticas de sessão

Cada sessão grava `stats/last-session.json` e `stats/session-<AAAAMMDD-HHMMSS>.json`:
engajamentos, reação, aquisição, erro final, trajetória, overshoot,
FOV, arma, sends/falhas/suprimidos e leituras. `onz-core --stats` formata o
resumo.
