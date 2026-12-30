# ONZ Hub — onboarding, tray, updater assinado e instalador (S2.3)

`onz-hub` é o launcher do ONZ em **Tauri 2** (Rust + WebView2, UI estática em
`hub/ui/`). Ele cobre o fluxo de onboarding do plano S2.3:
**instalar → checar build → offsets → iniciar CS2 → anexar**, com tray, updater
assinado e instalador Inno Setup `ONZ-Setup-<ver>.exe`.

O contrato read-only continua no `onz-core`: o hub apenas orquestra processos e
arquivos; não abre o jogo, não lê memória e não envia input.

## Layout instalado

```text
{app} = %LOCALAPPDATA%\Programs\ONZ
├─ onz-hub.exe
├─ bin\onz-core.exe
├─ bin\onz-panel.exe
├─ config\default.json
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

> **Limite atual:** o repositório `pomoudoro/onz` é privado e ainda não tem
> release com `latest.json`. O endpoint público do updater responde sem JSON
> válido; a UI mostra "sem canal" e os offsets incluídos continuam funcionando.
> Para ativar updates em produção é preciso publicar uma release com
> `ONZ-Setup-<ver>.exe` e `latest.json` acessíveis (releases públicas, ou trocar
> o endpoint por um canal autenticado). O check/instalação contra uma release
> pública real não foi exercitado nesta rodada; o que foi verificado está na
> seção de evidências.

## Instalador Inno Setup

`installer/onz.iss`:

- per-user (`PrivilegesRequired=lowest`), `DefaultDirName={localappdata}\Programs\ONZ`;
- x64 (`ArchitecturesAllowed=x64compatible`), Windows 10+;
- português do Brasil + inglês; wizard moderno; licença GPL-3.0 exibida;
- atalhos no Menu Iniciar e opção de atalho na área de trabalho;
- instala hub, bin, config default, offsets 27459479, LICENSE e README;
- **não** inclui `config/local.json` nem `stats/`, então atualizações preservam
  config calibrada e estatísticas do usuário; o instalador sobrescreve
  `config/default.json` e os binários;
- desinstalador remove os arquivos instalados, `config/local.json` e `stats/`,
  além dos diretórios vazios.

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
| `cargo test --release` no hub | 5/5 PASS: manifesto válido/adulterado/chave errada, feed HTTP local baixa+valida sha256+grava, paths `..`/absolutos recusados, build 27459479 detectada, e assinatura real (`ONZ_TEST_SIGNED_MANIFEST`) conferida contra a pubkey embutida |
| `tools/sign_offsets_feed.py` | pubkey `6d92ad40…`, build 27459479, 3 arquivos assinados |
| `tools/package_release.ps1 -SignUpdate` | stage 10 arquivos/14,7 MB; `ONZ-Setup-0.2.0.exe` 5,2 MB; `.sig` + `latest.json` gerados; pubkey do config == `.pub` do par; `signature` do `latest.json` == `.sig` |
| Instalação silenciosa em dir temp | exit 0; layout completo (`onz-hub.exe`, `bin/onz-core.exe`, `bin/onz-panel.exe`, `config/default.json`, `offsets/builds/27459479/*`, LICENSE, README, unins000) |
| `onz-core.exe --version` instalado | `onz-core 0.2.0` |
| `onz-core.exe --verify --soak 1` a partir do layout instalado | gate + offsets resolvidos na instalação, 7/7 PASS, `SMOKE OK` |
| Reinstalação silenciosa sobre instalação existente | exit 0; `stats/last-session.json` preservado |
| Hub instalado: `check_build` com CS2 em partida (pid 17320) | `build validada em runtime: Build 27459479 validada em disco + runtime (attach read-only ok)` — ver `docs/validation/hub-s2.3-installed-build.png` |
| Hub instalado: anexar | `onz-core` + `onz-panel` vivos; core logou `attach ....... ok pid 17320`, `acesso 0x1010`, `runtime gate . build ok signOnState=6`, `modo=live`, guarda de foco; UI `ANEXADO` — ver `hub-s2.3-attached.png` |
| Hub instalado: desanexar | core logou `parada ........ solicitada pelo hub; soltando botoes`, encerrou sessão de 24,6 s/3070 ticks/0 falhas de leitura, 0 sends (CS2 desfocado/suprimido), gravou stats; core e panel encerrados, hub permaneceu |
| Hub: verificar atualização | sem release pública no repo privado → mensagem honesta `sem atualização acessível no canal de releases: Could not fetch a valid release JSON from the remote` |
| Desinstalação silenciosa | exit 0; diretório de instalação removido por completo (incluindo `stats/`, sem `local.json` no teste) |

### Limites do que foi verificado

- **Updater ponta a ponta:** o download/instalação via `latest.json` de uma
  release pública não foi exercitado (repo privado, sem release). Foram
  verificados: pubkey ↔ par de chaves, assinatura do instalador (`--app-version`),
  formato do `latest.json`, e o instalador Inno silencioso que o fluxo executa.
- **Tray:** o menu/ícone compila e o app roda sem erro, mas clique nos itens do
  tray não foi automatizado; anexar/desanexar foi exercitado pela UI.
- **Input ao vivo pelo hub:** no teste de anexar pelo hub o CS2 estava
  desfocado/minimizado (guarda de foco suprimiu SendInput, 0 sends). A validação
  de mira/RCS/scope/triggerbot com input real é a evidência S2.3 de
  `docs/validation.md`; o hub só orquestra os mesmos binários.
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
docs/validation/hub-s2.3-*.png          capturas da UI instalada
```
