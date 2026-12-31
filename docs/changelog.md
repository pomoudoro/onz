# Histórico de alterações — ONZ

Resumo de versões e marcos. Metodologia, sessões, hashes e limites completos
ficam em [validation.md](validation.md); cada lote tem notas próprias em
[checklist-melhorias.md](checklist-melhorias.md), [hub.md](hub.md),
[panel.md](panel.md), [offsets.md](offsets.md) e [hardening.md](hardening.md).

## v0.2.0 — 31/12/2026

Primeira release pública: [GitHub Releases v0.2.0](https://github.com/pomoudoro/onz/releases/tag/v0.2.0)
(`ONZ-Setup-0.2.0.exe`, `.sig` e `latest.json`; build alvo `27459479`).

- **Painel (`onz-panel`):** reescrito em Dear ImGui v1.93.1 + Direct3D 11, com
  overlay click-through, menu de 6 abas (AIM/VISUAL/WORLD/CONFIG/AC/INFO), HUD
  de sessão, overlay visual, editor de config/presets/hotkeys via named pipe
  `\\.\pipe\onz-core` (core dono do config, hot-swap em runtime) e toggle de
  stream-proof por F8 (`WDA_EXCLUDEFROMCAPTURE`).
- **Mira e humanizer:** mira precisa com humanizer v2 e lead; refinamentos v0.2
  (config v4: keybinds + panic, override humano, visibilidade por
  `m_bSpottedByMask` com graça, mix de ossos, lead por velocidade real, presets)
  e refinamentos v5 (QPC, perfil em sino, envelope de desvios, tremor senoidal,
  feedforward, override por janela acumulada 2,5°/80 ms, config v5 com migração
  em memória).
- **Perfis e assistência:** perfis por arma (AK/M4/AWP/SSG/pistol/Deagle), RCS,
  auto-scope AWP/SSG com respeito ao zoom manual e triggerbot com hitchance,
  distância e deferência ao disparo do jogador (config v3).
- **WORLD e VISUAL:** C4/timer/defuse/site, granadas/projéteis, armas no chão e
  regras da rodada lidos do jogo e desenhados no overlay e na aba WORLD; VISUAL
  com barra de armadura, ocultar dormant, distância máxima, 3 estilos de caixa e
  cor personalizada. Offsets promovidos para 19 globais + 71 campos.
- **Hub e distribuição (`onz-hub`):** Tauri 2 (Rust + WebView2) com onboarding
  01–05, tray, captura de teclas pelo backend, presets, updater assinado
  (minisign) no canal público do GitHub Releases, feed de offsets Ed25519
  opcional e instalador Inno Setup per-user (`%LOCALAPPDATA%\Programs\ONZ`).
- **Hardening S2.4:** scanner próprio read-only (`tools/hardening_audit.py`),
  strings neutras e zero telemetria; auditoria estática e baseline de runtime
  documentados em [hardening.md](hardening.md).
- **Correções S2.1.1:** `latest.json` em UTF-8 sem BOM; core/panel em Job Object
  `KILL_ON_JOB_CLOSE`; panic/rearm locais atualizam status; stats limitados a
  1000 engajamentos no JSON com totais completos; validação Rust espelhada;
  rebuild replics distância/FOV e reverte osso em falha; leitura de módulos com
  realocação em `ERROR_INSUFFICIENT_BUFFER`.
- **Publicação:** histórico reescrito sem dados locais, repositório
  `pomoudoro/onz` público e limpo, par minisign do updater rotacionado (chaves
  fora do repo), release e canal anônimo validados, CI Windows verde (C++ e hub).
  Evidências em [validation.md](validation.md) (seção Publicação pública).
- **Limites conhecidos:** validação ao vivo com input físico (Tier S #2) e
  `--verify --soak 1` com partida/bots ativos; update automático pela UI no
  próximo bump; observação ao vivo de C4 plantada, granadas e `dormant=1`;
  capturas do painel são da validação S2.1, anteriores ao lote S2.2 WORLD.

## S1 — v0.1 (base do core)

- `onz-core` C++20 x64 somente leitura: gate de build em duas pontas
  (disco + runtime), pipeline de offsets, leitura de entidades e ossos, seleção
  de alvo, humanizer v1, mira por `SendInput` calibrada, config/stats e CLI.
- Offsets da build `27459479`: 19 globais + 39 campos naquele lote
  ([offsets.md](offsets.md)).
- Validação offline em bots (`cs2_aim`, 3 × 30 s): 21 engajamentos, 15 hits
  (71,4%), 10 kills HS, reação média 186 ms, aquisição 351 ms, erro final médio
  0,382° ([validation.md](validation.md)).
