# ONZ - Plano completo por item - camada 2 interna (ASCII)

Data: 2026-12-31
Base main: 050dab7 (origin/main)
Branch camada 2: feat/internal-addons (aaed557 local, fora do remoto)
Build alvo: CS2 27459479 / dwBuildNumber 14202
Escopo: os 13 itens das tabelas "Vale a pena" (9) e "Talvez" (4).
Fora de escopo: itens de "Nao vale a pena" e qualquer mudanca no contrato B1
(read-only `0x1010` + `ReadProcessMemory` + `SendInput`).

Legenda de estado:
  [OK]      existe no repo/branch e esta validado
  [PARCIAL] existe em parte, desligado ou com limite conhecido
  [NOVO]    nao existe; precisa de RE + implementacao
  [GATE]    depende de outro item ou de decisao tecnica com timebox

---

## 1. Regras fixas

1. O mainline B1 nao muda. Build default (`ONZ_ENABLE_INTERNAL=OFF`) continua
   sem `onz-addons.exe`, sem `onz-addon.dll`, sem `offsets/internal`.
2. Todo item novo vive na branch `feat/internal-addons` (ou derivada dela) e
   e opt-in em 3 niveis: branch, flag de build (`x64-internal`) e runtime
   (feature default OFF, nunca auto-load).
3. O pacote da camada 2 e `ONZ-Setup-<ver>-addons.exe`
   (`tools\package_release.ps1 -IncludeAddons`). Ele nao entra no updater B1;
   `-SignUpdate` com `-IncludeAddons` e recusado.
4. O gate interno exige CS2 build 27459479 e `client.dll` com sha256/size do
   build atual (hash em `internal_offsets.json`). Build diferente = recusa
   explicita. Atualizacao do CS2 exige re-derivar patterns e hashes.
5. Feature nova nasce `implemented=false`, default OFF. So vira
   `implemented=true` depois de testes host-side + validacao ao vivo em DM
   com CS2 `-insecure` build 27459479.
6. Desligar uma feature para de escrever/hookar logica, mas os hooks ja
   preparados continuam instalados ate `unload`/`shutdown` (padrao atual do
   `apply_mask`). Limpeza de efeitos (glow, skin, estado) e feita na thread do
   jogo via flags dirty/`fn_update_pawn_fx`; `shutdown` remove todos os hooks,
   restaura estado e faz `FreeLibraryAndExitThread`.
7. Strings do painel/core sao auditadas pelo B1 (`tools\hardening_audit.py`).
   Rotulos e chaves da camada 2 ficam no DLL (`addon_state.cpp`), nao no
   painel. O `--layer2` audita `src/internal` e os binarios internos.
8. Config real de He preservada em qualquer build/instalacao:
   `%LOCALAPPDATA%\Programs\ONZ\config\local.json`,
   `config\overlay.json`, `config\hub.json` e `stats\last-session.json`.

---

## 2. Estado atual do repo

### 2.1 Branch e defasagem em relacao a main

```
main (050dab7)
  |
  |  bc67e6d correcoes CPD/ESP/waiting_match/atalhos/Ctrl+M
  |  050dab7 modo DM pratico + hot-apply + overlay.json
  |
merge-base 137bd84
  |
  +-- feat/internal-addons (aaed557)
        7e508e0 F0 infraestrutura da camada 2
        8af650a docs checklist visual
        36b664d F1 visuals internos
        5823b64 F2 mira interna
        aaed557 F3 aba ADDONS/hub/instalador variante
```

Pendencia obrigatoria antes de qualquer item: `main` ja tem os commits acima
(mais docs/updater) e `feat/internal-addons` nao. O Lote 0 (item 01) faz o
merge de `main` na branch e revalida tudo.

### 2.2 O que ja existe na branch

- Loader `onz-addons.exe` (gate de disco/runtime, `LoadLibraryW` remoto,
  `--load`/`--status`/`--eject`), DLL `onz-addon.dll` (CRT estatica, thread
  de controle, pipe multi-cliente `\\.\pipe\onz-addons`, `unload` limpo).
- Hook engine x64: patch de entrada de 14 bytes (`FF 25`), trampolim perto
  do alvo, relocacao RIP-relativa/CALL rel32, recusa branch no prologo,
  suspensao de threads durante patch.
- 6 hooks ativos possiveis (todos em `client.dll`):
  `fn_update_pawn_fx` 0xC63D10, `fn_get_fov` 0x88A8D0,
  `fn_override_view` 0xB97530, `fn_glow_set_type` 0xBAAE20,
  `fn_create_move` 0xB605B8, `fn_sync_cmd_view` 0xCE6C40.
- `offsets/internal/builds/27459479/internal_offsets.json`: 70 entradas
  verificadas, gate sha256/size so de `client.dll`.
- 10 features, 8 implementadas e validadas ao vivo:
  `no_flash`, `no_smoke` (overlay), `no_zoom`, `third_person`, `glow`,
  `aim_hidden`, `aim_correction`, `aim_manip`.
  `chams` e `skins`: `implemented=false`.
- Config `config/addons.json` v1 somente com booleanos por feature.
- Painel: aba ADDONS condicional (features dinamicas, hooks/hits, contadores,
  panic, unload). Hub: card de addons que so orquestra load/eject/status.

### 2.3 Limites tecnicos que afetam os planos

- Gate/offsets atuais so aceitam `module == "client.dll"`. Chams (e qualquer
  hook fora de `client.dll`) exige estender gate e pipeline para multiplos
  modulos.
- `config/addons.json` so guarda booleanos. Features com parametros
  (trigger interno, rage aim, chams, skins, viewmodel FOV, movimento) precisam
  da extensao de options descrita na secao 3.
- O painel faz poll do status do addon a cada ~200 ms (`PanelIpc`). Hitmarker
  visual rapido exige poll menor ou caminho proprio.
- O mainline B1 usa `m_bSpottedByMask` como visibilidade aproximada
  (`spotted_by_local`, bit = indice do controller local - 1). Radar writing
  spotted altera essa leitura no painel/core quando ativo; isso e efeito
  colateral esperado e precisa estar documentado.

---

## 3. Convencoes e infra compartilhada

### 3.1 Adicionar uma feature nova (checklist padrao)

1. `src/internal/addon_protocol.hpp`: novo `FeatureId` (bits 0..9 ocupados;
   proximo bit = 10), atualizar `feature_phase`.
2. `src/internal/addon_state.cpp`: linha em `kFeatures`
   `{FeatureId::X, "key", "Label", "F4", true/false}`; `implemented=false`
   ate validar ao vivo. `implemented_features_mask()` deriva da tabela.
3. `src/internal/addon_runtime.hpp/.cpp`:
   - campos de offset na struct `Offsets` e `require(...)` em
     `resolve_offsets`;
   - constantes de bit e mascara de grupo (`kPawnFxMask`, `kAimMask` ou novo
     `kCmdMask`);
   - `kImplementedMask` inclui o bit;
   - `apply_mask` prepara/ativa hooks necessarios;
   - `status_json` expoe contadores/estado novo;
   - `init`/`shutdown` resetam hooks e estado.
4. Logica pura em header novo `src/internal/addon_<nome>.hpp` (sem Windows/jogo)
   para testar host-side; runtime le/escreve memoria e chama a logica pura.
5. `tests/addon_tests.cpp`: novo grupo de teste; somar em `run_addon_tests`.
6. `src/panel/menu_addons.cpp`: so mexer se houver options novas, contador
   especifico ou rotulo; a lista de features e dinamica via status.
7. `docs/internal-addons.md`: registrar desenho, comandos, validacao e
   limites conhecidos.

### 3.2 Offsets internos (schema x pattern)

- Campo/global que ja existe em `offsets/builds/27459479/offsets.json`:
  adicionar entrada `kind: "schema"`, `ref: "<nome>"` em
  `offsets/internal/builds/27459479/internal_patterns.json`. O pipeline copia
  offset/type/size e marca `verified`.
- Constante de layout da build (ex.: `CViewSetup`, campos protobuf): entrada
  `kind: "const"` com `offset`, `size`, `type`, `xref` e justificativa de RE.
- Funcao para hook: `kind: "function"` com pattern unico; contrato do
  pipeline: exatamente 1 match em `client.dll`; 0 ou >1 falha explicito.
- Regenerar e conferir:
  `python tools\build_internal_offsets.py --build 27459479`
  `python tools\build_internal_offsets.py --build 27459479 --verify`
- `AddonRuntime::init` falha claro se uma entrada exigida faltar; nao ha
  fallback silencioso.

### 3.3 Extensao de options (proposta, so quando um item precisar)

Config atual:
```json
{"version":1,"features":{"no_flash":false,"glow":false}}
```

Extensao retrocompativel:
```json
{
  "version": 2,
  "features": {"trigger_internal": true},
  "options": {
    "trigger_internal": {"delay_ticks": 2, "hold_ticks": 1, "cooldown_ticks": 0},
    "chams": {"visible_color": [255, 64, 64, 255], "occluded_color": [160, 64, 255, 255]}
  }
}
```

- `AddonState` guarda defaults por feature; `version: 1` carrega com defaults
  e grava v2.
- Novo comando de pipe `set_options` `{feature, options}` com validacao e
  clamp; `set_features` continua igual; `status` devolve `options`.
- Painel desenha widgets basicos na aba ADDONS; strings neutras.
- Testes: roundtrip v2, carga de v1 legado, clamp/valor invalido, persistencia
  e restauracao apos reload.
- Implementar junto com o primeiro item que precisar (03/05/06/08/10/13).

### 3.4 Comandos padrao (worktree da branch)

```powershell
# criar worktree isolado (nao mexe na main nem no instalador padrao)
git worktree add ..\cs2-addons feat/internal-addons
cd ..\cs2-addons

. .\tools\devshell.ps1

# B1 intacto
cmake --preset x64-release
cmake --build --preset x64-release
build\x64-release\bin\onz_tests.exe
cargo test --manifest-path hub\src-tauri\Cargo.toml

# camada 2
cmake --preset x64-internal
cmake --build --preset x64-internal
build\x64-internal\bin\onz_tests.exe

# offsets, auditoria, empacotamento
python tools\build_internal_offsets.py --build 27459479 --verify
python tools\hardening_audit.py --static-only
python tools\hardening_audit.py --static-only --layer2
.\tools\package_release.ps1 -IncludeAddons
```

Validacao ao vivo sempre em sessao dedicada (CS2 build 27459479,
`-insecure`, DM com bots), com a config de He preservada.

### 3.5 Template de validacao ao vivo por item

1. Baseline OFF: contador da feature em 0, comportamento normal.
2. ON: efeito observavel + contador/hits crescendo no status/aba ADDONS.
3. OFF: escrita para, efeito cessa, sem crash; ON/OFF 5x.
4. Interacao com `aim_hidden`/`aim_correction`/ESP/radar quando aplicavel.
5. Panic (todas OFF + persistido) e unload limpo (`onz-addon.dll` some dos
   modulos do CS2, CS2 vivo).
6. `--load` recoloca online; painel reconecta; jogo responsivo.

---

## 4. Resumo dos itens

| ID | Item | Origem | Lote | Estimativa | Depende de |
|---|---|---|---|---|---|
| 01 | Ativar camada 2 pronta | Vale | 0 | 0 h codigo + 1-2 h pacote/instalacao/teste | nada |
| 02 | Radar / spotted | Vale | 1 | 2-4 h | 01 |
| 03 | No recoil interno | Vale | 1 | 3-6 h | 01 |
| 04 | No spread real | Vale | 2A | 8-16 h (1-2 dias) | 01 |
| 05 | Triggerbot interno | Vale | 1 | 4-8 h | 01 |
| 06 | Bhop / auto-jump | Vale | 1 | 2-4 h | 01 |
| 07 | Chams | Vale | 2B | 16-32 h (2-4 dias) | 01 + gate multi-modulo |
| 08 | Rage aim + raycast/penetracao | Vale | 2A | 16-32 h (2-4 dias) | 01, 04, 05 |
| 09 | Hitmarker / damage log | Vale | opcional | 4-8 h | 01 |
| 10 | Skins / facas / luvas / agents | Talvez | timebox | 4-12 h (timebox 8 h) | 01 |
| 11 | Auto-strafe / edge-jump / fast-stop | Talvez | timebox | 4-8 h cada | 01 (+ trace em edge) |
| 12 | Stickers / name tag / StatTrak | Talvez | timebox | 4-12 h + skins | 01, 10 |
| 13 | Viewmodel FOV / modelos / wireframe | Talvez | timebox | 8-24 h | 01 (+ 07 para modelos) |

### Lotes recomendados

- Lote 0 (1-2 h): item 01.
- Lote 1 (1,5-2 dias): itens 02, 03, 05, 06.
- Lote 2A (2-4 dias): item 04 + 08 (combate; RE compartilhado de spread/trace).
- Lote 2B (2-4 dias): item 07 (visual).
- Opcional: item 09 (4-8 h).
- Total do que vale a pena: ~5-8 dias de bancada, sem imprevistos de RE.
- Talvez: 10, 11, 12, 13 com timebox curto; parquear se o gate falhar.

---

## 5. Planos por item

---

## 01. Ativar a camada 2 pronta

| Campo | Valor |
|---|---|
| ID | L2-01 |
| Origem | Vale a pena |
| Lote | 0 |
| Estimativa | 0 h de codigo + 1-2 h empacotar/instalar/testar |
| Branch alvo | feat/internal-addons |
| Depende de | nada |

### Estado atual

- [OK] Branch `feat/internal-addons` com F0-F3 (aaed557), 8/10 features
  validadas ao vivo no build 27459479, loader/DLL/hub/instalador variante.
- [GATE] Branch baseada em 137bd84, sem os commits recentes da main
  (bc67e6d, 050dab7, docs/updater). O fluxo DM novo (`overlay.json`,
  hot-apply, toggle mestre DM) nao existe nela ainda.
- [PARCIAL] `dist\ONZ-Setup-0.2.0-addons.exe` ainda nao existe com a base
  atualizada; `dist\ONZ-Setup-0.2.0.exe` e `dist\stage` atuais sao B1 puro.

### Objetivo

Ter a variante de addons instalada e testada em cima do mainline atual, sem
escrever feature nova.

### Passos

1. Sincronizar a branch:
   - `git worktree add ..\cs2-addons feat/internal-addons`
   - dentro do worktree: `git merge main`
   - resolver conflitos preservando o comportamento B1 novo (modo DM, hot-apply,
     `overlay.json`, correcoes de CPD/ESP/waiting_match/Ctrl+M) e a camada 2
     (aba ADDONS, hub card, instalador variante).
2. Validar a branch mesclada:
   - build `x64-release` e `x64-internal`; `onz_tests` nos dois presets;
   - `cargo test` do hub; `node --check hub\ui\app.js`;
   - `build_internal_offsets.py --verify`;
   - `hardening_audit.py --static-only` (B1 clean) e `--layer2`.
3. Empacotar:
   - `.\tools\package_release.ps1 -IncludeAddons`
   - conferir stage: `bin\onz-addons.exe`, `bin\onz-addon.dll`,
     `offsets\internal\builds\27459479\*.json`, `config\default.json`,
     `bin\onz-core.exe`, `bin\onz-panel.exe`, `onz-hub.exe`;
   - conferir `dist\ONZ-Setup-0.2.0-addons.exe` gerado.
   - Se necessario, rodar de novo o pacote padrao sem `-IncludeAddons` para
     deixar `dist\stage` B1 puro (a variante sobrescreve `dist\stage`).
4. Instalar a variante em silencio:
   - `dist\ONZ-Setup-0.2.0-addons.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-`
   - conferir hashes instalados == stage para core/panel/hub/loader/DLL;
   - conferir `local.json`, `overlay.json`, `stats\last-session.json`
     preservados; `config\hub.json` existente mantido.
5. Validar ao vivo:
   - abrir Hub, conferir card "Addons internos (experimental)" e switch
     default OFF;
   - ligar switch, abrir CS2 em DM, "Carregar no CS2", abrir painel e aba
     ADDONS;
   - conferir 10 features, 8 implementadas, `chams`/`skins` desabilitadas,
     gate/hooks/offsets/uptime;
   - testar cada uma das 8 com o modo DM (aim + ESP nos dois lados):
     `no_flash`, `no_smoke`, `no_zoom`, `third_person`, `glow`,
     `aim_hidden`, `aim_correction`, `aim_manip`;
   - panic pela UI; unload limpo; conferir que `onz-addon.dll` nao esta nos
     modulos do CS2 e o jogo continua vivo;
   - `--load` recoloca online; painel reconecta.
6. Registrar validacao em `docs/internal-addons.md` e atualizar
   `docs/hub.md`/`docs/panel.md` se o merge mudou algo de UI.

### Arquivos

- Merge em `src/panel/*`, `src/core/*`, `hub/src-tauri/src/lib.rs`,
  `hub/ui/*`, `docs/*`, `README.md`, `tools/package_release.ps1`,
  `installer/onz.iss`, `CMakeLists.txt`.

### Aceite

- `main` intacta; branch `feat/internal-addons` com merge commit e arvore
  limpa.
- Builds x64-release e x64-internal OK; testes PASS; auditorias clean.
- Variante instalada e 8 features testadas ao vivo; unload remove a DLL e
  CS2 permanece vivo; config de He preservada.

### Riscos e rollback

- Conflito de merge em painel/hub: resolver mantendo as duas funcionalidades;
  se o merge ficar arriscado, parar e revisar antes de buildar.
- Rollback: reinstalar `dist\ONZ-Setup-0.2.0.exe` (B1 puro); o
  `[InstallDelete]` do instalador padrao remove loader/DLL/offsets internos
  de uma variante anterior. Configs preservadas.

---

## 02. Radar / spotted

| Campo | Valor |
|---|---|
| ID | L2-02 |
| Origem | Vale a pena |
| Lote | 1 |
| Estimativa | 2-4 h |
| Branch alvo | feat/internal-addons |
| Depende de | 01 |

### Estado atual

- [OK] Mainline le `m_entitySpottedState` (`pawn+0x1EB8`), `m_bSpotted`
  (`+0x8`) e `m_bSpottedByMask` (`+0xC`, `uint32[2]`), e usa
  `spotted_by_local` (bit = indice do controller local - 1) no ESP e em
  `aim.visible_only`.
- [NOVO] Nenhuma feature de camada 2 escreve spotted/radar.
- [OK] Offsets disponiveis no `offsets.json` do mainline para `schema_ref`:
  `C_CSPlayerPawn.m_entitySpottedState` 0x1EB8,
  `EntitySpottedState_t.m_bSpotted` 0x8 (size 1),
  `EntitySpottedState_t.m_bSpottedByMask` 0xC (size 8, `uint32[2]`).
- [GATE] Efeito colateral conhecido: ao escrever o mask local, o ESP do painel
  e `aim.visible_only` passam a enxergar esses inimigos como "visiveis".

### Objetivo

Feature `radar` (sem hook novo): marcar inimigos vivos como spotted para o
jogador local, aparecendo no radar, via escrita de estado no hook
`fn_update_pawn_fx` ja existente.

### Desenho

```
CreateMove / update_pawn_fx (thread do jogo, pawn local)
  |
  +-- radar ON e local vivo (team 2|3, health>0, life_state==0)
        |
        +-- achar slot do controller local (1..64 comparando ponteiro)
        +-- para cada controller 1..64:
        |     resolver pawn via m_hPlayerPawn & 0x7FFF
        |     pular local/aliado/morto/dormant
        |     write u8  pawn+spottedState+0x8   = 1
        |     write u64 pawn+spottedState+0xC   |= (1ull << local_slot)
        |
        +-- counters: radar_writes, radar_targets
```

- Offsets internos novos (schema_ref): `C_CSPlayerPawn.m_entitySpottedState`,
  `EntitySpottedState_t.m_bSpotted`, `EntitySpottedState_t.m_bSpottedByMask`.
- Protocolo/estado: `FeatureId::Radar` (bit 10), key `radar`, label
  "Radar reveal (spotted)", fase F4, `implemented=false` ate validar.
- Runtime: bit `kBitRadar` incluido em `kPawnFxMask` (hook
  `fn_update_pawn_fx` ja e preparado para esse grupo); `Offsets` ganha
  `spotted_state`, `spotted`, `spotted_mask`; `handle_update_pawn_fx` executa
  o bloco acima so quando `pawn == local` e local vivo; sem alocacao.
- Logica pura nova `src/internal/addon_radar.hpp`:
  `radar_mask_with_slot(uint64_t old_mask, int slot)` (slot 0..63) e
  `radar_slot_for_controller`/validacao; testes host-side.
- Status: `radar: {writes, targets}`; contador na aba ADDONS (opcional).

### Passos

1. Adicionar as 3 entradas schema em `internal_patterns.json`; regenerar
   `internal_offsets.json` e verificar.
2. Protocolo/estado/runtime: enum, `kFeatures`, bit/mask, offsets, handler,
   `status_json`, `init`/`shutdown` sem estado persistente.
3. Helper puro + testes:
   - preserva bits antigos;
   - seta bit 0, 31, 32, 63;
   - rejeita slot fora de 0..63.
4. Build `x64-internal` + `onz_tests`; audit `--layer2`.
5. Validacao ao vivo em DM:
   - OFF: inimigos sem escrita, radar normal, contador 0;
   - ON: inimigos vivos aparecem no radar; `radar_writes` cresce; verificar
     que aliados/mortos nao sao escritos;
   - documentar que ESP/visible_only passam a tratar esses inimigos como
     visiveis enquanto radar ON;
   - ON/OFF 5x, panic, unload limpo, CS2 vivo.
6. Marcar `implemented=true`, atualizar `docs/internal-addons.md`.

### Arquivos

- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado
  `internal_offsets.json`)
- `src/internal/addon_protocol.hpp`
- `src/internal/addon_state.cpp`
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `src/internal/addon_radar.hpp` (novo)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Em DM, radar mostra inimigos vivos com a feature ON; OFF restaura o
  comportamento normal (campos voltam a ser atualizados pelo jogo).
- Nenhum crash em 5 ciclos ON/OFF, panic e unload; B1 audit clean.

### Riscos e rollback

- Escrita de spotted pode ser sobrescrita pelo jogo a cada tick; por isso a
  escrita roda em `fn_update_pawn_fx` (mesmo tick) sem throttle.
- Nao escrever quando local morto/congelado; se o radar piscar, medir a
  frequencia do hook e considerar escrever tambem em `fn_create_move`.
- Rollback: toggle off; panic; unload. Nenhum hook novo e instalado.

### Tempo detalhado

- 0,5 h offsets + plumbing; 1 h runtime/helper; 0,5-1 h testes; 1-1,5 h
  validacao ao vivo. Total 2-4 h.

---

## 03. No recoil interno

| Campo | Valor |
|---|---|
| ID | L2-03 |
| Origem | Vale a pena |
| Lote | 1 |
| Estimativa | 3-6 h |
| Branch alvo | feat/internal-addons |
| Depende de | 01 |

### Estado atual

- [OK] B1 tem RCS externo via `SendInput` que compensa
  `m_vecCsViewPunchAngle` por delta (nao e por tick).
- [OK] Camada 2 tem hook `fn_create_move` e `aim_correction`, que subtrai o
  punch do `usercmd` (`aim_compensate_punch`) quando a feature esta ligada.
- [NOVO] Nao existe feature dedicada de no-recoil.
- [OK] Offsets ja presentes no interno: `CPlayer_CameraServices` (0x1328),
  `CPlayer_CameraServices.m_vecCsViewPunchAngle` (0x48),
  `C_CSPlayerPawn.m_pAimPunchServices` (0x1598).
- [GATE] Confirmar ao vivo se basta compensar o angulo do `usercmd` ou se a
  camera ainda chuta visualmente; campos de tick do punch
  (`m_nCsViewPunchAngleTick` +0x54, `m_flCsViewPunchAngleTickRatio` +0x58) e
  `C_CSPlayerPawn.m_iShotsFired` (+0x1EE8) existem no `offsets.json` do
  mainline e podem ser adicionados como schema_ref se necessario.

### Objetivo

Feature `no_recoil`: compensar o view punch de forma deterministica em todo
tick no `usercmd`, sem mover o mouse/camera real, sem duplicar com
`aim_correction` e sem conflitar com o RCS externo do B1.

### Desenho

```
CreateMove (fn_create_move detour)
  |
  +-- kCmdMask = kAimMask | kBitNoRecoil  (hooks create_move + sync_cmd_view)
  |
  +-- le cmd atual (base_pb->viewangles), buttons, punch da camera
  |
  +-- evaluate_aim estendido:
  |     next = current
  |     if (aim_correction || no_recoil) next -= punch   (UMA vez)
  |     if (aim_manip) next.yaw += offset
  |     if (aim_hidden && attack && alvo) next = angulo do alvo (precedencia)
  |
  +-- se write_angles: grava base_pb, hasBits, restaura CSGOInput+0x688
  |   e atualiza input_history (mesmo caminho F2)
  |
  +-- contadores: recoil_writes, aim_writes
```

- Regra anti-duplicacao: `aim_correction` e `no_recoil` compartilham a mesma
  etapa de subtracao; com as duas ligadas, subtrai uma vez so. Teste puro
  obrigatorio para essa matriz (`none`, `correction`, `no_recoil`, `ambas`).
- Mascara: hoje `handle_create_move` retorna cedo se `(mask & kAimMask)==0`.
  Introduzir `kCmdMask = kAimMask | kBitNoRecoil` para hooks e para o gate do
  handler; manter `kAimMask` para a selecao de alvo do silent aim.
- Opcional (so se o teste ao vivo mostrar camera chutando): zerar
  `m_vecCsViewPunchAngle` (12 bytes) e campos de tick no pawn local durante
  CreateMove; validar antes que isso nao altera o dano/disparo. Se nao for
  necessario, nao escrever nesses campos.
- Protocolo/estado: `FeatureId::NoRecoil` (bit 11), key `no_recoil`, label
  "Sem recuo (cmd)", fase F4, `implemented=false` ate validar.
- Status: `recoil: {writes, last_punch}`.

### Passos

1. Estender `addon_aim.hpp`/`evaluate_aim` com `no_recoil` e a regra de
   subtracao unica; testes host-side da matriz de precedencia e sanitizacao.
2. Runtime: bit/mascara `kCmdMask`, leitura de punch tambem quando so
   `no_recoil` esta ON, contador, `status_json`.
3. Build/testes/audit.
4. Validacao ao vivo em DM:
   - OFF: recoil normal;
   - ON: rajada de AK/M4 (5-10 tiros) em parede/bot; agrupamento sobe e a
     camera nao e arrastada; comparar `last_punch`;
   - com `aim_correction` ON junto: mesmo resultado, sem compensar duas vezes;
   - com `aim_hidden` ON: silenciosa continua matando e nao pisca camera;
   - com RCS externo do B1 ON: testar e documentar conflito (os dois escrevem
     mira); recomendacao: usar so um;
   - ON/OFF 5x, panic, unload limpo, CS2 vivo.
5. Marcar `implemented=true`; documentar limite/uso junto com RCS B1.

### Arquivos

- `src/internal/addon_aim.hpp`
- `src/internal/addon_protocol.hpp`
- `src/internal/addon_state.cpp`
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Compensacao por tick funciona em rajada; camera/input real preservados;
  `aim_correction + no_recoil` subtrai uma vez; nenhum crash; B1 intacto.

### Riscos e rollback

- Duplicacao com `aim_correction` ou RCS externo: mitigada por teste puro e
  documentacao; toggle off volta ao normal sem desinstalar nada.
- Se o servidor rejeitar/ajustar angulos compensados em algum modo, validar
  apenas em DM `-insecure` e registrar o limite; nao afirmar eficacia online
  sem teste.

### Tempo detalhado

- 1 h logica pura/testes; 1 h runtime; 1-2 h validacao ao vivo; 0-2 h
  contingencia se precisar zerar punch visual. Total 3-6 h.

---

## 04. No spread real

| Campo | Valor |
|---|---|
| ID | L2-04 |
| Origem | Vale a pena |
| Lote | 2A (combate) |
| Estimativa | 8-16 h (1-2 dias) |
| Branch alvo | feat/internal-addons |
| Depende de | 01 |

### Estado atual

- [NOVO] Nao existe feature de no-spread na camada 2.
- [OK] O mainline le `m_fAccuracyPenalty`, `m_iRecoilIndex`,
  `m_flRecoilIndex`, `m_weaponMode` para HUD/triggerbot/hitchance.
- [OK] Campos no `offsets.json` do mainline prontos para `schema_ref`:
  `C_CSWeaponBase.m_fAccuracyPenalty` 0x1A58,
  `C_CSWeaponBase.m_iRecoilIndex` 0x1A64,
  `C_CSWeaponBase.m_flRecoilIndex` 0x1A68,
  `C_CSWeaponBase.m_weaponMode` 0x1A40,
  `C_CSPlayerPawn.m_flVelocityModifier` 0x1EF0.
- [OK] Resolucao de arma ativa ja mapeada no interno:
  `m_pWeaponServices` 0x12F0, `m_hActiveWeapon` 0x60, `m_AttributeManager`
  0x1290, `m_Item` 0x50, `m_iItemDefinitionIndex` 0x1BA.
- [NOVO] Nao ha pattern/funcao de spread ou inaccuracy no
  `internal_patterns.json`; o hook `fn_create_move` ja existe.
- [GATE] "No spread real" depende de RE da funcao de spread/inaccuracy. Zerar
  `m_fAccuracyPenalty` sozinho e parcial (nao cobre spread de movimento/arma).

### Objetivo

Feature `no_spread`: eliminar a dispersao real dos tiros do jogador local,
com hook na funcao de spread/inaccuracy (preferencial) + escrita de campos de
accuracy/recoil, default OFF, com validacao visual do agrupamento.

### Desenho (fases com gate)

```
Fase A - offsets e arma (1 h)
  schema_ref: accuracy penalty, recoil index int/float, weaponMode,
              velocityModifier
  helper runtime: active_weapon(local) via weapon_services -> handle -> ent

Fase B - RE no client.dll 27459479 (2-5 h, timebox 5 h)
  xrefs para m_fAccuracyPenalty (0x1A58) / m_flRecoilIndex (0x1A68)
  identificar getter(s) de inaccuracy/spread usados no disparo local
  verificar prologo hookavel (14 bytes, sem branch) e pattern unico
  adicionar kind=function em internal_patterns; build_internal_offsets --verify
  GATE: sem pattern unico/estavel -> registrar e decidir por fallback parcial

Fase C - runtime (3-8 h)
  feature no_spread (bit 12, F4, implemented=false)
  hook_spread(s): detour retorna 0.0f quando alvo e o pawn/arma local
  escrita de campos no tick: accuracy=0, recoil index=0 (conforme teste)
  cleanup/shutdown; counters spread_hits/spread_field_writes

Fase D - testes e ao vivo (2 h)
```

- Precedencia/ordem no CreateMove: o hook de spread e chamado pelo engine
  fora do nosso detour de CreateMove; o detour so age quando o contexto for o
  jogador local (comparar `this`/pawn/arma com o pawn local, sem alocacao).
- Fallback parcial (se a Fase B falhar): feature limitada a zerar
  `m_fAccuracyPenalty` e `m_flRecoilIndex` no pawn/arma local em
  `handle_create_move` e/ou `fn_update_pawn_fx`; rotular no doc como parcial
  (nao chama de "real"). Nao marcar `implemented=true` como completo sem o
  hook de spread.
- Config: bool `no_spread` (sem options na primeira versao; opcional
  intensidade 0..1 se necessario).

### Passos

1. Fase A: entradas schema + helper de arma ativa; testes de offsets.
2. Fase B: RE com REA/IDA; documentar RVAs, xrefs e assinaturas; adicionar
   pattern(s) e gerar offsets; testar `--verify`.
3. Fase C: enum/estado/runtime/detour(s); hook preparado em `apply_mask`;
   contador; `status_json`; `shutdown` remove hooks.
4. Testes puros: validacao de retorno zero/normal, helper de alvo local.
5. Validacao ao vivo em DM:
   - OFF: padrao de 10 tiros na parede mostra dispersao normal;
   - ON parado e em movimento: agrupamento vira ponto/padrao deterministico;
     `m_fAccuracyPenalty` fica 0;
   - testar AK, M4, AWP, pistola; rajada + troca de arma + recarga;
   - interacao com `trigger_internal`/`aim_hidden` quando existirem;
   - ON/OFF 5x, panic, unload limpo, CS2 vivo.
6. Decidir `implemented`: true para hook de spread validado; fallback parcial
   fica documentado (implemented=false ou flag separada, sem enganar).

### Arquivos

- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado)
- `src/internal/addon_protocol.hpp`
- `src/internal/addon_state.cpp`
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp` (novos offsets,
  hooks, helper de arma ativa)
- `src/internal/addon_spread.hpp` (novo, logica pura)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Hook de spread retorna 0 para o jogador local sem afetar bots/outros
  pawns; agrupamento reduzido visivelmente; contador de hits cresce;
  troca de arma/recarga sem crash; unload restaura bytes originais.

### Riscos e rollback

- Funcao de spread com prologo nao hookavel ou pattern multiplo: gate falha
  explicito; nao forcar patch. Timebox de RE: 5 h.
- Hook em funcao quente: manter detour minimo (comparacoes + retorno), sem
  lock/alocacao; usar atomicos apenas para contadores.
- Rollback: toggle off; panic; unload. Remover entrada de hook se o pattern
  mudar de build.

### Tempo detalhado

- 1 h Fase A; 2-5 h RE; 3-8 h runtime/hook; 2 h testes/ao vivo. Total
  8-16 h. RE compartilhado com o item 08 (trace no caminho de disparo).

---

## 05. Triggerbot interno

| Campo | Valor |
|---|---|
| ID | L2-05 |
| Origem | Vale a pena |
| Lote | 1 |
| Estimativa | 4-8 h |
| Branch alvo | feat/internal-addons |
| Depende de | 01 (+ options schema 3.3) |

### Estado atual

- [OK] B1 tem triggerbot externo via `SendInput`: usa `m_iIDEntIndex`, resolve
  entidade, valida inimigo vivo/distancia, hitchance aproximado por
  `m_fAccuracyPenalty`, delay/hold/cooldown e `defer_when_user_firing`.
- [OK] Camada 2 le `m_nButtons` (0x60) e `m_nCommandNumber` (0x8) no
  `handle_create_move`; `kInAttackMask = 1 << 0`; hook CreateMove existe.
- [NOVO] Nao existe trigger interno.
- [OK] Offsets para adicionar via schema_ref: `C_CSPlayerPawn.m_iIDEntIndex`
  0x370C, `C_CSWeaponBase.m_fAccuracyPenalty` 0x1A58; arma/item def ja
  mapeados (`m_pWeaponServices`, `m_hActiveWeapon`, `m_AttributeManager`,
  `m_Item`, `m_iItemDefinitionIndex`).
- [GATE] `config/addons.json` atual so tem booleanos; parametros exigem a
  extensao de options (secao 3.3).

### Objetivo

Feature `trigger_internal`: disparar no mesmo tick via `usercmd`
(`IN_ATTACK`), sem `SendInput`, com maquina de estados testavel
(delay/hold/cooldown/hitchance/distancia/arma de fogo) e integracao com
`aim_hidden`.

### Desenho

```
CreateMove
  |
  +-- trigger_internal ON e local vivo
  |
  +-- le local.m_iIDEntIndex (raw handle) -> idx = raw & 0x7FFF
  +-- resolve pawn em entity_from_index(idx); valida inimigo vivo/team
  +-- arma ativa: def_index -> weapon_def_is_firearm (lista do B1)
  +-- distancia (olhos/origem), accuracy_penalty da arma ativa
  +-- le buttons atuais (IN_ATTACK do usuario?) e command_number
  |
  +-- addon_trigger (puro): decide press_attack / denied_*
  |     delay_ticks, hold_ticks, cooldown_ticks, min_hitchance, max_distance
  |     defer_when_user_firing
  |
  +-- se press: m_nButtons |= IN_ATTACK
  +-- se trigger vai atirar: aim_hidden enxerga attack=true no mesmo tick
  +-- counters: trigger_fires, trigger_on_target, trigger_denied_*
```

- Options novas (`options.trigger_internal`, defaults iniciais):
  `delay_ticks=2` (0..100), `hold_ticks=1` (1..20),
  `cooldown_ticks=0` (0..200), `min_hitchance=0.0` (0..1),
  `max_distance_m=0` (0=ilimitado, 0..500),
  `accuracy_zero=0.05` (0.001..1.0), `defer_when_user_firing=true`.
- Ordem no handler: decidir trigger antes de avaliar `aim_hidden` para que o
  disparo do trigger seja o `attack` visto pelo silent aim; depois gravar
  botoes e angulos. Se o usuario ja segura IN_ATTACK, nao reescrever botao
  (evita segurar/duplicar).
- Reuso de logica B1: copiar/reimplementar `weapon_def_is_firearm` como helper
  puro no header interno (nao linkar codigo do core externo na DLL sem
  necessidade); hitchance igual ao B1:
  `clamp(1 - accuracy_penalty/accuracy_zero, 0, 1)`.
- Interacao: desligar triggerbot externo do B1 quando usar o interno (os dois
  juntos disparam em duplicidade). `trigger_internal` nao depende de
  `no_spread`; quando `no_spread` existir, hitchance pode usar os valores
  reais.

### Passos

1. Implementar extensao de options 3.3 no estado/pipe/painel/testes.
2. Adicionar offsets schema (`m_iIDEntIndex`, `m_fAccuracyPenalty`; se faltar
   algum campo de arma, adicionar tambem).
3. Criar `addon_trigger.hpp` puro com maquina de estados e testes:
   - sem alvo / aliado / morto / nao-arma -> nao atira;
   - delay conta ticks e reseta se alvo muda;
   - hold segura por N ticks e solta;
   - cooldown bloqueia;
   - hitchance e distancia;
   - usuario ja atirando e `defer_when_user_firing`.
4. Runtime: feature bit 13, hook CreateMove (grupo `kCmdMask` inclui
   trigger; `sync_cmd_view` nao e necessario so para trigger, mas o grupo
   pode reutilizar se aim estiver junto), leitura/resolucao, escrita de
   buttons, contadores e options no status.
5. Build/testes/audit.
6. Validacao ao vivo em DM:
   - OFF: nenhum disparo sem mouse;
   - ON: mira no inimigo (sem clique esquerdo), tiro sai no tick e acerta;
     contadores crescem; delay/hold/cooldown alteram comportamento;
   - com `aim_hidden` ON: camera parada, tiro sai e acerta;
   - com B1 triggerbot desligado (documentar conflito);
   - ON/OFF 5x, panic, unload limpo, CS2 vivo.
7. Marcar `implemented=true`; documentar opcoes/limites.

### Arquivos

- `src/internal/addon_protocol.hpp`, `addon_state.cpp` (+ options v2)
- `src/internal/addon_handler.cpp` (`set_options`)
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `src/internal/addon_trigger.hpp` (novo)
- `src/panel/menu_addons.cpp` (options)
- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Disparo so em inimigo vivo com arma de fogo valida, dentro dos gates e
  opcoes; botao IN_ATTACK setado no cmd sem `SendInput`; contadores coerentes;
  sem crash; unload limpo.

### Riscos e rollback

- Tickrate/atraso: usar `m_nCommandNumber`/seq como base de ticks, nao
  milissegundos; documentar que delay em ticks difere do delay_ms do B1.
- Conflito com B1 triggerbot e com `aim_hidden`: ordem definida acima;
  matriz de teste cobre.
- Se o servidor ignorar botao sintetico no cmd em algum modo, registrar como
  limite da validacao ao vivo (DM `-insecure`).
- Rollback: toggle off; panic; unload.

### Tempo detalhado

- 1-2 h options; 0,5 h offsets; 2-3 h logica+runtime; 1-2 h testes e ao vivo.
  Total 4-8 h.

---

## 06. Bhop / auto-jump

| Campo | Valor |
|---|---|
| ID | L2-06 |
| Origem | Vale a pena |
| Lote | 1 |
| Estimativa | 2-4 h |
| Branch alvo | feat/internal-addons |
| Depende de | 01 |

### Estado atual

- [NOVO] Nenhuma feature de movimento na camada 2.
- [OK] `CUserCmd.m_nButtons` 0x60 (uint64) e `m_nCommandNumber` 0x8 existem
  no interno; `handle_create_move` ja le esses campos; `kInAttackMask = 1`.
- [NOVO] `IN_JUMP` (bit 1 = `1ull << 1`) ainda nao esta definido no runtime;
  nao ha campos de movimento (`forwardmove`/`sidemove`) mapeados.

### Objetivo

Feature `bhop`: manter `IN_JUMP` pressionado no `usercmd` enquanto ativa,
permitindo salto automatico ao encostar no chao (auto-jump/bhop basico), sem
`SendInput`.

### Desenho

```
CreateMove
  |
  +-- bhop ON e local vivo (team 2|3, health>0, life_state==0)
  |
  +-- buttons = read(cmd + m_nButtons)
  +-- buttons |= (1ull << 1)   // IN_JUMP
  +-- write(cmd + m_nButtons, buttons)
  +-- counter bhop_writes
```

- Logica pura `src/internal/addon_movement.hpp`:
  `bhop_buttons(uint64_t current, bool enabled, bool local_alive)` ->
  devolve `current | IN_JUMP` ou `current`; teste preserva outros bits
  (IN_ATTACK, IN_DUCK etc.) e nao escreve quando local morto.
- Feature `FeatureId::Bhop` (bit 14), key `bhop`, label "Bhop / auto-jump",
  fase F4, `implemented=false` ate validar. Incluir bit no grupo
  `kCmdMask`/hook CreateMove (nao precisa de `sync_cmd_view` para bhop;
  criar `kMoveMask` ou reutilizar `kCmdMask`).
- Sem options na v1; se necessario depois, opcao `only_when_moving` booleana.

### Passos

1. Protocolo/estado/runtime + helper puro + testes.
2. Build/testes/audit.
3. Validacao ao vivo em DM:
   - OFF: pulo manual normal;
   - ON: correr e saltar em area aberta; o personagem repete saltos ao
     pousar; contador cresce; `IN_ATTACK`/outros botoes preservados;
   - ON/OFF 5x, panic, unload, CS2 vivo.
4. Se o pulo so registrar no primeiro tick (botao lido so no prototipo),
   investigar por ate 2 h os campos de botao/subtick do
   `CBaseUserCmdPB`/`input_history`; se nao houver caminho simples, registrar
   limite e manter `implemented=false`.
5. Marcar `implemented=true` se o salto repetido funcionar; documentar.

### Arquivos

- `src/internal/addon_protocol.hpp`
- `src/internal/addon_state.cpp`
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `src/internal/addon_movement.hpp` (novo)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Com ON, saltos repetidos ao pousar em DM; OFF restaura controle normal;
  botoes de ataque nao sao alterados; sem crash.

### Riscos e rollback

- Se o cliente CS2 exigir subtick move/button em `input_history` para jumps
  sucessivos, o custo sobe; timebox de 2 h para investigar.
- Rollback: toggle off; panic; unload.

### Tempo detalhado

- 0,5 h plumbing; 0,5-1 h helper/runtime/testes; 1-2 h ao vivo. Total 2-4 h.

---

## 07. Chams

| Campo | Valor |
|---|---|
| ID | L2-07 |
| Origem | Vale a pena |
| Lote | 2B (visual) |
| Estimativa | 16-32 h (2-4 dias) |
| Branch alvo | feat/internal-addons |
| Depende de | 01 + extensao de gate multi-modulo |

### Estado atual

- [PARCIAL] `FeatureId::Chams` (bit 4) existe no protocolo, na tabela
  `kFeatures` com `implemented=false`, e nao entra na mascara implementada.
- [NOVO] Nao ha hooks em `scenesystem.dll`/`materialsystem2.dll`.
- [GATE] Gate e pipeline atuais sao fechados em `client.dll`:
  - `parse_internal_offsets` rejeita `module != "client.dll"`;
  - `InternalOffsets` so guarda hash/size de `client.dll`;
  - `AddonRuntime::verify_gate` so verifica `client.dll`;
  - `tools/build_internal_offsets.py` usa `INTERNAL_MODULE = "client.dll"` e
    `build.json` do mainline so lista `cs2.exe`, `client.dll`, `engine2.dll`,
    `steam.inf` (sem hashes de `scenesystem.dll`/`materialsystem2.dll`).
- [OK] Hook engine x64 e `InlineHook` sao genericos (recebem ponteiro alvo),
  mas o runtime so resolve alvos de `client.dll`.
- [OK] ESP/glow/visibilidade ja tem leitura de entidades e spotted para
  decidir visivel/oculto.

### Objetivo

Implementar `chams`: colorir modelos de inimigos (cor visivel e cor oculta/
xray) via hooks de render/material em `scenesystem.dll` e/ou
`materialsystem2.dll`, com gate multi-modulo, default OFF, `implemented=true`
so depois de validacao ao vivo.

### Fase 0 - Gate multi-modulo (4-8 h, obrigatoria antes do RE de render)

```
internal_patterns.json
  "modules": {
    "client.dll":        {sha256, size},
    "scenesystem.dll":   {sha256, size},
    "materialsystem2.dll": {sha256, size}
  }
  entries: [{name, module, kind, pattern, xref, ...}]
        |
        v
build_internal_offsets.py
  - gate de disco le build.json + hashes dos modulos extras (calculados
    da instalacao Steam e gravados em internal_modules.json ou no proprio
    internal_patterns.json apos verificacao)
  - module.scan() por modulo; contrato: 1 match unico no modulo indicado
  - module_hashes[module] = {sha256, size}
  - internal_offsets.json aceita entradas com module em module_hashes
        |
        v
addon_offsets.{hpp,cpp}
  - InternalOffsets guarda module_hashes map (nome -> sha256/size)
  - parser aceita lista de modulos suportados; entradas exigem module
    presente em module_hashes; testes host-side com JSON sintetico
        |
        v
AddonRuntime (DLL)
  - carrega cada modulo com GetModuleHandleW; GetModuleInformation
  - GetModuleFileNameW + sha256_file + size == module_hashes[module]
  - verifica bytes de pattern no RVA dentro do modulo mapeado
  - alvo de hook = base_modulo + rva; guarda modulos/base/tamanho
  - status_json reporta modules{name,base,size,hash_ok,patterns}
  - falha de qualquer modulo = init falha explicito
```

- `hardening_audit.py --layer2`: revisar/estender a lista de imports
  esperados apenas se necessario; B1 default continua igual.

### Fase 1 - RE do caminho de render/material (timebox 8 h)

Objetivo do RE: achar 1 ou 2 funcoes hookaveis que permitam trocar o
material/cor de um modelo de jogador inimigo:

1. Inventariar exports/xrefs de `scenesystem.dll` e `materialsystem2.dll`
   ligados a desenho de entidade/modelo/material (draw/model/material
   override; usar REA/IDA e comparar com strings/vtables).
2. Identificar onde o engine escolhe o material do modelo do pawn e onde da
   para diferenciar o pawn local, aliados e inimigos (ponteiro do pawn ou
   scene node/entity index).
3. Verificar se o prologo e hookavel pelo `InlineHook` (14 bytes, sem
   branch, com relocacao RIP-relativa suportada); extrair pattern unico.
4. Decidir tecnica:
   - preferencia: hook unico de draw/material que recebe ponteiro do
     modelo/entidade e devolve/permite sobrescrever material;
   - alternativa: 2 hooks (ex.: selecao de material + frame stage) se um so
     nao cobrir xray/depth.
5. GATE: se em 8 h nao houver funcao estavel + pattern unico + forma de
   identificar o pawn, parar e manter `chams` `implemented=false`;
   documentar achados.

### Fase 2 - Implementacao da feature (6-12 h)

- `FeatureId::Chams` passa a `implemented=true` so no fim.
- Options (`options.chams`): `visible_color` RGBA (default 255,64,64,255),
  `occluded_color` RGBA (default 160,64,255,255), `show_allies=false`,
  `only_enemies=true`, `style=0`.
- Logica pura `src/internal/addon_chams.hpp`:
  - decide cor por `(is_local, is_ally, alive, visible_por_spotted_ou_mapa)`;
  - valida RGBA/clamp; tabela de estado por pawn.
- Runtime:
  - hooks novos preparados em `apply_mask` quando bit Chams ligado;
  - detours minimos: sem alocacao/mutex na thread de render; ler pawn
    apontado pela entidade/argumento; consultar mascara atomica; aplicar
    material/cor; restaurar ao desligar/shutdown;
  - mapa/array lock-free de entidades tocadas (limite 65) similar a
    `glow_props_`; limpeza quando feature OFF;
  - contadores `chams_hits`, `chams_applied`;
  - `shutdown` remove hooks dos 3 modulos e limpa estado.
- Testes: parsing multi-modulo, hook engine em stub extra, logica de cor,
  clamp de options.

### Passos

1. Fase 0 (gate multi-modulo) com testes e verify de offsets.
2. Fase 1 (RE) com timebox de 8 h; registrar RVAs/patterns/xrefs.
3. Fase 2: runtime/hooks/options/UI/testes/auditoria.
4. Validacao ao vivo em DM:
   - OFF: visual normal;
   - ON: inimigos com cor visivel quando expostos e cor oculta/xray atras
     de parede; aliados/local nao afetados;
   - trocar cores via options; trocar de mapa; alt-tab; morte/respawn;
   - ON/OFF 5x sem flicker/crash; panic; unload limpo; CS2 vivo.
5. Documentar limites (xray real depende da tecnica; materials diferentes
   podem exigir ajuste por build).

### Arquivos

- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado)
- `tools/build_internal_offsets.py`
- `src/internal/addon_offsets.hpp` / `addon_offsets.cpp`
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `src/internal/addon_protocol.hpp`, `addon_state.cpp`, `addon_handler.cpp`
- `src/internal/addon_chams.hpp` (novo)
- `src/panel/menu_addons.cpp` (options)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Gate multi-modulo falha explicita se qualquer DLL mudar de hash/size ou
  pattern; chams visivel/oculto funciona ao vivo; OFF restaura; unload
  limpo; B1 audit clean.

### Riscos e rollback

- Crash na thread de render: maior risco da tierlist; mitigar com detour
  minimo, sem lock/alocacao, validar offline/VM antes e testar em DM.
- Drift de patch em DLLs de render: pipeline multi-modulo precisa re-derivar
  tudo; build desconhecida e recusada.
- Timebox: 8 h de RE; se estourar, parkar. Rollback: toggle off, panic,
  unload; reinstalar B1 puro remove artefatos.

### Tempo detalhado

- 4-8 h gate multi-modulo; 8-16 h RE/implementacao/hooks; 4-8 h validacao e
  ajustes. Total 16-32 h.

---

## 08. Rage aim com raycast/penetracao

| Campo | Valor |
|---|---|
| ID | L2-08 |
| Origem | Vale a pena |
| Lote | 2A (combate) |
| Estimativa | 16-32 h (2-4 dias) |
| Branch alvo | feat/internal-addons |
| Depende de | 01, 04 (no_spread), 05 (trigger interno); trace pode exigir gate multi-modulo do 07 |

### Estado atual

- [OK] F2 tem `aim_hidden` (selecao por menor distancia angular, scan de
  inimigos vivos nao dormant por team/health, head bone + fallback, escrita
  de `usercmd` + `input_history`, camera restaurada via `fn_sync_cmd_view`).
- [PARCIAL] A selecao atual nao usa raycast/penetracao; ignora visibilidade
  real; nao dispara sozinha (depende de `IN_ATTACK`).
- [NOVO] Nao existe wrapper de trace/raycast no interno, nem offset de funcao
  de trace; nao ha dados de dano/penetracao de arma nos offsets internos.
- [GATE] Trace pode estar em `client.dll` (preferido) ou `engine2.dll`
  (exige gate multi-modulo do item 07); a posicao exata e definida no RE.

### Objetivo

Feature `rage_aim`: escolher alvo por visibilidade real (trace) e, opcional,
penetracao/dano; mirar e atirar no mesmo tick via `usercmd`, combinada com
`aim_hidden` (camera parada) e a maquina de disparo do trigger interno.

### Fases

```
Fase 1 - wrapper de trace (RE 4-8 h, timebox 8 h)
  achar funcao de trace do engine (TraceShape/TraceRay) via xrefs do
  caminho de disparo/spread (RE do item 04) ou strings/vtables
  derivar structs de entrada/saida (start, end, mask, ignore, filter,
  fraction, hit_entity, contents, surface) com REA
  adicionar pattern + consts em internal_patterns; testar trace em
  alvo conhecido (distancia/fraction/hit_entity) com contadores no status
  GATE: sem funcao/struct confiavel -> parar e manter implemented=false

Fase 2 - visibilidade real + selecao (4-8 h)
  addon_rage.hpp puro:
    score por (visivel, distancia, hp, fov, ameaca)
    candidatos: caixa/cabeca/pescoco/peito a partir de bones ja lidos
  runtime no CreateMove:
    por candidato, trace olho_local -> ponto (mask de bala)
    visivel = hit_entity == alvo ou fraction ~1 sem mundo no caminho
    escolher melhor candidato; aplicar mesma escrita de aim_hidden
    contador targets_checked/visible

Fase 3 - penetracao (4-8 h)
  dados de arma: dano, penetration/armor pen (schema/RE; campos provaveis
  em C_CSWeaponBase* nao presentes no offsets.json atual -> adicionar
  via schema tracker/RE com xref)
  trace com mask de penetracao; se acertar mundo antes do alvo, estimar
  perda por espessura/material e comparar com dano minimo (option)
  validar contra bots atras de parede fina (DM) com log de dano do
  hitmarker/eventos ou HP do bot

Fase 4 - auto-fire e integracao (4-8 h)
  feature rage_aim (bit 15, F4, implemented=false)
  options.rage_aim:
    fov_deg (1..180, default 90), max_distance_m (0..500, 0=sem limite),
    target_mode (0=fov,1=distancia,2=hp), penetration=false,
    min_damage=20, auto_fire=true, delay_ticks=0, cooldown_ticks=0
  no CreateMove: se alvo valido e auto_fire, seta IN_ATTACK no mesmo cmd
  (mesmo mecanismo do item 05; desligar trigger interno ou compartilhar
  o estado para nao duplicar)
  aim_hidden ja escreve angulos e restaura camera; repetir validacao de
  input_history/sync_cmd_view com rage ON
```

### Passos

1. Fase 1 (trace) com timebox de 8 h; registrar structs/offsets no doc e no
   `internal_patterns.json`.
2. Fase 2: `addon_rage.hpp` + testes puros de score/validacao; integracao no
   `handle_create_move` com limites (ex.: max 8 candidatos/tick, sem
   alocacao); contadores.
3. Fase 3: dados de arma e modelo de penetracao; testes puros de calculo de
   dano minimo; validacao ao vivo.
4. Fase 4: options v2 (`set_options`), auto-fire, integracao com trigger e
   aim_hidden; UI minima na aba ADDONS; testes.
5. Validacao ao vivo em DM:
   - alvo atras de parede grossa: com penetration OFF nao atira; ON nao
     atira se dano insuficiente;
   - alvo exposto: mira + dispara no mesmo tick, camera parada, abate;
   - parede fina (madeira/porta) com penetration ON: acerta com dano menor;
   - 20 kills em bots para medir taxa; ON/OFF 5x; panic; unload limpo.
6. Marcar `implemented=true` so com trace + auto-fire validados; documentar
   todos os limites (DM `-insecure`, dados de penetracao aproximados se for o
   caso).

### Arquivos

- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado)
- `src/internal/addon_protocol.hpp`, `addon_state.cpp`, `addon_handler.cpp`
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `src/internal/addon_rage.hpp` (novo), possivel `addon_trace.hpp`
- `src/internal/addon_aim.hpp` (pontos de mira/score compartilhados)
- `src/panel/menu_addons.cpp` (options)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Trace confiavel (validado em alvos conhecidos); selecao por visibilidade
  real; auto-fire no mesmo tick via cmd; camera parada; penetracao so quando
  configurada e com dano minimo; sem crash; unload limpo.

### Riscos e rollback

- RE de trace/estruturas e o maior custo; timebox 8 h na Fase 1.
- Trace na thread do CreateMove pode ser custoso: limitar candidatos por tick
  e cachear resultado do tick.
- Penetracao exata do CS2 e complexa; entregar penetracao baseada em trace +
  dano aproximado e declarar limite; nao alegar dano identico ao servidor.
- Rollback: toggle off; panic; unload.

### Tempo detalhado

- 4-8 h trace; 4-8 h selecao/visibilidade; 4-8 h penetracao; 4-8 h
  auto-fire/options/testes/ao vivo. Total 16-32 h (RE compartilhado com 04).

---

## 09. Hitmarker / damage log

| Campo | Valor |
|---|---|
| ID | L2-09 |
| Origem | Vale a pena (opcional) |
| Lote | opcional |
| Estimativa | 4-8 h |
| Branch alvo | feat/internal-addons |
| Depende de | 01 |

### Estado atual

- [OK] Painel desenha HUD/ESP ImGui e mostra stats de sessao; `PanelIpc` faz
  poll de status do addon a cada ~200 ms.
- [NOVO] Nao ha captura de eventos de dano (`player_hurt`/`player_death`) na
  camada 2 nem hitmarker/damage log visual.
- [OK] Overlay tem espaco livre no HUD e ja desenha caixas/textos via
  ImDrawList; `VisualConfig` persiste preferencias em `overlay.json`.

### Objetivo

Feature `hitmarker`: capturar eventos de dano causados pelo jogador local
via hook no dispatcher de eventos do cliente, expor os ultimos eventos no
status do addon e desenhar hitmarker + damage log no overlay.

### Desenho

```
Fase 1 - RE do dispatcher de eventos (1-2 h, timebox 3 h)
  localizar funcao de dispatch de game events no client.dll 27459479
  (xrefs a strings de eventos/vtable do event manager; REA/IDA)
  pattern unico -> internal_patterns; struct/args: evento com nome,
  keys/valores; hookavel por InlineHook
  GATE: sem pattern estavel -> parkar

Fase 2 - captura (1-2 h)
  feature hitmarker (bit 16, F4, implemented=false)
  detour no dispatcher:
    ler nome do evento (player_hurt / player_death)
    comparar attacker/userid com slot local (controller local)
    ler dmg_health, hitgroup, weapon (inteiros)
    gravar em ring buffer fixo (16 entradas) com seq atomico e
    timestamp monotonic_ms; sem heap/lock na thread do jogo
  status_json:
    hit: {seq, events:[{seq, t_ms, type, dmg, hitgroup, kill}]}

Fase 3 - overlay (1-2 h)
  PanelIpc: permitir poll mais rapido do pipe addon (ex.: 50 ms) ou
  segundo poll dedicado somente quando hitmarker ativo
  painel/main.cpp + overlay/esp:
    hitmarker X no centro (ou crosshair) com fade 150-300 ms,
    cor por headshot/kill; damage log com ultimos 4-8 eventos
    (dmg, hitgroup, tempo), desenhado so se addon online + feature ON
  strings neutras (auditoria B1 do painel)
```

- O hitmarker local usa o tempo de recebimento no painel + `seq` para nao
  redesenhar evento antigo; se os clocks QPC forem compartilhaveis, usar
  `t_ms` como referencia e cair para tempo local se houver diferenca.
- Nao guardar nomes/strings dinamicas no buffer do jogo; traduzir
  `hitgroup`/`type` no painel.
- `hitmarker` nao precisa de options na v1; opcional: tamanho do log, cor.

### Passos

1. Fase 1 RE com timebox de 3 h; documentar funcao/pattern/estrutura.
2. Fase 2 ring buffer puro em `addon_hitlog.hpp` + testes (wrap, seq,
   filtro de attacker local, evento sem dados); runtime detour/status.
3. Fase 3 poll mais rapido no `PanelIpc` + desenho no overlay + testes de
   nao regressao do HUD/ESP.
4. Build/testes/audit (B1 e layer2).
5. Validacao ao vivo em DM:
   - OFF: eventos nao coletados/contador 0;
   - ON: atirar em bot gera hitmarker no centro + entrada no log; headshot e
     kill diferenciados se o evento trouxer hitgroup/morte;
   - rajada/escopeta/multiplos alvos; latencia visual aceitavel;
   - ON/OFF 5x, panic, unload limpo, CS2 vivo.
6. Marcar `implemented=true`; doc.

### Arquivos

- `src/internal/addon_protocol.hpp`, `addon_state.cpp`, `addon_runtime.*`
- `src/internal/addon_hitlog.hpp` (novo)
- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado)
- `src/panel/panel_ipc.hpp` / `panel_ipc.cpp` (poll configuravel)
- `src/panel/main.cpp`, `overlay.cpp`/`esp.cpp`, `panel_state.hpp`
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`, `docs/panel.md`

### Aceite

- Eventos de dano do jogador local capturados sem crash; hitmarker e log
  visiveis com feature ON; OFF nao desenha/coleta; B1 audit clean.

### Riscos e rollback

- Dispatcher chamado com frequencia: detour minimo, sem heap/lock; comparar
  nome de evento por ponteiro/string estavel sem copiar demais.
- Poll de 50 ms no pipe do addon aumenta carga leve; so ativar quando a
  feature esta ON ou usar poll adaptativo.
- Rollback: toggle off; panic; unload.

### Tempo detalhado

- 1-2 h RE; 1-2 h captura/status; 1-2 h overlay/poll; 1-2 h testes/ao vivo.
  Total 4-8 h.

---

## 10. Skins / facas / luvas / agents (viewmodel 1a pessoa)

| Campo | Valor |
|---|---|
| ID | L2-10 |
| Origem | Talvez (timebox curto) |
| Estimativa | 4-12 h; timebox 8 h (1 dia) |
| Branch alvo | feat/internal-addons |
| Depende de | 01 |

### Estado atual

- [PARCIAL] Feature `skins` (bit 6, F1) existe com `implemented=false`.
- [OK] Runtime `apply_skin_locked` escreve kit fixo 38, seed 1, wear 0.01 em
  `C_EconEntity.m_nFallbackPaintKit` (0x18A8), `m_nFallbackSeed` (0x18AC),
  `m_flFallbackWear` (0x18B0) da arma ativa, salva/restaura, e chama
  `fn_skin_update` (0xCB6610).
- [PARCIAL] Validacao ao vivo anterior: campos escritos e `skin_active=true`,
  mas o viewmodel em 1a pessoa nao repintou (diff de pixel ~0.002). Por isso
  `implemented=false`.
- [OK] Offsets de arma/item: `m_pWeaponServices` 0x12F0,
  `m_hActiveWeapon` 0x60, `m_AttributeManager` 0x1290, `m_Item` 0x50,
  `m_iItemDefinitionIndex` 0x1BA.
- [OK] `m_nFallbackStatTrak` 0x18B4 existe no offsets.json do mainline, mas
  o runtime interno nao escreve.
- [NOVO] Nao ha offsets de viewmodel (ex.: servico/handle de viewmodel do
  pawn) nem de inventario/econ para facas/luvas/agents.

### Objetivo

Fazer o skin aparecer em 1a pessoa (viewmodel) e permitir escolher paint kit
via option; se sobrar tempo no timebox, avaliar facas/luvas/agents.

### Fases e timebox

1. RE do viewmodel (timebox 4 h):
   - investigar por que `fn_skin_update` na arma nao repinta o viewmodel em 1a
     pessoa; mapear entidade/servico de viewmodel do pawn local (campos tipo
     `m_hViewModel`/`m_pViewModelServices` no schema do CS2; confirmar com
     REA/IDA e schema tracker);
   - verificar se o viewmodel tem `C_EconEntity`/`C_EconItemView` proprio com
     fallback paint/seed/wear, ou se usa outro caminho de material/inventario;
   - testar escrever os mesmos fallback fields no viewmodel + chamar refresh
     (ou funcao de update de viewmodel encontrada);
   - GATE: se em 4 h nao achar o caminho do viewmodel, registrar achados e
     parquear com `implemented=false`.
2. Implementacao (2-6 h):
   - options `skins`: `paint_kit` (int, default 38), `seed` (0..1000),
     `wear` (0.0..1.0, default 0.01), `stat_trak` (-1=off, 0..999999);
   - generalizar `SavedSkin` para salvar/restaurar arma + viewmodel (lista
     pequena por handle/ponteiro);
   - aplicar nos dois entidades e chamar refresh; detectar troca de arma,
     drop/pickup, respawn; limpar no OFF/shutdown;
   - helper puro de validacao/clamp + testes.
3. Validacao ao vivo (1-2 h):
   - ON: viewmodel e modelo em mundo mudam de skin (diff de pixel > limiar);
     trocar arma 5x; recarregar; morrer/respawnar; OFF restaura os valores
     originais; ON/OFF 5x; panic; unload limpo.
4. Extras (somente se o timebox de 8 h sobrar):
   - facas: paint kit na faca equipada (mesmos fallback fields) deve funcionar
     se o viewmodel for corrigido; trocar def index/modelo exige mais RE;
   - luvas/agents: provavelmente dependem de inventario/econ (escrita em
     `CEconItemView`/equipamento local) e nao cabem no timebox; documentar
     como nao entregue.

### Arquivos

- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `src/internal/addon_protocol.hpp`, `addon_state.cpp`, `addon_handler.cpp`
- `src/internal/addon_skins.hpp` (novo, validacao/clamp)
- `src/panel/menu_addons.cpp` (options)
- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado,
  campos do viewmodel)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Se o caminho do viewmodel for encontrado: skin visivel em 1a pessoa e no
  mundo, restauravel, sem crash; `skins` vira `implemented=true`.
- Se o gate de 4 h falhar: branch documenta o achado, feature continua
  `implemented=false`, nenhum codigo incompleto exposto.

### Riscos e rollback

- Cosmetico e incerto; timebox rigido de 8 h. Nao insistir alem disso.
- Escrita em econ/viewmodel pode conflitar com update do jogo; sempre salvar
  e restaurar valores originais; evitar escrever em entidades de outros
  jogadores.
- Rollback: toggle off; panic; unload.

---

## 11. Auto-strafe / edge-jump / fast-stop

| Campo | Valor |
|---|---|
| ID | L2-11 |
| Origem | Talvez (timebox curto) |
| Estimativa | 4-8 h cada |
| Branch alvo | feat/internal-addons |
| Depende de | 01; edge-jump depende do wrapper de trace (08) |

### Estado atual

- [OK] Hook CreateMove e `m_nButtons` 0x60 existem.
- [NOVO] Campos de movimento do usercmd (`forwardmove`/`sidemove`/`upmove` do
  `CBaseUserCmdPB`) nao estao mapeados no interno; `C_BaseEntity.m_vecAbsVelocity`
  (0x3F8) existe no offsets.json do mainline para schema_ref; flags de chao
  (`m_fFlags` ou equivalente) nao estao no offsets.json atual.
- [NOVO] Nenhuma logica de movimento/subtick existe na camada 2.
- [GATE] CS2 usa movimento por subtick (`input_history`/`CBaseUserCmdPB`);
  escrever so campos classicos pode ter efeito parcial. Investigar por ate
  2 h o layout de movimento do `CBaseUserCmdPB` antes de cada subitem.

### Prerequisito comum (1-3 h, compartilhado)

1. Mapear via RE/schema tracker os campos de movimento do
   `CBaseUserCmdPB` (forward/side/up) e o layout de `CUserCmd` para chegar
   neles (`m_pBaseUserCmdPB` 0x40 ja mapeado); adicionar como const/schema.
2. Mapear flags de chao/estado (`m_fFlags` ou equivalente) e adicionar offset.
3. Se o servidor ignorar os campos classicos e so usar subtick move, avaliar
   custo de escrever `CCSGOInputHistoryEntryPB` de movimento; timebox 2 h.
4. Helper `src/internal/addon_movement.hpp` compartilhado.

### 11a. Auto-strafe (4-8 h)

- Objetivo: em voo (jump), ajustar `sidemove`/`forwardmove` para acelerar na
  direcao lateral desejada (air strafe).
- Logica pura: dado `velocity` (Vec3), `view_yaw`, `on_ground`, `enabled`,
  devolver `forwardmove`/`sidemove` (limites +/-450 como no engine, validar com
  RE); se no chao, nao escrever; preservar `IN_JUMP`/outros botoes.
- Runtime: no CreateMove, ler velocidade/origem/view angles; se no ar e
  feature ON, escrever campos de movimento; contador `autostrafe_writes`.
- Feature `auto_strafe` (bit 17, F4, `implemented=false`); options
  `strength` (0..1, default 1) e `mode` (0=sempre lateral, 1=seguir tecla).
- Testes puros: direcao perpendicular, clamp, chao nao altera.
- Ao vivo: saltar com W e ver curva/ganho de velocidade; OFF normal; sem
  crash; unload limpo.
- Gate: se movimento classico nao surtir efeito, investigar subtick (2 h);
  senao parkar.

### 11b. Edge-jump (4-8 h)

- Objetivo: pular automaticamente ao se aproximar da borda de uma superficie
  enquanto corre.
- Depende do wrapper de trace do item 08 (ou trace simples proprio) e do
  bhop (item 06).
- Logica pura: dado `on_ground`, `velocity`, `trace_ground_ahead` (hit ou
  nao), `horizonte_ms`, decidir setar IN_JUMP; histerese para nao pular em
  cada tick.
- Runtime: no CreateMove, trace da origem/pe para frente na direcao da
  velocidade (distancia proporcional a velocidade); se sem chao a frente e
  feature ON, OR IN_JUMP; contador `edgejump_writes`.
- Feature `edge_jump` (bit 18), options `horizon_ms` (50..500 default 150).
- Testes puros de decisao; ao vivo perto de bordas em DM; OFF normal; unload.
- Gate: sem trace confiavel, nao implementar.

### 11c. Fast-stop / counter-strafe (4-8 h)

- Objetivo: ao soltar as teclas de movimento, aplicar contra-movimento por
  poucos ticks para parar mais rapido.
- Logica pura: dado `velocity`, `current_forward/side` (input do usuario),
  `enabled`, ticks decorridos, devolver movimento oposto limitado; detectar
  quando o usuario esta com comando de movimento zero; resetar ao voltar a
  andar.
- Runtime: no CreateMove, se feature ON e usuario sem movimento e velocidade
  acima do limiar, escrever forward/side opostos por N ticks; contador.
- Feature `fast_stop` (bit 19), options `ticks` (1..10 default 3),
  `min_speed` (0..500 default 50).
- Testes puros de direcao/clamp/reset; ao vivo medir parada (distancia
  percorrida apos soltar W) ON vs OFF; sem crash; unload.
- Gate: depende do mapeamento de movimento comum; subtick pode limitar.

### Arquivos (todos os subitens)

- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado)
- `src/internal/addon_protocol.hpp`, `addon_state.cpp`, `addon_handler.cpp`
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `src/internal/addon_movement.hpp` (novo)
- `src/panel/menu_addons.cpp` (options)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Cada subitem ligado/desligado sem crash e com efeito observavel em DM;
  gates de timebox respeitados; campos de movimento documentados.

### Riscos e rollback

- Movimento/subtick e o maior risco; nao vale comecar por edge-jump/fast-stop
  antes do mapeamento comum.
- Conflito com bhop/auto-strafe: features independentes; testar combinacoes.
- Rollback: toggle off; panic; unload.

---

## 12. Stickers / name tag / StatTrak

| Campo | Valor |
|---|---|
| ID | L2-12 |
| Origem | Talvez (timebox curto) |
| Estimativa | 4-12 h + skins (item 10) |
| Branch alvo | feat/internal-addons |
| Depende de | 01, 10 (visual em 1a pessoa) |

### Estado atual

- [PARCIAL] Pipeline de skin escreve `m_nFallbackPaintKit`/`Seed`/`Wear` da
  arma ativa; `m_nFallbackStatTrak` 0x18B4 existe no offsets.json mas nao e
  escrito.
- [NOVO] `C_EconItemView` so tem `m_iItemDefinitionIndex` mapeado; nao ha
  offsets de `m_szCustomName`/name tag, lista de atributos (stickers) nem
  funcao de set attribute.
- [GATE] O viewmodel em 1a pessoa nao repinta hoje (item 10); se o item 10
  nao resolver, o resultado fica so no modelo de mundo/econ local.

### Objetivo

Feature `econ_extras` (ou subfeatures) para StatTrak, name tag e stickers em
itens locais, com escrita salvavel/restauravel e efeito local.

### Fases

1. StatTrak (2-4 h):
   - options `stat_trak` (int -1=off, 0..999999);
   - escrever `m_nFallbackStatTrak` 0x18B4 na arma ativa junto do skin;
     salvar/restaurar; chamar `fn_skin_update`;
   - testar contador/painel local e modelo em mundo; se so funcionar com kill
     counter em atributo, registrar limite.
2. Name tag (2-4 h):
   - RE/schema de `C_EconItemView`: localizar campo de nome customizado
     (`m_szCustomName` ou equivalente) e/ou atributo de name tag;
   - adicionar offset via const/schema; escrever string local (validar
     tamanho/UTF-8, sem alocacao na thread do jogo); salvar/restaurar bytes;
   - testar no modelo em mundo/viewmodel; se precisar de refresh especifico,
     achar funcao e adicionar pattern.
3. Stickers (2-4 h):
   - RE/schema da lista de atributos do item (`CEconItemView` attribute list);
     localizar funcao de set attribute ou layout direto;
   - options: lista de ate 4 stickers `{slot, id, wear, rotation, color}`;
     aplicar/restaurar; refresh;
   - testar no modelo em mundo/viewmodel; se o Path for complexo demais,
     parquear com achados documentados.

### Passos

1. Implementar options v2 (secao 3.3) antes.
2. Fase 1 StatTrak com testes/validacao.
3. Fase 2 name tag: RE -> offsets -> runtime -> teste ao vivo.
4. Fase 3 stickers: RE -> offsets -> runtime -> teste ao vivo.
5. Timebox total: 12 h (ou 4 h por fase sem caminho claro); parquear o que
   falhar sem deixar feature meio-ligada.
6. Documentar limites (local only; viewmodel depende do item 10; atributos
   podem nao persistir entre mapas).

### Arquivos

- `src/internal/addon_runtime.*`, `addon_protocol.hpp`, `addon_state.cpp`,
  `addon_handler.cpp`
- `src/internal/addon_skins.hpp` (extensao pura)
- `src/panel/menu_addons.cpp` (options)
- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- StatTrak/name tag/stickers configurados aparecem localmente (mundo e/ou
  viewmodel conforme item 10), restauram ao desligar, sem crash; B1 intacto.

### Riscos e rollback

- Layout de `CEconItemView`/atributos e complexo e pode mudar; cada fase com
  timebox e restauracao de bytes originais.
- Escrita de string exige cuidado com tamanho e encoding; nunca alocar na
  thread do jogo.
- Rollback: toggle off; panic; unload; reinstalar B1 puro.

---

## 13. Viewmodel FOV / modelos custom / wireframe

| Campo | Valor |
|---|---|
| ID | L2-13 |
| Origem | Talvez (timebox curto) |
| Estimativa | 8-24 h |
| Branch alvo | feat/internal-addons |
| Depende de | 01; modelos/wireframe dependem do item 07 |

### Estado atual

- [OK] Hook `fn_override_view` 0xB97530 ja existe e e usado por
  `third_person`, que escreve `CViewSetup.m_vecOrigin` 0x4A0 e le
  `m_angView` 0x4B8.
- [NOVO] Campos de FOV/viewmodel FOV do `CViewSetup` nao estao mapeados no
  interno; nao ha override de modelo/material (depende do item 07).
- [NOVO] `CViewSetup` tem campos de FOV e origem/viewmodel; layout exato
  precisa ser confirmado via schema tracker/REA antes de usar.

### Fases

1. Viewmodel FOV (2-4 h) - independente do item 07:
   - RE/schema: localizar `CViewSetup` campos de FOV (mundo) e FOV do
     viewmodel na build 27459479; adicionar `const` em
     `internal_patterns.json` com xref;
   - feature `viewmodel_fov` (bit 20, F4, `implemented=false`); options
     `fov` (60..100, default 68; validar faixa ao vivo);
   - no `detour_override_view`: quando feature ON e o setup for do jogador
     local, escrever o campo de FOV do viewmodel; nao alterar FOV do mundo
     nem o third_person;
   - helper puro de clamp; testes; ao vivo com AK/AWP: viewmodel mais
     aberto/fechado, mira/zoom normal; ON/OFF 5x; unload limpo.
2. Modelos customizados (6-12 h) - depende do item 07:
   - usar o mesmo hook de render/material do chams para sobrescrever o
     modelo/material do viewmodel local por outro modelo carregado;
   - options `model` (indice/nome de modelo conhecido) com allowlist;
     restaurar ao OFF/shutdown;
   - validar em DM; alto risco de crash/render; timebox 8 h.
3. Wireframe / materiais (4-8 h) - depende do item 07:
   - aplicar material wireframe (flag/atributo do material) em viewmodel ou
     mundo via hook de render/material; restaurar;
   - options `wireframe_scope` (0=viewmodel, 1=inimigos, 2=mundo) default
     viewmodel; testar performance e crash; timebox 4 h.
4. Se o item 07 nao entregar hooks estaveis, apenas a Fase 1 fica de pe;
   Fases 2-3 sao parkadas.

### Passos

1. Fase 1: RE/schema de `CViewSetup`, offsets, feature/options/runtime no
   `detour_override_view`, testes, ao vivo.
2. Apos item 07: Fase 2 e 3 no hook de render/material; options; testes;
   validacao ao vivo; timebox por fase.
3. Documentar o que ficou entregue e o que foi parkado.

### Arquivos

- `offsets/internal/builds/27459479/internal_patterns.json` (+ regenerado)
- `src/internal/addon_protocol.hpp`, `addon_state.cpp`, `addon_handler.cpp`
- `src/internal/addon_runtime.hpp` / `addon_runtime.cpp`
- `src/internal/addon_view.hpp` (novo, logica pura/clamp)
- `src/panel/menu_addons.cpp` (options)
- `tests/addon_tests.cpp`
- `docs/internal-addons.md`

### Aceite

- Viewmodel FOV ajustavel sem afetar FOV do mundo/mira; OFF restaura;
  modelos/wireframe (se entregues) aplicam/restauram sem crash; B1 clean.

### Riscos e rollback

- Cosmetico; so investir depois de chams. Modelos customizados podem
  conflitar com validacao de assets do cliente; testar em DM `-insecure`.
- Rollback: toggle off; panic; unload.

---

## 6. Matriz de dependencias

```
01 merge main + build/instalador da variante
 |
 +--> 02 radar/spotted (hook update_pawn_fx, sem hook novo)
 +--> 03 no_recoil (CreateMove + sync_cmd_view)
 +--> 04 no_spread (RE spread/inaccuracy; usar arma ativa)
 |       |
 |       +--> 08 rage_aim (trace + penetracao + auto-fire)
 |               ^
 +--> 05 trigger_internal (CreateMove; opcionalmente com 04/08)
 |               |
 +--> 06 bhop (CreateMove buttons)
 |       |
 |       +--> 11b edge_jump (precisa trace)
 +--> 07 chams (gate multi-modulo + hooks render/material)
 |       |
 |       +--> 13 modelos/wireframe (viewmodel FOV e independente)
 +--> 09 hitmarker (event hook + poll/overlay)
 +--> 10 skins viewmodel
 |       |
 |       +--> 12 stickers/name tag/StatTrak
 +--> 11a auto_strafe / 11c fast_stop (campos de movimento comuns)
```

Ordem pratica:

1. `01` (obrigatorio).
2. Lote 1: `02`, `03`, `06`, `05` (ordem de menor risco para maior; `05`
   depende de options).
3. Lote 2: escolher `04 -> 08` (combate) ou `07` (visual) - ou ambos se
   houver tempo; `04` e `08` compartilham RE do caminho de disparo/trace.
4. Opcional: `09`.
5. Talvez com timebox: `10`, `11a`, `12`, `13` (fase 1); `11b/11c` e
   `13` (fases 2/3) so depois dos itens 08/07.

---

## 7. Criterios globais de pronto, parada e rollback

### Pronto (por item)

- Codigo na branch `feat/internal-addons`, default OFF, `implemented=true`
  somente apos validacao ao vivo.
- Testes host-side novos em `tests/addon_tests.cpp` PASS no `x64-internal`;
  `x64-release` continua PASS sem o grupo addons.
- `build_internal_offsets.py --verify` OK; `hardening_audit.py
  --static-only` clean; `--static-only --layer2` sem achados inesperados.
- Validacao ao vivo registrada em `docs/internal-addons.md`: OFF, ON, OFF,
  interacao, panic, unload limpo, CS2 vivo.
- Nenhum artefato de camada 2 entra no stage/instalador B1 padrao.

### Parada (timebox)

- RE sem pattern unico/hookavel dentro do timebox do item: parar, documentar
  o que foi descoberto, manter `implemented=false`, nao forcar patch.
- Efeito nao reproduzivel ao vivo em DM `-insecure`: nao promover a
  `implemented=true`; nao declarar sucesso online sem teste.

### Rollback

- Curto: desligar a feature na aba ADDONS (para de escrever; hooks ficam
  preparados ate unload) ou panic (todas OFF + persiste).
- Medio: `--eject` / botao "Descarregar addon (unload limpo)" restaura hooks
  e remove a DLL do CS2.
- Longo: reinstalar `dist\ONZ-Setup-0.2.0.exe` (B1 puro); o instalador padrao
  remove `bin\onz-addons.exe`, `bin\onz-addon.dll`, `offsets\internal` e
  preserva `config\local.json`, `config\overlay.json`,
  `config\hub.json`, `stats\`.

---

## 8. Comandos de referencia

```powershell
# worktree da camada 2
git worktree add ..\cs2-addons feat/internal-addons

# build/testes
. .\tools\devshell.ps1
cmake --preset x64-release
cmake --build --preset x64-release
build\x64-release\bin\onz_tests.exe
cmake --preset x64-internal
cmake --build --preset x64-internal
build\x64-internal\bin\onz_tests.exe
cargo test --manifest-path hub\src-tauri\Cargo.toml
node --check hub\ui\app.js

# offsets e auditoria
python tools\build_internal_offsets.py --build 27459479 --verify
python tools\hardening_audit.py --static-only
python tools\hardening_audit.py --static-only --layer2

# pacote e instalacao
.\tools\package_release.ps1 -IncludeAddons
dist\ONZ-Setup-0.2.0-addons.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-

# addon em runtime
build\x64-internal\bin\onz-addons.exe --status
build\x64-internal\bin\onz-addons.exe --load
build\x64-internal\bin\onz-addons.exe --eject
```

Caminhos de runtime (instalacao): `%LOCALAPPDATA%\Programs\ONZ\bin\onz-addons.exe`,
`...\bin\onz-addon.dll`, `...\config\addons.json`,
`...\config\hub.json`, `...\config\local.json`, `...\config\overlay.json`,
`...\stats\last-session.json`.
