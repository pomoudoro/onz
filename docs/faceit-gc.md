# FACEIT e Gamers Club — research e plano de construção (S3)

Data: 2026-12-31 · status: **research planejado, não iniciado** · fora da v0.2.0
Alvo de referência: CS2 build `27459479` (Patch 1.42.0.2, `dwBuildNumber=14202`)
Plataformas: **FACEIT Anti-Cheat** e **Gamers Club Anti-Cheat 2.0**

Este é o plano de pesquisa para entender o que seria necessário para o ONZ operar
em partidas protegidas pelas duas plataformas. O documento consolida fatos das
fontes oficiais (acessadas em 31/12/2026), mapeia a superfície atual do ONZ
contra o que os anti-cheats tornam público, lista os gaps e deixa um runbook
reproduzível para quem quiser executar a research e enviar commits.

**O que este documento não é:**

- **Não há teste do ONZ em FACEIT ou GC.** Nenhuma sessão foi executada nessas
  plataformas; não existe suporte declarado nem compatibilidade comprovada.
- **Nada aqui foi implementado no produto.** O mainline B1 continua read-only no
  `cs2.exe`: abre o processo com `0x1010` (`PROCESS_VM_READ |
  PROCESS_QUERY_LIMITED_INFORMATION`) e lê só com `ReadProcessMemory`, sem
  escrita, injeção, hook ou driver.
- **Não há promessa de bypass, indetecção ou "funcionar sem ban".** As duas
  plataformas proíbem cheats e programas de terceiros em suas regras; a pesquisa
  mede requisitos, superfície e reação observável em laboratório. O item S3 do
  roadmap já registra: *research não é compromisso de entrega nem promessa de
  bypass ou indetecção*.

## Resumo

| Pergunta | Resposta curta |
|---|---|
| O ONZ funciona em FACEIT/GC hoje? | Não testado; sem suporte declarado; fora do B1 e da v0.2.0. |
| O que existe de código específico? | Nada no mainline. A camada 2 opt-in (`feat/internal-addons`, local, fora do remoto público) tem DLL/hooks/escrita dentro do `cs2.exe`, mas também nunca foi testada em FACEIT/GC. |
| Qual é o primeiro passo? | Montar o laboratório físico com os requisitos das plataformas e medir o que a build B1 atual consegue fazer quando o CS2 é iniciado pelo cliente da FACEIT/GC (gate, handle `0x1010`, overlay, `SendInput`, reação do AC). |
| O que decidiria "funcionar"? | Evidência reproduzível de que o fluxo escolhido funciona sob o AC e de que a conta não é bloqueada na janela de observação — sem confundir "não bloqueou hoje" com "não detecta". |
| Qual é o custo/risco? | Alto: requisitos de boot/segurança, camadas de input/IA e revisão humana; qualquer teste real usa conta dedicada e assume risco de bloqueio permanente (GC vincula contas e hardware; FACEIT pode postergar bans). |
| Onde está no roadmap? | S3 — research (planejado, não iniciado). Trilhas neste doc: R0–R8. |

## Regras das plataformas (o que está escrito)

As regras abaixo são citadas das fontes oficiais e valem independentemente de
qualquer resultado técnico. Elas explicam por que "funcionar" não é só uma
questão de engenharia.

### FACEIT

A página *What is deemed to be a cheat?* lista como baníveis:

- qualquer cheat/hack, **incluindo skin changers e quaisquer loaders/drivers de
  cheat**;
- scripts/macros externos feitos para vantagem, como scripts de no-recoil ou
  macros de bunny-hop;
- uso de exploits para tentar burlar o FACEIT Anti-Cheat;
- exploits do jogo (ex.: remover texturas para ver através de paredes ou
  remover smokes);
- tentativas de **debugar ou modificar o FACEIT Anti-Cheat**;
- usar o Anti-Cheat em máquina virtual ou serviço de cloud gaming;
- tentativas de evadir bans anteriores;
- a lista não é exaustiva: "qualquer software ou ajuda externa que forneça
  vantagem injusta resultará em ban".

A mesma página traz uma lista de softwares considerados seguros (VibranceGUI,
troca de fontes, `.cfg`, simple radar, Timer Resolution, Intelligent standby
list cleaner) e explica que, fora das listas, o AC provavelmente avisa que o
software não pode rodar enquanto ele está ativo.

### Gamers Club

- **Regras de Conduta — uso de cheat:** proíbem quaisquer programas de terceiros
  não autorizados, incluindo "mods", "hacks", "cheats", "scripts", "bots",
  "trainers" e programas de automação que interajam com o jogo de qualquer forma;
  exploits; programas que interceptem, emulem ou redirecionem comunicação entre
  o jogo e os servidores da GC; **programas que coletem informações do jogo
  lendo áreas de memória do CS2**; incentivar/divulgar/conivência com cheat.
- **EULA do Anti-Cheat (EmacLab):** o software é licenciado para uso apenas no
  ambiente Gamers Club e não pode ser alterado, descompilado ou desmontado.
- **Punições:** bloqueio de todas as contas associadas ao jogador e das contas
  futuras; conta com banimento VAC em registro não pode ser usada na GC; o
  hardware/TPM é usado para atrelar o banimento à máquina; contas/hardware já
  banidos são banidos automaticamente; a decisão final em casos de análise por
  IA é humana. A lista de banidos por cheat é pública.

## Requisitos técnicos das plataformas

### FACEIT Anti-Cheat

| Item | Fato oficial | Implicação para o ONZ |
|---|---|---|
| Arquitetura | Composto por três partes: app cliente (precisa rodar durante partidas protegidas), **driver em modo kernel carregado no boot** e um **SDK server-side** que valida que o AC está funcionando na partida. | Um teste precisa do cliente instalado e do AC ativo; "jogo aberto" não é suficiente. |
| Driver | Pode ser desativado pelo tray ("disable driver") sem desinstalar o AC; para voltar a jogar, reiniciar o PC. O AC só ativa e coleta dados de jogo/AC quando o Counter-Strike está rodando. | O laboratório precisa de reboots controlados e registrar estado do driver. |
| SO e virtualização | Somente Windows 10 e 11; Mac/Linux não existem; usar o AC em VM ou cloud gaming é proibido e bloqueado. | Testes de jogo só em máquina física. VM fica restrita a laboratório de driver/signing. |
| Cadeia de boot | **Secure Boot e TPM 2.0 obrigatórios para todos** desde 25/11/2025; UEFI + GPT; o TPM fornece "measured boot" e atestação assinada que o AC verifica. | A máquina de teste precisa estar com UEFI, Secure Boot e TPM 2.0 funcionais (inclusive atestação). |
| Windows | O histórico do AC (atualizado em 06/01/2026) diz que Windows 11 é obrigatório desde novembro/2025. O FAQ de requisitos (atualizado em 01/10/2026) diz que Windows 10 22H2 com ESU vale a partir de 14/10/2026 até outubro/2027, quando Windows 11 passa a ser obrigatório (alguns dispositivos podem exigir antes). | As duas páginas têm datas diferentes; conferir o requisito vigente no cliente no dia do teste. |
| IOMMU + VBS | Em rollout limitado desde abril/2025; em outubro/2025 já eram exigidos de 60% dos jogadores; para todos acima de 3.000 Elo desde agosto/2025, com expansão em ondas até todos. | O laboratório deve ter IOMMU (VT-d/AMD-Vi) e VBS ativos para reproduzir o ambiente atual. |
| Verificação declarada | O AC "verifica a integridade da cadeia de boot e da memória do sistema" e coleta o necessário para detectar software malicioso ou não autorizado. | Assume-se leitura de memória, processos, módulos e drivers; o que exatamente é inspecionado não é público. |
| Human Input Detection | Camada de machine learning que entrou no ar em 05/08/2026 (Season 9). Lê os **inputs do jogo em tempo real** do início ao fim da partida e sinaliza jogadas que "nenhum humano conseguiria produzir realisticamente"; é pesada junto com outros sinais do AC; bans podem ser adiados para pegar várias contas antes de o cheat developer avisar. | Humanizer e `SendInput` podem ser avaliados pelo **padrão de input no jogo**, não só pela origem do evento. Não há como garantir aprovação dessa camada. |

### Gamers Club Anti-Cheat 2.0

| Item | Fato oficial | Implicação para o ONZ |
|---|---|---|
| Fornecedor e cliente | O AC é fornecido pela **EmacLab** e licenciado para a Gamers Club. O cliente é uma aplicação com interface (a central de ajuda cita WebView2 Runtime como dependência), exige Steam aberta e logada em conta cadastrada na GC, e o CS2 é iniciado pelo fluxo da plataforma com o AC rodando. | O RUNBOOK precisa abrir o CS2 pelo cliente/plataforma, não pelo `onz-hub` nem direto pela Steam. |
| Anti-Cheat 2.0 | Pilares: **Secure Boot**, **TPM 2.0**, **IOMMU (VT-d/AMD-Vi)**, **VBS/HVCI** (Integridade de Memória), **Hyper-V + VT-x/AMD SVM** (ambos obrigatórios), **Lista de Bloqueio de Drivers Vulneráveis da Microsoft** e Windows 10 19045 ou Windows 11. | Máquina física com todo o stack ativo; drivers vulneráveis assinados (BYOVD) entram na blocklist. |
| Virtualização | O Help Center afirma que o Anti-Cheat da GC **não é compatível com máquinas virtuais**. | Nada de jogar dentro de VM; VM só serve para o laboratório de driver/signing. |
| Coleta (EULA) | O texto do EULA/EmacLab descreve: escanear a memória do computador desde a inicialização do sistema; verificar arquivos relacionados ao jogo, ao sistema e pastas do disco; identificar hardware e software; relatar resultados; obter imagens e vídeos do jogo (retenção de 7 dias se não houver detecção de trapaça). O EULA ainda cita CS:GO e é anterior ao 2.0. | O AC tem visibilidade de memória, processos, arquivos, hardware e capturas de tela; medir "só o processo do ONZ" é insuficiente. |
| Coleta (2.0) | A página oficial do Anti-Cheat 2.0 descreve: coleta de dados (screenshots, processos, hardware ID), análise via IA, avaliação humana e decisão; análise comportamental; detecção de DMA. Ban automático só em dois casos: conta com VAC ban e hardware já banido. | O bloqueio pode vir depois, por análise humana/IA da partida, não só no instante do carregamento. |
| TPM e banimento | O TPM 2.0 funciona como identidade da máquina; a GC declara que o banimento pode ser atrelado à assinatura do TPM para combater spoofers de hardware. | Testes devem assumir que o hardware da máquina de teste pode ser associado a um banimento. |

### Comparativo

| Dimensão | FACEIT | Gamers Club 2.0 |
|---|---|---|
| Componente no jogo | App + driver kernel no boot + SDK server-side | App cliente (EmacLab) rodando na plataforma + AC do jogo |
| Boot/segurança | Secure Boot + TPM 2.0 obrigatórios; IOMMU + VBS em expansão | Secure Boot + TPM 2.0 + IOMMU + VBS/HVCI + Hyper-V/virtualização + blocklist de drivers vulneráveis |
| VM | Proibida para jogar | Incompatível para jogar |
| Coleta pública | Integridade de boot/memória; AC ativo via SDK; input em tempo real (Human Input Detection) | Memória desde o boot, arquivos, processos, hardware ID, screenshots/vídeos, análise de IA e humana |
| Sinal comportamental | Human Input Detection (ML sobre inputs do jogo) | Análise comportamental por IA + avaliação humana |
| Ban | Política de banimento da FACEIT; bans podem ser adiados | Bloqueio de todas as contas ligadas, hardware/TPM associado; VAC ban impede acesso; lista pública |
| Regras sobre software externo | Proíbem cheats/hacks, loaders/drivers, macros/scripts externos, skin changers, bypass | Proíbem qualquer programa de terceiros não autorizado que interaja com o jogo, inclusive leitura de memória do CS2 |

## Como o ONZ aparece hoje (superfície atual)

### Componentes

| Componente | Onde roda | O que toca no CS2 | Pegada observável por fora |
|---|---|---|---|
| `onz-core.exe` (mainline B1) | Processo próprio | Abre `cs2.exe` com `0x1010` (`VM_READ \| QUERY_LIMITED_INFORMATION`); lê com `ReadProcessMemory`; gate de disco (hash/tamanho de `cs2.exe`, `client.dll`, `engine2.dll`, `csgo/steam.inf`) e runtime (`dwBuildNumber=14202`, `dwNetworkGameClient`/`signOnState`); `SendInput` relativo com humanizer a 125 Hz; sem rede. | Processo `onz-core.exe`, handle `0x1010` para `cs2.exe`, pipe `\\.\pipe\onz-core`, config/stats em disco (`config\local.json`, `stats\last-session.json`). Nenhum módulo dentro do jogo. |
| `onz-panel.exe` (mainline B1) | Processo próprio | Abre `cs2.exe` com `0x1010`; desenha overlay Dear ImGui/D3D11 em janela própria; fala com o core pelo pipe; sem rede. | Processo `onz-panel.exe`, janela de overlay, handle `0x1010` para `cs2.exe`, pipe. Nenhum módulo dentro do jogo. |
| `onz-hub.exe` (mainline B1) | Processo próprio (Tauri 2) | Não abre o jogo, não lê memória e não envia input; lança core/painel e sinaliza parada; rede só sob demanda para updater assinado e feed de offsets (GitHub). | Processo/janela, instalação em `%LOCALAPPDATA%\Programs\ONZ`, conexões HTTPS apenas quando checa update/feed. |
| `onz-addons.exe` (camada 2 opt-in, branch local) | Processo próprio | Roda o gate e abre o CS2 com direitos de escrita; injeta `onz-addon.dll` com `LoadLibraryW` remoto; `--load`/`--status`/`--eject`. | Processo loader, handle de escrita no `cs2.exe`, pipe `\\.\pipe\onz-addons`, `config\addons.json`. |
| `onz-addon.dll` (camada 2 opt-in, branch local) | Dentro do `cs2.exe` | Módulo carregado no jogo; inline hooks de 14 bytes (`FF 25`) com trampolim próximo em funções do `client.dll` (ex.: `get_fov`, `override_view`, `set_color`, `create_move`, `sync_cmd_view`); escrita de estado de entidade e `usercmd`; features default OFF; 8/10 implementadas (`chams` e `skins` desligadas). | Módulo `onz-addon.dll` na lista de módulos do `cs2.exe`, hooks detectáveis por integridade, páginas executáveis privadas (trampolins), pipe, arquivo de config. Nenhuma ocultação. |
| Driver / serviço / HID / DMA | — | Não existe no ONZ hoje. `IMemoryReader` é plugável (`UsermodeReader` é a implementação atual). | — |

A camada 2 está na branch local `feat/internal-addons` (fora do remoto público,
build com `ONZ_ENABLE_INTERNAL=ON`), não faz parte do B1 e nunca deve entrar no
instalador/updater padrão. Ver `docs/internal-addons.md` na branch.

### O que um anti-cheat tem para observar

| Categoria | O que existe no ambiente | ONZ B1 (mainline) | Camada 2 (branch) |
|---|---|---|---|
| Cadeia de boot/TPM | Secure Boot, medições do TPM, atestação, VBS/HVCI | O ONZ não altera boot/TPM; os requisitos são da máquina | Idem |
| Drivers/serviços | Drivers assinados, serviços, blocklist de vulneráveis | Nenhum driver/serviço do ONZ | Nenhum driver; DLL é user-mode |
| Processos/handles | Lista de processos, caminhos, janelas, tabela de handles do sistema | `onz-core`/`onz-panel`/`onz-hub` visíveis; core/painel abrem `cs2.exe` com `0x1010` | Loader visível e handle de escrita no `cs2.exe` |
| Memória do jogo | Módulos, threads, páginas executáveis, hooks, integridade RX, IAT | Nenhum artefato dentro do `cs2.exe` | DLL carregada, hooks inline, trampolins, escrita de entidades/`usercmd` |
| Disco/arquivos | Binários, configs, logs, strings | `onz-*` instalados em `%LOCALAPPDATA%\Programs\ONZ`; config/stats; strings neutras (auditoria S2.4) | `onz-addons.exe`, `onz-addon.dll`, `offsets\internal`, `config\addons.json` |
| Input | Origem dos eventos e padrão do input dentro do jogo | `SendInput` relativo sem origem em hardware físico; humanizer v5 (reação, envelope em sino, tremor, arco, overshoot) | Idem, mais escrita direta de `usercmd` em features de aim |
| Rede | Conexões dos processos e do jogo | Core/painel sem rede; hub só GitHub sob demanda; sem tráfego para o jogo | Sem rede; pipe local `\\.\pipe\onz-addons` |
| Servidor | SDK da FACEIT, servidores da GC, capturas/processos/hardware ID, IA/humana | Fluxo de jogo iniciado pela plataforma; ONZ não fala com servidores do jogo | Idem |

**O que cada AC faz na prática com cada superfície é desconhecido**; a tabela
acima é um mapa de onde olhar, não um veredito de detecção. A auditoria S2.4 do
ONZ foi feita em usermode e diz explicitamente que `clean` não é
afirmação de invisibilidade perante VAC kernel/servidor; para FACEIT/GC o mesmo
vale, com a diferença de que agora os ACs têm driver em kernel e camadas
comportamentais declaradas.

## Gaps: o que falta para funcionar

### Trilha B1 (externa, mainline)

| # | Hipótese / pergunta | Como verificar | Se falhar |
|---|---|---|---|
| B1 | O gate de disco+runtime continua passando quando o CS2 é iniciado pelo cliente da FACEIT/GC (mesmos hashes de `cs2.exe`/`client.dll`/`engine2.dll` e `steam.inf`; build `27459479`). | Rodar `onz-core --attach --pid <pid>` com o jogo aberto pela plataforma e registrar a saída do gate. | Capturar o erro exato; se a plataforma alterar arquivos/binário, o gate atual não cobre a build e o assunto vira pipeline de offsets/validação, não relaxar o gate. |
| B2 | O AC permite que um processo externo abra `cs2.exe` com `0x1010` e leia com `ReadProcessMemory`. | Probe com `onz-core --dry-run` + `hardening_audit.py --pid auto`; registrar `OpenProcess`/leitura. | Se o kernel do AC filtrar/derrubar o handle, o B1 externo não funciona nessas plataformas sem mudar o contrato de acesso — decisão de arquitetura, não patch rápido. |
| B3 | O overlay D3D11 do painel aparece e é utilizável sobre o jogo protegido (janela em foco, `Insert`/`F8`, FPS). | Probe visual com `onz-panel --duration`; capturas sem dados pessoais. | Registrar e considerar caminhos alternativos só em research. |
| B4 | `SendInput` relativo chega ao jogo e não é bloqueado pelo AC; o humanizer é aceito pela camada comportamental. | Probe `--run` em conta dedicada; `--stats --json`; observar reação do AC e input no jogo. | Se a origem do evento for filtrada, research de input (HID/2PC). Se for a camada comportamental, humanizer v5 precisa de dados reais — sem garantia. |
| B5 | O AC não bloqueia/avisa/derruba o jogo por causa dos processos, janelas, pipe ou arquivos do ONZ durante a sessão. | 3 sessões em dias diferentes + janela de observação de 7 e 30 dias (bans podem ser adiados). | Se houver aviso/kick/ban: registrar e parar; qualquer mitigação vira research separada. |
| B6 | O fluxo de uso funciona com o CS2 aberto pelo cliente da plataforma (o hub não abre o jogo; usuário inicia core/painel ou usa o hub depois). | Testar `onz-hub` com CS2 já aberto pela FACEIT/GC; ajustar instruções se necessário. | Documentar limitação; não alterar o contrato de que o hub não abre o jogo. |
| B7 | Regras das plataformas. | Leitura das regras oficiais (seção anterior). | As regras já proíbem cheats/leitura de memória/automação; nenhum resultado técnico muda isso. |

O B1 não tem nenhum código específico para FACEIT/GC. O caminho mais barato é
medir B1–B4 primeiro; se o handle `0x1010` ou o overlay já falharem, a research
de camada 2/driver não começa em partida real.

### Trilha camada 2 (in-process, branch local)

| # | Gap | Observação |
|---|---|---|
| C1 | DLL e hooks visíveis | A DLL entra na lista de módulos do `cs2.exe`; hooks inline de 14 bytes alteram bytes de `client.dll`; trampolins ficam em memória executável privada. Qualquer scanner de módulos/integridade vê. Não existe ocultação no addon. |
| C2 | Handle de escrita e thread remota | O loader abre o CS2 com direitos de escrita e cria thread remota para `LoadLibraryW`; a tabela de handles e notificações de thread expõem. |
| C3 | Comunicação local | Pipe `\\.\pipe\onz-addons` e config `config/addons.json` são visíveis; não há ofuscação. |
| C4 | Requisitos de segurança do host | Secure Boot/TPM/VBS/HVCI/IOMMU/blocklist **não impedem injeção user-mode por si**, mas desligam caminhos de driver vulnerável/bootkit/DMA e permitem ao AC assumir um ambiente mais íntegro; VM é proibida para jogar. |
| C5 | Camada comportamental | FACEIT Human Input Detection e a análise de IA/humana da GC olham o padrão de jogo/input, não só o módulo. Features de aim interno (`aim_hidden`, `aim_correction`, `aim_manip`) tendem a ser o caso mais visível; nenhuma validação existe. |
| C6 | Ocultação / kernel | Não existe esconder módulo/hook, não existe driver, não existe leitura de kernel. Qualquer evolução aqui é research pesada e fora do B1. |

### Trilha de driver, "leaked certs (FACEIT/GC)", input e DMA

O roadmap S3 cita `KMDF em VM`, `HID`, `DMA` e `leaked certs (FACEIT/GC)`.
Relação com FACEIT/GC:

- **KMDF em VM / assinatura de driver:** Secure Boot + HVCI + blocklist de
  drivers vulneráveis fazem o caminho de driver depender de assinatura aceita
  pelo Windows (rota legítima: certificado EV + submissão/atestação ou WHQL
  no Hardware Developer Center da Microsoft; test-signing não vale em máquina
  retail com Secure Boot/HVCI). Um driver carregado também é visível para o AC
  (serviço, módulo em kernel, driver load notifications). O ONZ tem
  `IMemoryReader` plugável; hoje só existe `UsermodeReader`.
- **"Leaked certs (FACEIT/GC)":** tratar como research de certificados
  vazados/comprometidos usados para assinar driver de kernel (de fornecedores de
  AC ou terceiros). Critérios de avaliação: sujeito/emissor/thumbprint,
  validade, EKU de code signing, cadeia até raiz confiável, revogação
  (CRL/OCSP), histórico de vazamento, se já está na blocklist da Microsoft ou
  é detectado por Defender/AC. Certificado vazado tende a ser revogado e
  colocado na blocklist; nada disso está no repositório (`.gitignore` já ignora
  `*.key`, `*.pem`, `*.pfx`, `*.p12`).
- **HID / 2PC:** caminho de input por hardware HID ou segundo PC para não usar
  `SendInput`. A camada Human Input Detection/GC analisa o input **dentro do
  jogo**, então trocar a origem do evento não resolve sozinho o sinal
  comportamental; é research sem código no ONZ (o checklist v0.2 cita
  "2PC/HID" como plano separado).
- **DMA:** leitura por placa externa. FACEIT e GC exigem IOMMU + VBS em ondas,
  justamente para bloquear DMA; a pesquisa precisa de hardware dedicado e só
  faz sentido em bancada com IOMMU ligado/desligado.

## Plano S3 — trilhas e entregáveis

| ID | Trilha | Objetivo | Entregável | Estado |
|---|---|---|---|---|
| R0 | Fontes + plano | Consolidar requisitos oficiais, superfície, gaps e runbook neste doc | `docs/faceit-gc.md` + links no README/architecture | **Feito** (este commit) |
| R1 | Laboratório e inventário | Montar máquina física com o stack de segurança; instalar FACEIT e GC; inventariar processos/serviços/drivers/arquivos/versões/hashes | Tabela de inventário + `env.txt`/hashes fora do repo + seção de resultados neste doc | Planejado |
| R2 | Probe B1: gate, handle e overlay | Medir B1–B3 em partida real com conta dedicada | Logs/JSON + tabela de resultado; atualizar "Estado" | Planejado |
| R3 | Probe B1: input e observação | Medir B4–B5 em 3 sessões + janela de 7/30 dias | Tabela de sessões e status da conta | Planejado |
| R4 | Probe camada 2 | Em branch isolada: medir visibilidade de DLL/hooks/pipe e reação do AC com features OFF | Relatório na branch; nunca merge no mainline | Planejado |
| R5 | Driver / assinatura / leaked certs | Testar carregamento de driver KMDF em VM com Secure Boot + VBS/HVCI + blocklist; avaliar candidatos a cert | Matriz de tentativas + eventos CodeIntegrity; nenhum segredo no repo | Planejado |
| R6 | Input HID / 2PC | Pesquisar origem de input alternativa e o que muda frente à camada comportamental | Nota de research | Planejado |
| R7 | DMA / IOMMU | Bancada de DMA com IOMMU on/off para entender o que os requisitos bloqueiam | Nota de research | Planejado |
| R8 | Decisão e status | Consolidar o que foi medido, riscos e recomendação (manter research, branch opt-in ou encerrar) | Atualização deste doc + README | Planejado |

Cada trilha vira um ou mais commits pequenos. Nenhuma altera o B1 padrão além
de docs e ferramentas read-only; R4/R5/R6/R7 ficam em branch/flag off.

## Runbook reproduzível

### 0. Pré-requisitos

**Máquina (física, não VM):**

- Windows 11 x64 (ou Windows 10 22H2 com ESU se o requisito vigente da
  plataforma permitir), UEFI + GPT, Secure Boot ligado, TPM 2.0 pronto (PTT/fTPM
  valem), virtualização (VT-x/SVM) ligada na BIOS, Hyper-V + VBS/HVCI
  (Integridade de Memória) ativos, IOMMU (VT-d/AMD-Vi) ligado na BIOS e Lista de
  Bloqueio de Drivers Vulneráveis da Microsoft ativa.
- Acesso de administrador para instalar os clientes e (só na fase R5) rodar
  lab de driver.
- Contas de teste FACEIT e GC/Steam dedicadas, sem dados pessoais; assumir risco
  de bloqueio permanente da conta e de associação de hardware/TPM (GC) e de
  bans adiados (FACEIT). Não registrar senhas, SteamID, e-mail ou IP em
  evidência.

**Repo e build:**

```powershell
. .\tools\devshell.ps1
cmake --preset x64-release
cmake --build --preset x64-release
build\x64-release\bin\onz-core.exe --version
```

Para R4, usar um worktree/branch isolado de `feat/internal-addons` (que tem
`offsets\internal`, `onz-addons.exe` e `onz-addon.dll`) e o preset
`x64-internal`; o checkout da `main` não contém a camada 2.

**Evidência:** pasta fora do repo, ex.
`%TEMP%\opencode\faceit-gc-20261231\`, com `env.txt`, JSON do scanner, logs de
sessão e capturas sem dados pessoais.

### 1. Verificar o ambiente

Rodar e salvar a saída em `env.txt`:

```powershell
Confirm-SecureBootUEFI
Get-Tpm | Select-Object TpmPresent,TpmReady,TpmEnabled,ManufacturerVersion
Get-CimInstance -ClassName Win32_DeviceGuard -Namespace root\Microsoft\Windows\DeviceGuard |
  Select-Object VirtualizationBasedSecurityStatus,SecurityServicesRunning,SecurityServicesConfigured
Get-CimInstance Win32_Processor | Select-Object Name,VirtualizationFirmwareEnabled,SecondLevelAddressTranslationExtensions
bcdedit /enum "{current}" | Select-String -Pattern 'hypervisorlaunchtype'
Get-CimInstance Win32_ComputerSystem | Select-Object Manufacturer,Model,TotalPhysicalMemory
```

Conferir também pela interface:

- `msinfo32`: **BIOS Mode = UEFI**, **Secure Boot State = On**;
- `tpm.msc`: TPM pronto, especificação **2.0**;
- Segurança do Windows > Segurança do dispositivo > Isolamento de núcleo:
  **Integridade da memória** ligada e **Lista de bloqueio de drivers vulneráveis
  da Microsoft** ligada (Windows 11 22H2+);
- BIOS/UEFI: VT-x (Intel) ou SVM (AMD), VT-d (Intel) ou AMD-Vi/IOMMU (AMD)
  habilitados.

Registrar cada item como PASS/FAIL e a data. Se algum requisito atual da
plataforma falhar, resolver antes de continuar (o cliente do AC exibe o erro
correspondente e não inicia).

### 2. Inventariar FACEIT e GC (read-only)

1. Instalar o cliente oficial da FACEIT e o Anti-Cheat da GC; abrir o jogo em
   uma partida de teste em cada um para garantir que o AC carregou.
2. Descobrir os componentes (o padrão é heurístico; os nomes reais podem não
   casar):

```powershell
$pat = 'faceit|gamer|gc|emac|anticheat'
Get-Process | Where-Object { $_.Path -and ($_.Name -match $pat -or $_.Path -match $pat) } |
  Select-Object ProcessName,Id,Path
Get-CimInstance Win32_Service | Where-Object { $_.PathName -match $pat } |
  Select-Object Name,State,StartMode,PathName
driverquery /v /fo csv | ConvertFrom-Csv |
  Where-Object { $_.'Module Name' -match $pat -or $_.'Display Name' -match $pat } |
  Select-Object 'Module Name','Display Name',Path
Get-ChildItem 'C:\Program Files','C:\Program Files (x86)',$env:ProgramData,"$env:LOCALAPPDATA" -Directory -ErrorAction SilentlyContinue |
  Where-Object { $_.Name -match $pat } | Select-Object FullName
```

3. Completar com System Informer/Autoruns (processos, serviços, drivers
   carregados, módulos), Visualizador de Eventos e `Get-AuthenticodeSignature`/
   `Get-FileHash` nos binários encontrados. **Não anexar debugger ao processo do
   AC durante a partida** (as regras da FACEIT proíbem debugar/modificar o AC);
   para análise estática, copiar o arquivo e trabalhar offline com REA/strings.
4. Preencher a tabela de inventário:

```text
plataforma | data | versao_cliente/AC | componente | tipo (processo/servico/driver/arquivo) |
caminho | assinante | sha256 | observacao
```

### 3. Baseline B1 com o scanner do ONZ

Com o CS2 aberto pela plataforma em partida (AC ativo):

```powershell
python tools\hardening_audit.py --static-only --no-net
python tools\hardening_audit.py --pid auto --json "$env:TEMP\opencode\faceit-gc-20261231\audit_baseline.json"
```

- Registrar `verdict`, achados, módulos do CS2, páginas executáveis, handles para
  o `cs2.exe` e se o `OpenProcess` do scanner funcionou sob o AC. Se o scanner
  não conseguir abrir o jogo, guardar a mensagem de erro exata — é sinal
  relevante para B2.
- Rodar de novo com o core anexado (`python tools\hardening_audit.py --pid
  <pid> --compare audit_baseline.json --json audit_with_core.json`) depois do
  passo 4.1, para medir o que o ONZ adiciona na tabela de handles.

### 4. Probe B1 em partida (conta dedicada)

**4.1 Gate e anexo**

```powershell
Get-Process cs2 | Select-Object Id,Path,StartTime
.\build\x64-release\bin\onz-core.exe --attach --pid <pid>
```

Registrar: gate de disco ok/falha, `dwBuildNumber` (esperado `14202`),
`signOnState`, erros de `OpenProcess`. Se o jogo atualizou de build, o gate
recusa — atualizar offsets é outro lote; não desabilitar o gate.

**4.2 Leitura sem input (dry-run)**

```powershell
.\build\x64-release\bin\onz-core.exe --dry-run --pid <pid> --duration 120
```

Registrar ticks, falhas de leitura, alvos (a saída do dry-run é log; o `--json`
vale para `--verify`/`--stats`); não há `SendInput` aqui.

**4.3 Overlay**

```powershell
.\build\x64-release\bin\onz-panel.exe --pid <pid> --duration 120
```

Conferir overlay visível, `Insert`/`F8`, FPS; salvar captura recortada sem
HUD/conta pessoal.

**4.4 Input (só se 4.1–4.3 passarem sem aviso do AC)**

```powershell
.\build\x64-release\bin\onz-core.exe --run --pid <pid> --preset casual --duration 60
.\build\x64-release\bin\onz-core.exe --stats --json
```

Registrar sends/falhas/estatísticas, resposta do jogo e qualquer aviso/kick do
AC. **Parar imediatamente** se houver aviso, kick ou bloqueio; não repetir na
mesma conta para "confirmar".

**4.5 Observação**

Repetir 4.1–4.4 em **3 sessões (partidas ou 3 × 30 min) em dias diferentes** e
acompanhar a conta em 7 e 30 dias (a FACEIT declara que pode adiar bans; a GC
tem análise por IA e humana). Tabela de resultado:

```text
data | plataforma | windows_build | versao_AC | cs2_build | sha256_do_onz |
gate | attach_0x1010 | overlay | sendinput | reacao_do_AC | conta_7d | conta_30d | notas
```

### 5. Probe da camada 2 (branch isolada, opcional)

Somente depois de R2/R3. A camada 2 **não está na main**; usar um worktree de
`feat/internal-addons` com `x64-internal` (e `offsets\internal\builds\27459479`
presente na branch). Features default OFF.

```powershell
build\x64-internal\bin\onz-addons.exe --load --pid <pid>
build\x64-internal\bin\onz-addons.exe --status
python tools\hardening_audit.py --pid auto --json "$env:TEMP\opencode\faceit-gc-20261231\audit_addon.json"
build\x64-internal\bin\onz-addons.exe --eject
```

Registrar: `onz-addon.dll` aparece nos módulos do `cs2.exe`? Quais hooks foram
preparados? Qual a reação do AC só com o módulo carregado? Não usar features de
aim nesta etapa; qualquer feature ativa aumenta a superfície. Evidência fica no
relatório da branch; nada de merge no mainline.

### 6. Laboratório de driver / "leaked certs" (VM, sem jogo)

Só faz sentido se as trilhas anteriores indicarem necessidade de primitiva em
kernel. É laboratório de carregamento de driver, não de partida:

1. VM Windows 11 com **vTPM 2.0**, **Secure Boot** ligado (template Microsoft
   Windows), VBS/HVCI ligado quando a virtualização aninhada permitir, e
   blocklist de drivers vulneráveis ativa. Registrar as limitações de
   virtualização da VM.
2. Compilar um driver KMDF mínimo (ex.: amostra Echo do WDK), sem nenhuma
   interação com jogo.
3. Verificar assinatura: `signtool verify /pa /ph /v driver.sys`; conferir
   cadeia, EKU de code signing, validade e revogação (CRL/OCSP); ler o log
   `Applications and Services Logs > Microsoft > Windows > CodeIntegrity >
   Operational` durante tentativa de carga.
4. Rotas a comparar e registrar: test-signing (não aceito no retail com Secure
   Boot/HVCI); assinatura via EV + atestação/WHQL (rota legítima, documentada
   pela Microsoft); candidato a certificado vazado (preencher
   sujeito/emissor/thumbprint/validade/EKU/revogação/fonte e resultado de
   carga; nunca gravar chave/certificado no repo).
5. Só se um driver carregar validamente e o ambiente permitir, avaliar um
   `IMemoryReader` de driver numa branch separada — e medir que ele continua
   visível como driver/serviço para o AC.

### 7. Evidência, commits e critérios de pronto

**Sequência sugerida de commits (cada um pequeno e verificável):**

| Commit | Conteúdo | Branch |
|---|---|---|
| 1 | `docs: adiciona plano de research FACEIT/GC (S3)` — este arquivo + README/architecture | `main` (docs apenas) |
| 2 | `tools: inventário read-only do ambiente FACEIT/GC` — script que replica §1–2 (sem rede, sem escrita no jogo) | branch de research |
| 3 | `docs(faceit-gc): registra inventário e baseline B1` — resultados de R1/R2 com hashes e ambiente | branch de research |
| 4 | `docs(faceit-gc): registra probe B1 em partida` — resultados de R3 + tabela de sessões | branch de research |
| 5 | `research: probe camada 2` — só na branch da camada 2; sem merge no mainline | `feat/internal-addons` ou derivada |
| 6 | `docs: decisão S3 FACEIT/GC` — recomendação e status final | branch de research |

**Higiene de commit:** sem SteamID/e-mail/IP/captura com conta; sem binários,
pfx/pem/key; links relativos conferidos; UTF-8 sem BOM/LF como o resto dos docs;
`python tools\hardening_audit.py --static-only --no-net` deve continuar `clean`;
testes C++/Rust não mudam com docs, mas rodar `ctest` e `cargo test --release`
quando o commit tocar código.

**Critérios de pronto por trilha:**

| Trilha | Pronto quando |
|---|---|
| R1 | Tabela de inventário preenchida para FACEIT e GC, com versões/hashes e ambiente PASS em todos os requisitos vigentes |
| R2 | Gate + anexo `0x1010` + dry-run registrados em partida real; falhas com mensagem exata |
| R3 | Overlay e input medidos em 3 sessões + status da conta em 7 e 30 dias; qualquer aviso/kick/ban registrado |
| R4 | Visibilidade de módulo/hook/pipe registrada na branch; reação do AC documentada |
| R5 | Matriz de carga de driver na VM com log CodeIntegrity; nenhum segredo no repo |
| R6/R7 | Nota de research com o que foi medido e limites |
| R8 | Decisão escrita com evidência; mainline B1 intacto |

## Perguntas em aberto

| # | Pergunta | Como responder | Onde registrar |
|---|---|---|---|
| 1 | O gate de build do ONZ casa com o CS2 iniciado por FACEIT/GC? | §4.1 | tabela R2 |
| 2 | O AC permite `OpenProcess(0x1010)`/`ReadProcessMemory` no `cs2.exe`? | §3/§4.2 | tabela R2 |
| 3 | O overlay D3D11 aparece/utiliza sobre o jogo protegido? | §4.3 | tabela R2 |
| 4 | `SendInput` chega ao jogo; a camada HID/IA da FACEIT e a análise da GC reagem? | §4.4/§4.5 | tabela R3 |
| 5 | Quais processos/serviços/drivers/arquivos cada AC expõe? | §2 | inventário R1 |
| 6 | O AC inspeciona nomes de processos, janelas, pipes ou arquivos `onz-*`? | §3/§4 + observação | tabela R2/R3 |
| 7 | O AC restringe handles ao `cs2.exe` via callback de kernel? | §3/§4.2 | tabela R2 |
| 8 | DLL/hooks/pipe da camada 2 são vistos com features OFF? | §5 | relatório R4 |
| 9 | Qual é o requisito vigente de Windows/IOMMU na data do teste? | rechecar fontes oficiais | nota R1 |
| 10 | Um driver KMDF carrega sob Secure Boot + HVCI + blocklist com assinatura válida? | §6 | matriz R5 |

## Riscos e limites

- **Sem evidência hoje:** nenhuma validação em FACEIT/GC; nada neste doc deve
  ser citado como "suportado" ou "indetectável".
- **Ban e vínculo de hardware:** GC bloqueia contas ligadas e pode atrelar o
  banimento ao TPM/hardware; FACEIT adia banimentos para pegar múltiplas contas.
  Qualquer teste real usa conta dedicada e aceita risco permanente.
- **VM:** proibida/incompatível para jogar nas duas plataformas; VM serve só ao
  laboratório de driver/carga, não a partidas.
- **Contrato B1:** o mainline continua read-only (`0x1010` +
  `ReadProcessMemory`), sem escrita/injeção/hook/driver; camada 2 é opt-in,
  branch separada, fora do updater/instalador padrão.
- **Limites de detecção:** a auditoria S2.4 usermode do ONZ não vê kernel,
  callbacks, ETW nem sinais de servidor; `clean` no baseline local não é
  afirmação de invisibilidade para FACEIT/GC.
- **Mudança de plataforma:** requisitos e clientes mudam frequentemente (as
  próprias páginas oficiais foram atualizadas entre março e novembro/2026);
  revalidar fontes e versões antes de qualquer conclusão.
- **Escopo:** este doc cobre o necessário para FACEIT/GC; os demais itens S3
  (raycast/visibilidade, KMDF, HID, DMA) seguem no roadmap e só entram aqui na
  medida em que afetam essas plataformas.

## Referências

Fontes primárias acessadas em 31/12/2026:

**FACEIT (support.faceit.com):**

- What is FACEIT Anti-cheat and how does it work?
  <https://support.faceit.com/hc/en-us/articles/9394666828188-What-is-FACEIT-Anti-cheat-and-how-does-it-work>
- The history of the FACEIT Anti-cheat
  <https://support.faceit.com/hc/en-us/articles/9394645990044-The-history-of-the-FACEIT-Anti-cheat>
- Windows Security Requirements FAQ
  <https://support.faceit.com/hc/en-us/articles/23117181142556-Windows-Security-Requirements-FAQ>
- How can I check if I need to make any changes to my PC before using the FACEIT Anti-Cheat?
  <https://support.faceit.com/hc/en-us/articles/23117375791772-How-can-I-check-if-I-need-to-make-any-changes-to-my-PC-before-using-the-FACEIT-Anti-Cheat>
- Human Input Detection FAQ
  <https://support.faceit.com/hc/en-us/articles/28929483475612-Human-Input-Detection-FAQ>
- What is deemed to be a cheat?
  <https://support.faceit.com/hc/en-us/articles/360015788779-What-is-deemed-to-be-a-cheat>

**Gamers Club:**

- Como funciona o Anti-Cheat 2.0 na Gamers Club
  <https://help.gamersclub.com.br/pt_br/como-funciona-o-anti-cheat-20-na-gamers-club-BkD1a8gje>
- Anti-Cheat 2.0 — Requisitos de segurança
  <https://help.gamersclub.com.br/pt_br/anti-cheat-requisitos-de-seguranca-Hye6a8OiWl>
- Segurança Baseada em Virtualização (VBS)
  <https://help.gamersclub.com.br/pt_br/seguranca-baseada-em-virtualizacao-vbs-rJwsIqi_Zl>
- Tudo sobre o HVCI (Integridade da Memória)
  <https://help.gamersclub.com.br/pt_br/tudo-sobre-o-hvci-integridade-da-memoria-rJlZYNGRMg>
- Lista de Bloqueio de Drivers Vulneráveis da Microsoft
  <https://help.gamersclub.com.br/pt_br/lista-de-bloqueio-de-drivers-vulneraveis-da-microsoft-H1rsxNMCfx>
- CS2 não abre pelo Anti-Cheat Gamers Club (VM e Steam)
  <https://help.gamersclub.com.br/pt_br/cs2-no-abre-pelo-anti-cheat-gamers-club-HJzEPXVOt>
- O Anti-Cheat não abre (WebView2 Runtime)
  <https://help.gamersclub.com.br/pt_br/o-anti-cheat-no-abre-HknHqhnRn>
- Regras de Conduta
  <https://help.gamersclub.com.br/pt_br/regras-de-conduta-BJUDriZ_Y>
- Bloqueios e Restrições
  <https://help.gamersclub.com.br/pt_br/bloqueios-Sk8MjGhuK>
- Anti-Cheat 2.0 (página oficial)
  <https://eventos.gamersclub.gg/anticheat>
- Contrato de licença / EULA do Anti-Cheat (EmacLab/Gamers Club)
  <https://privacy.gamersclub.gg/anti-cheat>

**Microsoft Learn:**

- Microsoft recommended driver block rules
  <https://learn.microsoft.com/en-us/windows/security/application-security/application-control/app-control-for-business/design/microsoft-recommended-driver-block-rules>
- Attestation Sign Windows Drivers
  <https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-attestation>
