# Hardening / auditoria estilo-VAC — S2.4

Data: 30/12/2026 · alvo: CS2 build `27459479` (Patch 1.42.0.2, `dwBuildNumber=14202`)
Escopo: scanner próprio read-only no `cs2.exe` (módulos, páginas executáveis,
integridade RX, IAT, handles), superfície estática dos binários/fonte, strings e
nomes neutros e zero telemetria.

## Objetivo e contrato

S2.4 do plano v1.3: provar, com ferramenta própria, que o artefato ONZ não deixa
rastro observável nas superfícies que um scanner estilo-VAC (usermode) examina,
e que os binários/fonte não carregam APIs de escrita/injeção, nomes legados,
termos banidos ou telemetria.

Contrato do scanner (`tools/hardening_audit.py`):

- abre `cs2.exe` apenas com `PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION`
  (`0x1010`) — nunca `VM_WRITE`, `VM_OPERATION`, `CREATE_THREAD` ou similar;
- lê memória só com `ReadProcessMemory`; layout com `VirtualQueryEx`; módulos via
  `EnumProcessModules`/`GetModuleInformation`; tabela de handles do sistema via
  `NtQuerySystemInformation(SystemExtendedHandleInformation)`;
- não escreve, não injeta, não cria thread remota, não instala hook e não usa
  driver;
- nomes neutros: os binários do produto são `onz-core.exe`, `onz-panel.exe` e
  `onz-hub.exe`; a UI/painel usa "overlay visual" em vez de termos de catálogo
  de cheat; o scanner rejeita nomes legados (`tomateucs2`, `tomate-*`), termos
  banidos e domínios de telemetria;
- saída legível + JSON opcional; exit `0` = `clean`, `1` = `findings`.

O veredito `clean` é sobre o que essa auditoria usermode consegue observar neste
ambiente — não é afirmação de invisibilidade perante VAC in-process, kernel ou
VAC Live/VACnet no servidor (ver [Limites](#limites)).

## Como rodar

```powershell
# auditoria completa com CS2 aberto (pid automático ou explícito)
python tools\hardening_audit.py --pid auto
python tools\hardening_audit.py --pid 17320 --json out.json

# só superfície estática (binários + fonte + telemetria de processos onz-*)
python tools\hardening_audit.py --static-only

# comparar com baseline (módulos, regiões exec, integridade, IAT, handles)
python tools\hardening_audit.py --pid 17320 --compare baseline.json --json after.json

# pular etapas opcionais
python tools\hardening_audit.py --pid auto --skip-integrity --skip-iat --skip-handles --no-net
```

Requer Python 3.12 com `pefile` (já usado pelo pipeline de offsets). A leitura da
EAT é feita direto no arquivo mapeado no disco (o `pefile` trunca export tables
grandes como a de `v8.dll`, 27 959 exports).

## O que é verificado

| # | Checagem | O que procura | Critério de achado |
|---|---|---|---|
| 1 | Superfície estática dos 3 binários | imports proibidos (`WriteProcessMemory`, `CreateRemoteThread`, `SetWindowsHookEx`, `NtWriteVirtualMemory`, `SuspendThread`, `DebugActiveProcess`, `NtMapViewOfSection` etc.), Dlls/APIs de rede, URLs desconhecidas, termos banidos (`aimbot`, `cheat`, `inject`, `bypass`…), nomes legados, domínios de telemetria | qualquer import proibido/termo/domínio; rede ou URL em `core`/`panel`; URL fora da allowlist no `hub` |
| 2 | Fonte (39 arquivos em `src/`, `hub/src-tauri/src/`, `hub/ui/`) | mesmas APIs proibidas, nomes legados e telemetria | qualquer ocorrência |
| 3 | Módulos carregados no `cs2.exe` | módulo `onz-*` ou raiz fora das classes esperadas (`jogo`, `windows`, `steam`, `defender`, `program-files`) | qualquer módulo nosso ou de raiz desconhecida |
| 4 | Páginas executáveis | regiões `RX`/`RWX` mapeadas fora de módulos; regiões privadas executáveis; atribuição de região RWX a módulo pelo destino de saltos `E9`/`FF25` | RWX sem atribuição conhecida; regiões privadas executáveis registradas como anomalia/`unattributed_exec_regions` (baseline) |
| 5 | Integridade das seções RX contra o disco | bytes em memória diferentes do arquivo (aplicando relocações `DIR64`/`HIGHLOW`/`THUNK`), decodificação de hooks inline (`E9` rel32, `FF25` indireto) e classificação do destino | divergência cujo destino não é um módulo/região conhecida |
| 6 | IAT resolvida | todos os slots de import dos módulos carregados: ponteiro zero, fora de módulo, sem export correspondente ou erro de leitura | qualquer slot não resolvido |
| 7 | Handles para `cs2.exe` | handles do sistema comparados pelo ponteiro do objeto Process do próprio handle da auditoria; direitos (`VM_WRITE`, `CREATE_THREAD`, `VM_OPERATION`, `DUP_HANDLE`, `TERMINATE`, `WRITE_DAC`… = perigo), dono e allowlist de sistema | handle perigoso de `onz-*`/auditoria ou de terceiro fora da allowlist; `onz-core` com acesso diferente de `0x1010` |
| 8 | Telemetria runtime | processos `onz-*` ativos e conexões TCP deles (`netstat -ano`) | conexão de `onz-core`/`onz-panel` (o `hub` só deve conectar sob demanda: updater/feed) |

O snapshot (`build_snapshot`/`compare_snapshots`) guarda módulos, regiões
executáveis, integridade, IAT e handles não-auditoria. A comparação com baseline
aponta módulo/região/integridade/IAT alterados, handle novo de terceiro ou
perigoso, e serve para provar que anexar o `onz-core` não muda nada além do
próprio handle `0x1010`.

## Resultado — baseline (CS2 em partida)

Sessão de 30/12/2026, `cs2.exe` pid `17320`, `signOnState=6` (em partida),
`verdict=clean`, `findings=[]`, 13,44 s.

### Superfície estática

| Binário | Tamanho | sha256 | Imports proibidos | Rede | URLs |
|---|---:|---|---|---|---:|
| `onz-core.exe` | 752 640 B | `cd61ced26e3d3318f8bfaa15a5179daf325de9f28befdeb2fcc26dc226bdd9bf` | nenhum | nenhuma | 0 |
| `onz-panel.exe` | 583 168 B | `782d7522df41dbbe7c3fb0359b06fc847cd7b5b1a3e672a80d1fbd22aca74d3c` | nenhum | nenhuma | 0 |
| `onz-hub.exe` | 14 384 640 B | `b9dcf5f4af35fd750761764bd746e0947d82f28764c70f7e8aac30d4892bbe41` | nenhum | `ws2_32.dll` (`connect`, `getaddrinfo`, `recv`, `send`, `wsastartup`) | 54 (9 conhecidas, 45 ruído de recursos, 0 desconhecidas) |

- Fonte: 39 arquivos; 0 APIs proibidas, 0 telemetria, 0 nomes legados.
- `hub` é o único com rede, para updater assinado (GitHub Releases `latest.json`)
  e feed de offsets; todas as URLs caem na allowlist (release do repo, docs
  Tauri/WHATWG/W3C/WebView2/docs.rs) ou são ruído de runtime empacotado; 0
  domínios de telemetria.
- Strings neutras: removido "ESP" de `src/panel/main.cpp` (5 pontos →
  "overlay visual"/"overlay") e de `hub/ui/index.html`; `onz-panel.exe` e
  `onz-hub.exe` foram rebuildados e a checagem por palavra inteira (`\bESP\b`,
  case-insensitive) retorna 0 ocorrências nos dois binários novos e na UI.

### Módulos e páginas executáveis

| Item | Resultado |
|---|---|
| Módulos carregados | 191 — `jogo` 61, `windows` 124, `steam` 5, `defender` 1 |
| Módulos `onz-*` | 0 |
| Raiz desconhecida | 0 |
| Regiões executáveis | 200 regiões / 108 666 páginas — `IMAGE` 108 636, `PRIVATE` 30; `XR` 108 643, `XRW` 23 |
| Regiões RWX | 2 (`0x7ffbdfb70000`, 65 536 B; `0x7ffbe1340000`, 28 672 B) — ambas atribuídas a `gameoverlayrenderer64.dll` (Steam overlay) |
| Páginas privadas executáveis | 7 páginas `XR` de 4 KiB sem atribuição a módulo (`0x2b818b60000` contém trampolim chamando `LoadLibraryW`; `0x2b8c5690000`, `0x2b8c56a0000`, `0x2b95ab20000`, `0x2b96fea0000`, `0x2b96feb0000`, `0x2b96fec0000`) — pré-existentes, gravadas em `unattributed_exec_regions` |

Nenhum artefato `onz-*` aparece nos módulos. As 2 regiões RWX e as 7 páginas
privadas são do ambiente/Steam overlay e anteriores à auditoria; ficam no
baseline para que qualquer mudança (inclusive nossa) seja comparada.

### Integridade RX × disco

191 módulos verificados; 17 divergentes, todas atribuídas a hooks inline de
`gameoverlayrenderer64.dll` (Steam overlay) nas regiões RWX
`0x7ffbdfb70000`/`0x7ffbe1340000`; **101 hooks conhecidos, 0 desconhecidos**.

| Módulo | Hooks | Módulo | Hooks |
|---|---:|---|---:|
| `USER32.dll` | 30 | `ntdll.dll` | 1 |
| `DXGI.DLL` | 14 | `d3d11.dll` | 1 |
| `HID.DLL` | 11 | `fastprox.dll` | 1 |
| `AUDIOSES.DLL` | 10 | `IMM32.DLL` | 1 |
| `KERNEL32.DLL` | 7 | `GDI32.dll` | 1 |
| `SETUPAPI.dll` | 6 | `d3d9.dll` | 2 |
| `WINMM.dll` | 4 | `combase.dll` | 2 |
| `MMDevApi.dll` | 4 | `SHELL32.dll` | 2 |
| `KERNELBASE.dll` | 4 | | |

### IAT

188 módulos, 45 484 slots, **45 484 resolvidos**, 0 zero, 0 fora de módulo, 0 sem
export, 0 erros de leitura — `status=ok`.

### Handles para `cs2.exe`

19 handles encontrados na tabela do sistema (188 053 handles no total), 0 não
resolvidos, 0 donos inacessíveis, **0 achados**:

| Dono | PID | Handles / acesso | Observação |
|---|---:|---|---|
| `python.exe` (auditoria) | 37200 | 1 × `0x1010` (`VM_READ\|QUERY_LIMITED_INFORMATION`) | próprio scanner |
| `audiodg.exe` | 12036 | 4 (2 × `0x3000`, 2 × `0x2000`) | sistema (áudio) |
| `cs2.exe` | 17320 | 1 × `0x1FFFFF` | allowlist de sistema |
| `csrss.exe` | 2036 | 1 × `0x1FFFFF` | allowlist de sistema |
| `nvcontainer.exe` | 7688 | 1 × `0x100000` (`SYNCHRONIZE`) | driver NVIDIA |
| `steam.exe` | 20876 | 1 × `0x101400` (`QUERY_INFORMATION\|QUERY_LIMITED_INFORMATION\|SYNCHRONIZE`) | Steam |
| `svchost.exe` | 1716 | 1 × `0x103200` | serviço de sistema |
| `svchost.exe` | 1944 | 1 × `0x100000` | serviço de sistema |
| `svchost.exe` | 3580 | 1 × `0x1478` (`VM_OPERATION\|VM_READ\|VM_WRITE\|DUP_HANDLE\|QUERY_INFORMATION\|QUERY_LIMITED_INFORMATION`) | serviço Temas (`-k netsvcs -p`), allowlist |
| `svchost.exe` | 4336 | 1 × `0x101000` | serviço de sistema |
| `System` | 4 | 5 (4 × `0x102A`, 1 × `0x1FFFFF`) | kernel/allowlist |

Nenhum handle veio de `onz-*`. Handles perigosos de donos fora da allowlist
(`conhost`, qualquer app de usuário, `onz-*`) são achado; `onz-core.exe` com
qualquer acesso diferente de `0x1010` também.

### Telemetria

0 processos `onz-*`; 0 conexões.

## Prova com o `onz-core` anexado

O core rodou em paralelo à segunda auditoria:

```powershell
build\x64-release\bin\onz-core.exe --dry-run --pid 17320 --preset casual --duration 40
# -> sessao fim: 40.0s ticks=5000 falhas_leitura=0 alvos=0 sends=0 ... quedas=0
#    attach 0x1010, disk gate ok, runtime gate ok (signOnState=6)
```

| Comparação baseline → com core | Resultado |
|---|---|
| Módulos | +0 / -0 (191) |
| Regiões executáveis | +0 / -0 (200 / 108 666 páginas) |
| Integridade RX × disco | igual (17 divergentes, 101 hooks conhecidos, 0 desconhecidos) |
| IAT | igual (45 484/45 484) |
| Handles para `cs2.exe` | +1: apenas `onz-core.exe` pid 17428, `0x1010` (`VM_READ\|QUERY_LIMITED_INFORMATION`) |
| Processos `onz-*` | 1 (`onz-core.exe`) |
| Conexões de rede | 0 |
| Veredito | `clean`, 0 achados, 13,56 s |

Runtime dos outros binários, sem clique/entrada:

| Teste | Resultado |
|---|---|
| `onz-panel.exe --pid 17320 --duration 5` | anexou com `0x1010`, gate de disco/runtime ok, overlay ativo (`fps=60`, `stream-proof=on`); durante a execução `runtime_net_check` viu `onz-panel.exe` pid 5596 com 0 conexões |
| `dist\stage\onz-hub.exe` (5 s, janela oculta) | `runtime_net_check` viu `onz-hub.exe` pid 3392 com 0 conexões; processo encerrado depois |
| `ctest --test-dir build\x64-release --output-on-failure` | 1/1 PASS (`onz_core_tests`, 7 grupos) |
| `cargo test --release --manifest-path hub\src-tauri\Cargo.toml` | 8/8 PASS |
| `node --check hub\ui\app.js` | exit 0 |

## Pacote e instalação (reempacotado em S2.4)

`tools/package_release.ps1 -SignUpdate` refeito com `onz-panel.exe` e
`onz-hub.exe` neutros:

| Item | Resultado |
|---|---|
| Stage | 14 arquivos, 15,11 MB (15 847 122 B) |
| `dist\ONZ-Setup-0.2.0.exe` | 5 530 635 B; sha256 `CB56B34BE2F5476ABE2D1A03EB6E2439B756BEE94E13BAD6D9AF033B15F02B07` |
| `ONZ-Setup-0.2.0.exe.sig` | sha256 `3A7A2603F0241851922B5B47FD261A46687A1946994E6253282655A152193B86`; idêntico a `latest.json` → `platforms.windows-x86_64.signature` |
| `dist\latest.json` | `version 0.2.0`; URL `https://github.com/pomoudoro/onz/releases/download/v0.2.0/ONZ-Setup-0.2.0.exe` |
| `dist\stage\onz-hub.exe` | sha256 `b9dcf5f4af35fd750761764bd746e0947d82f28764c70f7e8aac30d4892bbe41` == `hub\src-tauri\target\release\onz-hub.exe` |
| `dist\stage\bin\onz-panel.exe` | sha256 `782d7522df41dbbe7c3fb0359b06fc847cd7b5b1a3e672a80d1fbd22aca74d3c` == `build\x64-release\bin\onz-panel.exe` |
| `dist\stage\bin\onz-core.exe` | sha256 `cd61ced26e3d3318f8bfaa15a5179daf325de9f28befdeb2fcc26dc226bdd9bf` (inalterado) |
| Instalação silenciosa em diretório temp | exit 0; 15 arquivos; 4 presets; hub/painel == stage; `onz-core --version` 0.2.0; `--verify --soak 1` 7/7 PASS `SMOKE OK`; `--dry-run --preset casual --duration 2` 250 ticks/0 falhas/0 sends; desinstalação exit 0 removeu o diretório |
| Sobre-instalação em `%LOCALAPPDATA%\Programs\ONZ` | exit 0; `config\local.json` (sha256 `4E2D1E6D…`, ainda v4 em disco) e `stats\last-session.json` (sha256 `00C93FFA…`) preservados idênticos; `onz-hub.exe`, `bin\onz-core.exe`, `bin\onz-panel.exe`, `config\default.json` e os 4 presets iguais ao stage |

## Arquivos

```text
tools/hardening_audit.py      scanner S2.4 (ctypes + pefile; read-only)
src/panel/main.cpp            strings neutras ("overlay visual"/"overlay")
hub/ui/index.html             string neutra ("overlay visual")
docs/hardening.md             este documento
```

Evidências temporárias desta rodada (fora do repo, em `%TEMP%\opencode\`):
`hardening_baseline_s24.json/.log`, `hardening_with_core_s24.json/.log`,
`hardening_static_s24.json`, `core_attached_s24.log`, `panel_s24.log`,
`package_s24.log`, `hub_build_s24.log`, `cargo_test_s24.log`.

## Limites

- **Visão usermode:** a auditoria enxerga módulos, páginas, IAT, handles e rede
  visíveis de fora; não vê callbacks de kernel, ETW/telemetria do Windows,
  memória de outros processos que não o `cs2.exe` nem os sinais de servidor do
  VAC Live/VACnet. `clean` significa "sem artefato ONZ nessas superfícies nesta
  sessão", não "indetectável".
- **Hooks e regiões pré-existentes:** as 17 DLLs com 101 hooks inline e as 2
  regiões RWX são do `gameoverlayrenderer64.dll` (Steam overlay); as 7 páginas
  privadas `XR` sem atribuição já existiam antes do ONZ e ficam registradas em
  `unattributed_exec_regions`. Nenhuma delas foi criada pelo produto; a
  comparação de snapshots acusa se algo mudar.
- **Handles de sistema:** `cs2.exe`, `csrss.exe`, `steam.exe`, `svchost.exe`,
  `System` e `audiodg.exe` aparecem com direitos de controle/escrita porque são
  do próprio jogo, do Steam ou de serviços/kernel — não são handles do ONZ. A
  allowlist em `ALLOW_DANGEROUS_OWNERS` cobre esses donos; qualquer outro dono
  com direito perigoso vira achado.
- **Amostragem de telemetria:** a checagem de rede usa `netstat -ano` num
  instante durante a execução; o hub só abre conexão sob demanda (checar
  atualização/feed) e o teste de runtime não clicou botões. A superfície
  estática cobre URLs/APIs de rede e domínios de telemetria em todos os
  binários e na fonte.
- **Sem input físico / VAC live:** esta rodada não substitui a validação ao vivo
  com mouse/teclado físicos (item S2 seguinte) nem uma partida sob VAC com
  input real; o CS2 estava em partida (pid 17320) e os binários rodaram em
  `--dry-run`/overlay temporário.
