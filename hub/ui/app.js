const invoke = window.__TAURI__.core.invoke;
const $ = (sel) => document.querySelector(sel);
const $$ = (sel) => Array.from(document.querySelectorAll(sel));

document.addEventListener("contextmenu", (e) => e.preventDefault());

let currentState = null;
let lastBuildCheck = null;
let updateAvailable = false;
let updateStatus = null;
const stepUi = {};
let busy = false;
let configView = null;
let configDirty = false;
let activeTab = "inicio";
let lastDiag = null;
let prevAttached = null;
let prevCs2 = null;
let lastStateError = "";
let confirmResolver = null;

function nowStamp() {
  const d = new Date();
  return d.toTimeString().slice(0, 8);
}

function errText(e) {
  if (typeof e === "string") return e;
  if (e && typeof e.message === "string") return e.message;
  return String(e);
}

function setText(sel, value) {
  const el = $(sel);
  if (el) el.textContent = value;
}

function shortPath(p) {
  if (!p) return "—";
  if (p.length <= 52) return p;
  return "…" + p.slice(p.length - 51);
}

function pct(rate) {
  return `${Math.round((Number(rate) || 0) * 100)}%`;
}

function fmtMs(v) {
  const n = Number(v) || 0;
  return `${n.toFixed(0)} ms`;
}

function fmtWhen(iso) {
  if (!iso) return "—";
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return iso;
  return d.toLocaleString("pt-BR", { day: "2-digit", month: "2-digit", hour: "2-digit", minute: "2-digit" });
}

/* ----------------------------------------------------------------- toasts -- */

function toast(text, kind = "info") {
  const box = $("#toasts");
  if (!box) return;
  const clean = String(text || "").replace(/\s+/g, " ").trim();
  const el = document.createElement("div");
  el.className = `toast ${kind}`;
  el.textContent = clean.length > 150 ? clean.slice(0, 147) + "…" : clean;
  box.appendChild(el);
  while (box.children.length > 4) box.removeChild(box.firstChild);
  setTimeout(() => {
    el.classList.add("out");
    setTimeout(() => el.remove(), 200);
  }, 3600);
}

/* -------------------------------------------------------------------- log -- */

function trimLog() {
  const box = $("#activity");
  while (box.children.length > 250) box.removeChild(box.firstChild);
}

function addLog(text, kind = "info") {
  const box = $("#activity");
  if (!box) return;
  const lines = String(text).split(/\r?\n/);
  for (const raw of lines) {
    if (raw.trim() === "") continue;
    const line = document.createElement("div");
    line.className = `term-line ${kind}`;
    const t = document.createElement("span");
    t.className = "t";
    t.textContent = nowStamp();
    line.appendChild(t);
    line.appendChild(document.createTextNode(raw));
    box.appendChild(line);
  }
  box.scrollTop = box.scrollHeight;
  trimLog();
}

function addLogDetail(label, text) {
  const box = $("#activity");
  if (!box) return;
  const det = document.createElement("details");
  det.className = "term-details";
  const sum = document.createElement("summary");
  sum.textContent = `${nowStamp()} ${label}`;
  const pre = document.createElement("pre");
  const body = String(text);
  pre.textContent = body.length > 14000 ? "…" + body.slice(-14000) : body;
  det.appendChild(sum);
  det.appendChild(pre);
  box.appendChild(det);
  box.scrollTop = box.scrollHeight;
  trimLog();
}

async function copyText(text) {
  try {
    if (navigator.clipboard && window.isSecureContext) {
      await navigator.clipboard.writeText(text);
      return true;
    }
  } catch (_) {}
  try {
    const ta = document.createElement("textarea");
    ta.value = text;
    ta.style.position = "fixed";
    ta.style.opacity = "0";
    document.body.appendChild(ta);
    ta.select();
    const ok = document.execCommand("copy");
    ta.remove();
    return ok;
  } catch (_) {
    return false;
  }
}

async function handleLogTool(kind) {
  if (kind === "clear") {
    $("#activity").replaceChildren();
    addLog("atividade limpa.", "info");
    return;
  }
  if (kind === "copy") {
    const ok = await copyText($("#activity").innerText);
    toast(ok ? "Atividade copiada" : "Não foi possível copiar", ok ? "ok" : "err");
    return;
  }
  if (kind === "copy-core") {
    const ok = await copyText($("#diag-core-log").textContent);
    toast(ok ? "Log do core copiado" : "Não foi possível copiar", ok ? "ok" : "err");
    return;
  }
  if (kind === "copy-diag") {
    const paths = ["#diag-root", "#diag-config", "#diag-offsets", "#diag-logs", "#diag-stats"]
      .map((sel) => `${sel.slice(6)}: ${$(sel)?.textContent || "—"}`)
      .join("\n");
    const text = `ONZ Hub ${currentState ? currentState.version : "?"}\n${paths}\n\n--- log do core ---\n${$("#diag-core-log").textContent}\n\n--- atividade ---\n${$("#activity").innerText}`;
    const ok = await copyText(text);
    toast(ok ? "Diagnóstico copiado" : "Não foi possível copiar", ok ? "ok" : "err");
  }
}

/* ----------------------------------------------------------------- render -- */

function setBadge(name, text, cls = "") {
  const el = document.querySelector(`[data-badge="${name}"]`);
  if (!el) return;
  el.textContent = text;
  el.className = `badge ${cls}`.trim();
}

function setStepState(id, cls) {
  const el = $(id);
  if (!el) return;
  el.classList.remove("done", "warn", "bad");
  if (cls) el.classList.add(cls);
}

/* Cards do Início: detalhes só aparecem quando o passo está ativo/online.
   Fora isso, viram uma linha compacta (título + resumo + badge) e expandem
   ao clicar; transições de estado (ex.: CS2 abriu, anexou) reabrem sozinhas
   e descartam qualquer expandir/recolher manual anterior. */
function applyStep(id, autoKey, wantOpen, summary) {
  const card = $(`#${id}`);
  if (!card) return;
  const ui = stepUi[id] || (stepUi[id] = { auto: "", manual: null, summary: "" });
  if (ui.auto !== autoKey) {
    ui.auto = autoKey;
    ui.manual = null;
  }
  ui.summary = summary;
  const open = ui.manual === null ? wantOpen : ui.manual;
  card.classList.toggle("collapsed", !open);
  const sum = card.querySelector(".step-summary");
  if (sum) sum.textContent = summary;
  const btn = card.querySelector(".step-chev");
  if (btn) {
    btn.setAttribute("aria-expanded", open ? "true" : "false");
    btn.setAttribute("aria-label", open ? "Recolher detalhes" : "Expandir detalhes");
  }
}

function toggleStep(id) {
  const card = $(`#${id}`);
  const ui = stepUi[id];
  if (!card || !ui) return;
  ui.manual = card.classList.contains("collapsed");
  applyStep(id, ui.auto, false, ui.summary);
}

function setUpdateStatus(kind, version) {
  updateStatus = { kind, version: version || "" };
  if (kind === "available") setBadge("update", `v${version}`, "warn");
  else if (kind === "unreachable") setBadge("update", "sem canal", "warn");
  else if (kind === "ok") setBadge("update", "em dia", "ok");
  else setBadge("update", "não checado", "");
}

function renderChips(st) {
  const chips = $("#config-chips");
  if (!chips) return;
  if (!st.config) {
    chips.replaceChildren();
    return;
  }
  const c = st.config;
  const items = [
    [`fov ${Number(c.fov_deg).toFixed(1)}°`, ""],
    [`visível ${c.visible_only ? "sim" : "não"}`, c.visible_only ? "ok" : "warn"],
    [`ossos ${c.bone_mix ? "mix" : "fixo"}`, ""],
    [`rcs ${c.rcs_enabled ? "on" : "off"}`, c.rcs_enabled ? "ok" : ""],
    [`scope ${c.scope_mode}`, ""],
    [`trigger ${c.triggerbot_enabled ? "on" : "off"}`, c.triggerbot_enabled ? "warn" : ""],
    [c.calibrated ? "calibrado" : "teórico", c.calibrated ? "ok" : "warn"],
    [`config v${c.version} · ${st.config_source}`, st.config_source === "default" ? "warn" : ""],
  ];
  chips.replaceChildren(
    ...items.map(([txt, cls]) => {
      const s = document.createElement("span");
      s.className = `chip ${cls}`.trim();
      s.textContent = txt;
      return s;
    })
  );
}

function render(st) {
  currentState = st;
  setText("#hub-version", `hub v${st.version}`);
  setText("#pill-build", `build ${st.target_build}`);
  const pillCs2 = $("#pill-cs2");
  pillCs2.textContent = st.cs2_running ? "CS2 aberto" : "CS2 fechado";
  pillCs2.className = `pill ${st.cs2_running ? "ok" : ""}`;

  const installOk = st.core_present && st.panel_present && st.offsets_present;
  setText("#core-path", shortPath(st.core_path));
  setText("#panel-path", shortPath(st.panel_path));
  setText("#root-path", shortPath(st.root));
  setStepState("#step-install", installOk ? "done" : "bad");
  setBadge("install", installOk ? "ok" : "incompleto", installOk ? "ok" : "bad");

  setText("#build-target", String(st.target_build));
  setText("#build-patch", st.build ? st.build.patch_version : "—");
  setText("#build-dw", st.build ? String(st.build.dw_build_number) : "—");
  setText("#offsets-count", st.build ? `${st.build.offline_files} campos · build ${st.build.build}` : "—");
  const buildMetaOk = !!st.build && st.build.build === st.target_build && st.core_present;
  if (lastBuildCheck) {
    setStepState("#step-build", lastBuildCheck.ok ? "done" : "bad");
    setBadge(
      "build",
      lastBuildCheck.ok ? (lastBuildCheck.attach_ok ? "runtime ok" : "pacote ok") : "falhou",
      lastBuildCheck.ok ? "ok" : "bad"
    );
  } else {
    setStepState("#step-build", buildMetaOk ? "done" : "warn");
    setBadge("build", buildMetaOk ? "pacote ok" : "checar", buildMetaOk ? "ok" : "warn");
  }

  setText("#cs2-status", st.cs2_running ? "em execução" : "fechado");
  setText("#cs2-pids", st.cs2_running ? st.cs2_pids.join(", ") : "—");
  setStepState("#step-cs2", st.cs2_running ? "done" : "warn");
  setBadge("cs2", st.cs2_running ? "aberto" : "aguardando", st.cs2_running ? "ok" : "warn");

  const attached = st.core_running;
  setText("#core-status", st.core_running ? `rodando · pid ${st.core_pid}` : "parado");
  setText("#panel-status", st.panel_running ? `overlay · pid ${st.panel_pid}` : "parado");
  if (st.config) {
    const c = st.config;
    const trig = c.triggerbot_enabled ? "trigger on" : "trigger off";
    setText(
      "#config-status",
      `v${c.version} · fov ${numberOr(c.fov_deg, 1)}° · rcs ${c.rcs_enabled ? "on" : "off"} · scope ${c.scope_mode} · ${trig}`
    );
    setText(
      "#session-keys",
      `teclas: mira ${keyBindLabel(c.aim_key, c.aim_mode)} · trigger ${keyBindLabel(c.trigger_key, c.trigger_mode)} · panic ${keyLabel(c.panic_key)}`
    );
  } else {
    setText("#config-status", "—");
    setText("#session-keys", "teclas: —");
  }
  const qd = $("#quick-dm-toggle");
  if (qd && document.activeElement !== qd) {
    const on = !!(st.config && st.config.ignore_teammates === false && st.config.visible_only === false && st.overlay_show_allies);
    qd.checked = on;
    setText("#quick-dm-label", on ? "ligado" : "desligado");
  }
  setStepState("#step-attach", attached ? "done" : st.cs2_running ? "warn" : "");
  setBadge("attach", attached ? "anexado" : "parado", attached ? "ok" : "");
  renderChips(st);

  const ls = st.last_session;
  if (ls) {
    if (!ls.engagements) {
      setText(
        "#last-session-line",
        `última sessão: sem engajamentos · modo ${ls.mode || ls.weapon || "—"} · ${fmtWhen(ls.ended_at)}`
      );
    } else {
      setText(
        "#last-session-line",
        `última sessão: ${ls.engagements} engajamentos · ${pct(ls.on_target_rate)} on-target · reação ${fmtMs(ls.reaction_ms_mean)} · ${(ls.weapon || ls.mode || "—").toUpperCase()}`
      );
    }
  } else {
    setText("#last-session-line", "Nenhuma sessão registrada ainda.");
  }

  // Hero
  const hero = $("#hero");
  let heroClass = "hero card ";
  let title = "Carregando…";
  let sub = "";
  if (!installOk) {
    heroClass += "bad";
    title = "Instalação incompleta";
    sub = "Faltam componentes do pacote ONZ nesta instalação. Reinstale pelo ONZ-Setup ou confira a raiz detectada.";
  } else if (attached) {
    heroClass += "attached";
    title = "Anexado ao CS2";
    sub = `core pid ${st.core_pid}${st.panel_running ? ` · overlay pid ${st.panel_pid}` : " · overlay ausente"} · config ${st.config ? `fov ${numberOr(st.config.fov_deg, 1)}° · rcs ${st.config.rcs_enabled ? "on" : "off"} · ${st.config.triggerbot_enabled ? "trigger on" : "trigger off"}` : "—"}`;
  } else if (st.cs2_running) {
    heroClass += "open";
    title = "CS2 aberto";
    sub = "Entre em uma partida (signOnState FULL) e clique em Jogar agora para anexar o core read-only + overlay.";
  } else {
    heroClass += "closed";
    title = "CS2 fechado";
    sub = "Inicie o CS2 pelo hub ou pelo Steam e entre em um mapa de treino com bots.";
  }
  if (hero) hero.className = heroClass;
  setText("#hero-title", title);
  setText("#hero-sub", sub);

  setText("#update-current", `v${st.version}`);
  setText("#diag-root", shortPath(st.root));
  setText("#diag-config", shortPath(st.config ? st.config.path : `${st.root}\\config`));
  setText("#diag-offsets", shortPath(st.offsets_path));
  setText("#diag-logs", shortPath(st.log_dir));

  const btnPlay = $("#btn-play");
  if (st.cs2_running) {
    btnPlay.textContent = attached ? "Reanexar" : "Jogar agora (anexar)";
  } else {
    btnPlay.textContent = "Abrir CS2 pelo Steam";
  }

  if (prevAttached === true && !attached) {
    addLog("sessão anexada terminou (desanexada ou encerrada pelo core/CS2).", "warn");
  }
  if (prevCs2 === true && !st.cs2_running) {
    addLog("CS2 fechado.", "info");
  }
  prevAttached = attached;
  prevCs2 = st.cs2_running;

  // Etapas do Início: recolhe o que está ok/parado/offline; expande o ativo.
  applyStep(
    "step-install",
    installOk ? "ok" : "bad",
    !installOk,
    installOk ? "pacote completo · core, panel e offsets" : "faltam componentes — reinstale pelo Setup"
  );

  const buildKey = lastBuildCheck
    ? lastBuildCheck.ok
      ? lastBuildCheck.attach_ok
        ? "checked-runtime"
        : "checked-package"
      : "checked-fail"
    : buildMetaOk
      ? "meta-ok"
      : "meta-bad";
  const buildWarn = !buildMetaOk || !!(lastBuildCheck && !lastBuildCheck.ok);
  const buildSummary = st.build
    ? `build ${st.build.build} · ${st.build.offline_files} campos · patch ${st.build.patch_version}`
    : "sem metadados de build";
  applyStep("step-build", buildKey, buildWarn, buildSummary);

  applyStep(
    "step-cs2",
    st.cs2_running ? "open" : "closed",
    !!st.cs2_running,
    st.cs2_running ? `em execução · pid ${st.cs2_pids.join(", ")}` : "fechado · aguardando o jogo"
  );

  const attachKey = attached ? "attached" : st.cs2_running ? "ready" : "idle";
  const attachSummary = attached
    ? `anexado · core pid ${st.core_pid}${st.panel_running ? ` · overlay pid ${st.panel_pid}` : " · overlay ausente"}`
    : st.cs2_running
      ? "parada · CS2 aberto, pronto para anexar"
      : "parada · sem core/overlay";
  applyStep("step-attach", attachKey, !!attached, attachSummary);

  if (!updateStatus) setUpdateStatus(null);
  const uKind = updateStatus.kind || "idle";
  const updateSummary =
    uKind === "available"
      ? `v${updateStatus.version} disponível`
      : uKind === "unreachable"
        ? "canal offline · offsets locais seguem valendo"
        : uKind === "ok"
          ? "sem atualização pendente"
          : `v${st.version} · não checado`;
  applyStep("step-update", uKind, uKind === "available", updateSummary);

  applyAvailability();
}

function numberOr(v, digits) {
  const n = Number(v);
  return Number.isFinite(n) ? n.toFixed(digits) : "?";
}

function applyAvailability() {
  const st = currentState;
  const attached = !!(st && st.core_running);
  $$("button[data-action]").forEach((b) => {
    const a = b.dataset.action;
    let dis = busy;
    if (a === "detach") dis = dis || !attached;
    if (a === "install-update") {
      b.hidden = !updateAvailable;
      dis = dis || !updateAvailable;
    }
    if (["save-config", "save-apply", "reload-config", "load-default", "load-preset", "apply-preset", "reset-keys"].includes(a)) {
      dis = dis || !configView;
    }
    b.disabled = dis;
  });
  const qd = $("#quick-dm-toggle");
  if (qd) qd.disabled = busy || !configView;
}

async function refresh() {
  try {
    const st = await invoke("hub_state");
    lastStateError = "";
    render(st);
  } catch (e) {
    const msg = errText(e);
    if (msg !== lastStateError) {
      lastStateError = msg;
      addLog(`estado: ${msg}`, "err");
    }
  }
}

/* ---------------------------------------------------------------- actions -- */

function reportResult(res, okLabel) {
  if (res.ok) {
    addLog(`${okLabel}: ${res.message}`, "ok");
    toast(res.message, "ok");
  } else {
    addLog(`erro: ${res.message}`, "err");
    toast(res.message, "err");
  }
  if (res.log && res.log.trim()) {
    addLogDetail(res.ok ? "detalhes" : "log do erro", res.log.trim());
  }
}

async function runAction(name, fn, btn) {
  if (busy) return;
  busy = true;
  if (btn) btn.classList.add("loading");
  applyAvailability();
  try {
    await fn();
  } catch (e) {
    const msg = errText(e);
    addLog(`erro: ${msg}`, "err");
    toast(msg, "err");
  } finally {
    if (btn) btn.classList.remove("loading");
    busy = false;
    applyAvailability();
    await refresh();
    if (activeTab === "diag") refreshDiagnostics();
  }
}

const actions = {
  async "close-app"() {
    openCloseModal();
  },
  async "open-root"() {
    reportResult(await invoke("open_path", { kind: "root" }), "pasta");
  },
  async "open-config"() {
    reportResult(await invoke("open_path", { kind: "config" }), "config");
  },
  async "open-offsets"() {
    reportResult(await invoke("open_path", { kind: "offsets" }), "offsets");
  },
  async "open-logs"() {
    reportResult(await invoke("open_path", { kind: "logs" }), "logs");
  },
  async "open-stats"() {
    reportResult(await invoke("open_path", { kind: "stats" }), "stats");
  },
  async "check-build"() {
    addLog("checando build e gate em disco/runtime…", "info");
    const res = await invoke("check_build");
    lastBuildCheck = res;
    reportResult(res, res.attach_ok ? "build validada em runtime" : "build");
  },
  async "sync-offsets"() {
    const feed = ($("#feed-url").value || "").trim() || null;
    addLog(feed ? "baixando manifesto assinado de offsets…" : "validando offsets incluídos…", "info");
    const res = await invoke("sync_offsets", { feedUrl: feed });
    reportResult({ ok: res.ok, message: res.message, log: (res.files || []).join("\n") }, "offsets");
  },
  async play() {
    const st = await invoke("hub_state");
    if (!st.cs2_running) {
      addLog("CS2 fechado; iniciando pelo Steam…", "info");
      reportResult(await invoke("launch_cs2"), "CS2");
      return;
    }
    if (st.core_running) {
      addLog("já anexado; reanexando para aplicar config atual…", "info");
      reportResult(await invoke("detach"), "desanexado");
    }
    addLog("anexando core read-only + overlay (o core confirma o gate de runtime)…", "info");
    reportResult(await invoke("attach"), "anexado");
  },
  async detach() {
    addLog("desanexando…", "info");
    reportResult(await invoke("detach"), "desanexado");
  },
  async "check-update"() {
    addLog("consultando updater assinado…", "info");
    const res = await invoke("check_update");
    updateAvailable = !!res.available;
    addLog(res.message + (res.notes ? ` — ${res.notes}` : ""), res.available ? "ok" : "info");
    const unreachable = res.message.startsWith("sem atualização acessível") || res.message.startsWith("updater indisponível") || res.message.startsWith("falha ao consultar atualização");
    toast(res.message, res.available ? "ok" : unreachable ? "warn" : "info");
    if (res.available) {
      const b = $("#btn-install-update");
      b.hidden = false;
      b.textContent = `Instalar v${res.version}`;
    } else {
      $("#btn-install-update").hidden = true;
    }
    setUpdateStatus(res.available ? "available" : unreachable ? "unreachable" : "ok", res.version);
    applyAvailability();
  },
  async "install-update"() {
    addLog("baixando e instalando atualização assinada…", "info");
    reportResult(await invoke("install_update"), "updater");
  },
  async "save-config"() {
    await persistConfig(false);
  },
  async "save-apply"() {
    await persistConfig(true);
  },
  async "reload-config"() {
    if (configDirty) {
      const ok = await openConfirm({
        title: "Descartar mudanças?",
        text: "As alterações não salvas no formulário serão perdidas e o config será relido do disco.",
        okLabel: "Descartar mudanças",
      });
      if (!ok) return;
    }
    await loadConfig();
    addLog("config recarregado do disco; mudanças descartadas.", "info");
  },
  async "load-default"() {
    if (!configView) return;
    if (configDirty) {
      const ok = await openConfirm({
        title: "Carregar o padrão?",
        text: "O formulário será preenchido com o config/default.json e as alterações não salvas serão substituídas.",
        okLabel: "Carregar padrão",
      });
      if (!ok) return;
    }
    configView.config = JSON.parse(JSON.stringify(configView.default_config));
    populateConfig();
    setConfigDirty(true);
    addLog("padrão (default.json) carregado no formulário — ainda não salvo.", "info");
    toast("Padrão carregado no formulário", "info");
  },
  async "load-preset"() {
    const preset = selectedPreset();
    if (!preset) return;
    if (configDirty) {
      const ok = await openConfirm({
        title: "Substituir alterações não salvas?",
        text: `Carregar o preset ${preset.label} no formulário descarta as mudanças que ainda não foram gravadas.`,
        okLabel: "Carregar preset",
      });
      if (!ok) return;
    }
    configView.config = JSON.parse(JSON.stringify(preset.config));
    populateConfig();
    setConfigDirty(true);
    addLog(`preset ${preset.label} carregado no formulário — revise e salve.`, "info");
    toast(`Preset ${preset.label} no formulário`, "info");
  },
  async "apply-preset"() {
    const preset = selectedPreset();
    if (!preset) return;
    const st = await invoke("hub_state");
    const extra = st.core_running ? " O core ativo recarrega o novo config em runtime (sem reanexar)." : "";
    const ok = await openConfirm({
      title: `Aplicar preset ${preset.label}?`,
      text: `Isso grava o preset em config/local.json (mantendo backup .bak) e substitui o config atual.${extra}`,
      okLabel: "Aplicar e salvar",
    });
    if (!ok) return;
    addLog(`aplicando preset ${preset.label} em config/local.json…`, "info");
    const res = await invoke("apply_preset", { name: preset.name });
    reportResult(res, "preset");
    await loadConfig();
    await reapplyIfAttached();
  },
  async "reset-keys"() {
    if (!configView) return;
    const dk = (configView.default_config && configView.default_config.keys) || {};
    const fallback = {
      aim: "xbutton2",
      aim_mode: "hold",
      triggerbot: "xbutton1",
      triggerbot_mode: "hold",
      panic: "end",
    };
    cancelKeyCapture();
    for (const field of ["aim", "aim_mode", "triggerbot", "triggerbot_mode", "panic"]) {
      const val = typeof dk[field] === "string" ? dk[field] : fallback[field];
      cfgSet(configView.config, `keys.${field}`, val);
    }
    populateConfig();
    setConfigDirty(true);
    addLog("teclas restauradas para o padrão — revise e salve.", "info");
    toast("Teclas restauradas ao padrão", "info");
  },
};

/* ---------------------------------------------------------------- config -- */

const OUTPUT_FMT = {
  "aim.fov_deg": (v) => `${Number(v).toFixed(1)}°`,
  "aim.lead_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "aim.visibility_grace_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "aim.max_distance_m": (v) => (Number(v) > 0 ? `${Number(v).toFixed(0)} m` : "sem limite"),
  "humanizer.correction_tau_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "humanizer.duration_jitter_pct": (v) => `${Number(v).toFixed(0)}%`,
  "humanizer.arc_pct": (v) => `${Number(v).toFixed(0)}%`,
  "humanizer.override_residual_deg": (v) => `${Number(v).toFixed(2)}°`,
  "humanizer.override_window_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "humanizer.override_pause_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "rcs.strength": (v) => Number(v).toFixed(2),
  "rcs.max_step_deg": (v) => `${Number(v).toFixed(0)}°`,
  "rcs.tail_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "scope.toggle_cooldown_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "scope.hold_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "scope.release_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "scope.manual_override_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "triggerbot.delay_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "triggerbot.hold_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "triggerbot.cooldown_ms": (v) => `${Number(v).toFixed(0)} ms`,
  "triggerbot.max_distance_m": (v) => (Number(v) > 0 ? `${Number(v).toFixed(0)} m` : "sem limite"),
  "triggerbot.min_hitchance": (v) => Number(v).toFixed(2),
  "triggerbot.accuracy_zero": (v) => Number(v).toFixed(2),
};

function cfgGet(obj, path) {
  return path.split(".").reduce((o, k) => (o == null ? undefined : o[k]), obj);
}

function cfgSet(obj, path, value) {
  const parts = path.split(".");
  let cur = obj;
  for (let i = 0; i < parts.length - 1; i++) {
    if (typeof cur[parts[i]] !== "object" || cur[parts[i]] === null) cur[parts[i]] = {};
    cur = cur[parts[i]];
  }
  cur[parts[parts.length - 1]] = value;
}

function setConfigDirty(dirty) {
  configDirty = dirty;
  const badge = $("#cfg-dirty-badge");
  if (badge) {
    badge.textContent = dirty ? "não salvo" : "salvo";
    badge.className = `badge ${dirty ? "warn" : "ok"}`;
  }
  const tab = $("#tab-config");
  if (tab) {
    tab.classList.toggle("dirty", dirty);
    tab.title = dirty ? "Há alterações não salvas na configuração" : "";
  }
}

function updateConfigOutputs() {
  if (!configView) return;
  $$("[data-out]").forEach((out) => {
    const path = out.dataset.out;
    const v = cfgGet(configView.config, path);
    const fmt = OUTPUT_FMT[path];
    out.textContent = v === undefined || v === null ? "—" : fmt ? fmt(v) : String(v);
  });
}

function renderMouseReadout() {
  const box = $("#cfg-mouse");
  const badge = $("#cfg-mouse-badge");
  if (!box || !configView) return;
  const m = configView.config.mouse || {};
  const rows = [
    ["sensibilidade", Number(m.sensitivity || 0).toFixed(2)],
    ["calibrado", m.calibrated ? "sim" : "não"],
    ["counts/grau x", Number(m.counts_per_degree_x || 0).toFixed(3)],
    ["counts/grau y", Number(m.counts_per_degree_y || 0).toFixed(3)],
    ["calibrado em", m.calibrated_at || "—"],
  ];
  box.replaceChildren(
    ...rows.map(([k, v]) => {
      const div = document.createElement("div");
      const s = document.createElement("span");
      s.textContent = k;
      const b = document.createElement("b");
      b.textContent = v;
      div.appendChild(s);
      div.appendChild(b);
      return div;
    })
  );
  if (badge) {
    badge.textContent = m.calibrated ? "calibrado" : "teórico";
    badge.className = `badge ${m.calibrated ? "ok" : "warn"}`;
  }
}

/* --------------------------------------------------------------- keybinds -- */

const KEY_ALWAYS = new Set(["always", "sempre", "none", "off"]);
const KEY_MODE_ALWAYS = new Set(["always", "sempre", "on", "sempre_on"]);
const KEY_RESERVED = new Set([
  "lbutton",
  "rbutton",
  "left",
  "right",
  "mouse1",
  "mouse2",
  "leftbutton",
  "rightbutton",
  "vk_lbutton",
  "vk_rbutton",
]);
const KEY_NAMED = new Set([
  "xbutton1", "x1", "mouse4", "xbutton2", "x2", "mouse5", "mbutton", "middle",
  "end", "home", "insert", "delete", "del", "pgup", "pageup", "pgdn", "pagedown",
  "pause", "scroll", "scrolllock", "capslock", "numlock", "tab", "space", "enter",
  "return", "esc", "escape", "backspace", "up", "down", "uparrow", "downarrow",
  "leftarrow", "rightarrow", "shift", "lshift", "rshift", "ctrl", "control",
  "lctrl", "rctrl", "alt", "lalt", "ralt", "tilde", "grave",
  ...Array.from({ length: 16 }, (_, i) => `f${i + 1}`),
]);
const KEY_LABELS = {
  xbutton1: "XButton1",
  x1: "XButton1",
  mouse4: "XButton1",
  xbutton2: "XButton2",
  x2: "XButton2",
  mouse5: "XButton2",
  mbutton: "MButton",
  middle: "MButton",
  lshift: "LShift",
  rshift: "RShift",
  lctrl: "LCtrl",
  rctrl: "RCtrl",
  lalt: "LAlt",
  ralt: "RAlt",
  pgup: "PgUp",
  pageup: "PgUp",
  pgdn: "PgDn",
  pagedown: "PgDn",
  capslock: "CapsLock",
  numlock: "NumLock",
  scrolllock: "ScrollLock",
  backspace: "Backspace",
  esc: "Esc",
  escape: "Esc",
  del: "Delete",
  leftarrow: "←",
  rightarrow: "→",
  uparrow: "↑",
  downarrow: "↓",
  up: "↑",
  down: "↓",
  tilde: "~",
  grave: "~",
  "`": "~",
};
const KEY_FIELD_LABELS = { aim: "Mira", triggerbot: "Triggerbot", panic: "Panic" };

function normKey(s) {
  return String(s || "").replace(/[\s_-]/g, "").toLowerCase();
}

function keyLabel(name) {
  const v = normKey(name);
  if (!v) return "—";
  if (KEY_ALWAYS.has(v)) return "sempre";
  if (KEY_LABELS[v]) return KEY_LABELS[v];
  if (Array.from(v).length === 1) return v.toUpperCase();
  return v.charAt(0).toUpperCase() + v.slice(1);
}

function keyStatus(name, allowAlways, mode) {
  const raw = String(name || "").trim();
  const v = normKey(raw);
  const modeNorm = normKey(mode);
  if (!v) return { cls: "warn", short: "vazia", long: "defina uma tecla" };
  if (KEY_RESERVED.has(v)) {
    return { cls: "bad", short: "reservada", long: "botão esquerdo/direito do mouse é reservado" };
  }
  if (KEY_ALWAYS.has(v)) {
    if (!allowAlways) return { cls: "bad", short: "proibida", long: "'always' não é permitido no panic" };
    if (!KEY_MODE_ALWAYS.has(modeNorm)) {
      return { cls: "bad", short: "modo!", long: "'always' exige modo always" };
    }
    return { cls: "ok", short: "sempre", long: "sempre ligada (modo always)" };
  }
  let valid = KEY_NAMED.has(v);
  if (!valid && Array.from(v).length === 1) valid = /^[a-z0-9`]$/.test(v);
  if (!valid) return { cls: "bad", short: "inválida", long: `tecla desconhecida: ${raw}` };
  if (KEY_MODE_ALWAYS.has(modeNorm)) {
    return { cls: "ok", short: "sempre", long: "modo always: ignora a tecla e fica sempre ativa" };
  }
  return { cls: "ok", short: "ok", long: `${keyLabel(raw)} · ${mode || "hold"}` };
}

function keyBindLabel(key, mode) {
  if (KEY_MODE_ALWAYS.has(normKey(mode))) return "sempre (always)";
  if (KEY_ALWAYS.has(normKey(key))) return `sempre (${mode || "hold"})`;
  return `${keyLabel(key)} · ${mode || "hold"}`;
}

function updateKeysUi() {
  if (!configView) return;
  const keys = configView.config.keys || {};
  const modeOf = (k) => keys[`${k}_mode`] || "hold";
  const states = {
    aim: keyStatus(keys.aim, true, modeOf("aim")),
    triggerbot: keyStatus(keys.triggerbot, true, modeOf("triggerbot")),
    panic: keyStatus(keys.panic, false, "hold"),
  };
  for (const [id, st] of Object.entries(states)) {
    const el = $(`#key-state-${id}`);
    if (!el) continue;
    el.textContent = st.short;
    el.className = `key-state ${st.cls}`;
    el.title = st.long;
  }
  const summary = $("#keys-summary");
  if (!summary) return;
  const items = [
    [`mira ${keyBindLabel(keys.aim, modeOf("aim"))}`, states.aim.cls],
    [`trigger ${keyBindLabel(keys.triggerbot, modeOf("triggerbot"))}`, states.triggerbot.cls],
    [`panic ${keyLabel(keys.panic)}`, states.panic.cls],
  ];
  summary.replaceChildren(
    ...items.map(([text, cls]) => {
      const span = document.createElement("span");
      span.className = `chip${cls === "ok" || cls === "bad" || cls === "warn" ? ` ${cls}` : ""}`;
      span.textContent = text;
      return span;
    })
  );
}

let capturing = null;
let captureSeq = 0;

function stopKeyCapture() {
  if (!capturing) return;
  const { btn, field } = capturing;
  capturing = null;
  btn.textContent = "Capturar";
  btn.classList.remove("capturing");
  btn.setAttribute("aria-pressed", "false");
  if (field) field.classList.remove("capturing");
}

function cancelKeyCapture() {
  if (!capturing) return;
  stopKeyCapture();
  invoke("cancel_key_capture").catch(() => {});
}

async function startKeyCapture(path) {
  const input = $(`[data-cfg="${path}"]`);
  const btn = $(`[data-capture="${path}"]`);
  if (!input || !btn || !configView) return;
  if (capturing && capturing.path === path) {
    cancelKeyCapture();
    return;
  }
  if (capturing) cancelKeyCapture();
  const field = input.closest(".key-field");
  const seq = ++captureSeq;
  capturing = { path, input, btn, field, seq };
  btn.textContent = "Cancelar";
  btn.classList.add("capturing");
  btn.setAttribute("aria-pressed", "true");
  if (field) field.classList.add("capturing");
  input.blur();
  addLog("capturando tecla — aperte a tecla ou o botão do mouse (Esc cancela)…", "info");
  toast("Aperte a tecla ou o botão do mouse (Esc cancela)", "info");
  let res;
  try {
    res = await invoke("capture_next_key", { timeoutMs: 15000 });
  } catch (e) {
    if (capturing && capturing.seq === seq) {
      stopKeyCapture();
      toast(`captura: ${errText(e)}`, "err");
    }
    return;
  }
  if (!capturing || capturing.seq !== seq) return;
  if (res && res.reason === "key" && res.key) {
    applyCapturedKey(res.key);
    return;
  }
  stopKeyCapture();
  if (!res) return;
  addLog(`captura: ${res.reason}${res.key ? ` (${res.key})` : ""}`, "info");
  if (res.reason === "reserved") {
    toast("botão esquerdo/direito do mouse é reservado — use o lateral (X1/X2) ou o do meio", "err");
  } else if (res.reason === "blur") {
    toast("captura cancelada: a janela do hub perdeu o foco", "info");
  } else if (res.reason === "timeout") {
    toast("captura: tempo esgotado — clique em Capturar e tente de novo", "info");
  } else {
    addLog("captura de tecla cancelada.", "info");
  }
}

function applyCapturedKey(name) {
  if (!capturing || !configView) return;
  const { path, input } = capturing;
  const id = path.split(".")[1];
  input.value = name;
  cfgSet(configView.config, path, name);
  setConfigDirty(true);
  updateConfigOutputs();
  updateKeysUi();
  stopKeyCapture();
  addLog(`tecla ${KEY_FIELD_LABELS[id] || id} definida: ${name} (ainda não salvo)`, "info");
  toast(`${KEY_FIELD_LABELS[id] || id} = ${keyLabel(name)} (ainda não salvo)`, "ok");
}

function populateConfig() {
  if (!configView) return;
  $$("[data-cfg]").forEach((el) => {
    const path = el.dataset.cfg;
    const v = cfgGet(configView.config, path);
    if (el.type === "checkbox") {
      el.checked = !!v;
    } else if (el.tagName === "SELECT") {
      el.value = v === undefined || v === null ? "" : String(v);
    } else if (el.type === "range" || el.type === "number") {
      if (v !== undefined && v !== null) el.value = Number(v);
    } else if (el.type === "text") {
      el.value = v === undefined || v === null ? "" : String(v);
    }
  });
  updateConfigOutputs();
  updateKeysUi();
  setText("#cfg-source", configView.source === "local" ? "config/local.json" : "config/default.json (sem local)");
  setText("#cfg-path", shortPath(configView.path));
  setConfigDirty(false);
  renderMouseReadout();
}

function onCfgInput(e) {
  const el = e.target.closest ? e.target.closest("[data-cfg]") : null;
  if (!el || !configView) return;
  let v;
  if (el.type === "checkbox") v = el.checked;
  else if (el.type === "range" || el.type === "number") v = Number(el.value);
  else if (el.tagName === "SELECT" && el.dataset.int === "1") v = parseInt(el.value, 10);
  else v = el.value;
  cfgSet(configView.config, el.dataset.cfg, v);
  updateConfigOutputs();
  if (el.dataset.cfg.startsWith("keys.")) updateKeysUi();
  setConfigDirty(true);
}

function selectedPreset() {
  const sel = $("#preset-select");
  if (!sel || !configView || !Array.isArray(configView.presets)) return null;
  return configView.presets.find((p) => p.name === sel.value) || null;
}

function populatePresets() {
  const sel = $("#preset-select");
  const badge = $("#preset-badge");
  const desc = $("#preset-desc");
  if (!sel || !configView) return;
  const presets = Array.isArray(configView.presets) ? configView.presets : [];
  const prev = sel.value;
  sel.replaceChildren(
    ...presets.map((p) => {
      const opt = document.createElement("option");
      opt.value = p.name;
      opt.textContent = p.label;
      return opt;
    })
  );
  if (presets.some((p) => p.name === prev)) sel.value = prev;
  if (badge) {
    badge.textContent = presets.length ? `${presets.length} perfis` : "nenhum";
    badge.className = `badge ${presets.length ? "ok" : "warn"}`;
  }
  renderPresetDesc();
}

function renderPresetDesc() {
  const p = selectedPreset();
  setText("#preset-desc", p ? p.description : "Nenhum preset encontrado em config/presets/.");
}

async function loadConfig() {
  try {
    configView = await invoke("get_config");
    populateConfig();
    populatePresets();
  } catch (e) {
    configView = null;
    const msg = errText(e);
    addLog(`config: ${msg}`, "err");
    toast(`config: ${msg}`, "err");
  }
  applyAvailability();
}

async function reapplyIfAttached() {
  const st = await invoke("hub_state");
  if (st.core_running) {
    addLog("config salvo; o core ativo recarrega em runtime (hot-swap).", "info");
    toast("Aplicado no core ativo (hot-swap)", "ok");
  } else {
    addLog("config salvo; será lido no próximo “Jogar agora”.", "info");
    toast("Salvo; vale no próximo anexo", "info");
  }
}

async function applyQuickDm(on) {
  const tgl = $("#quick-dm-toggle");
  if (!configView) {
    toast("config indisponível", "err");
    if (tgl) tgl.checked = !on;
    return;
  }
  busy = true;
  applyAvailability();
  try {
    cfgSet(configView.config, "aim.ignore_teammates", !on);
    cfgSet(configView.config, "aim.visible_only", !on);
    addLog(`DM todos os lados: ${on ? "ligando" : "desligando"} (mira + ESP)…`, "info");
    const res = await invoke("save_config", { config: configView.config });
    addLog(`config: ${res.message}`, "ok");
    const ov = await invoke("set_overlay_allies", { showAllies: on });
    addLog(`overlay: ${ov.message}`, "ok");
    setText("#quick-dm-label", on ? "ligado" : "desligado");
    addLog(
      on
        ? "DM ligado: mira nos dois lados (sem filtro de visibilidade) + ESP de aliados; core/overlay ativos recarregam em runtime."
        : "DM desligado: mira e ESP voltam ao padrão (aliados ignorados/ocultos, somente visíveis).",
      "ok"
    );
    toast(on ? "DM ligado: aim + ESP nos dois lados" : "DM desligado", "ok");
    await loadConfig();
    const st = await invoke("hub_state");
    if (st.core_running) addLog("core ativo recarrega o config em runtime (hot-swap).", "info");
  } catch (e) {
    addLog(`DM: ${errText(e)}`, "err");
    toast(`DM: ${errText(e)}`, "err");
    await refresh();
  } finally {
    busy = false;
    applyAvailability();
  }
}

async function persistConfig(apply) {
  if (!configView) return;
  addLog("salvando config em config/local.json…", "info");
  const res = await invoke("save_config", { config: configView.config });
  addLog(`config: ${res.message}`, "ok");
  toast("Config salvo", "ok");
  await loadConfig();
  if (!apply) return;
  await reapplyIfAttached();
}

/* ----------------------------------------------------------- diagnostics -- */

function renderStats(s) {
  const grid = $("#stats-grid");
  const empty = $("#stats-empty");
  const badge = $("#stats-badge");
  if (!grid || !empty || !badge) return;
  if (!s) {
    grid.replaceChildren();
    empty.classList.remove("hidden");
    badge.textContent = "vazio";
    badge.className = "badge";
    return;
  }
  empty.classList.add("hidden");
  const tiles = [
    ["engajamentos", String(s.engagements), `${s.settled} travados · ${s.aborted} abortados · ${s.misses} misses`],
    ["on-target", pct(s.on_target_rate), "taxa de permanência"],
    ["reação média", fmtMs(s.reaction_ms_mean), "reação"],
    ["aquisição mediana", fmtMs(s.acquire_ms_median), "aquisição"],
    ["erro médio", `${Number(s.final_error_deg_mean || 0).toFixed(2)}°`, "erro final"],
    ["RCS eventos", String(s.rcs_events), "compensações"],
    ["scope cliques", String(s.scope_clicks), "AWP/SSG"],
    ["trigger disparos", String(s.trigger_fires), s.trigger_enabled ? "ligado" : "desligado"],
    ["duração", `${Number(s.duration_s || 0).toFixed(1)} s`, `${s.ticks} ticks · ${s.sends} sends`],
    ["arma", (s.weapon || "—").toUpperCase(), s.mode || "—"],
    ["calibrado", s.calibrated ? "sim" : "não", s.calibrated ? "cpd calibrado" : "cpd teórico"],
    ["override humano", String(s.override_pauses || 0), "pausas por takeover"],
    ["segurança", String(s.panic_events || 0), `tecla solta ${s.key_release_aborts || 0} · foco ${s.focus_aborts || 0}`],
    ["visibilidade", String(s.visibility_drops || 0), `${s.visibility_denials || 0} negados · ${s.visibility_grace_ticks || 0} graça`],
    ["ossos", `${s.bone_head || 0}/${s.bone_neck || 0}/${s.bone_chest || 0}`, "cabeça / pescoço / peito"],
    ["encerrada", fmtWhen(s.ended_at), "horário local"],
  ];
  grid.replaceChildren(
    ...tiles.map(([k, v, sub]) => {
      const div = document.createElement("div");
      div.className = "stat";
      const kk = document.createElement("div");
      kk.className = "k";
      kk.textContent = k;
      const vv = document.createElement("div");
      vv.className = "v";
      vv.textContent = v;
      const ss = document.createElement("div");
      ss.className = "s";
      ss.textContent = sub;
      div.appendChild(kk);
      div.appendChild(vv);
      div.appendChild(ss);
      return div;
    })
  );
  badge.textContent = `${s.engagements} engajamentos`;
  badge.className = `badge ${s.engagements > 0 ? "ok" : ""}`.trim();
}

async function refreshDiagnostics() {
  try {
    const d = await invoke("diagnostics");
    lastDiag = d;
    const raw = (d.core_log_tail || "").split(/\r?\n/);
    while (raw.length && raw[raw.length - 1] === "") raw.pop();
    const tail = raw.slice(-90).join("\n") || "(sem log do core ainda — anexe pelo Início)";
    const pre = $("#diag-core-log");
    if (pre && pre.textContent !== tail) {
      pre.textContent = tail;
      pre.scrollTop = pre.scrollHeight;
    }
    renderStats(d.session);
    setText("#diag-stats", shortPath(d.stats_path));
    setText("#diag-logs", shortPath(d.log_dir));
  } catch (_) {
    /* silencioso: o polling tenta de novo */
  }
}

/* ------------------------------------------------------------------ tabs -- */

function switchTab(name) {
  activeTab = name;
  $$(".tab").forEach((t) => {
    const on = t.dataset.tab === name;
    t.classList.toggle("active", on);
    t.setAttribute("aria-selected", on ? "true" : "false");
  });
  $$(".view").forEach((v) => v.classList.toggle("hidden", v.id !== `view-${name}`));
  if (name === "diag") refreshDiagnostics();
  if (name === "config" && !configView) loadConfig();
}

/* ---------------------------------------------------------------- wiring -- */

$$(".step-head").forEach((head) => {
  const card = head.closest(".step");
  if (!card) return;
  head.addEventListener("click", () => toggleStep(card.id));
  head.addEventListener("keydown", (e) => {
    if (e.target.closest("button, a, input, select, textarea")) return;
    if (e.key === "Enter" || e.key === " ") {
      e.preventDefault();
      toggleStep(card.id);
    }
  });
});

$$(".tab[data-tab]").forEach((t) => t.addEventListener("click", () => switchTab(t.dataset.tab)));
$$("[data-action]").forEach((btn) => {
  btn.addEventListener("click", () => {
    const name = btn.dataset.action;
    const fn = actions[name];
    if (!fn) return;
    runAction(name, fn, btn);
  });
});
/* ------------------------------------------------------- close-to-tray -- */

const closeModal = $("#close-modal");
function openCloseModal() {
  if (!closeModal) return;
  const note = $("#close-dirty-note");
  if (note) note.classList.toggle("hidden", !configDirty);
  closeModal.classList.remove("hidden");
  const btn = $("#btn-close-minimize");
  if (btn) btn.focus();
}
function hideCloseModal() {
  if (closeModal) closeModal.classList.add("hidden");
}
if (closeModal) {
  closeModal.addEventListener("click", (e) => {
    if (e.target === closeModal) hideCloseModal();
  });
}

const confirmModal = $("#confirm-modal");
function openConfirm({ title = "Confirmar", text = "", okLabel = "Confirmar" } = {}) {
  return new Promise((resolve) => {
    if (!confirmModal) {
      resolve(window.confirm(text || title));
      return;
    }
    if (confirmResolver) {
      const prev = confirmResolver;
      confirmResolver = null;
      prev(false);
    }
    confirmResolver = resolve;
    setText("#confirm-title", title);
    setText("#confirm-text", text);
    const ok = $("#confirm-ok");
    if (ok) ok.textContent = okLabel;
    confirmModal.classList.remove("hidden");
    const cancel = $("#confirm-cancel");
    if (cancel) cancel.focus();
  });
}
function finishConfirm(value) {
  if (confirmModal) confirmModal.classList.add("hidden");
  const resolve = confirmResolver;
  confirmResolver = null;
  if (resolve) resolve(value);
}
if (confirmModal) {
  confirmModal.addEventListener("click", (e) => {
    if (e.target === confirmModal) finishConfirm(false);
  });
  const ok = $("#confirm-ok");
  if (ok) ok.addEventListener("click", () => finishConfirm(true));
  const cancel = $("#confirm-cancel");
  if (cancel) cancel.addEventListener("click", () => finishConfirm(false));
}

document.addEventListener("keydown", (e) => {
  if (e.key !== "Escape") return;
  if (confirmModal && !confirmModal.classList.contains("hidden")) {
    finishConfirm(false);
    return;
  }
  if (closeModal && !closeModal.classList.contains("hidden")) hideCloseModal();
});
$$("[data-modal]").forEach((btn) => {
  btn.addEventListener("click", async () => {
    const kind = btn.dataset.modal;
    hideCloseModal();
    if (kind === "cancel") return;
    if (kind === "minimize") {
      addLog("janela minimizada para a bandeja; core/overlay seguem ativos.", "info");
      try {
        await invoke("hide_to_tray");
      } catch (e) {
        toast(errText(e), "err");
      }
      return;
    }
    if (kind === "quit") {
      addLog("encerrando ONZ Hub (soltando botões e parando core/overlay)…", "info");
      toast("Encerrando ONZ Hub…", "info");
      try {
        await invoke("quit_app");
      } catch (e) {
        toast(errText(e), "err");
      }
    }
  });
});
if (window.__TAURI__.event && typeof window.__TAURI__.event.listen === "function") {
  window.__TAURI__.event.listen("close-to-tray", () => openCloseModal());
}

$$("[data-log]").forEach((btn) => btn.addEventListener("click", () => handleLogTool(btn.dataset.log)));
$$("[data-cfg]").forEach((el) => {
  el.addEventListener("input", onCfgInput);
  el.addEventListener("change", onCfgInput);
});
$$("[data-capture]").forEach((btn) => {
  btn.addEventListener("click", () => startKeyCapture(btn.dataset.capture));
});
const presetSel = $("#preset-select");
if (presetSel) presetSel.addEventListener("change", renderPresetDesc);
const quickDmToggle = $("#quick-dm-toggle");
if (quickDmToggle) quickDmToggle.addEventListener("change", () => applyQuickDm(quickDmToggle.checked));

addLog("ONZ Hub iniciado. Fluxo: instalar → checar build → CS2 → anexar.", "info");
refresh();
loadConfig();
setInterval(refresh, 1500);
setInterval(() => {
  if (activeTab === "diag") refreshDiagnostics();
}, 2000);
