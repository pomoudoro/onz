const invoke = window.__TAURI__.core.invoke;
const $ = (sel) => document.querySelector(sel);
const $$ = (sel) => Array.from(document.querySelectorAll(sel));

document.addEventListener("contextmenu", (e) => e.preventDefault());

let currentState = null;
let lastBuildCheck = null;
let updateAvailable = false;
let busy = false;

function nowStamp() {
  const d = new Date();
  return d.toTimeString().slice(0, 8);
}

function addLog(text, kind = "info") {
  const box = $("#activity");
  const line = document.createElement("div");
  line.className = `term-line ${kind}`;
  const t = document.createElement("span");
  t.className = "t";
  t.textContent = nowStamp();
  line.appendChild(t);
  line.appendChild(document.createTextNode(text));
  box.appendChild(line);
  box.scrollTop = box.scrollHeight;
}

function setText(sel, value) {
  const el = $(sel);
  if (el) el.textContent = value;
}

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

function shortPath(p) {
  if (!p) return "—";
  if (p.length <= 46) return p;
  return "…" + p.slice(p.length - 45);
}

function render(st) {
  currentState = st;
  setText("#hub-version", `hub v${st.version}`);
  setText("#pill-build", `build ${st.build ? st.build.build : st.target_build}`);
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
    setBadge("build", lastBuildCheck.ok ? (lastBuildCheck.attach_ok ? "runtime ok" : "pacote ok") : "falhou",
      lastBuildCheck.ok ? "ok" : "bad");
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
    setText("#config-status", `v${c.version} · fov ${c.fov_deg}° · rcs ${c.rcs_enabled ? "on" : "off"} · scope ${c.scope_mode} · ${trig}${c.calibrated ? " · calibrado" : ""}`);
  } else {
    setText("#config-status", "—");
  }
  setStepState("#step-attach", attached ? "done" : (st.cs2_running ? "warn" : ""));
  setBadge("attach", attached ? "anexado" : "parado", attached ? "ok" : "");

  setText("#update-current", `v${st.version}`);
  const btnPlay = $("#btn-play");
  if (st.cs2_running) {
    btnPlay.textContent = attached ? "Jogar agora (reanexar)" : "Jogar agora (anexar)";
  } else {
    btnPlay.textContent = "Jogar agora (iniciar CS2)";
  }
}

async function refresh() {
  try {
    const st = await invoke("hub_state");
    render(st);
  } catch (e) {
    addLog(`estado: ${e}`, "err");
  }
}

async function withBusy(fn) {
  if (busy) return;
  busy = true;
  $$("button").forEach((b) => (b.disabled = true));
  try {
    await fn();
  } finally {
    busy = false;
    $$("button").forEach((b) => (b.disabled = false));
    $("#btn-install-update").hidden = !updateAvailable;
    await refresh();
  }
}

function reportResult(res, okLabel) {
  if (res.ok) {
    addLog(`${okLabel}: ${res.message}`, "ok");
  } else {
    addLog(`erro: ${res.message}`, "err");
  }
  if (res.log) addLog(res.log.trim(), res.ok ? "info" : "err");
}

const actions = {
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
  async "check-build"() {
    addLog("checando build e gate em disco/runtime…");
    const res = await invoke("check_build");
    lastBuildCheck = res;
    reportResult(res, res.attach_ok ? "build validada em runtime" : "build");
  },
  async "sync-offsets"() {
    const feed = ($("#feed-url").value || "").trim() || null;
    addLog(feed ? "baixando manifesto assinado de offsets…" : "validando offsets incluídos…");
    const res = await invoke("sync_offsets", { feedUrl: feed });
    reportResult({ ok: res.ok, message: res.message, log: (res.files || []).join("\n") }, "offsets");
  },
  async "launch-cs2"() {
    addLog("abrindo CS2 via Steam…");
    reportResult(await invoke("launch_cs2"), "CS2");
  },
  async play() {
    const st = await invoke("hub_state");
    if (!st.cs2_running) {
      addLog("CS2 fechado; iniciando pelo Steam…");
      reportResult(await invoke("launch_cs2"), "CS2");
      return;
    }
    if (st.core_running) {
      addLog("já anexado; reanexando para aplicar config atual…");
      await invoke("detach");
    }
    addLog("anexando core read-only + overlay…");
    reportResult(await invoke("attach"), "anexado");
  },
  async detach() {
    addLog("desanexando…");
    reportResult(await invoke("detach"), "desanexado");
  },
  async "check-update"() {
    addLog("consultando updater assinado…");
    const res = await invoke("check_update");
    updateAvailable = !!res.available;
    addLog(res.message + (res.notes ? ` — ${res.notes}` : ""), res.available ? "ok" : "info");
    if (res.available) {
      const b = $("#btn-install-update");
      b.hidden = false;
      b.textContent = `Instalar v${res.version}`;
    }
    const unreachable = res.message.startsWith("sem atualização acessível");
    setBadge(
      "update",
      res.available ? `v${res.version}` : unreachable ? "sem canal" : "ok",
      res.available || unreachable ? "warn" : "ok"
    );
  },
  async "install-update"() {
    addLog("baixando e instalando atualização assinada…");
    const res = await invoke("install_update");
    reportResult(res, "updater");
  },
};

$$("[data-action]").forEach((btn) => {
  btn.addEventListener("click", () => {
    const name = btn.getAttribute("data-action");
    if (name === "install-update") {
      withBusy(actions["install-update"]);
    } else {
      withBusy(actions[name] || (() => {}));
    }
  });
});

addLog("ONZ Hub iniciado. Fluxo: instalar → checar build → CS2 → anexar.");
refresh();
setInterval(refresh, 1500);
