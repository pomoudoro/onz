# Offsets — pipeline da build 27459479

O `onz-core` nunca chuta offset. Todo global e campo usado em runtime vem de
`offsets/builds/27459479/offsets.json`, gerado por `tools/build_offsets.py` a
partir dos binários em disco.

## Contrato

- **pattern único**: cada pattern precisa casar **exatamente 1 vez** em `.text`.
  0 matches ou >1 matches significam **ausência** — a derivação falha inteira
  (`DERIVACAO FALHOU`), nunca "pega o primeiro".
- **gate de disco**: antes de derivar, o script confere tamanho + sha256 de
  `cs2.exe`, `client.dll`, `engine2.dll` e `csgo/steam.inf` contra
  `offsets/builds/27459479/build.json`.
- **alvo em dados**: globais só são aceitos se o alvo RIP-relativo cair em
  seção de dados (`.data`/`.bss`), não em código.
- **verify**: `--verify` re-deriva tudo e compara com o `offsets.json` em
  disco; qualquer divergência de valor, campo faltando ou `verified != true`
  falha.

```powershell
python tools\build_offsets.py --build 27459479            # gera offsets.json
python tools\build_offsets.py --build 27459479 --verify   # re-deriva e compara
python tools\build_offsets.py --build 27459479 --game-dir "D:\Steam\...\game"
```

## Como os patterns foram derivados (REA)

Ferramentas: `pefile` + `capstone` sobre os binários locais da build. Para cada
global, localizamos a instrução que referencia o endereço (RIP-relativo
`mov [rip+disp], reg` / `mov reg, [rip+disp]` / `lea reg, [rip+disp]`) e
cortamos o pattern na instrução + contexto imediato estável. O validador é o
endereço final: o alvo calculado precisa bater com a seção de dados e, quando
a mudança é pequena entre builds, com o valor nominal conhecido.

Campos de struct que não têm pattern estável (offsets de schema) vêm de
`offsets/builds/27459479/schema_fields.json`, com fonte e build declarados
(CS2OpenDev schema tracker, `build_id` 27459479), e são confirmados em runtime
no smoke test (`--verify` do `onz-core`, S1.4/S1.5). Campos de classes cujo
layout cliente difere do schema de `server.dll` entram como `runtime+manual`,
com o valor medido em memória:

- `CBasePlayerController.m_iszPlayerName` = `0x6FC` (schema listava `0x51C`)
- `CCSPlayerController.m_hPlayerPawn` = `0x92C` (schema listava `0x8EC`)
- `CCSPlayerController.m_bPawnIsAlive` = `0x934` (schema listava `0x8FC`)
- `CCSPlayerController.m_iPawnHealth` = `0x938` (schema listava `0x900`)
- `CSkeletonInstance.m_boneArray` = `scene_node + 0x1C0` (ponteiro por
  instância; o candidato `0x1A0` continha o inteiro `3`, não um ponteiro)
- `GlobalVars.curtime` = `0x30` (float, `*(float*)(*(uintptr_t*)(client+dwGlobalVars)+0x30)`):
  `GlobalVars` não é exposta no schema; confirmado em runtime contra
  `m_flSimulationTime` do pawn/arma ativos em amostras consecutivas
  (`40924.8750` vs `40924.8750`; `41179.3398` vs `41179.3438`, avançando 1.0/s).
- `CEntityIdentity.m_designerName` = `0x20` (`CUtlSymbolLarge`, ponteiro direto
  para a C string): layout do schema (`assetrename.dll`, `0x20`) confirmado em
  runtime na tabela de entidades do client (`weapon_ak47`, `weapon_awp`,
  `weapon_knife`, `cs_player_controller`, `cs_gamerules`, `func_bomb_target`).
- `CGameSceneNode.m_bDormant` = `259`/`0x103` (bool, `client.dll`): o candidato
  antigo do schema (`0xE7`) não era bool no cliente; o campo foi promovido com
  módulo `client.dll` e lido como `0` nas entidades ativas observadas em runtime
  em 30/12/2026. Ainda não houve observação de `dormant=1` em entidade oculta.

## Globais derivados — build 27459479 (Patch 1.42.0.2)

| Global | Módulo | Offset | Método | Site único (RVA) |
|---|---|---|---|---|
| `dwEntityList` | client.dll | `0x2714590` | rip_rel32 | `0x15BF6F9` |
| `dwGameEntitySystem` | client.dll | `0x2714590` | rip_rel32 | `0xA1720B` |
| `dwLocalPlayerController` | client.dll | `0x2536300` | rip_rel32 | `0x934350` |
| `dwLocalPlayerPawn` | client.dll | `0x255EAB8` | derived (`dwPrediction + 0xF8`) | `0xBCB0D5` |
| `dwPrediction` | client.dll | `0x255E9C0` | rip_rel32 | `0xBF24A0` |
| `dwCSGOInput` | client.dll | `0x2574560` | rip_rel32 | `0xEE2AA` |
| `dwViewAngles` | client.dll | `0x2574BE8` | derived (`dwCSGOInput + 0x688`) | `0xB5A36B` |
| `dwViewMatrix` | client.dll | `0x25643D0` | rip_rel32 | `0xC0F703` |
| `dwGameRules` | client.dll | `0x255E3F8` | rip_rel32 (captura 1) | `0x22E4FE` |
| `dwPlantedC4` | client.dll | `0x24C4F68` | rip_rel32 | `0x7E1E62` |
| `dwGlobalVars` | client.dll | `0x222AAD0` | rip_rel32 | `0xB7B28C` |
| `dwGlowManager` | client.dll | `0x255B110` | rip_rel32 | `0xBA3F50` |
| `dwWeaponC4` | client.dll | `0x24C2C00` | rip_rel32 | `0x7F9681` |
| `dwViewRender` | client.dll | `0x2564D98` | rip_rel32 | `0xB6CF29` |
| `dwServerConfirmedReservation` | client.dll | `0x2575748` | rip_rel32 | `0xCE3423` |
| `dwBuildNumber` | engine2.dll | `0x6B2D18` | rip_rel32 | `0x206244` |
| `dwNetworkGameClient` | engine2.dll | `0x9AFB70` | rip_rel32 | `0x1CEBE0` |
| `dwWindowWidth` | engine2.dll | `0x9B42D8` | rip_rel32 | `0x210297` |
| `dwWindowHeight` | engine2.dll | `0x9B42DC` | rip_rel32 | `0x21029F` |

Campos por pattern:

| Campo | Módulo | Offset | Site único (RVA) |
|---|---|---|---|
| `dwNetworkGameClient_signOnState` | engine2.dll | `0x230` | `0x7D72E` |
| `dwGameEntitySystem_highestEntityIndex` | client.dll | `0x2120` | `0x9F73ED` |

Notas:

- **`dwBuildNumber` não é o buildid do Steam.** O `dwBuildNumber` (engine2+`0x6B2D18`)
  é um contador interno do engine: na build 27459479 (Patch 1.42.0.2) ele vale
  `14202` em memória, enquanto o `buildid` do Steam/manifest é `27459479`. O
  valor de runtime fica fixado em `build.json` como `dw_build_number` (lido com
  os binários exatos deste build, gate de disco ok) e o gate de runtime compara
  a memória contra ele. O gate de disco (sha256 + `steam.inf`) é a âncora do
  buildid do Steam; o gate de runtime é a âncora do engine.
- **`dwGameEntitySystem_highestEntityIndex` não serve de limite de iteração.**
  Em runtime nesta build vimos pawns em índices 303..337 com o valor em `0x2120`
  igual a 172. O walker do `onz-core` percorre os 64 chunks de 512 descritores
  (array de ponteiros de chunk em `CGameEntitySystem + 0x10`; descritor
  `CEntityIdentity` de `0x70` bytes; `+0x0` = `CEntityInstance*`). O campo fica
  derivado e registrado, mas não é usado como bound.
- **Cadeia de ossos / cena (confirmada em runtime):** `CEntityInstance + 0x330`
  (`m_pGameSceneNode`) → `CGameSceneNode + 0xC8` (`m_vecAbsOrigin`, Vec3);
  `scene_node + 0x1C0` é o ponteiro do array de `CTransform` (bone = 32 bytes:
  `Vec3` pos + `float` scale + `Quaternion` rot). Em runtime: `bone[0]` raiz na
  origem, `bone[1]` pélvis (~+38 z), `bone[7]` cabeça (~+61 z), ponteiro único
  por pawn. `dwViewMatrix` é uma matriz 4x4 row-major: as linhas de clip são
  `m[0..3]` (x), `m[4..7]` (y), `m[12..15]` (w) e a projeção é
  `sx = W/2 + (cx/cw)*(W/2)`, `sy = H/2 - (cy/cw)*(H/2)` com
  `dwWindowWidth/Height` do engine2. Validado no smoke S1.4 (passo 5).
- **Jogadores (S1.5):** `entity_list` em chunks (64 chunks de 512 descritores
  `CEntityIdentity` de `0x70`; `+0x0` = `CEntityInstance*`). Controllers ficam
  nos índices `1..64` (chunk 0) e cada um guarda `m_hPlayerPawn` (`0x92C`) como
  `CHandle` (índice = `raw & 0x7FFF`). O `EntityReader::scan_players` resolve
  64 controllers → pawns; no smoke em bots deu 10/10 (5v5). `m_entitySpottedState`
  fica em `pawn + 0x1EB8`; `m_bSpotted` em `+8` (absoluto `0x1EC0`) e
  `m_bSpottedByMask` (`uint32[2]`) em `+12` (absoluto `0x1EC4`), confirmado
  observando `spotted`/máscara mudarem durante a partida.
- **Leitura em bloco:** o walker completo (`walk_all`) lê cada bloco de chunk
  (512 × 0x70 = 57.344 bytes) em um único `ReadProcessMemory`, com fallback
  slot a slot; o loop de jogo usa o scan de controllers (só chunk 0 + pawns)
  para não reler o bloco inteiro por tick.

- `dwEntityList` e `dwGameEntitySystem` apontam para o mesmo endereço nesta
  build — confirmado por dois sites independentes (`mov [rip+...], rcx; jmp`
  no init do entity system e `mov rbx, [rip+...]; mov [rip+...], rbx` no
  walker de chunks).
- `dwLocalPlayerPawn` e `dwViewAngles` usam a captura de displacement de um
  site único (o código acessa o global como `[reg + disp]`); o valor final é
  `base + disp`.
- Os patterns vivem em `PATTERN_GLOBALS` / `PATTERN_FIELDS` dentro de
  `tools/build_offsets.py`.

### Mira, arma e times (S1.6–S1.9, runtime-verified)

- **Olho/ângulos:** `C_BaseModelEntity.m_vecViewOffset` = `0xF60` (schema);
  `eye = m_vecAbsOrigin + m_vecViewOffset` (fallback `z+64`).
  `dwViewAngles` = `client + 0x2574BE8` (`dwCSGOInput + 0x688`), lido como
  `QAngle {pitch, yaw, roll}` **apenas para leitura** (nenhuma escrita).
  O sistema operacional recebe só `SendInput` relativo de mouse; a conversão
  usa `counts_per_degree` calibrado (`mouse.counts_per_degree_x/y`).
- **Cadeia da arma ativa:** `C_BasePlayerPawn.m_pWeaponServices` `0x12F0` →
  `CPlayer_WeaponServices.m_hActiveWeapon` `0x60` (CHandle) →
  `C_EconEntity.m_AttributeManager` `0x1290` → `C_AttributeContainer.m_Item`
  `0x50` → `C_EconItemView.m_iItemDefinitionIndex` `0x1BA` (`uint16`).
  Classes usadas pelo humanizer: `7` AK-47, `16`/`60` M4A4/M4A1-S, `9` AWP,
  `40` SSG 08 e o grupo de pistolas (1–4, 30, 32, 36, 61, 63).
- **Ossos:** `scene_node + 0x1C0` aponta para `CTransform[256]` (stride 32 B:
  posição `Vec3` +0, escala +12, quaternion +16). Índices confirmados em
  runtime na 27459479: `4` chest, `6` neck, `7` head; fallback pela origem
  (`+46/+58/+64`) se o osso vier implausível.
- **Times:** `C_BaseEntity.m_iTeamNum` (`0x3E7`, lido como byte): `2` = T,
  `3` = CT; `1` = espectador e `0` = sem time não são alvo. A seleção compara
  o time do alvo com o do pawn local e, com `aim.ignore_teammates=true`
  (default), ignora aliados — o smoke `--verify` passo 6 reporta `lado`,
  `aliados` e `inimigos`.
- **Velocidade do alvo (S2.4 refinamentos):** `C_BaseEntity.m_vecAbsVelocity` =
  offset `1016` (RVA `0x3F8`, 12 bytes, `Vector`, método `schema`, fonte
  CS2OpenDev schema tracker build 27459479) — usado pelo lead de movimento
  (`TargetLead::predict_point`). `m_iIDEntIndex` (`0x370C`), `m_bIsScoped`
  (`0x1ED0`), `m_zoomLevel` (`0x1F60`), `m_fAccuracyPenalty` (`0x1A58`) e
  `m_vecCsViewPunchAngle` (`+0x48`) sustentam triggerbot, scope e RCS.
### WORLD — C4, granadas, armas no chão e regras (S2.2)

- **Curtime:** `dwGlobalVars` → `+0x30` (`GlobalVars.curtime`, manual) é a base
  dos `GameTime_t`; `time_left = m_flC4Blow - curtime`,
  `defuse_left = m_flDefuseCountDown - curtime`,
  `detonação = m_flDetonateTime - curtime`. Se `dwGlobalVars`/curtime faltar, os
  derivados viram `null` no JSON/HUD (nunca inventa timer).
- **Regras:** `dwGameRules` é lido **sempre pelo ponteiro global** (`client +
  dwGameRules`; o ponteiro bate com `cs_gamerules + 0x600`): `m_bFreezePeriod`
  `0x40`, `m_iRoundTime` `0x68`, `m_gamePhase` `0x84`, `m_bMapHasBombTarget`
  `0x99`, `m_bBombPlanted` `0x8C7`, `m_bBombDropped` `0x9A8`,
  `m_iRoundWinStatus` `0x9AC` (offsets absolutos do layout client).
- **C4:** `dwPlantedC4` → `C_PlantedC4*` (nulo fora de plantio): `m_bBombTicking`
  `0x1288`, `m_nBombSite` `0x128C` (0=A, 1=B), `m_flC4Blow` `0x12B8`,
  `m_flTimerLength` `0x12C0`, `m_bBeingDefused` `0x12C4`,
  `m_bCannotBeDefused` `0x12BC`, `m_flDefuseLength` `0x12D4`,
  `m_flDefuseCountDown` `0x12D8`, `m_bBombDefused` `0x12DC`, `m_hBombDefuser`
  `0x12E0`, `m_bHasExploded` `0x12BD`, `m_bC4Activated` `0x12D0`,
  `m_bTenSecWarning` `0x12D1`; origem via `m_pGameSceneNode` → `m_vecAbsOrigin`.
- **Granadas:** `m_designerName` classifica itens (`weapon_hegrenade`,
  `weapon_flashbang`, `weapon_smokegrenade`, `weapon_molotov`,
  `weapon_incgrenade`, `weapon_decoy`) e projéteis (`*_projectile`):
  `C_BaseGrenade.m_bIsLive` `0x126A`, `m_flDetonateTime` `0x1270`,
  `m_hThrower` `0x1290`, `C_BaseCSGrenadeProjectile.m_flSpawnTime` `0x12E8`,
  `m_nBounces` `0x12C8`, `C_SmokeGrenadeProjectile.m_bDidSmokeEffect` `0x1364`.
  Projéteis entram sempre; itens no chão só com `m_hOwnerEntity` inválido.
- **Armas no chão:** entidades `weapon_*` (exceto `weapon_c4` e granadas) com
  `m_hOwnerEntity` (`0x520`) inválido (`0xFFFFFFFF`); label pela tabela de
  `def_index` (`C_EconEntity.m_AttributeManager 0x1290` →
  `C_AttributeContainer.m_Item 0x50` → `C_EconItemView.m_iItemDefinitionIndex
  0x1BA`); origem em `scene + 0xC8`; dormant em `scene + 0x103`.
- **Armadura:** `C_CSPlayerPawn.m_ArmorValue` `0x1F00` (`0..100`, confirmado em
  runtime: 100/0). Campos de `CCSPlayerController` (`0x93C/0x940/0x941`) vieram
  inconsistentes no probe e não são usados.
- **Download/tolerância:** `EntityReader::world_offsets_ok()` valida globais e
  campos WORLD; offsets antigos sem o bloco continuam válidos para o core/ESP
  (o WORLD desliga e o JSON publica `world: null`, sem quebrar o resto).
- **Totais desta build:** 19 globais + 71 campos no `offsets.json`, todos
  `verified: true`; `tools/build_offsets.py --verify` re-deriva os 19 globais e
  confere os 71 campos.

## Cross-check nominal vs catálogo (build 26879581)

`offsets/catalog_reference_26879581.json` guarda só valores nominais do
catálogo interno (sem patterns) para conferência. Resultado nesta build:
20 entradas iguais (14 globais + 6 campos), 5 globais mudaram de posição,
0 ausentes.

| Global | 26879581 | 27459479 | Δ |
|---|---|---|---|
| `dwEntityList` / `dwGameEntitySystem` | `0x27145B0` | `0x2714590` | -32 |
| `dwBuildNumber` | `0x6B2D1C` | `0x6B2D18` | -4 |
| `dwWindowWidth` | `0x9B42D0` | `0x9B42D8` | +8 |
| `dwWindowHeight` | `0x9B42D4` | `0x9B42DC` | +8 |

Quando o jogo atualizar de novo: `build.json` falha no gate de disco → rode o
REA de novo para os sites que sumirem, atualize patterns/build e rode
`build_offsets.py` + `--verify`.
