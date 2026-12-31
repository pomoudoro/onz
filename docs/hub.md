# ONZ Hub — onboarding, tray, updater assinado e instalador (S2.3 + refinamentos v0.2)

`onz-hub` é o launcher do ONZ em **Tauri 2** (Rust + WebView2, UI estática em
`hub/ui/`). Ele cobre o fluxo de onboarding do plano S2.3:
**instalar → checar build → offsets → iniciar CS2 → anexar**, com tray, updater
assinado e instalador Inno Setup `ONZ-Setup-<ver>.exe`. Desde os refinamentos
v0.2 (config v4) o hub também edita as seções novas (mira/visibilidade, humanizer
+ override, RCS, scope com override manual, triggerbot, teclas & panic) e aplica
presets por público (`casual`, `pro`, `streamer`, `rage`).

O contrato read-only continua no `onz-core`: o hub apenas orquestra processos e
arquivos; não abre o jogo, não lê memória e não envia input.

## Layout instalado

```text
{app} = %LOCALAPPDATA%\Programs\ONZ
├─ onz-hub.exe
├─ bin\onz-core.exe
├─ bin\onz-panel.exe
├─ config\default.json
├─ config\presets\{casual,pro,streamer,rage}.json
├─ offsets\builds\27459479\{build.json, offsets.json, schema_fields.json}
├─ LICENSE
├─ README.md
└─ unins000.exe
```

Em desenvolvimento o hub aceita o layout do repositório (`build/x64-release/bin/...`)
ou `ONZ_HUB_ROOT` / `ONZ_INSTALL_DIR` apontando para uma raiz com
`bin/onz-core.exe` ou `offsets/builds` + `config/default.json`.

Logs do hub: `%LOCALAPPDATA%\ONZ\logs\` (`core.out.log`, `core.err.log`,
`panel.out.log`, `panel.err.log`). A UI tem atalhos para abrir config, offsets e
logs no Explorer.

## Onboarding e comandos Tauri

| Etapa | Comando Tauri | O que faz |
|---|---|---|
| 01 Instalação | `hub_state` | Detecta raiz, `onz-core.exe`, `onz-panel.exe`, offsets, build, config resumida, PIDs de `cs2.exe`/core/panel. |
| 02 Build & offsets | `check_build` | Roda `onz-core --version` e, com CS2 aberto, `onz-core --attach` (gate de disco + runtime read-only). Lê `build.json`/`offsets.json`. |
| 02 Offsets | `sync_offsets` | Sem feed: valida os offsets incluídos da build 27459479. Com feed: baixa manifesto Ed25519, verifica assinatura, baixa cada arquivo e confere sha256 antes de gravar. |
| 03 CS2 | `launch_cs2` | Abre `steam.exe -applaunch 730` (fallback `steam://rungameid/730`). |
| 04 Anexar | `attach` | Cria evento Win32 `Local\ONZ_Stop_<pid>_<nanos>`, lança `onz-core.exe --run --stop-event <nome>` e `onz-panel.exe`, com stdout/stderr nos logs. |
| 04 Desanexar | `detach` | Sinaliza o evento; o core sai do loop, solta botões (`release_buttons` + `mouse.release_all()`) e grava stats; fallback `kill` após 2,5 s; `onz-panel` é encerrado. |
| 05 Updater | `check_update` / `install_update` | Consulta o endpoint configurado do `tauri-plugin-updater`; baixa o instalador com verificação minisign e executa o Inno Setup em modo silencioso. |
| Configuração | `get_config` / `save_config` | Lê `default.json` + `local.json` mesclados (sempre em v5, com `presets[]` embutidos; `local.json` v4 tem o resíduo de override elevado para ≥2,5° em memória) e grava o local de forma atômica com backup `local.json.bak`. |
| Presets | `apply_preset` | Valida o nome (`[A-Za-z0-9_-]`), carrega `config/presets/<nome>.json`, valida contra o esquema v5 e grava em `config/local.json` (backup `.bak`). |
| Teclas & panic | `capture_next_key` / `cancel_key_capture` | Captura a próxima tecla/botão com o hub em foco: polling de `GetAsyncKeyState` a cada 6 ms no backend Rust, confere o PID de `GetForegroundWindow()` contra o processo do hub, devolve `CaptureResult { reason, key }` (`key`/`cancel`/`timeout`/`blur`/`reserved`), `Esc` ou o botão **Cancelar** cancela, modificadores (`shift/ctrl/alt`) são testados por último e clique esquerdo/direito retorna `reserved`. Usa `CAPTURE_GEN` para invalidar capturas antigas. |
| Acesso rápido | `open_path` | Abre raiz, config, offsets ou logs no Explorer. |

O fechamento da janela esconde para o **tray** (menu: Abrir ONZ Hub, Jogar agora
(anexar), Desanexar, Sair). Sair pelo tray e `RunEvent::Exit` chamam o mesmo
`stop_runtime` (evento de parada + release de botões + kill dos filhos).

### Parada graciosa no core

`onz-core --stop-event <nome>` (em `--dry-run`/`--run`) abre o evento com
`OpenEventW(SYNCHRONIZE, FALSE, nome)`. O loop e a espera por partida checam
`WaitForSingleObject(h, 0)`; ao sinalizar, `--run` solta os botões, loga
`parada ........ solicitada pelo hub; soltando botoes`, fecha o handle e grava a
sessão. Sem o evento (ou se ele não existir) o comportamento antigo permanece.

## Configuração v5, presets e UI

A UI tem três abas: **Início** (passos 01–05, status da sessão e atividade),
**Configuração** (editor completo) e **Diagnóstico** (tiles de engajamentos,
prova, override humano, segurança, visibilidade, ossos + log).

- **UX do Início (divulgação progressiva):** os cards 01–05 têm cabeçalho
  clicável com chevron, resumo de uma linha e badge. O estado decide o padrão:
  **Instalação** recolhe quando o pacote está completo; **Build & offsets**
  recolhe quando a metadata bate com o alvo (e depois de `check_build` ok),
  mantendo o resumo `build · campos · patch`; **CS2** expande só com o jogo
  aberto; **Sessão** expande só quando `onz-core` está anexado (parado vira
  `parada · CS2 aberto, pronto para anexar` ou `parada · sem core/overlay`);
  **Atualizações** expande só quando há versão disponível, e o estado
  `unreachable` (mensagens `sem atualização acessível`, `updater indisponível`
  ou `falha ao consultar atualização`, por erro HTTP/rede no endpoint ou falha do
  plugin) colapsa para `sem canal` + `canal offline · offsets locais seguem valendo`.
  Transições de estado (CS2 abriu, anexou, update apareceu) descartam o
  expandir/recolher manual anterior e reabrem/fecham sozinhas. **Atividade**
  segue sempre visível na coluna esquerda.
- **Mata-mata (DM):** card no topo da aba Configuração com o toggle **Mata-mata
  (DM): todos os lados**. Ele grava `aim.ignore_teammates=false` e
  `aim.visible_only=false` em `config/local.json` e `show_allies` em
  `config/overlay.json`; o core e o overlay ativos detectam as mudanças de
  arquivo (~400 ms) e aplicam em runtime, sem desanexar/reanexar.
- **Editor v5:** cards Mira (enabled, tick, lead, FOV, osso, alvo, histerese,
  `visible_only`, `visibility_grace_ms`, `max_distance_m`, `bone_mix`,
  `bone_mix_distance_bias`, ignore_teammates), Humanizer (base + perfis por arma,
  `correction_tau_ms`, `duration_jitter_pct`, `arc_pct`, `lock_stop_only` e bloco
  `override_*`), RCS, Scope (`mode`, `zoom`, cooldown/hold/release,
  `respect_manual`, `manual_override_ms`), Triggerbot (inclui
  `defer_when_user_firing`), Teclas & panic (chips das binds ativas, Capturar,
  validação client-side espelhando o parser, Restaurar padrão e datalist dos nomes
  aceitos), Presets, Arquivo e Mouse.
- **Captura de teclas:** o WebView2 não entrega `XButton1`/`XButton2` ao DOM
  (viram navegação), então a captura roda no backend Rust com
  `GetAsyncKeyState` (bits 15 e 0, polling de 6 ms), checando o PID do foreground
  contra o hub. O botão vira **Cancelar** durante a captura; `Esc` cancela; blur,
  timeout (15 s) e botão reservado geram toasts/registro próprios. O parser aceita
  `xbutton1/xbutton2` (+ `x1/x2/mouse4/mouse5`), `mbutton/middle`, teclas de
  navegação/função/letras/dígitos e setas — `up_arrow`/`down_arrow`/`left_arrow`/
  `right_arrow` são normalizadas (remove `_`/`-` e lowercase) antes de casar, e o
  mesmo espelho vale no `keys.cpp` e no validador Rust (teste C++ cobre as 4
  setas).
- **Arquivo e confirmação:** alterações não salvas marcam ponto laranja na aba
  Configuração (`tab.dirty`); aplicar preset, descartar mudanças, carregar padrão
  e carregar preset abrem modal `#confirm-modal` quando há mudanças no formulário.
  O modal de fechamento (`#close-modal`) escolhe entre minimizar para a bandeja e
  sair do ONZ.
- **Validação:** `validate_config` no backend espelha o core — `version: 5`,
  ranges do plano (ex.: `aim.tick_hz` 10..500, `humanizer.correction_tau_ms`
  1..200, `humanizer.override_residual_deg` 0,5..15, `scope.toggle_cooldown_ms`
  20..2000, `triggerbot.delay_ms` 0..1000, `min_hitchance` 0..1) e
  `validate_key_bindings` com as mesmas regras de
  `parse_key_name`/`parse_key_bindings` (rejeita `lbutton`/`rbutton`, exige modo
  `always` quando a tecla é `always`, panic sem `always`).
- **Merge e migração:** `read_config_view` lê o JSON local e mescla sobre os
  defaults v5; `migrate_merged_config` eleva `override_residual_deg` de um
  `local.json` v4 (ou anterior) para pelo menos 2,5° (preserva valores maiores) e
  o resultado aparece como `config v5 · local`. Um `local.json` antigo
  (v1/v2/v3/v4) continua abrindo; o slider do editor vai de 0,5 a 15° (passo
  0,5). `config_summary_from_value` alimenta os chips da aba Início (fov, rcs,
  scope, trigger, visível, mix de ossos, tick).
- **Presets:** o select da aba Configuração lista os 4 presets lidos de
  `config/presets/` (com label, descrição e config completa). **Carregar no
  formulário** preenche o editor sem gravar (o usuário revisa e salva);
  **Aplicar e salvar** chama `apply_preset`, atualiza `config/local.json` com
  backup e recarrega a UI. O preset `rage` usa `always` em mira/triggerbot e
  `visible_only=false`; os demais usam `xbutton2`/`xbutton1` em `hold` e panic
  `end`.
- **Stats v3:** `SessionSummary`/`read_session_summary` expõem os contadores
  novos (`key_release`, `focus`, `panic`, `override`, `visibility`,
  `bone_ticks`, `scope_manual_overrides`, `trigger_denied_weapon`,
  `trigger_denied_user`), mostrados nos tiles do Diagnóstico.

## Feed de offsets assinado (opcional)

O pacote já leva os offsets da build alvo, então o fluxo padrão funciona sem
rede. O campo "Feed assinado de offsets" da UI (ou a variável
`ONZ_OFFSETS_FEED`) aceita a URL de um manifesto no formato:

```json
{
  "payload_b64": "<base64 do payload>",
  "signature": "<base64 Ed25519 de 64 bytes>"
}
```

Payload (JSON UTF-8):

```json
{
  "schema": 1,
  "build": 27459479,
  "files": {
    "builds/27459479/build.json": "<sha256>",
    "builds/27459479/offsets.json": "<sha256>",
    "builds/27459479/schema_fields.json": "<sha256>"
  }
}
```

- A pubkey Ed25519 (32 bytes em hex) está em `hub/src-tauri/src/lib.rs`
  (`OFFSETS_PUBKEY_HEX = 6d92ad4028e8ee5ee49da3ea440285ef2fcfecdca651c9460baf3ac42d3c4cab`).
- A chave privada fica **fora do repositório**, por padrão em
  `%LOCALAPPDATA%\onz\keys\offsets_signing.key` (32 bytes raw).
- `tools/sign_offsets_feed.py` lê `offsets/builds/<build>/`, gera
  `dist/offsets-feed/offsets-manifest.json` assinado e copia os arquivos para
  `builds/<build>/` ao lado do manifesto; publique esse diretório em qualquer
  hospedagem estática/HTTPS.
- O hub recusa caminhos absolutos/`..` no manifesto, exige schema 1 e só grava
  depois de baixar e validar o sha256 de todos os arquivos.

## Updater assinado

Configuração em `hub/src-tauri/tauri.conf.json`:

- `plugins.updater.pubkey`: pubkey minisign gerada por `npx tauri signer generate`
  (chave privada em `%LOCALAPPDATA%\onz\keys\hub_updater.key`, fora do repo).
- `plugins.updater.endpoints`: `https://github.com/pomoudoro/onz/releases/latest/download/latest.json`.

Fluxo do `install_update`:

1. `updater.check()` busca o `latest.json` e compara versões.
2. `update.download(...)` baixa o artefato e valida a assinatura minisign contra a
   pubkey configurada (o `-SignUpdate` assina com `--app-version 0.2.0`).
3. O hub para core/panel, grava o instalador verificado em
   `%TEMP%\ONZ\ONZ-Setup-<ver>.exe`, executa-o com as flags do Inno Setup
   (`/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-`) e encerra o hub para liberar
   os arquivos.

`tools/package_release.ps1 -SignUpdate` gera `dist/ONZ-Setup-0.2.0.exe`,
`dist/ONZ-Setup-0.2.0.exe.sig` e `dist/latest.json`:

```json
{
  "version": "0.2.0",
  "notes": "...",
  "pub_date": "2026-12-30T...",
  "platforms": {
    "windows-x86_64": {
      "signature": "<conteudo do .sig>",
      "url": "https://github.com/pomoudoro/onz/releases/download/v0.2.0/ONZ-Setup-0.2.0.exe"
    }
  }
}
```

Chaves/ambiente:

```powershell
# gerar par novo (a privada fica fora do repo; cole a publica em tauri.conf.json)
npx tauri signer generate -p "<senha>" -w "$env:LOCALAPPDATA\onz\keys\hub_updater.key"
# empacotar + assinar
$env:TAURI_SIGNING_PRIVATE_KEY_PATH = "$env:LOCALAPPDATA\onz\keys\hub_updater.key"
$env:TAURI_SIGNING_PRIVATE_KEY_PASSWORD = "<senha>"
.\tools\package_release.ps1 -SignUpdate
```

> **Chave vigente (31/12/2026):** o par minisign foi rotacionado (key id
> `6150F60FC6D1E4E3`); a pubkey em `tauri.conf.json` confere com
> `hub_updater.key.pub`. A chave privada criptografada e a senha ficam em
> `%LOCALAPPDATA%\onz\keys\` fora do repositório; as chaves anteriores ficaram
> como `.old` apenas localmente.

> **Canal público:** o repositório `pomoudoro/onz` e a release `v0.2.0` são
> públicos. O `latest.json` é gravado em UTF-8 sem BOM pelo gerador
> (`tools/package_release.ps1 -SignUpdate`), o instalador `v0.2.0` foi gerado a
> partir de `main` após as correções do S2.1.1 e o endpoint
> `releases/latest/download/latest.json` responde 200 sem token. Foram
> conferidos o manifesto, a assinatura minisign contra a pubkey embutida, o
> `.sig` e o instalador silencioso; o download/instalação automática de uma
> versão futura pela UI do updater não foi exercitado ponta a ponta (a versão
> atual é a mesma do manifesto).

## Instalador Inno Setup

`installer/onz.iss`:

- per-user (`PrivilegesRequired=lowest`), `DefaultDirName={localappdata}\Programs\ONZ`;
- x64 (`ArchitecturesAllowed=x64compatible`), Windows 10+;
- português do Brasil + inglês; wizard moderno; licença GPL-3.0 exibida;
- atalhos no Menu Iniciar e opção de atalho na área de trabalho;
- instala hub, bin, config default, presets (`config\presets\*.json`), offsets
  27459479, LICENSE e README;
- **não** inclui `config/local.json` nem `stats/`, então atualizações preservam
  config calibrada e estatísticas do usuário; o instalador sobrescreve
  `config/default.json`, os presets e os binários;
- desinstalador remove os arquivos instalados, `config/local.json`,
  `config/local.json.bak` e `stats/`, além dos diretórios vazios (incluindo
  `config\presets`).

Compilar (o `tools/package_release.ps1` localiza o ISCC automaticamente):

```powershell
winget install --id JRSoftware.InnoSetup --scope user --silent
.\tools\package_release.ps1
```

Flags silenciosas usadas nos testes: `/VERYSILENT /SUPPRESSMSGBOXES /NORESTART
/NOICONS /DIR="<dir>" /LOG="<log>"`; desinstalar: `unins000.exe /VERYSILENT
/SUPPRESSMSGBOXES /NORESTART`.

## Build do hub

Requisitos: Node/npm, Rust (`%USERPROFILE%\.cargo\bin`), WebView2 Runtime e o
toolchain MSVC/Windows SDK do `tools/devshell.ps1`.

```powershell
# build C++ + hub + stage + instalador + assinatura
.\tools\package_release.ps1 -SignUpdate

# só o hub (a partir de hub/)
. ..\tools\devshell.ps1
$env:Path = "$env:USERPROFILE\.cargo\bin;$env:Path"
npm install
npm run build        # tauri build --no-bundle -> src-tauri\target\release\onz-hub.exe

# testes Rust (inclui manifesto assinado + feed HTTP local)
cd src-tauri
cargo test --release
```

Teste opcional com a chave privada real do feed (fora do repo):

```powershell
python tools\sign_offsets_feed.py
$env:ONZ_TEST_SIGNED_MANIFEST = (Resolve-Path dist\offsets-feed\offsets-manifest.json).Path
cargo test --release --manifest-path hub\src-tauri\Cargo.toml verifies_manifest
```

## Evidências verificadas (30/12/2026)

| Checagem | Resultado |
|---|---|
| `onz-core --verify --soak 2` (repo, 0.2.0) | gate disco/runtime ok, 7/7 PASS, `SMOKE OK` |
| `--stop-event` no `--dry-run` (evento nomeado sinalizado) | saiu em ~14 ms com release de botões |
| `cargo test --release` no hub (com `ONZ_TEST_SIGNED_MANIFEST`) | **8/8 PASS**: manifesto válido/adulterado/chave errada, feed HTTP local baixa+valida sha256+grava, paths `..`/absolutos recusados, build 27459479 detectada, assinatura real conferida contra a pubkey embutida, validação do config v5 (aceita default, rejeita residual 0,25/20 e valores/bindings inválidos), presets v5 válidos + migração v3/v4→v5 (0,25→2,5; 3,0 preservado), escrita atômica do local com backup `.bak` |
| `tools/sign_offsets_feed.py` | pubkey `6d92ad40…`, build 27459479, 3 arquivos assinados |
| `tools/package_release.ps1 -SignUpdate` | stage 14 arquivos/15,0 MB (inclui `config\presets\*.json`); `ONZ-Setup-0.2.0.exe` 5,3 MB; `.sig` + `latest.json` gerados; `signature` do `latest.json` == `.sig` |
| Instalação silenciosa em dir temp (v4/presets) | exit 0; layout completo (`onz-hub.exe`, `bin/onz-core.exe`, `bin/onz-panel.exe`, `config/default.json`, `config/presets/{casual,pro,streamer,rage}.json`, `offsets/builds/27459479/*`, LICENSE, README, unins000) |
| `onz-core.exe --version` instalado | `onz-core 0.2.0` |
| `onz-core.exe --verify --soak 1` a partir do layout instalado | gate + offsets resolvidos na instalação, 7/7 PASS, `SMOKE OK` |
| `onz-core.exe --dry-run --preset casual --duration 2` no layout instalado | preset resolvido em `config\presets\casual.json`; 245 ticks, 0 falhas de leitura, `osso=head visivel=sim`, 0 sends (dry-run) |
| Reinstalação silenciosa sobre instalação existente | exit 0; `stats/last-session.json` preservado |
| QA visual da UI v4 (4ª build do hub, 30/12) | abas Início (cards 01–05, Sessão, Atividade, chip `config v4 · local`), Configuração (todos os cards v4 + select de 4 presets) e Diagnóstico (tiles de engajamentos/prova/override/segurança/visibilidade/ossos + log) conferidas em tela; as capturas antigas da 1ª build (`qa-hub-01..05`) foram removidas do repo |
| Hub instalado: `check_build` com CS2 em partida (pid 17320) | `build validada em runtime: Build 27459479 validada em disco + runtime (attach read-only ok)` — ver `docs/validation/hub-s2.3-installed-build.png` |
| Hub instalado: anexar | `onz-core` + `onz-panel` vivos; core logou `attach ....... ok pid 17320`, `acesso 0x1010`, `runtime gate . build ok signOnState=6`, `modo=live`, guarda de foco; UI `ANEXADO` — ver `hub-s2.3-attached.png` |
| Hub instalado: desanexar | core logou `parada ........ solicitada pelo hub; soltando botoes`, encerrou sessão de 24,6 s/3070 ticks/0 falhas de leitura, 0 sends (CS2 desfocado/suprimido), gravou stats; core e panel encerrados, hub permaneceu |
| Hub: verificar atualização (estado S2.3, antes da publicação) | na S2.3 o repo era privado e o GET anônimo do `latest.json` retornava 404 → mensagem honesta `sem atualização acessível no canal de releases: Could not fetch a valid release JSON from the remote` (estado `unreachable`/`sem canal`); após a publicação o endpoint responde 200 (ver seção de publicação em `validation.md`) |
| Desinstalação silenciosa | exit 0; diretório de instalação removido por completo (incluindo `stats/`, sem `local.json` no teste) |
| Hub v0.2: `ctest` + `cargo test` + `npm run build` (30/12) | `ctest` 1/1 (`onz_core_tests`, 7 grupos, inclui `up_arrow`/`down_arrow`/`left_arrow`/`right_arrow`), `cargo test --release` **8/8 PASS** com `ONZ_TEST_SIGNED_MANIFEST` (inclui validação de setas com underscore), `node --check hub/ui/app.js` exit 0 e hub rebuildado |
| Hub v0.2: captura de teclas (input sintético `mouse_event`/`keybd_event` com o hub em foco) | `xbutton2` manteve o campo e acendeu dirty; `h` capturou no triggerbot; `Esc` cancelou sem alterar; clique esquerdo em área neutra devolveu `reserved` com toast; **Restaurar padrão** voltou `xbutton1`; **Descartar mudanças** abriu o modal e restaurou o formulário; log registrou os motivos de captura |
| Hub v0.2: UX dos cards do Início | 01/02 recolhidos com pacote/build ok, 03 CS2 expandido com jogo aberto, 04 Sessão recolhida (`parada · CS2 aberto, pronto para anexar`) e expansível/recolhível por clique, 05 Atualizações recolhida em `não checado` e depois do check offline em `sem canal`/`canal offline · offsets locais seguem valendo` (o badging `unreachable` do S2.1.1 também cobre `updater indisponível` e `falha ao consultar atualização`); capturas em `docs/validation/hub-v0.2-{inicio,teclas,diag,confirm}.png` |
| Reempacote v0.2 (UX/keybinds, 30/12) | `tools/package_release.ps1 -SignUpdate`: stage 14 arquivos/15,1 MB com `config\presets\*.json`; `ONZ-Setup-0.2.0.exe` 5,3 MB (sha256 `0C430BF7…`) assinado; `.sig` + `latest.json` com assinatura idêntica; hub do stage == `target\release\onz-hub.exe` (sha256 `A56DB09B…`) |
| Instalação silenciosa em dir temp (pacote novo) | exit 0; 15 arquivos; presets presentes; `onz-hub.exe` instalado == stage (sha256); `onz-core 0.2.0`; `--verify --soak 1` 7/7 PASS `SMOKE OK`; desinstalação exit 0 removeu o diretório |
| Instalação silenciosa sobre `%LOCALAPPDATA%\Programs\ONZ` | exit 0; `config\local.json` e `stats\last-session.json` preservados (sha256 idênticos); `config\presets\{casual,pro,streamer,rage}.json` presentes; `onz-hub.exe` instalado == stage (sha256); `local.json` v3 calibrado (`fov 8.0`) preservado |
| Hub instalado (novo pacote) | abriu em `Início` com os cards v0.2 (01/02 recolhidos, 03 CS2 expandido, 04/05 recolhidos) — `docs/validation/hub-v0.2-installed.png` |
| Reempacote v0.2 (config v5/suavidade, 30/12) | `ctest` 1/1 PASS (7 grupos, inclui migração v4→v5 e perfil em sino), `cargo test --release` **8/8 PASS** (v5), `node --check hub/ui/app.js` exit 0; stage 14 arquivos/15,1 MB; `ONZ-Setup-0.2.0.exe` 5.531.315 bytes (sha256 `D47E1009…`), `.sig` + `latest.json` com assinatura idêntica; hub do stage == release (sha256 `A3CAEB06…`) |
| Instalação silenciosa em dir temp (v5) | exit 0; 15 arquivos; presets v5 (casual/pro/rage residual 2,5; streamer 3,0); `onz-hub.exe` == stage; `onz-core --verify --soak 1` 7/7 PASS `SMOKE OK`; `--dry-run --preset casual --duration 2` 250 ticks/0 falhas; desinstalação removeu o diretório |
| Sobre-instalação em `%LOCALAPPDATA%\Programs\ONZ` (v5) | exit 0; `config\local.json` (v4, residual 0,25) e `stats\last-session.json` preservados (sha256 idênticos); `config/default.json` e presets atualizados para v5; hub instalado == stage |
| Hub instalado v5 com `local.json` v4 real | abriu e migrou em memória: Configuração mostrou `Resíduo takeover 2.50°`, `Janela takeover 80 ms`, `Pausa takeover 300 ms` (origem `config/local.json`, estado `SALVO`) — `docs/validation/hub-v0.2-v5-{installed,config,diag}.png`; `onz-core --run --config` com o mesmo `local.json` logou `humanizer .... ... override=sim(acum 2.5deg/80ms pausa 300ms) graca=100ms` |
| Reempacote v0.2 (S2.4 strings neutras, 30/12) | `ctest` 1/1 PASS, `cargo test --release` **8/8 PASS**, `node --check hub/ui/app.js` exit 0; `npm run build` (Tauri `--no-bundle`) ok; `\bESP\b` = 0 em `onz-panel.exe`, `onz-hub.exe` e `hub/ui/index.html`; stage 14 arquivos/15,11 MB; `ONZ-Setup-0.2.0.exe` 5 530 635 bytes (sha256 `CB56B34B…`), `.sig` + `latest.json` com assinatura idêntica; hub do stage == release (sha256 `B9DCF5F4…`), painel do stage == build (`782D7522…`); auditoria S2.4 `clean` em [hardening.md](hardening.md) |
| Instalação silenciosa em dir temp (S2.4) | exit 0; 15 arquivos; 4 presets v5; `onz-hub.exe` e `bin\onz-panel.exe` == stage; `onz-core --verify --soak 1` 7/7 PASS `SMOKE OK`; `--dry-run --preset casual --duration 2` 250 ticks/0 falhas/0 sends; desinstalação exit 0 removeu o diretório |
| Sobre-instalação em `%LOCALAPPDATA%\Programs\ONZ` (S2.4) | exit 0; `config\local.json` (v4 em disco, sha256 `4E2D1E6D…`) e `stats\last-session.json` (sha256 `00C93FFA…`) preservados idênticos; `onz-hub.exe`, `bin\onz-core.exe`, `bin\onz-panel.exe`, `config/default.json` e presets iguais ao stage |

### Correções S2.1.1 (30/12/2026)

- **Job Object no hub:** `spawn_attach` cria um Job com
  `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` e atribui `onz-core` e `onz-panel`; se o
  hub morrer/crashar sem `stop_runtime`, o fechamento do handle encerra os
  filhos órfãos (`Win32_System_JobObjects` em `windows-sys`).
- **Validação espelhada:** `validate_config` cobre `aim` completo
  (`hysteresis`, margem, `distance_switch_ratio`, `hp_switch_margin`), `mouse`
  (sensibilidade, eixos, contagem por grau, `calibrated` exige cpd > 0,
  `calibrated_at`, `calibration_build`), `humanizer.seed`/`lost_grace_ms`/
  `correction_gain`/`base`/`weapons.*` (6 armas, 12 campos, min ≤ max) e
  `stats.dir`, com testes Rust de regressão.
- **Updater na UI:** `app.js` classifica `updater indisponível` e
  `falha ao consultar atualização` como `unreachable` (toast warn e estado
  `sem canal`), não só `sem atualização acessível`.
- **`latest.json`:** `tools/package_release.ps1` grava com
  `File.WriteAllText` + `UTF8Encoding($false)`; conferido em Windows PowerShell
  5.1 (primeiro byte `7B`, sem `EF BB BF`).
- **Evidência:** `ctest` 1/1 (9 grupos), `cargo test --release` 8/8, `npm run
  build` (Tauri `--no-bundle`) ok, `node --check hub/ui/app.js` exit 0; ver
  [validation.md](validation.md) seção S2.1.1.

### Limites do que foi verificado

- **Updater ponta a ponta:** o endpoint público, o `latest.json` UTF-8 sem BOM,
  a assinatura minisign contra a pubkey embutida, o `.sig` e o instalador Inno
  silencioso foram verificados. O download/instalação automática de uma versão
  futura disparado pela UI do updater não foi exercitado ponta a ponta porque a
  versão atual (`0.2.0`) é a mesma do manifesto; o canal está pronto para a
  próxima versão.
- **Tray:** o menu/ícone compila e o app roda sem erro, mas clique nos itens do
  tray não foi automatizado; anexar/desanexar foi exercitado pela UI.
- **Input ao vivo pelo hub:** no teste de anexar pelo hub o CS2 estava
  desfocado/minimizado (guarda de foco suprimiu SendInput, 0 sends). A validação
  de mira/RCS/scope/triggerbot com input real é a evidência S2.3 de
  `docs/validation.md`; o hub só orquestra os mesmos binários.
- **Captura de teclas físico vs sintético:** o QA da captura usou input
  sintético (`mouse_event`, `keybd_event` e `SendKeys`) com o hub em foco — valida
  o polling de `GetAsyncKeyState`, o filtro de foreground por PID e o fluxo de
  UI, mas não um clique/tecla de hardware físico nem o comportamento de
  `XButton1`/`XButton2` em mouse real; a lógica de captura é a mesma.
- **Painel:** `onz-panel.exe` instalado é o overlay ESP atual (S2.1/S2.3, sem
  abas ImGui completas); o hub o inicia como processo separado.
- **Assinatura Authenticode:** o instalador não tem certificado de código
  (SmartScreen pode avisar); a assinatura do updater é a minisign/Ed25519 do
  Tauri, separada.

## Arquivos

```text
hub/package.json, package-lock.json     Tauri CLI 2 (devDependency local)
hub/ui/{index.html,styles.css,app.js}   UI estática ONZ (tema tomate #FF4B2E)
hub/src-tauri/Cargo.toml, Cargo.lock    onz-hub (Rust)
hub/src-tauri/src/lib.rs                comandos, layout, feed assinado, updater, tray
hub/src-tauri/tauri.conf.json           janela, CSP, pubkey/endpoint do updater
hub/src-tauri/capabilities/default.json permissões core:default
hub/src-tauri/icons/*                   ícones gerados de hub/app-icon.png
installer/onz.iss                       instalador Inno Setup per-user
tools/package_release.ps1               build + stage + ISCC + assinatura/latest.json
tools/sign_offsets_feed.py              manifesto Ed25519 do feed de offsets
docs/validation/hub-s2.3-*.png          capturas da UI instalada (S2.3)
docs/validation/hub-v0.2-*.png          capturas da UI v0.2 (Início recolhido, Teclas & panic, Diagnóstico, modal, hub instalado)
docs/hardening.md                       auditoria S2.4 (scanner read-only, strings neutras, zero telemetria, evidências)
docs/checklist-melhorias.md             checklist do lote v0.2/config v4 (core, hub, presets, testes, pacote)
```
