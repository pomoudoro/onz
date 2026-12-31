use base64::{engine::general_purpose::STANDARD as B64, Engine};
use ed25519_dalek::{Signature, Verifier, VerifyingKey};
use reqwest::blocking::Client;
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::collections::BTreeMap;
use std::ffi::OsStr;
use std::fs::{self, File, OpenOptions};
use std::os::windows::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Mutex, OnceLock};
use std::time::{Duration, SystemTime, UNIX_EPOCH};
use tauri::menu::{Menu, MenuItem, PredefinedMenuItem};
use tauri::tray::{MouseButton, MouseButtonState, TrayIconBuilder, TrayIconEvent};
use tauri::{AppHandle, Emitter, Manager, RunEvent, State, WindowEvent, Wry};
use tauri_plugin_updater::UpdaterExt;
use windows_sys::Win32::Foundation::{CloseHandle, GetLastError, HANDLE, INVALID_HANDLE_VALUE};
use windows_sys::Win32::System::Diagnostics::ToolHelp::{
    CreateToolhelp32Snapshot, Process32FirstW, Process32NextW, PROCESSENTRY32W, TH32CS_SNAPPROCESS,
};
use windows_sys::Win32::System::JobObjects::{
    AssignProcessToJobObject, CreateJobObjectW, JobObjectExtendedLimitInformation, SetInformationJobObject,
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION, JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE,
};
use windows_sys::Win32::System::Threading::{CreateEventW, CreateMutexW, SetEvent};
use windows_sys::Win32::UI::Input::KeyboardAndMouse::{
    GetAsyncKeyState, VK_BACK, VK_CAPITAL, VK_DELETE, VK_DOWN, VK_END, VK_ESCAPE, VK_F1, VK_HOME,
    VK_INSERT, VK_LCONTROL, VK_LEFT, VK_LMENU, VK_LSHIFT, VK_LBUTTON, VK_MBUTTON, VK_NEXT,
    VK_NUMLOCK, VK_OEM_3, VK_PAUSE, VK_PRIOR, VK_RCONTROL, VK_RETURN, VK_RIGHT, VK_RMENU,
    VK_RBUTTON, VK_RSHIFT, VK_SCROLL, VK_SPACE, VK_TAB, VK_UP, VK_XBUTTON1, VK_XBUTTON2,
};
use windows_sys::Win32::UI::WindowsAndMessaging::{
    FindWindowW, GetForegroundWindow, GetWindowThreadProcessId, SetForegroundWindow, ShowWindow,
    SW_RESTORE,
};

const CREATE_NO_WINDOW: u32 = 0x0800_0000;
const TARGET_BUILD: u32 = 27_459_479;
// Chave publica Ed25519 do feed de offsets (a privada fica fora do repo,
// em %LOCALAPPDATA%\onz\keys\offsets_signing.key).
const OFFSETS_PUBKEY_HEX: &str = "6d92ad4028e8ee5ee49da3ea440285ef2fcfecdca651c9460baf3ac42d3c4cab";

#[derive(Debug, Clone, Serialize)]
struct BuildInfo {
    build: u32,
    patch_version: String,
    dw_build_number: u32,
    version_date: String,
    files: usize,
    offline_files: usize,
}

#[derive(Debug, Clone, Serialize)]
struct ConfigSummary {
    version: i64,
    aim_enabled: bool,
    fov_deg: f64,
    visible_only: bool,
    ignore_teammates: bool,
    bone_mix: bool,
    aim_key: String,
    aim_mode: String,
    trigger_key: String,
    trigger_mode: String,
    panic_key: String,
    rcs_enabled: bool,
    scope_mode: String,
    triggerbot_enabled: bool,
    calibrated: bool,
    path: String,
}

#[derive(Debug, Clone, Serialize)]
struct HubState {
    version: String,
    root: String,
    core_path: String,
    core_present: bool,
    panel_path: String,
    panel_present: bool,
    offsets_path: String,
    offsets_present: bool,
    build: Option<BuildInfo>,
    cs2_running: bool,
    cs2_pids: Vec<u32>,
    core_running: bool,
    core_pid: Option<u32>,
    panel_running: bool,
    panel_pid: Option<u32>,
    config: Option<ConfigSummary>,
    config_source: String,
    overlay_show_allies: bool,
    last_session: Option<SessionSummary>,
    log_dir: String,
    target_build: u32,
    updater_configured: bool,
}

#[derive(Debug, Clone, Serialize)]
struct SessionSummary {
    mode: String,
    weapon: String,
    started_at: String,
    ended_at: String,
    duration_s: f64,
    ticks: u64,
    sends: u64,
    engagements: u64,
    settled: u64,
    aborted: u64,
    misses: u64,
    on_target_rate: f64,
    reaction_ms_mean: f64,
    acquire_ms_median: f64,
    final_error_deg_mean: f64,
    rcs_events: u64,
    scope_clicks: u64,
    trigger_fires: u64,
    trigger_enabled: bool,
    calibrated: bool,
    key_release_aborts: u64,
    focus_aborts: u64,
    panic_events: u64,
    override_pauses: u64,
    visibility_denials: u64,
    visibility_grace_ticks: u64,
    visibility_drops: u64,
    bone_head: u64,
    bone_neck: u64,
    bone_chest: u64,
    scope_manual_overrides: u64,
    trigger_denied_weapon: u64,
    trigger_denied_user: u64,
}

#[derive(Debug, Clone, Serialize)]
struct PresetView {
    name: String,
    label: String,
    description: String,
    config: serde_json::Value,
}

#[derive(Debug, Clone, Serialize)]
struct ConfigView {
    path: String,
    source: String,
    config: serde_json::Value,
    default_config: serde_json::Value,
    presets: Vec<PresetView>,
}

#[derive(Debug, Clone, Serialize)]
struct Diagnostics {
    core_log_tail: String,
    panel_log_tail: String,
    session: Option<SessionSummary>,
    stats_path: String,
    log_dir: String,
}

#[derive(Default)]
struct TrayState {
    items: Option<TrayItems>,
    last_attached: Option<bool>,
}

struct TrayItems {
    attach: MenuItem<Wry>,
    detach: MenuItem<Wry>,
}

#[derive(Debug, Clone, Serialize)]
struct ActionResult {
    ok: bool,
    message: String,
    log: String,
}

#[derive(Debug, Clone, Serialize)]
struct BuildCheck {
    ok: bool,
    bundled: bool,
    attach_ok: bool,
    cs2_running: bool,
    build: Option<BuildInfo>,
    message: String,
    log: String,
}

#[derive(Debug, Clone, Serialize)]
struct OffsetResult {
    ok: bool,
    updated: bool,
    build: Option<u32>,
    message: String,
    files: Vec<String>,
}

#[derive(Debug, Clone, Serialize)]
struct UpdateInfo {
    available: bool,
    version: String,
    notes: String,
    message: String,
}

#[derive(Default)]
struct HubRuntime {
    core: Option<Child>,
    panel: Option<Child>,
    stop_event: Option<StopEvent>,
    // Job com KILL_ON_JOB_CLOSE: se o hub morrer/crashar sem stop_runtime,
    // o Windows fecha o handle e encerra core/painel orfaos.
    job: Option<JobObject>,
    last_action: String,
    last_log: String,
}

struct JobObject(usize);

impl Drop for JobObject {
    fn drop(&mut self) {
        if self.0 != 0 {
            unsafe {
                CloseHandle(self.0 as HANDLE);
            }
        }
    }
}

impl JobObject {
    fn kill_on_close() -> Option<Self> {
        unsafe {
            let job = CreateJobObjectW(std::ptr::null(), std::ptr::null());
            if job.is_null() || job == INVALID_HANDLE_VALUE {
                return None;
            }
            let mut info: JOBOBJECT_EXTENDED_LIMIT_INFORMATION = std::mem::zeroed();
            info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            let ok = SetInformationJobObject(
                job,
                JobObjectExtendedLimitInformation,
                &info as *const _ as *const core::ffi::c_void,
                std::mem::size_of::<JOBOBJECT_EXTENDED_LIMIT_INFORMATION>() as u32,
            );
            if ok == 0 {
                CloseHandle(job);
                return None;
            }
            Some(JobObject(job as usize))
        }
    }

    fn assign(&self, child: &Child) {
        use std::os::windows::io::AsRawHandle;
        unsafe {
            let _ = AssignProcessToJobObject(self.0 as HANDLE, child.as_raw_handle() as HANDLE);
        }
    }
}

impl HubRuntime {
    fn reap(&mut self) {
        if let Some(child) = self.core.as_mut() {
            if matches!(child.try_wait(), Ok(Some(_))) {
                self.core = None;
                self.stop_event = None;
            }
        }
        if let Some(child) = self.panel.as_mut() {
            if matches!(child.try_wait(), Ok(Some(_))) {
                self.panel = None;
            }
        }
    }
    fn core_running(&self) -> bool {
        self.core.is_some()
    }
    fn panel_running(&self) -> bool {
        self.panel.is_some()
    }
}

struct StopEvent(usize);

impl Drop for StopEvent {
    fn drop(&mut self) {
        if self.0 != 0 {
            unsafe {
                CloseHandle(self.0 as HANDLE);
            }
        }
    }
}

#[derive(Debug, Clone)]
struct Layout {
    root: PathBuf,
    core: PathBuf,
    panel: PathBuf,
    offsets: PathBuf,
    config: PathBuf,
}

fn first_existing(candidates: &[PathBuf]) -> PathBuf {
    for c in candidates {
        if c.is_file() {
            return c.clone();
        }
    }
    candidates.first().cloned().unwrap_or_default()
}

fn looks_like_root(dir: &Path) -> bool {
    if dir.join("bin").join("onz-core.exe").is_file() {
        return true;
    }
    if dir.join("offsets").join("builds").is_dir() && dir.join("config").join("default.json").is_file() {
        return true;
    }
    false
}

fn detect_root() -> PathBuf {
    for key in ["ONZ_HUB_ROOT", "ONZ_INSTALL_DIR"] {
        if let Some(v) = std::env::var_os(key) {
            let p = PathBuf::from(v);
            if looks_like_root(&p) {
                return p;
            }
        }
    }
    let mut starts = Vec::new();
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            starts.push(dir.to_path_buf());
        }
    }
    if let Ok(cwd) = std::env::current_dir() {
        starts.push(cwd);
    }
    for start in &starts {
        let mut dir = start.clone();
        for _ in 0..10 {
            if looks_like_root(&dir) {
                return dir;
            }
            match dir.parent() {
                Some(p) if p != dir => dir = p.to_path_buf(),
                _ => break,
            }
        }
    }
    starts
        .into_iter()
        .next()
        .unwrap_or_else(|| PathBuf::from("."))
}

fn detect_layout() -> Layout {
    let root = detect_root();
    let core = first_existing(&[
        root.join("bin").join("onz-core.exe"),
        root.join("build").join("x64-release").join("bin").join("onz-core.exe"),
        root.join("build").join("x64-debug").join("bin").join("onz-core.exe"),
    ]);
    let panel = first_existing(&[
        root.join("bin").join("onz-panel.exe"),
        root.join("build").join("x64-release").join("bin").join("onz-panel.exe"),
        root.join("build").join("x64-debug").join("bin").join("onz-panel.exe"),
    ]);
    let config = if root.join("config").join("local.json").is_file() {
        root.join("config").join("local.json")
    } else {
        root.join("config").join("default.json")
    };
    let offsets = root.join("offsets");
    Layout { root, core, panel, offsets, config }
}

fn read_build_info(root: &Path) -> Option<BuildInfo> {
    let builds = root.join("offsets").join("builds");
    let entries = fs::read_dir(&builds).ok()?;
    let mut best: Option<(u32, BuildInfo)> = None;
    for entry in entries.flatten() {
        let dir = entry.path();
        if !dir.is_dir() {
            continue;
        }
        let meta_path = dir.join("build.json");
        let Ok(text) = fs::read_to_string(&meta_path) else { continue };
        let Ok(j) = serde_json::from_str::<serde_json::Value>(&text) else { continue };
        let build = j.get("build").and_then(|v| v.as_u64()).unwrap_or(0) as u32;
        if build == 0 {
            continue;
        }
        let info = BuildInfo {
            build,
            patch_version: j.get("patch_version").and_then(|v| v.as_str()).unwrap_or("?").to_string(),
            dw_build_number: j.get("dw_build_number").and_then(|v| v.as_u64()).unwrap_or(0) as u32,
            version_date: j.get("version_date").and_then(|v| v.as_str()).unwrap_or("?").to_string(),
            files: j.get("files").and_then(|v| v.as_array()).map(|a| a.len()).unwrap_or(0),
            offline_files: fs::read_to_string(dir.join("offsets.json"))
                .ok()
                .and_then(|t| serde_json::from_str::<serde_json::Value>(&t).ok())
                .map(|o| {
                    let g = o.get("globals").and_then(|v| v.as_object()).map(|m| m.len()).unwrap_or(0);
                    let f = o.get("fields").and_then(|v| v.as_object()).map(|m| m.len()).unwrap_or(0);
                    g + f
                })
                .unwrap_or(0),
        };
        if best.as_ref().map(|(b, _)| build > *b).unwrap_or(true) {
            best = Some((build, info));
        }
    }
    best.map(|(_, info)| info)
}

fn config_summary_from_value(j: &serde_json::Value, path: &str) -> ConfigSummary {
    let aim = j.get("aim");
    let rcs = j.get("rcs");
    let scope = j.get("scope");
    let trigger = j.get("triggerbot");
    let mouse = j.get("mouse");
    let keys = j.get("keys");
    let key_str = |name: &str, def: &str| -> String {
        keys.and_then(|k| k.get(name))
            .and_then(|v| v.as_str())
            .unwrap_or(def)
            .to_string()
    };
    ConfigSummary {
        version: j.get("version").and_then(|v| v.as_i64()).unwrap_or(1),
        aim_enabled: aim.and_then(|a| a.get("enabled")).and_then(|v| v.as_bool()).unwrap_or(true),
        fov_deg: aim.and_then(|a| a.get("fov_deg")).and_then(|v| v.as_f64()).unwrap_or(8.0),
        visible_only: aim.and_then(|a| a.get("visible_only")).and_then(|v| v.as_bool()).unwrap_or(true),
        ignore_teammates: aim
            .and_then(|a| a.get("ignore_teammates"))
            .and_then(|v| v.as_bool())
            .unwrap_or(true),
        bone_mix: aim.and_then(|a| a.get("bone_mix")).and_then(|v| v.as_bool()).unwrap_or(true),
        aim_key: key_str("aim", "xbutton2"),
        aim_mode: key_str("aim_mode", "hold"),
        trigger_key: key_str("triggerbot", "xbutton1"),
        trigger_mode: key_str("triggerbot_mode", "hold"),
        panic_key: key_str("panic", "end"),
        rcs_enabled: rcs.and_then(|r| r.get("enabled")).and_then(|v| v.as_bool()).unwrap_or(false),
        scope_mode: scope
            .and_then(|s| s.get("mode"))
            .and_then(|v| v.as_str())
            .unwrap_or("auto")
            .to_string(),
        triggerbot_enabled: trigger
            .and_then(|t| t.get("enabled"))
            .and_then(|v| v.as_bool())
            .unwrap_or(false),
        calibrated: mouse.and_then(|m| m.get("calibrated")).and_then(|v| v.as_bool()).unwrap_or(false),
        path: path.to_string(),
    }
}

fn read_config_summary(layout: &Layout) -> Option<ConfigSummary> {
    let view = read_config_view(layout).ok()?;
    Some(config_summary_from_value(&view.config, &view.path))
}

fn json_at<'a>(v: &'a serde_json::Value, path: &[&str]) -> Option<&'a serde_json::Value> {
    let mut cur = v;
    for key in path {
        cur = cur.get(*key)?;
    }
    Some(cur)
}

fn jf(v: &serde_json::Value, path: &[&str]) -> f64 {
    json_at(v, path).and_then(|x| x.as_f64()).unwrap_or(0.0)
}

fn ju(v: &serde_json::Value, path: &[&str]) -> u64 {
    json_at(v, path).and_then(|x| x.as_u64()).unwrap_or(0)
}

fn js(v: &serde_json::Value, path: &[&str]) -> String {
    json_at(v, path).and_then(|x| x.as_str()).unwrap_or("").to_string()
}

fn jb(v: &serde_json::Value, path: &[&str]) -> bool {
    json_at(v, path).and_then(|x| x.as_bool()).unwrap_or(false)
}

fn read_session_summary(root: &Path) -> Option<SessionSummary> {
    let text = fs::read_to_string(root.join("stats").join("last-session.json")).ok()?;
    let j: serde_json::Value = serde_json::from_str(&text).ok()?;
    Some(SessionSummary {
        mode: js(&j, &["mode"]),
        weapon: js(&j, &["weapon_final"]),
        started_at: js(&j, &["started_at"]),
        ended_at: js(&j, &["ended_at"]),
        duration_s: jf(&j, &["duration_s"]),
        ticks: ju(&j, &["counters", "ticks"]),
        sends: ju(&j, &["counters", "sends"]),
        engagements: ju(&j, &["totals", "engagements"]),
        settled: ju(&j, &["totals", "settled"]),
        aborted: ju(&j, &["totals", "aborted"]),
        misses: ju(&j, &["totals", "misses"]),
        on_target_rate: jf(&j, &["totals", "on_target_rate"]),
        reaction_ms_mean: jf(&j, &["totals", "reaction_ms", "mean"]),
        acquire_ms_median: jf(&j, &["totals", "acquire_ms", "median"]),
        final_error_deg_mean: jf(&j, &["totals", "final_error_deg", "mean"]),
        rcs_events: ju(&j, &["assist", "rcs", "events"]),
        scope_clicks: ju(&j, &["assist", "scope", "clicks"]),
        trigger_fires: ju(&j, &["assist", "triggerbot", "fires"]),
        trigger_enabled: jb(&j, &["assist", "triggerbot", "enabled"]),
        calibrated: jb(&j, &["mouse", "calibrated"]),
        key_release_aborts: ju(&j, &["counters", "safety", "key_release_aborts"]),
        focus_aborts: ju(&j, &["counters", "safety", "focus_aborts"]),
        panic_events: ju(&j, &["counters", "safety", "panic_events"]),
        override_pauses: ju(&j, &["counters", "safety", "override_pauses"]),
        visibility_denials: ju(&j, &["counters", "safety", "visibility_denials"]),
        visibility_grace_ticks: ju(&j, &["counters", "safety", "visibility_grace_ticks"]),
        visibility_drops: ju(&j, &["counters", "safety", "visibility_drops"]),
        bone_head: ju(&j, &["counters", "bone_ticks", "head"]),
        bone_neck: ju(&j, &["counters", "bone_ticks", "neck"]),
        bone_chest: ju(&j, &["counters", "bone_ticks", "chest"]),
        scope_manual_overrides: ju(&j, &["assist", "scope", "manual_overrides"]),
        trigger_denied_weapon: ju(&j, &["assist", "triggerbot", "denied_weapon"]),
        trigger_denied_user: ju(&j, &["assist", "triggerbot", "denied_user"]),
    })
}

fn normalize_key_text(s: &str) -> String {
    s.chars()
        .filter(|c| !matches!(c, ' ' | '\t' | '-' | '_'))
        .flat_map(|c| c.to_lowercase())
        .collect()
}

fn key_name_ok(name: &str, allow_always: bool) -> Result<(), String> {
    const RESERVED: &[&str] = &[
        "lbutton", "rbutton", "left", "right", "mouse1", "mouse2", "leftbutton", "rightbutton",
        "vk_lbutton", "vk_rbutton",
    ];
    const NAMED: &[&str] = &[
        "xbutton1", "x1", "mouse4", "xbutton2", "x2", "mouse5", "mbutton", "middle", "end", "home",
        "insert", "delete", "del", "pgup", "pageup", "pgdn", "pagedown", "pause", "scroll",
        "scrolllock", "capslock", "numlock", "tab", "space", "enter", "return", "esc", "escape",
        "backspace", "up", "down", "uparrow", "downarrow", "leftarrow", "rightarrow", "shift",
        "lshift", "rshift", "ctrl", "control", "lctrl", "rctrl", "alt", "lalt", "ralt", "f1", "f2",
        "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12", "f13", "f14", "f15", "f16",
        "tilde", "grave",
    ];
    let v = normalize_key_text(name);
    if v.is_empty() {
        return Err("tecla vazia".into());
    }
    if RESERVED.contains(&v.as_str()) {
        return Err(format!("tecla reservada (botao esquerdo/direito do mouse): {name}"));
    }
    if matches!(v.as_str(), "always" | "sempre" | "none" | "off") {
        return if allow_always {
            Ok(())
        } else {
            Err(format!("'always' não é permitido aqui: {name}"))
        };
    }
    if NAMED.contains(&v.as_str()) {
        return Ok(());
    }
    if v.chars().count() == 1 {
        let c = v.chars().next().unwrap_or('?');
        if c.is_ascii_alphanumeric() || c == '`' {
            return Ok(());
        }
    }
    Err(format!("tecla desconhecida: {name}"))
}

fn key_target_is_always(name: &str) -> bool {
    matches!(normalize_key_text(name).as_str(), "always" | "sempre" | "none" | "off")
}

fn key_mode_ok(mode: &str) -> bool {
    matches!(
        normalize_key_text(mode).as_str(),
        "hold" | "segurar" | "segura" | "toggle" | "alternar" | "always" | "sempre" | "on" | "sempre_on"
    )
}

fn key_mode_is_always(mode: &str) -> bool {
    matches!(normalize_key_text(mode).as_str(), "always" | "sempre" | "on" | "sempre_on")
}

fn validate_key_bindings(keys: &serde_json::Map<String, serde_json::Value>) -> Result<(), String> {
    let get = |key: &str| -> Result<String, String> {
        keys.get(key)
            .and_then(|v| v.as_str())
            .map(|s| s.to_string())
            .ok_or_else(|| format!("config inválido: keys.{key} precisa ser texto"))
    };
    for (key_field, mode_field) in [("aim", "aim_mode"), ("triggerbot", "triggerbot_mode")] {
        let key_name = get(key_field)?;
        let mode_name = get(mode_field)?;
        key_name_ok(&key_name, true).map_err(|e| format!("config inválido: keys.{key_field}: {e}"))?;
        if !key_mode_ok(&mode_name) {
            return Err(format!("config inválido: keys.{mode_field} inválido: {mode_name}"));
        }
        if key_target_is_always(&key_name) && !key_mode_is_always(&mode_name) {
            return Err(format!("config inválido: keys.{key_field}: tecla 'always' exige modo always"));
        }
    }
    let panic = get("panic")?;
    key_name_ok(&panic, false).map_err(|e| format!("config inválido: keys.panic: {e}"))?;
    Ok(())
}

fn validate_config(config: &serde_json::Value) -> Result<(), String> {
    let obj = config.as_object().ok_or_else(|| "config inválido: raiz precisa ser objeto".to_string())?;
    if obj.get("version").and_then(|v| v.as_i64()) != Some(5) {
        return Err("config inválido: version precisa ser 5".into());
    }
    let section = |name: &str| -> Result<&serde_json::Map<String, serde_json::Value>, String> {
        obj.get(name)
            .and_then(|v| v.as_object())
            .ok_or_else(|| format!("config inválido: seção '{name}' ausente"))
    };
    let check_bool = |sec: &serde_json::Map<String, serde_json::Value>, sec_name: &str, key: &str| -> Result<(), String> {
        if !sec.get(key).map(|v| v.is_boolean()).unwrap_or(false) {
            return Err(format!("config inválido: {sec_name}.{key} precisa ser booleano"));
        }
        Ok(())
    };
    let check_num = |sec: &serde_json::Map<String, serde_json::Value>, sec_name: &str, key: &str, min: f64, max: f64| -> Result<(), String> {
        let v = sec
            .get(key)
            .and_then(|v| v.as_f64())
            .ok_or_else(|| format!("config inválido: {sec_name}.{key} precisa ser número"))?;
        if !v.is_finite() || v < min || v > max {
            return Err(format!("config inválido: {sec_name}.{key} fora da faixa ({min}..{max})"));
        }
        Ok(())
    };
    let check_enum = |sec: &serde_json::Map<String, serde_json::Value>, sec_name: &str, key: &str, allowed: &[&str]| -> Result<(), String> {
        let v = sec
            .get(key)
            .and_then(|v| v.as_str())
            .ok_or_else(|| format!("config inválido: {sec_name}.{key} precisa ser texto"))?;
        if !allowed.contains(&v) {
            return Err(format!("config inválido: {sec_name}.{key} deve ser um de {allowed:?}"));
        }
        Ok(())
    };

    let aim = section("aim")?;
    check_bool(aim, "aim", "enabled")?;
    check_bool(aim, "aim", "ignore_teammates")?;
    check_bool(aim, "aim", "visible_only")?;
    check_bool(aim, "aim", "bone_mix")?;
    check_bool(aim, "aim", "bone_mix_distance_bias")?;
    check_num(aim, "aim", "fov_deg", 0.5, 90.0)?;
    check_num(aim, "aim", "lead_ms", 0.0, 150.0)?;
    check_num(aim, "aim", "tick_hz", 10.0, 500.0)?;
    check_num(aim, "aim", "visibility_grace_ms", 0.0, 1000.0)?;
    check_num(aim, "aim", "max_distance_m", 0.0, 500.0)?;
    check_enum(aim, "aim", "bone", &["head", "neck", "chest"])?;
    check_enum(aim, "aim", "target", &["crosshair", "distance", "lowest_hp"])?;
    check_num(aim, "aim", "hysteresis", 1.0, 3.0)?;
    check_num(aim, "aim", "hysteresis_margin_deg", 0.0, 10.0)?;
    check_num(aim, "aim", "distance_switch_ratio", 0.1, 1.0)?;
    let hp_margin = aim
        .get("hp_switch_margin")
        .and_then(|v| v.as_i64())
        .ok_or_else(|| "config inválido: aim.hp_switch_margin precisa ser inteiro".to_string())?;
    if !(0..=100).contains(&hp_margin) {
        return Err("config inválido: aim.hp_switch_margin fora da faixa (0..100)".into());
    }

    let mouse = section("mouse")?;
    check_bool(mouse, "mouse", "calibrated")?;
    check_num(mouse, "mouse", "sensitivity", 0.1, 10.0)?;
    check_num(mouse, "mouse", "m_yaw", 0.005, 0.1)?;
    check_num(mouse, "mouse", "m_pitch", 0.005, 0.1)?;
    // cpd assinado: no CS o eixo X calibrado fica negativo (~-36 counts/grau).
    check_num(mouse, "mouse", "counts_per_degree_x", -100000.0, 100000.0)?;
    check_num(mouse, "mouse", "counts_per_degree_y", -100000.0, 100000.0)?;
    if mouse.get("calibrated").and_then(|v| v.as_bool()) == Some(true) {
        let cx = mouse.get("counts_per_degree_x").and_then(|v| v.as_f64()).unwrap_or(0.0);
        let cy = mouse.get("counts_per_degree_y").and_then(|v| v.as_f64()).unwrap_or(0.0);
        if cx == 0.0 || cy == 0.0 {
            return Err("config inválido: mouse.counts_per_degree_x/y precisa ser != 0 quando calibrated=true".into());
        }
    }
    if !mouse.get("calibrated_at").map(|v| v.is_string()).unwrap_or(false) {
        return Err("config inválido: mouse.calibrated_at precisa ser texto".into());
    }
    let cal_build = mouse
        .get("calibration_build")
        .and_then(|v| v.as_i64())
        .ok_or_else(|| "config inválido: mouse.calibration_build precisa ser inteiro".to_string())?;
    if cal_build < 0 {
        return Err("config inválido: mouse.calibration_build precisa ser >= 0".into());
    }

    let humanizer = section("humanizer")?;
    check_bool(humanizer, "humanizer", "lock_stop_only")?;
    check_bool(humanizer, "humanizer", "override_enabled")?;
    if humanizer.get("seed").and_then(|v| v.as_u64()).is_none() {
        return Err("config inválido: humanizer.seed precisa ser inteiro >= 0".into());
    }
    check_num(humanizer, "humanizer", "lost_grace_ms", 0.0, 2000.0)?;
    check_num(humanizer, "humanizer", "correction_gain", 0.05, 0.9)?;
    check_num(humanizer, "humanizer", "correction_tau_ms", 1.0, 200.0)?;
    check_num(humanizer, "humanizer", "duration_jitter_pct", 0.0, 50.0)?;
    check_num(humanizer, "humanizer", "arc_pct", 0.0, 50.0)?;
    check_num(humanizer, "humanizer", "override_residual_deg", 0.5, 15.0)?;
    check_num(humanizer, "humanizer", "override_window_ms", 10.0, 500.0)?;
    check_num(humanizer, "humanizer", "override_pause_ms", 50.0, 2000.0)?;
    let check_params = |params: &serde_json::Map<String, serde_json::Value>, path: &str| -> Result<(), String> {
        check_num(params, path, "reaction_ms", 10.0, 1000.0)?;
        check_num(params, path, "reaction_min_ms", 0.0, 1000.0)?;
        check_num(params, path, "reaction_max_ms", 0.0, 1000.0)?;
        let rmin = params.get("reaction_min_ms").and_then(|v| v.as_f64()).unwrap_or(0.0);
        let rmax = params.get("reaction_max_ms").and_then(|v| v.as_f64()).unwrap_or(0.0);
        if rmin > rmax {
            return Err(format!("config inválido: {path}.reaction_min_ms maior que reaction_max_ms"));
        }
        check_num(params, path, "ease", 1.0, 10.0)?;
        check_num(params, path, "jitter_deg", 0.0, 5.0)?;
        check_num(params, path, "overshoot_pct", 0.0, 25.0)?;
        check_num(params, path, "stop_radius_deg", 0.03, 2.0)?;
        check_num(params, path, "miss_pct", 0.0, 100.0)?;
        check_num(params, path, "move_time_base_ms", 0.0, 500.0)?;
        check_num(params, path, "move_time_per_deg_ms", 0.0, 100.0)?;
        check_num(params, path, "move_time_min_ms", 0.0, 1000.0)?;
        check_num(params, path, "move_time_max_ms", 0.0, 2000.0)?;
        let mmin = params.get("move_time_min_ms").and_then(|v| v.as_f64()).unwrap_or(0.0);
        let mmax = params.get("move_time_max_ms").and_then(|v| v.as_f64()).unwrap_or(0.0);
        if mmin > mmax {
            return Err(format!("config inválido: {path}.move_time_min_ms maior que move_time_max_ms"));
        }
        Ok(())
    };
    let base = humanizer
        .get("base")
        .and_then(|v| v.as_object())
        .ok_or_else(|| "config inválido: humanizer.base ausente".to_string())?;
    check_params(base, "humanizer.base")?;
    let weapons = humanizer
        .get("weapons")
        .and_then(|v| v.as_object())
        .ok_or_else(|| "config inválido: humanizer.weapons ausente".to_string())?;
    for key in ["ak", "m4", "awp", "ssg", "pistol", "deagle"] {
        let w = weapons
            .get(key)
            .and_then(|v| v.as_object())
            .ok_or_else(|| format!("config inválido: humanizer.weapons.{key} ausente"))?;
        check_params(w, &format!("humanizer.weapons.{key}"))?;
    }

    let rcs = section("rcs")?;
    check_bool(rcs, "rcs", "enabled")?;
    check_num(rcs, "rcs", "strength", 0.0, 2.0)?;
    check_num(rcs, "rcs", "max_step_deg", 1.0, 45.0)?;
    check_num(rcs, "rcs", "tail_ms", 0.0, 2000.0)?;
    let rw = rcs
        .get("weapons")
        .and_then(|v| v.as_object())
        .ok_or_else(|| "config inválido: rcs.weapons ausente".to_string())?;
    for key in ["ak", "m4", "awp", "ssg", "pistol", "deagle"] {
        if !rw.get(key).map(|v| v.is_boolean()).unwrap_or(false) {
            return Err(format!("config inválido: rcs.weapons.{key} precisa ser booleano"));
        }
    }

    let scope = section("scope")?;
    check_enum(scope, "scope", "mode", &["auto", "scope", "noscope"])?;
    let zoom = scope
        .get("zoom")
        .and_then(|v| v.as_i64())
        .ok_or_else(|| "config inválido: scope.zoom precisa ser inteiro".to_string())?;
    if zoom != 1 && zoom != 2 {
        return Err("config inválido: scope.zoom deve ser 1 ou 2".into());
    }
    check_bool(scope, "scope", "respect_manual")?;
    check_num(scope, "scope", "toggle_cooldown_ms", 20.0, 2000.0)?;
    check_num(scope, "scope", "hold_ms", 10.0, 250.0)?;
    check_num(scope, "scope", "release_ms", 0.0, 2000.0)?;
    check_num(scope, "scope", "manual_override_ms", 50.0, 5000.0)?;

    let trigger = section("triggerbot")?;
    check_bool(trigger, "triggerbot", "enabled")?;
    check_bool(trigger, "triggerbot", "defer_when_user_firing")?;
    check_num(trigger, "triggerbot", "delay_ms", 0.0, 1000.0)?;
    check_num(trigger, "triggerbot", "hold_ms", 5.0, 500.0)?;
    check_num(trigger, "triggerbot", "cooldown_ms", 0.0, 2000.0)?;
    check_num(trigger, "triggerbot", "max_distance_m", 0.0, 500.0)?;
    check_num(trigger, "triggerbot", "min_hitchance", 0.0, 1.0)?;
    check_num(trigger, "triggerbot", "accuracy_zero", 0.001, 10.0)?;

    let keys = section("keys")?;
    validate_key_bindings(keys)?;

    let stats = section("stats")?;
    let stats_dir = stats
        .get("dir")
        .and_then(|v| v.as_str())
        .ok_or_else(|| "config inválido: stats.dir precisa ser texto".to_string())?;
    if stats_dir.trim().is_empty() {
        return Err("config inválido: stats.dir não pode ser vazio".into());
    }
    Ok(())
}

fn write_local_config(root: &Path, config: &serde_json::Value) -> Result<(PathBuf, String), String> {
    validate_config(config)?;
    let dir = root.join("config");
    fs::create_dir_all(&dir).map_err(|e| format!("mkdir {}: {e}", dir.display()))?;
    let local = dir.join("local.json");
    let mut backup = String::new();
    if local.is_file() {
        let bak = dir.join("local.json.bak");
        if fs::copy(&local, &bak).is_ok() {
            backup = format!(" (backup: {})", bak.display());
        }
    }
    let pretty = serde_json::to_string_pretty(config).map_err(|e| format!("serialização do config: {e}"))?;
    let tmp = dir.join("local.json.tmp");
    fs::write(&tmp, pretty).map_err(|e| format!("gravação {}: {e}", tmp.display()))?;
    fs::rename(&tmp, &local).map_err(|e| format!("gravação {}: {e}", local.display()))?;
    Ok((local, backup))
}

fn overlay_show_allies(root: &Path) -> bool {
    let path = root.join("config").join("overlay.json");
    fs::read_to_string(&path)
        .ok()
        .and_then(|t| serde_json::from_str::<serde_json::Value>(&t).ok())
        .and_then(|j| j.get("show_allies").and_then(|v| v.as_bool()))
        .unwrap_or(false)
}

fn write_overlay_allies(root: &Path, show_allies: bool) -> Result<(PathBuf, String), String> {
    let dir = root.join("config");
    fs::create_dir_all(&dir).map_err(|e| format!("mkdir {}: {e}", dir.display()))?;
    let path = dir.join("overlay.json");
    let mut j = fs::read_to_string(&path)
        .ok()
        .and_then(|t| serde_json::from_str::<serde_json::Value>(&t).ok())
        .filter(|v| v.is_object())
        .unwrap_or_else(|| serde_json::json!({}));
    if let Some(obj) = j.as_object_mut() {
        obj.insert("show_allies".into(), serde_json::json!(show_allies));
    }
    let mut backup = String::new();
    if path.is_file() {
        let bak = dir.join("overlay.json.bak");
        if fs::copy(&path, &bak).is_ok() {
            backup = format!(" (backup: {})", bak.display());
        }
    }
    let pretty = serde_json::to_string_pretty(&j).map_err(|e| format!("serialização overlay: {e}"))?;
    let tmp = dir.join("overlay.json.tmp");
    fs::write(&tmp, pretty).map_err(|e| format!("gravação {}: {e}", tmp.display()))?;
    fs::rename(&tmp, &path).map_err(|e| format!("gravação {}: {e}", path.display()))?;
    Ok((path, backup))
}

fn merge_json(base: &serde_json::Value, over: &serde_json::Value) -> serde_json::Value {
    match (base, over) {
        (serde_json::Value::Object(b), serde_json::Value::Object(o)) => {
            let mut out = b.clone();
            for (k, v) in o {
                let merged = match out.get(k) {
                    Some(bv) => merge_json(bv, v),
                    None => v.clone(),
                };
                out.insert(k.clone(), merged);
            }
            serde_json::Value::Object(out)
        }
        _ => over.clone(),
    }
}

fn preset_meta(name: &str) -> (&'static str, &'static str) {
    match name {
        "casual" => (
            "Casual (usuário comum)",
            "Mira suave, triggerbot desligado, anti-parede e override humano ativos. Bom para começar.",
        ),
        "pro" => (
            "Pro",
            "Mira mais rápida, RCS ativo, triggerbot com hitchance alta e deferência ao tiro manual.",
        ),
        "streamer" => (
            "Streamer",
            "Movimento mais natural e lento, reação maior, triggerbot desligado e override reforçado.",
        ),
        "rage" => (
            "Rage (xitar no talo)",
            "Tudo no máximo: FOV 45°, triggerbot 0 ms/5 ms, RCS 2.0 em todas as armas, teclas always, sem anti-parede/override.",
        ),
        _ => ("Preset", ""),
    }
}

fn read_presets(root: &Path) -> Vec<PresetView> {
    let dir = root.join("config").join("presets");
    let mut out = Vec::new();
    let Ok(entries) = fs::read_dir(&dir) else {
        return out;
    };
    for entry in entries.flatten() {
        let path = entry.path();
        if !path.is_file() || path.extension().and_then(|e| e.to_str()) != Some("json") {
            continue;
        }
        let Some(name) = path.file_stem().and_then(|s| s.to_str()).map(|s| s.to_string()) else {
            continue;
        };
        let Ok(text) = fs::read_to_string(&path) else { continue };
        let Ok(config) = serde_json::from_str::<serde_json::Value>(&text) else { continue };
        if validate_config(&config).is_err() {
            continue;
        }
        let (label, description) = preset_meta(&name);
        out.push(PresetView {
            name,
            label: label.to_string(),
            description: description.to_string(),
            config,
        });
    }
    let order = |n: &str| match n {
        "casual" => 0,
        "pro" => 1,
        "streamer" => 2,
        "rage" => 3,
        _ => 9,
    };
    out.sort_by(|a, b| order(&a.name).cmp(&order(&b.name)).then_with(|| a.name.cmp(&b.name)));
    out
}

// Config v4 -> v5: override_residual_deg passou de residuo por tick (0.25deg)
// para deslocamento manual acumulado dentro da janela (2.5deg/80ms). Eleva
// valores antigos para o novo default e preserva valores mais altos.
fn migrate_merged_config(mut config: serde_json::Value, local_version: i64) -> serde_json::Value {
    if local_version < 5 {
        if let Some(h) = config.get_mut("humanizer").and_then(|v| v.as_object_mut()) {
            let old = h
                .get("override_residual_deg")
                .and_then(|v| v.as_f64())
                .filter(|v| v.is_finite())
                .unwrap_or(2.5);
            h.insert("override_residual_deg".into(), serde_json::json!(old.max(2.5)));
        }
    }
    config
}

fn read_config_view(layout: &Layout) -> Result<ConfigView, String> {
    let local_path = layout.root.join("config").join("local.json");
    let default_path = layout.root.join("config").join("default.json");
    let default_text = fs::read_to_string(&default_path).map_err(|e| format!("default.json: {e}"))?;
    let default_config: serde_json::Value =
        serde_json::from_str(&default_text).map_err(|e| format!("default.json inválido: {e}"))?;
    let presets = read_presets(&layout.root);
    if local_path.is_file() {
        let text = fs::read_to_string(&local_path).map_err(|e| format!("local.json: {e}"))?;
        let local_config: serde_json::Value =
            serde_json::from_str(&text).map_err(|e| format!("local.json inválido: {e}"))?;
        let local_version = local_config.get("version").and_then(|v| v.as_i64()).unwrap_or(1);
        // Campos novos entram pelos defaults mesmo que o local.json seja antigo.
        let mut config = migrate_merged_config(merge_json(&default_config, &local_config), local_version);
        if let (serde_json::Value::Object(map), Some(ver)) = (&mut config, default_config.get("version")) {
            map.insert("version".into(), ver.clone());
        }
        Ok(ConfigView {
            path: local_path.to_string_lossy().to_string(),
            source: "local".into(),
            config,
            default_config,
            presets,
        })
    } else {
        Ok(ConfigView {
            path: default_path.to_string_lossy().to_string(),
            source: "default".into(),
            config: default_config.clone(),
            default_config,
            presets,
        })
    }
}

fn load_preset_file(root: &Path, name: &str) -> Result<serde_json::Value, String> {
    if name.is_empty() || !name.chars().all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-') {
        return Err("preset inválido".into());
    }
    let path = root.join("config").join("presets").join(format!("{name}.json"));
    let text = fs::read_to_string(&path).map_err(|e| format!("preset {name}: {e}"))?;
    let cfg: serde_json::Value =
        serde_json::from_str(&text).map_err(|e| format!("preset {name} inválido: {e}"))?;
    validate_config(&cfg).map_err(|e| format!("preset {name}: {e}"))?;
    Ok(cfg)
}

fn tail_file(path: &Path, max_bytes: usize) -> String {
    let Ok(bytes) = fs::read(path) else {
        return String::new();
    };
    let start = bytes.len().saturating_sub(max_bytes);
    String::from_utf8_lossy(&bytes[start..]).to_string()
}

fn find_processes(exe_name: &str) -> Vec<u32> {
    let mut pids = Vec::new();
    unsafe {
        let snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if snap == INVALID_HANDLE_VALUE || snap.is_null() {
            return pids;
        }
        let mut entry: PROCESSENTRY32W = std::mem::zeroed();
        entry.dwSize = std::mem::size_of::<PROCESSENTRY32W>() as u32;
        if Process32FirstW(snap, &mut entry) != 0 {
            loop {
                let len = entry.szExeFile.iter().position(|&c| c == 0).unwrap_or(entry.szExeFile.len());
                let name = String::from_utf16_lossy(&entry.szExeFile[..len]);
                if name.eq_ignore_ascii_case(exe_name) {
                    pids.push(entry.th32ProcessID);
                }
                if Process32NextW(snap, &mut entry) == 0 {
                    break;
                }
            }
        }
        CloseHandle(snap);
    }
    pids
}

fn log_dir() -> PathBuf {
    let base = std::env::var_os("LOCALAPPDATA")
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from("."));
    let dir = base.join("ONZ").join("logs");
    let _ = fs::create_dir_all(&dir);
    dir
}

fn run_capture(exe: &Path, args: &[&str], cwd: &Path) -> Result<(bool, String), String> {
    let output = Command::new(exe)
        .args(args)
        .current_dir(cwd)
        .creation_flags(CREATE_NO_WINDOW)
        .output()
        .map_err(|e| format!("falha ao executar {}: {e}", exe.display()))?;
    let mut text = String::from_utf8_lossy(&output.stdout).to_string();
    if !output.stderr.is_empty() {
        if !text.is_empty() && !text.ends_with('\n') {
            text.push('\n');
        }
        text.push_str(&String::from_utf8_lossy(&output.stderr));
    }
    Ok((output.status.success(), text))
}

fn truncate_log(text: &str) -> String {
    const MAX: usize = 6000;
    if text.len() <= MAX {
        return text.to_string();
    }
    let mut start = text.len() - MAX;
    while !text.is_char_boundary(start) {
        start -= 1;
    }
    format!("...{}", &text[start..])
}

#[tauri::command]
fn hub_state(app: AppHandle, state: State<'_, Mutex<HubRuntime>>) -> HubState {
    let layout = detect_layout();
    let cs2_pids = find_processes("cs2.exe");
    let (core_running, core_pid, panel_running, panel_pid) = {
        let mut rt = state.lock().unwrap();
        rt.reap();
        (
            rt.core_running(),
            rt.core.as_ref().map(|c| c.id()),
            rt.panel_running(),
            rt.panel.as_ref().map(|c| c.id()),
        )
    };
    let config_source = if layout.root.join("config").join("local.json").is_file() { "local" } else { "default" };
    sync_tray_status(&app, core_running);
    HubState {
        version: env!("CARGO_PKG_VERSION").to_string(),
        root: layout.root.to_string_lossy().to_string(),
        core_path: layout.core.to_string_lossy().to_string(),
        core_present: layout.core.is_file(),
        panel_path: layout.panel.to_string_lossy().to_string(),
        panel_present: layout.panel.is_file(),
        offsets_path: layout.offsets.to_string_lossy().to_string(),
        offsets_present: layout.offsets.join("builds").is_dir(),
        build: read_build_info(&layout.root),
        cs2_running: !cs2_pids.is_empty(),
        cs2_pids,
        core_running,
        core_pid,
        panel_running,
        panel_pid,
        config: read_config_summary(&layout),
        config_source: config_source.to_string(),
        overlay_show_allies: overlay_show_allies(&layout.root),
        last_session: read_session_summary(&layout.root),
        log_dir: log_dir().to_string_lossy().to_string(),
        target_build: TARGET_BUILD,
        updater_configured: true,
    }
}

#[tauri::command]
fn get_config() -> Result<ConfigView, String> {
    let layout = detect_layout();
    read_config_view(&layout)
}

#[tauri::command]
fn save_config(config: serde_json::Value) -> Result<ActionResult, String> {
    let layout = detect_layout();
    let (path, backup) = write_local_config(&layout.root, &config)?;
    Ok(ActionResult {
        ok: true,
        message: format!("Config salvo em {}{}", path.display(), backup),
        log: String::new(),
    })
}

#[tauri::command]
fn set_overlay_allies(show_allies: bool) -> Result<ActionResult, String> {
    let layout = detect_layout();
    let (path, backup) = write_overlay_allies(&layout.root, show_allies)?;
    Ok(ActionResult {
        ok: true,
        message: format!(
            "Overlay: aliados (ESP dois lados) {} em {}{}",
            if show_allies { "ligados" } else { "desligados" },
            path.display(),
            backup
        ),
        log: String::new(),
    })
}

#[tauri::command]
fn apply_preset(name: String) -> Result<ActionResult, String> {
    let layout = detect_layout();
    let cfg = load_preset_file(&layout.root, &name)?;
    let (path, backup) = write_local_config(&layout.root, &cfg)?;
    let (label, _) = preset_meta(&name);
    Ok(ActionResult {
        ok: true,
        message: format!("Preset {label} aplicado em {}{}", path.display(), backup),
        log: String::new(),
    })
}

#[tauri::command]
fn diagnostics() -> Diagnostics {
    let layout = detect_layout();
    let dir = log_dir();
    let core_out = tail_file(&dir.join("core.out.log"), 16000);
    let core_err = tail_file(&dir.join("core.err.log"), 4000);
    let mut core_log_tail = core_out;
    if !core_err.trim().is_empty() {
        if !core_log_tail.is_empty() && !core_log_tail.ends_with('\n') {
            core_log_tail.push('\n');
        }
        core_log_tail.push_str("--- stderr ---\n");
        core_log_tail.push_str(&core_err);
    }
    Diagnostics {
        core_log_tail,
        panel_log_tail: tail_file(&dir.join("panel.err.log"), 4000),
        session: read_session_summary(&layout.root),
        stats_path: layout.root.join("stats").join("last-session.json").to_string_lossy().to_string(),
        log_dir: dir.to_string_lossy().to_string(),
    }
}

#[tauri::command]
fn check_build() -> BuildCheck {
    let layout = detect_layout();
    let cs2_running = !find_processes("cs2.exe").is_empty();
    let build = read_build_info(&layout.root);
    let mut log = String::new();
    let mut core_version_ok = false;
    if layout.core.is_file() {
        match run_capture(&layout.core, &["--version"], &layout.root) {
            Ok((ok, text)) => {
                core_version_ok = ok;
                log.push_str(&text);
            }
            Err(e) => log.push_str(&format!("{e}\n")),
        }
    } else {
        log.push_str(&format!("onz-core.exe ausente: {}\n", layout.core.display()));
    }
    let bundled = build.is_some() && core_version_ok;
    let mut attach_ok = false;
    if cs2_running && layout.core.is_file() {
        if !log.ends_with('\n') && !log.is_empty() {
            log.push('\n');
        }
        match run_capture(&layout.core, &["--attach"], &layout.root) {
            Ok((ok, text)) => {
                attach_ok = ok;
                log.push_str(&text);
            }
            Err(e) => log.push_str(&format!("{e}\n")),
        }
    }
    let (ok, message) = if !layout.core.is_file() {
        (false, "onz-core.exe não encontrado na instalação".to_string())
    } else if build.is_none() {
        (false, "offsets ausentes ou inválidos para a build alvo".to_string())
    } else if !core_version_ok {
        (false, "onz-core --version falhou".to_string())
    } else if cs2_running && !attach_ok {
        (false, "CS2 aberto, mas o gate de build recusou o attach".to_string())
    } else if cs2_running {
        (true, format!("Build {} validada em disco + runtime (attach read-only ok)", TARGET_BUILD))
    } else {
        (
            true,
            format!("Build {} empacotada ok; abra o CS2 para validar o gate em runtime", TARGET_BUILD),
        )
    };
    BuildCheck {
        ok,
        bundled,
        attach_ok,
        cs2_running,
        build,
        message,
        log: truncate_log(&log),
    }
}

fn hex_to_bytes32(hex: &str) -> Result<[u8; 32], String> {
    if hex.len() != 64 {
        return Err("chave pública inválida".into());
    }
    let mut out = [0u8; 32];
    for i in 0..32 {
        out[i] = u8::from_str_radix(&hex[i * 2..i * 2 + 2], 16).map_err(|_| "chave pública inválida".to_string())?;
    }
    Ok(out)
}

fn sha256_hex(bytes: &[u8]) -> String {
    let digest = Sha256::digest(bytes);
    let mut s = String::with_capacity(64);
    for b in digest {
        s.push_str(&format!("{b:02x}"));
    }
    s
}

#[derive(Debug, Deserialize)]
struct SignedManifest {
    payload_b64: String,
    signature: String,
}

#[derive(Debug, Deserialize)]
struct OffsetsManifest {
    schema: u32,
    build: u32,
    files: BTreeMap<String, String>,
}

fn verify_signed_manifest_with_key(manifest_bytes: &[u8], pubkey_hex: &str) -> Result<OffsetsManifest, String> {
    let env: SignedManifest = serde_json::from_slice(manifest_bytes).map_err(|e| format!("manifesto inválido: {e}"))?;
    let payload = B64.decode(env.payload_b64.as_bytes()).map_err(|e| format!("payload base64 inválido: {e}"))?;
    let sig_bytes = B64.decode(env.signature.as_bytes()).map_err(|e| format!("assinatura base64 inválida: {e}"))?;
    if sig_bytes.len() != 64 {
        return Err("assinatura com tamanho inválido".into());
    }
    let key_bytes = hex_to_bytes32(pubkey_hex)?;
    let key = VerifyingKey::from_bytes(&key_bytes).map_err(|e| format!("chave pública inválida: {e}"))?;
    let sig = Signature::from_slice(&sig_bytes).map_err(|e| format!("assinatura inválida: {e}"))?;
    key.verify(&payload, &sig).map_err(|_| "assinatura Ed25519 do manifesto não confere".to_string())?;
    let manifest: OffsetsManifest =
        serde_json::from_slice(&payload).map_err(|e| format!("payload do manifesto inválido: {e}"))?;
    if manifest.schema != 1 {
        return Err(format!("schema de manifesto não suportado: {}", manifest.schema));
    }
    if manifest.files.is_empty() {
        return Err("manifesto sem arquivos".into());
    }
    Ok(manifest)
}

fn validate_bundled(layout: &Layout) -> Result<Option<u32>, String> {
    let info = read_build_info(&layout.root).ok_or_else(|| "nenhum build.json em offsets/builds".to_string())?;
    if info.offline_files == 0 {
        return Err(format!("offsets.json da build {} ausente ou vazio", info.build));
    }
    if info.build != TARGET_BUILD {
        return Err(format!(
            "build de offsets {} difere da build alvo {}",
            info.build, TARGET_BUILD
        ));
    }
    if layout.offsets.join("builds").join(info.build.to_string()).join("offsets.json").is_file() == false {
        return Err("offsets.json não encontrado".into());
    }
    Ok(Some(info.build))
}

fn safe_rel_path(rel: &str) -> Result<PathBuf, String> {
    let p = Path::new(rel);
    if p.is_absolute() {
        return Err(format!("caminho absoluto recusado no manifesto: {rel}"));
    }
    for comp in p.components() {
        if matches!(comp, std::path::Component::ParentDir | std::path::Component::RootDir | std::path::Component::Prefix(_)) {
            return Err(format!("caminho inseguro recusado no manifesto: {rel}"));
        }
    }
    Ok(p.to_path_buf())
}

fn sync_offsets_blocking(layout: Layout, feed_url: Option<String>, pubkey_hex: &str) -> OffsetResult {
    let feed = feed_url
        .filter(|s| !s.trim().is_empty())
        .or_else(|| std::env::var("ONZ_OFFSETS_FEED").ok().filter(|s| !s.trim().is_empty()));
    let Some(feed_url) = feed else {
        return match validate_bundled(&layout) {
            Ok(Some(build)) => OffsetResult {
                ok: true,
                updated: false,
                build: Some(build),
                message: format!("Offsets da build {build} já estão incluídos no pacote (assinatura/rede não necessárias)"),
                files: Vec::new(),
            },
            Ok(None) => OffsetResult {
                ok: false,
                updated: false,
                build: None,
                message: "nenhum build de offsets encontrado".into(),
                files: Vec::new(),
            },
            Err(e) => OffsetResult { ok: false, updated: false, build: None, message: e, files: Vec::new() },
        };
    };
    let base = match feed_url.rsplit_once('/') {
        Some((b, _)) => format!("{b}/"),
        None => return OffsetResult { ok: false, updated: false, build: None, message: "URL do feed inválida".into(), files: Vec::new() },
    };
    let client = match Client::builder()
        .timeout(Duration::from_secs(12))
        .user_agent(format!("ONZ-Hub/{}", env!("CARGO_PKG_VERSION")))
        .build()
    {
        Ok(c) => c,
        Err(e) => return OffsetResult { ok: false, updated: false, build: None, message: format!("cliente HTTP: {e}"), files: Vec::new() },
    };
    let manifest_bytes = match client.get(&feed_url).send().and_then(|r| r.error_for_status()).and_then(|r| r.bytes()) {
        Ok(b) => b.to_vec(),
        Err(e) => {
            return OffsetResult {
                ok: false,
                updated: false,
                build: validate_bundled(&layout).ok().flatten(),
                message: format!("não foi possível baixar o manifesto assinado: {e}"),
                files: Vec::new(),
            }
        }
    };
    let manifest = match verify_signed_manifest_with_key(&manifest_bytes, pubkey_hex) {
        Ok(m) => m,
        Err(e) => {
            return OffsetResult {
                ok: false,
                updated: false,
                build: None,
                message: e,
                files: Vec::new(),
            }
        }
    };
    let mut pending: Vec<(PathBuf, Vec<u8>)> = Vec::new();
    let mut files = Vec::new();
    for (rel, expected_hash) in &manifest.files {
        let rel_path = match safe_rel_path(rel) {
            Ok(p) => p,
            Err(e) => return OffsetResult { ok: false, updated: false, build: Some(manifest.build), message: e, files: Vec::new() },
        };
        let url = format!("{base}{rel}");
        let bytes = match client.get(&url).send().and_then(|r| r.error_for_status()).and_then(|r| r.bytes()) {
            Ok(b) => b.to_vec(),
            Err(e) => {
                return OffsetResult {
                    ok: false,
                    updated: false,
                    build: Some(manifest.build),
                    message: format!("falha ao baixar {rel}: {e}"),
                    files: Vec::new(),
                }
            }
        };
        let hash = sha256_hex(&bytes);
        if !hash.eq_ignore_ascii_case(expected_hash) {
            return OffsetResult {
                ok: false,
                updated: false,
                build: Some(manifest.build),
                message: format!("sha256 divergente em {rel} (esperado {expected_hash}, obtido {hash})"),
                files: Vec::new(),
            };
        }
        pending.push((layout.offsets.join(&rel_path), bytes));
        files.push(rel.clone());
    }
    for (dest, bytes) in pending {
        if let Some(parent) = dest.parent() {
            if let Err(e) = fs::create_dir_all(parent) {
                return OffsetResult { ok: false, updated: false, build: Some(manifest.build), message: format!("mkdir {}: {e}", parent.display()), files: Vec::new() };
            }
        }
        if let Err(e) = fs::write(&dest, &bytes) {
            return OffsetResult { ok: false, updated: false, build: Some(manifest.build), message: format!("gravação {}: {e}", dest.display()), files: Vec::new() };
        }
    }
    OffsetResult {
        ok: true,
        updated: true,
        build: Some(manifest.build),
        message: format!("Offsets da build {} atualizados e verificados (assinatura Ed25519 + sha256)", manifest.build),
        files,
    }
}

#[tauri::command]
async fn sync_offsets(feed_url: Option<String>) -> OffsetResult {
    let layout = detect_layout();
    let handle = std::thread::spawn(move || sync_offsets_blocking(layout, feed_url, OFFSETS_PUBKEY_HEX));
    match handle.join() {
        Ok(r) => r,
        Err(_) => OffsetResult { ok: false, updated: false, build: None, message: "falha interna ao sincronizar offsets".into(), files: Vec::new() },
    }
}

#[tauri::command]
fn launch_cs2() -> ActionResult {
    if !find_processes("cs2.exe").is_empty() {
        return ActionResult { ok: true, message: "CS2 já está aberto".into(), log: String::new() };
    }
    let steam = find_steam_exe();
    let result = if let Some(steam) = steam {
        Command::new(steam)
            .args(["-applaunch", "730"])
            .creation_flags(CREATE_NO_WINDOW)
            .spawn()
    } else {
        Command::new("cmd")
            .args(["/C", "start", "", "steam://rungameid/730"])
            .creation_flags(CREATE_NO_WINDOW)
            .spawn()
    };
    match result {
        Ok(_) => ActionResult {
            ok: true,
            message: "CS2 iniciando pelo Steam (build 27459479) — aguarde o menu e entre em um mapa de treino".into(),
            log: String::new(),
        },
        Err(e) => ActionResult { ok: false, message: format!("falha ao iniciar o CS2: {e}"), log: String::new() },
    }
}

fn find_steam_exe() -> Option<PathBuf> {
    let mut candidates = Vec::new();
    if let Ok(v) = std::env::var("ProgramFiles(x86)") {
        candidates.push(PathBuf::from(v).join("Steam").join("steam.exe"));
    }
    if let Ok(v) = std::env::var("ProgramFiles") {
        candidates.push(PathBuf::from(v).join("Steam").join("steam.exe"));
    }
    if let Ok(v) = std::env::var("LOCALAPPDATA") {
        candidates.push(PathBuf::from(v).join("Steam").join("steam.exe"));
    }
    candidates.into_iter().find(|p| p.is_file())
}

fn log_paths(name: &str) -> (PathBuf, PathBuf) {
    let dir = log_dir();
    (dir.join(format!("{name}.out.log")), dir.join(format!("{name}.err.log")))
}

fn rotate_log_if_big(path: &Path, max_bytes: u64) {
    if fs::metadata(path).map(|m| m.len() > max_bytes).unwrap_or(false) {
        let old = path.with_extension("old.log");
        let _ = fs::remove_file(&old);
        let _ = fs::rename(path, old);
    }
}

fn build_log_files(name: &str) -> Result<(File, File), String> {
    let (out_path, err_path) = log_paths(name);
    rotate_log_if_big(&out_path, 2 * 1024 * 1024);
    let out = OpenOptions::new()
        .create(true)
        .append(true)
        .open(&out_path)
        .map_err(|e| format!("log {name}.out.log: {e}"))?;
    let err = OpenOptions::new()
        .create(true)
        .append(true)
        .open(&err_path)
        .map_err(|e| format!("log {name}.err.log: {e}"))?;
    Ok((out, err))
}

fn make_stop_event() -> Result<(String, StopEvent), String> {
    let nanos = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0);
    let pid = std::process::id();
    let name = format!("Local\\ONZ_Stop_{pid}_{nanos}");
    let wide: Vec<u16> = OsStr::new(&name).encode_wide().chain(std::iter::once(0)).collect();
    let handle = unsafe { CreateEventW(std::ptr::null(), 1, 0, wide.as_ptr()) };
    if handle.is_null() || handle == INVALID_HANDLE_VALUE {
        return Err("CreateEventW falhou".into());
    }
    Ok((name, StopEvent(handle as usize)))
}

fn stop_runtime(rt: &mut HubRuntime) {
    if let Some(evt) = rt.stop_event.as_ref() {
        unsafe {
            SetEvent(evt.0 as HANDLE);
        }
    }
    if let Some(child) = rt.core.as_mut() {
        let deadline = std::time::Instant::now() + Duration::from_millis(2500);
        while std::time::Instant::now() < deadline {
            match child.try_wait() {
                Ok(Some(_)) => break,
                _ => std::thread::sleep(Duration::from_millis(40)),
            }
        }
        if matches!(child.try_wait(), Ok(None)) {
            let _ = child.kill();
            let _ = child.wait();
        }
    }
    rt.core = None;
    rt.stop_event = None;
    if let Some(mut child) = rt.panel.take() {
        let _ = child.kill();
        let _ = child.wait();
    }
    rt.job = None;
}

struct AttachStart {
    core_pid: u32,
    log_path: PathBuf,
    start_off: u64,
    panel_note: String,
}

fn spawn_attach(rt: &mut HubRuntime) -> Result<AttachStart, ActionResult> {
    rt.reap();
    if rt.core_running() {
        return Err(ActionResult { ok: true, message: "ONZ já está anexado".into(), log: String::new() });
    }
    let layout = detect_layout();
    if !layout.core.is_file() {
        return Err(ActionResult { ok: false, message: format!("onz-core.exe não encontrado em {}", layout.core.display()), log: String::new() });
    }
    if find_processes("cs2.exe").is_empty() {
        return Err(ActionResult { ok: false, message: "Abra o CS2 e entre em um mapa antes de anexar".into(), log: String::new() });
    }
    let (event_name, event) = match make_stop_event() {
        Ok(v) => v,
        Err(e) => return Err(ActionResult { ok: false, message: e, log: String::new() }),
    };
    let (out_path, _) = log_paths("core");
    let start_off = fs::metadata(&out_path).map(|m| m.len()).unwrap_or(0);
    let (core_out, core_err) = match build_log_files("core") {
        Ok(f) => f,
        Err(e) => return Err(ActionResult { ok: false, message: e, log: String::new() }),
    };
    let job = JobObject::kill_on_close();
    let mut cmd = Command::new(&layout.core);
    cmd.args(["--run", "--stop-event", &event_name])
        .current_dir(&layout.root)
        .stdin(Stdio::null())
        .stdout(Stdio::from(core_out))
        .stderr(Stdio::from(core_err))
        .creation_flags(CREATE_NO_WINDOW);
    let core_child = match cmd.spawn() {
        Ok(c) => c,
        Err(e) => {
            rt.job = None;
            return Err(ActionResult { ok: false, message: format!("falha ao iniciar onz-core: {e}"), log: String::new() });
        }
    };
    if let Some(j) = job.as_ref() {
        j.assign(&core_child);
    }
    let core_pid = core_child.id();
    rt.core = Some(core_child);
    rt.stop_event = Some(event);
    rt.job = job;
    let mut panel_note = String::from("painel: não encontrado");
    if layout.panel.is_file() {
        match build_log_files("panel") {
            Ok((out, err)) => {
                let mut pcmd = Command::new(&layout.panel);
                pcmd.current_dir(&layout.root)
                    .stdin(Stdio::null())
                    .stdout(Stdio::from(out))
                    .stderr(Stdio::from(err))
                    .creation_flags(CREATE_NO_WINDOW);
                match pcmd.spawn() {
                    Ok(c) => {
                        if let Some(j) = rt.job.as_ref() {
                            j.assign(&c);
                        }
                        rt.panel = Some(c);
                        panel_note = "painel: overlay ativo".into();
                    }
                    Err(e) => panel_note = format!("painel: falha ao iniciar ({e})"),
                }
            }
            Err(e) => panel_note = format!("painel: {e}"),
        }
    }
    rt.last_action = "attach".into();
    Ok(AttachStart { core_pid, log_path: out_path, start_off, panel_note })
}

fn log_since(path: &Path, start_off: u64) -> String {
    let Ok(bytes) = fs::read(path) else {
        return String::new();
    };
    if bytes.len() as u64 <= start_off {
        return String::new();
    }
    String::from_utf8_lossy(&bytes[start_off as usize..]).to_string()
}

fn friendly_attach_error(log: &str) -> String {
    for line in log.lines() {
        let trimmed = line.trim();
        if let Some(rest) = trimmed.strip_prefix("ERRO:") {
            return rest.trim().to_string();
        }
    }
    for line in log.lines().rev() {
        let trimmed = line.trim();
        if !trimmed.is_empty() {
            return trimmed.trim_start_matches("erro ........ ").to_string();
        }
    }
    "onz-core encerrou antes de confirmar o gate de runtime".into()
}

fn attach_and_report(app: &AppHandle) -> ActionResult {
    let start = {
        let state = app.state::<Mutex<HubRuntime>>();
        let mut rt = state.lock().unwrap();
        match spawn_attach(&mut rt) {
            Ok(s) => s,
            Err(res) => return res,
        }
    };
    let started = std::time::Instant::now();
    let mut extended = false;
    let mut ready = false;
    let mut exited = false;
    loop {
        std::thread::sleep(Duration::from_millis(80));
        let alive = find_processes("onz-core.exe").contains(&start.core_pid);
        let log = log_since(&start.log_path, start.start_off);
        if log.contains("arma ........") {
            ready = true;
            break;
        }
        if log.contains("aguardando ...") {
            extended = true;
        }
        if !alive {
            exited = true;
            break;
        }
        let limit = if extended { Duration::from_millis(11800) } else { Duration::from_millis(3600) };
        if started.elapsed() >= limit {
            break;
        }
    }
    let log = log_since(&start.log_path, start.start_off);
    if ready {
        sync_tray_status(app, true);
        let gate_note = log
            .lines()
            .find(|l| l.contains("runtime gate . build ok"))
            .map(|l| l.trim().trim_start_matches("runtime gate . ").to_string())
            .map(|g| format!(" · {g}"))
            .unwrap_or_default();
        return ActionResult {
            ok: true,
            message: format!("Anexado read-only ({}){} — logs em {}", start.panel_note, gate_note, log_dir().display()),
            log: format!("sessão confirmada pelo core em {} ms", started.elapsed().as_millis()),
        };
    }
    let still_alive = find_processes("onz-core.exe").contains(&start.core_pid);
    if !exited && still_alive {
        sync_tray_status(app, true);
        return ActionResult {
            ok: true,
            message: format!(
                "Anexado; onz-core ainda subindo (sem confirmação do gate em {} ms) — acompanhe em Diagnóstico",
                started.elapsed().as_millis()
            ),
            log: truncate_log(log.trim()),
        };
    }
    {
        let state = app.state::<Mutex<HubRuntime>>();
        let mut rt = state.lock().unwrap();
        stop_runtime(&mut rt);
        rt.last_action = "attach falhou".into();
        rt.last_log = log.clone();
    }
    sync_tray_status(app, false);
    ActionResult {
        ok: false,
        message: format!("Falha ao anexar: {}", friendly_attach_error(&log)),
        log: truncate_log(log.trim()),
    }
}

#[tauri::command]
async fn attach(app: AppHandle) -> ActionResult {
    let handle = app.clone();
    match tauri::async_runtime::spawn_blocking(move || attach_and_report(&handle)).await {
        Ok(r) => r,
        Err(e) => ActionResult { ok: false, message: format!("falha interna no attach: {e}"), log: String::new() },
    }
}

#[tauri::command]
fn detach(app: AppHandle, state: State<'_, Mutex<HubRuntime>>) -> ActionResult {
    let was = {
        let mut rt = state.lock().unwrap();
        let was = rt.core_running() || rt.panel_running();
        stop_runtime(&mut rt);
        was
    };
    sync_tray_status(&app, false);
    ActionResult {
        ok: true,
        message: if was { "Desanexado; botões soltos e processos encerrados".into() } else { "Nada estava anexado".into() },
        log: String::new(),
    }
}

#[tauri::command]
fn quit_app(app: AppHandle, state: State<'_, Mutex<HubRuntime>>) {
    QUITTING.store(true, Ordering::SeqCst);
    {
        let mut rt = state.lock().unwrap();
        stop_runtime(&mut rt);
    }
    app.exit(0);
}

#[tauri::command]
fn hide_to_tray(app: AppHandle) {
    if let Some(w) = app.get_webview_window("main") {
        let _ = w.hide();
    }
}

#[tauri::command]
fn open_path(kind: String, state: State<'_, Mutex<HubRuntime>>) -> ActionResult {
    let layout = detect_layout();
    let path = match kind.as_str() {
        "root" => layout.root.clone(),
        "config" => layout.config.parent().map(PathBuf::from).unwrap_or_else(|| layout.root.clone()),
        "offsets" => layout.offsets.clone(),
        "logs" => {
            let _ = state;
            log_dir()
        }
        "stats" => layout.root.join("stats"),
        _ => layout.root.clone(),
    };
    match Command::new("explorer.exe").arg(&path).spawn() {
        Ok(_) => ActionResult { ok: true, message: format!("Aberto: {}", path.display()), log: String::new() },
        Err(e) => ActionResult { ok: false, message: format!("falha ao abrir {}: {e}", path.display()), log: String::new() },
    }
}

#[tauri::command]
async fn check_update(app: AppHandle) -> UpdateInfo {
    let updater = match app.updater() {
        Ok(u) => u,
        Err(e) => {
            return UpdateInfo { available: false, version: String::new(), notes: String::new(), message: format!("updater indisponível: {e}") }
        }
    };
    match updater.check().await {
        Ok(Some(update)) => UpdateInfo {
            available: true,
            version: update.version.clone(),
            notes: update.body.clone().unwrap_or_default(),
            message: format!("Atualização assinada disponível: {}", update.version),
        },
        Ok(None) => UpdateInfo {
            available: false,
            version: String::new(),
            notes: String::new(),
            message: format!("ONZ Hub {} está na versão mais recente", env!("CARGO_PKG_VERSION")),
        },
        Err(e) => UpdateInfo {
            available: false,
            version: String::new(),
            notes: String::new(),
            message: format!("sem atualização acessível no canal de releases: {e}"),
        },
    }
}

#[tauri::command]
async fn install_update(app: AppHandle) -> ActionResult {
    let updater = match app.updater() {
        Ok(u) => u,
        Err(e) => return ActionResult { ok: false, message: format!("updater indisponível: {e}"), log: String::new() },
    };
    let update = match updater.check().await {
        Ok(Some(u)) => u,
        Ok(None) => return ActionResult { ok: true, message: "Já está na versão mais recente".into(), log: String::new() },
        Err(e) => return ActionResult { ok: false, message: format!("falha ao consultar atualização: {e}"), log: String::new() },
    };
    let version = update.version.clone();
    // O download do plugin ja valida a assinatura minisign do artefato contra a
    // pubkey configurada. Com Inno Setup, rodamos o instalador com as flags
    // silenciosas do Inno em vez do /S do NSIS.
    let bytes = match update.download(|_chunk, _total| {}, || {}).await {
        Ok(b) => b,
        Err(e) => return ActionResult { ok: false, message: format!("falha ao baixar/verificar atualização: {e}"), log: String::new() },
    };
    {
        let state = app.state::<Mutex<HubRuntime>>();
        let mut rt = state.lock().unwrap();
        stop_runtime(&mut rt);
    }
    let temp_dir = std::env::temp_dir().join("ONZ");
    if let Err(e) = fs::create_dir_all(&temp_dir) {
        return ActionResult { ok: false, message: format!("mkdir {}: {e}", temp_dir.display()), log: String::new() };
    }
    let installer = temp_dir.join(format!("ONZ-Setup-{version}.exe"));
    if let Err(e) = fs::write(&installer, &bytes) {
        return ActionResult { ok: false, message: format!("gravação {}: {e}", installer.display()), log: String::new() };
    }
    if let Err(e) = Command::new(&installer)
        .args(["/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/SP-"])
        .spawn()
    {
        return ActionResult { ok: false, message: format!("falha ao iniciar instalador: {e}"), log: String::new() };
    }
    let handle = app.clone();
    std::thread::spawn(move || {
        std::thread::sleep(Duration::from_millis(1200));
        QUITTING.store(true, Ordering::SeqCst);
        handle.exit(0);
    });
    ActionResult {
        ok: true,
        message: format!("Atualização {version} verificada (assinatura minisign) e instalador silencioso iniciado; o hub fecha para concluir"),
        log: format!("instalador: {}", installer.display()),
    }
}

use std::os::windows::ffi::OsStrExt;

fn show_main(app: &AppHandle) {
    if let Some(w) = app.get_webview_window("main") {
        let _ = w.show();
        let _ = w.unminimize();
        let _ = w.set_focus();
    }
}

fn sync_tray_status(app: &AppHandle, attached: bool) {
    let state = app.state::<Mutex<TrayState>>();
    let mut ts = state.lock().unwrap();
    if ts.last_attached == Some(attached) && ts.items.is_some() {
        return;
    }
    if let Some(items) = ts.items.as_ref() {
        let _ = items.attach.set_enabled(!attached);
        let _ = items.detach.set_enabled(attached);
    }
    ts.last_attached = Some(attached);
    if let Some(tray) = app.tray_by_id("onz-tray") {
        let tip = if attached { "ONZ / CS2 — anexado" } else { "ONZ / CS2 — pronto" };
        let _ = tray.set_tooltip(Some(tip));
    }
}

fn build_tray(app: &tauri::App) -> tauri::Result<()> {
    let show = MenuItem::with_id(app, "show", "Abrir ONZ Hub", true, None::<&str>)?;
    let attach_item = MenuItem::with_id(app, "attach", "Jogar agora (anexar)", true, None::<&str>)?;
    let detach_item = MenuItem::with_id(app, "detach", "Desanexar", false, None::<&str>)?;
    let quit_item = MenuItem::with_id(app, "quit", "Sair", true, None::<&str>)?;
    let sep = PredefinedMenuItem::separator(app)?;
    let menu = Menu::with_items(app, &[&show, &attach_item, &sep, &detach_item, &sep, &quit_item])?;
    {
        let tray_state = app.state::<Mutex<TrayState>>();
        let mut ts = tray_state.lock().unwrap();
        ts.items = Some(TrayItems { attach: attach_item, detach: detach_item });
    }
    let mut builder = TrayIconBuilder::with_id("onz-tray")
        .menu(&menu)
        .tooltip("ONZ / CS2 — pronto")
        .show_menu_on_left_click(false)
        .on_menu_event(|app, event| match event.id.as_ref() {
            "show" => show_main(app),
            "attach" => {
                let handle = app.clone();
                std::thread::spawn(move || {
                    attach_and_report(&handle);
                });
            }
            "detach" => {
                {
                    let state = app.state::<Mutex<HubRuntime>>();
                    let mut rt = state.lock().unwrap();
                    stop_runtime(&mut rt);
                    rt.last_action = "Desanexado pelo tray".into();
                }
                sync_tray_status(app, false);
            }
            "quit" => {
                QUITTING.store(true, Ordering::SeqCst);
                {
                    let state = app.state::<Mutex<HubRuntime>>();
                    let mut rt = state.lock().unwrap();
                    stop_runtime(&mut rt);
                }
                app.exit(0);
            }
            _ => {}
        })
        .on_tray_icon_event(|tray, event| {
            if let TrayIconEvent::Click {
                button: MouseButton::Left,
                button_state: MouseButtonState::Up,
                ..
            } = event
            {
                show_main(tray.app_handle());
            }
        });
    if let Some(icon) = app.default_window_icon().cloned() {
        builder = builder.icon(icon);
    }
    builder.build(app)?;
    Ok(())
}

static INSTANCE_GUARD: OnceLock<usize> = OnceLock::new();
static QUITTING: AtomicBool = AtomicBool::new(false);
static CLOSE_HINT_SHOWN: AtomicBool = AtomicBool::new(false);

fn acquire_single_instance() -> bool {
    let name: Vec<u16> = OsStr::new("Local\\ONZ_Hub_Single_Instance")
        .encode_wide()
        .chain(std::iter::once(0))
        .collect();
    unsafe {
        let handle = CreateMutexW(std::ptr::null(), 1, name.as_ptr());
        if handle.is_null() {
            return true;
        }
        let already = GetLastError() == 183; // ERROR_ALREADY_EXISTS
        if already {
            CloseHandle(handle);
            false
        } else {
            let _ = INSTANCE_GUARD.set(handle as usize);
            true
        }
    }
}

fn focus_existing_window() {
    let title: Vec<u16> = OsStr::new("ONZ / CS2").encode_wide().chain(std::iter::once(0)).collect();
    for _ in 0..30 {
        unsafe {
            let hwnd = FindWindowW(std::ptr::null(), title.as_ptr());
            if !hwnd.is_null() {
                ShowWindow(hwnd, SW_RESTORE);
                SetForegroundWindow(hwnd);
                break;
            }
        }
        std::thread::sleep(Duration::from_millis(80));
    }
}

/* ------------------------------------------------------ captura de teclas -- */

// A captura roda no backend (GetAsyncKeyState, o mesmo caminho que o core usa)
// porque o WebView2 não entrega XButton1/XButton2 ao DOM: ele os trata como
// comandos de navegação. Polling de 6 ms cobre teclado e mouse lateral/meio.
static CAPTURE_GEN: AtomicU64 = AtomicU64::new(0);

#[derive(Debug, Clone, Serialize)]
struct CaptureResult {
    reason: String,
    key: Option<String>,
}

fn key_state(vk: i32) -> u16 {
    unsafe { GetAsyncKeyState(vk) as u16 }
}

fn key_down(vk: i32) -> bool {
    (key_state(vk) & 0x8000) != 0
}

fn capture_candidates() -> Vec<(i32, String)> {
    let mut v: Vec<(i32, String)> = vec![
        (VK_XBUTTON1 as i32, "xbutton1".into()),
        (VK_XBUTTON2 as i32, "xbutton2".into()),
        (VK_MBUTTON as i32, "mbutton".into()),
        (VK_LBUTTON as i32, "__reserved__".into()),
        (VK_RBUTTON as i32, "__reserved__".into()),
        (VK_ESCAPE as i32, "__cancel__".into()),
        (VK_BACK as i32, "backspace".into()),
        (VK_TAB as i32, "tab".into()),
        (VK_RETURN as i32, "enter".into()),
        (VK_PAUSE as i32, "pause".into()),
        (VK_CAPITAL as i32, "capslock".into()),
        (VK_SPACE as i32, "space".into()),
        (VK_PRIOR as i32, "pgup".into()),
        (VK_NEXT as i32, "pgdn".into()),
        (VK_END as i32, "end".into()),
        (VK_HOME as i32, "home".into()),
        (VK_LEFT as i32, "left_arrow".into()),
        (VK_UP as i32, "up".into()),
        (VK_RIGHT as i32, "right_arrow".into()),
        (VK_DOWN as i32, "down".into()),
        (VK_INSERT as i32, "insert".into()),
        (VK_DELETE as i32, "delete".into()),
        (VK_NUMLOCK as i32, "numlock".into()),
        (VK_SCROLL as i32, "scroll".into()),
        (VK_OEM_3 as i32, "tilde".into()),
    ];
    for i in 0..16 {
        v.push(((VK_F1 as i32) + i, format!("f{}", i + 1)));
    }
    for c in b'A'..=b'Z' {
        v.push((c as i32, (c as char).to_ascii_lowercase().to_string()));
    }
    for c in b'0'..=b'9' {
        v.push((c as i32, (c as char).to_string()));
    }
    // Modificadores por último: apertar Shift+F captura "f", não "lshift".
    v.push((VK_LSHIFT as i32, "lshift".into()));
    v.push((VK_RSHIFT as i32, "rshift".into()));
    v.push((VK_LCONTROL as i32, "lctrl".into()));
    v.push((VK_RCONTROL as i32, "rctrl".into()));
    v.push((VK_LMENU as i32, "lalt".into()));
    v.push((VK_RMENU as i32, "ralt".into()));
    v
}

fn capture_key_blocking(timeout: Duration, my_gen: u64) -> CaptureResult {
    let result = |reason: &str, key: Option<&str>| CaptureResult {
        reason: reason.to_string(),
        key: key.map(|s| s.to_string()),
    };
    let candidates = capture_candidates();
    let my_pid = std::process::id();
    let mut was_down: Vec<bool> = candidates.iter().map(|(vk, _)| key_down(*vk)).collect();
    let start = std::time::Instant::now();
    loop {
        if CAPTURE_GEN.load(Ordering::SeqCst) != my_gen {
            return result("cancel", None);
        }
        if start.elapsed() >= timeout {
            return result("timeout", None);
        }
        let fg = unsafe { GetForegroundWindow() };
        let mut fg_pid: u32 = 0;
        unsafe { GetWindowThreadProcessId(fg, &mut fg_pid) };
        if fg_pid != my_pid {
            return result("blur", None);
        }
        for (i, (vk, name)) in candidates.iter().enumerate() {
            // Bit 15 = pressionada agora; bit 0 = pressionada desde a última
            // leitura (pega um toque bem rápido que caiba entre dois polls).
            let down = (key_state(*vk) & 0x8001) != 0;
            if down && !was_down[i] {
                if name == "__cancel__" {
                    return result("cancel", None);
                }
                if name == "__reserved__" {
                    return result("reserved", None);
                }
                return result("key", Some(name.as_str()));
            }
            was_down[i] = down;
        }
        std::thread::sleep(Duration::from_millis(6));
    }
}

#[tauri::command]
async fn capture_next_key(timeout_ms: Option<u64>) -> Result<CaptureResult, String> {
    let timeout = Duration::from_millis(timeout_ms.unwrap_or(15_000).clamp(2_000, 30_000));
    let my_gen = CAPTURE_GEN.fetch_add(1, Ordering::SeqCst) + 1;
    tauri::async_runtime::spawn_blocking(move || capture_key_blocking(timeout, my_gen))
        .await
        .map_err(|e| format!("captura de tecla: {e}"))
}

#[tauri::command]
fn cancel_key_capture() {
    CAPTURE_GEN.fetch_add(1, Ordering::SeqCst);
}

pub fn run() {
    if !acquire_single_instance() {
        focus_existing_window();
        return;
    }
    let app = tauri::Builder::default()
        .plugin(tauri_plugin_updater::Builder::new().build())
        .manage(Mutex::new(HubRuntime::default()))
        .manage(Mutex::new(TrayState::default()))
        .invoke_handler(tauri::generate_handler![
            hub_state,
            get_config,
            save_config,
            set_overlay_allies,
            apply_preset,
            diagnostics,
            check_build,
            sync_offsets,
            launch_cs2,
            attach,
            detach,
            quit_app,
            hide_to_tray,
            open_path,
            check_update,
            install_update,
            capture_next_key,
            cancel_key_capture
        ])
        .setup(|app| {
            build_tray(app)?;
            Ok(())
        })
        .on_window_event(|window, event| {
            if let WindowEvent::CloseRequested { api, .. } = event {
                if QUITTING.load(Ordering::SeqCst) {
                    return;
                }
                api.prevent_close();
                if CLOSE_HINT_SHOWN.swap(true, Ordering::SeqCst) {
                    let _ = window.hide();
                } else {
                    let _ = window.emit("close-to-tray", ());
                }
            }
        })
        .build(tauri::generate_context!())
        .expect("erro ao iniciar ONZ Hub");
    app.run(|app_handle, event| {
        if let RunEvent::Exit = event {
            let state = app_handle.state::<Mutex<HubRuntime>>();
            let mut rt = state.lock().unwrap();
            stop_runtime(&mut rt);
        }
    });
}

#[cfg(test)]
mod tests {
    use super::*;
    use ed25519_dalek::Signer;
    use std::io::{Read, Write as IoWrite};
    use std::net::TcpListener;

    fn key_hex(signing: &ed25519_dalek::SigningKey) -> String {
        signing
            .verifying_key()
            .to_bytes()
            .iter()
            .map(|b| format!("{b:02x}"))
            .collect()
    }

    fn sign_manifest(signing: &ed25519_dalek::SigningKey, payload: &[u8]) -> Vec<u8> {
        let sig = signing.sign(payload);
        let env = serde_json::json!({
            "payload_b64": B64.encode(payload),
            "signature": B64.encode(sig.to_bytes()),
        });
        serde_json::to_vec(&env).unwrap()
    }

    #[test]
    fn manifest_verifies_with_matching_key_and_rejects_tamper() {
        let signing = ed25519_dalek::SigningKey::from_bytes(&[7u8; 32]);
        let payload = br#"{"schema":1,"build":27459479,"files":{"builds/27459479/build.json":"abc"}}"#;
        let signed = sign_manifest(&signing, payload);
        let manifest = verify_signed_manifest_with_key(&signed, &key_hex(&signing)).expect("assinatura válida");
        assert_eq!(manifest.build, TARGET_BUILD);
        assert_eq!(manifest.files.len(), 1);

        let other = ed25519_dalek::SigningKey::from_bytes(&[8u8; 32]);
        assert!(verify_signed_manifest_with_key(&signed, &key_hex(&other)).is_err());

        let mut tampered = payload.to_vec();
        tampered[20] ^= b'0';
        let signed_tampered = sign_manifest(&signing, &tampered);
        assert!(verify_signed_manifest_with_key(&signed_tampered, &key_hex(&signing)).is_err());
    }

    #[test]
    fn signed_feed_downloads_and_writes_verified_offsets() {
        let signing = ed25519_dalek::SigningKey::from_bytes(&[9u8; 32]);
        let build_json = br#"{"schema":1,"build":27459479}"#;
        let offsets_json = br#"{"schema":1,"build":27459479,"globals":{},"fields":{}}"#;
        let files = serde_json::json!({
            "builds/27459479/build.json": sha256_hex(build_json),
            "builds/27459479/offsets.json": sha256_hex(offsets_json),
        });
        let payload = serde_json::to_vec(&serde_json::json!({
            "schema": 1,
            "build": TARGET_BUILD,
            "files": files,
        }))
        .unwrap();
        let manifest = sign_manifest(&signing, &payload);

        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let addr = listener.local_addr().unwrap();
        let server = std::thread::spawn(move || {
            for _ in 0..3 {
                let (mut stream, _) = listener.accept().unwrap();
                let mut req = [0u8; 2048];
                let n = stream.read(&mut req).unwrap_or(0);
                let first = String::from_utf8_lossy(&req[..n]);
                let path = first.split_whitespace().nth(1).unwrap_or("/").to_string();
                let body: Vec<u8> = match path.as_str() {
                    "/feed/offsets-manifest.json" => manifest.clone(),
                    "/feed/builds/27459479/build.json" => build_json.to_vec(),
                    "/feed/builds/27459479/offsets.json" => offsets_json.to_vec(),
                    _ => Vec::new(),
                };
                let head = format!(
                    "HTTP/1.1 200 OK\r\nContent-Length: {}\r\nConnection: close\r\n\r\n",
                    body.len()
                );
                let _ = stream.write_all(head.as_bytes());
                let _ = stream.write_all(&body);
            }
        });

        let root = std::env::temp_dir().join(format!("onz-feed-test-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("offsets")).unwrap();
        let layout = Layout {
            root: root.clone(),
            core: root.join("bin").join("onz-core.exe"),
            panel: root.join("bin").join("onz-panel.exe"),
            offsets: root.join("offsets"),
            config: root.join("config").join("default.json"),
        };
        let url = format!("http://{addr}/feed/offsets-manifest.json");
        let res = sync_offsets_blocking(layout.clone(), Some(url), &key_hex(&signing));
        assert!(res.ok, "sync falhou: {}", res.message);
        assert!(res.updated);
        assert_eq!(res.files.len(), 2);
        assert_eq!(fs::read(root.join("offsets/builds/27459479/build.json")).unwrap(), build_json);
        assert_eq!(fs::read(root.join("offsets/builds/27459479/offsets.json")).unwrap(), offsets_json);
        server.join().unwrap();
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn verifies_manifest_signed_by_external_key() {
        // Teste opcional: aponta para um manifesto assinado com a chave privada
        // real (fora do repo) para provar que a pubkey embutida confere.
        let Ok(path) = std::env::var("ONZ_TEST_SIGNED_MANIFEST") else {
            return;
        };
        let bytes = fs::read(path).expect("ler manifesto");
        let manifest = verify_signed_manifest_with_key(&bytes, OFFSETS_PUBKEY_HEX)
            .expect("manifesto assinado pela chave privada real");
        assert_eq!(manifest.build, TARGET_BUILD);
        assert!(manifest.files.contains_key("builds/27459479/build.json"));
    }

    #[test]
    fn safe_paths_reject_traversal() {
        assert!(safe_rel_path("builds/27459479/build.json").is_ok());
        assert!(safe_rel_path("../evil.json").is_err());
        assert!(safe_rel_path("C:/evil.json").is_err());
    }

    #[test]
    fn detects_target_build_in_repo() {
        let layout = detect_layout();
        let info = read_build_info(&layout.root).expect("build info");
        assert_eq!(info.build, TARGET_BUILD);
    }

    #[test]
    fn config_validation_accepts_default_and_rejects_bad_values() {
        let layout = detect_layout();
        let text = fs::read_to_string(layout.root.join("config").join("default.json")).unwrap();
        let mut cfg: serde_json::Value = serde_json::from_str(&text).unwrap();
        validate_config(&cfg).expect("default.json v5 válido");
        assert_eq!(cfg["version"], 5);

        cfg["aim"]["fov_deg"] = serde_json::json!(200.0);
        assert!(validate_config(&cfg).unwrap_err().contains("aim.fov_deg"));
        cfg["aim"]["fov_deg"] = serde_json::json!(8.0);
        cfg["scope"]["mode"] = serde_json::json!("hacked");
        assert!(validate_config(&cfg).unwrap_err().contains("scope.mode"));
        cfg["scope"]["mode"] = serde_json::json!("auto");
        cfg["triggerbot"]["min_hitchance"] = serde_json::json!(1.5);
        assert!(validate_config(&cfg).unwrap_err().contains("triggerbot.min_hitchance"));
        cfg["triggerbot"]["min_hitchance"] = serde_json::json!(0.7);
        cfg["aim"]["visible_only"] = serde_json::json!("sim");
        assert!(validate_config(&cfg).unwrap_err().contains("aim.visible_only"));
        cfg["aim"]["visible_only"] = serde_json::json!(true);
        cfg["aim"]["visibility_grace_ms"] = serde_json::json!(5000.0);
        assert!(validate_config(&cfg).unwrap_err().contains("aim.visibility_grace_ms"));
        cfg["aim"]["visibility_grace_ms"] = serde_json::json!(100.0);
        cfg["humanizer"]["override_residual_deg"] = serde_json::json!(20.0);
        assert!(validate_config(&cfg).unwrap_err().contains("humanizer.override_residual_deg"));
        cfg["humanizer"]["override_residual_deg"] = serde_json::json!(0.25);
        assert!(validate_config(&cfg).unwrap_err().contains("humanizer.override_residual_deg"));
        cfg["humanizer"]["override_residual_deg"] = serde_json::json!(2.5);
        cfg["scope"]["manual_override_ms"] = serde_json::json!(1.0);
        assert!(validate_config(&cfg).unwrap_err().contains("scope.manual_override_ms"));
        cfg["scope"]["manual_override_ms"] = serde_json::json!(1500.0);
        cfg["keys"]["aim"] = serde_json::json!("lbutton");
        assert!(validate_config(&cfg).unwrap_err().contains("keys.aim"));
        cfg["keys"]["aim_mode"] = serde_json::json!("always");
        cfg["keys"]["aim"] = serde_json::json!("always");
        validate_config(&cfg).expect("always/always válido");
        cfg["keys"]["aim_mode"] = serde_json::json!("hold");
        cfg["keys"]["aim"] = serde_json::json!("xbutton2");
        validate_config(&cfg).expect("xbutton2/hold válido");
        cfg["keys"]["aim"] = serde_json::json!("left_arrow");
        cfg["keys"]["panic"] = serde_json::json!("up_arrow");
        validate_config(&cfg).expect("setas com underscore válidas");
        cfg["keys"]["aim"] = serde_json::json!("xbutton2");
        cfg["keys"]["panic"] = serde_json::json!("end");
        cfg["keys"]["aim"] = serde_json::json!("always");
        assert!(validate_config(&cfg).unwrap_err().contains("keys.aim"));
        cfg["keys"]["aim"] = serde_json::json!("xbutton2");
        cfg["keys"]["panic"] = serde_json::json!("always");
        assert!(validate_config(&cfg).unwrap_err().contains("keys.panic"));
        cfg["keys"]["panic"] = serde_json::json!("end");
        cfg["version"] = serde_json::json!(3);
        assert!(validate_config(&cfg).unwrap_err().contains("version"));

        // Regressao S2.1.1: validacao espelhada dos novos campos.
        let mut bad: serde_json::Value = serde_json::from_str(&text).unwrap();
        bad["aim"]["hysteresis"] = serde_json::json!(9.0);
        assert!(validate_config(&bad).unwrap_err().contains("aim.hysteresis"));
        let mut bad: serde_json::Value = serde_json::from_str(&text).unwrap();
        bad["mouse"]["calibrated"] = serde_json::json!(true);
        bad["mouse"]["counts_per_degree_x"] = serde_json::json!(0.0);
        bad["mouse"]["counts_per_degree_y"] = serde_json::json!(0.0);
        assert!(validate_config(&bad).unwrap_err().contains("mouse.counts_per_degree"));
        let mut bad: serde_json::Value = serde_json::from_str(&text).unwrap();
        bad["mouse"]["calibrated"] = serde_json::json!(true);
        bad["mouse"]["counts_per_degree_x"] = serde_json::json!(-100001.0);
        bad["mouse"]["counts_per_degree_y"] = serde_json::json!(36.0);
        assert!(validate_config(&bad).unwrap_err().contains("mouse.counts_per_degree_x"));
        let mut signed: serde_json::Value = serde_json::from_str(&text).unwrap();
        signed["mouse"]["calibrated"] = serde_json::json!(true);
        signed["mouse"]["counts_per_degree_x"] = serde_json::json!(-36.363624572753906);
        signed["mouse"]["counts_per_degree_y"] = serde_json::json!(36.3636360168457);
        validate_config(&signed).expect("cpd assinado calibrado válido");
        let mut one_sided: serde_json::Value = serde_json::from_str(&text).unwrap();
        one_sided["mouse"]["calibrated"] = serde_json::json!(true);
        one_sided["mouse"]["counts_per_degree_x"] = serde_json::json!(-36.0);
        one_sided["mouse"]["counts_per_degree_y"] = serde_json::json!(0.0);
        assert!(validate_config(&one_sided).unwrap_err().contains("mouse.counts_per_degree"));
        let mut bad: serde_json::Value = serde_json::from_str(&text).unwrap();
        bad["humanizer"]["base"]["reaction_min_ms"] = serde_json::json!(500.0);
        bad["humanizer"]["base"]["reaction_max_ms"] = serde_json::json!(100.0);
        assert!(validate_config(&bad).unwrap_err().contains("reaction_min_ms"));
        let mut bad: serde_json::Value = serde_json::from_str(&text).unwrap();
        bad["humanizer"]["weapons"]["awp"]["ease"] = serde_json::json!(0.0);
        assert!(validate_config(&bad).unwrap_err().contains("weapons.awp.ease"));
        let mut bad: serde_json::Value = serde_json::from_str(&text).unwrap();
        bad["stats"]["dir"] = serde_json::json!("");
        assert!(validate_config(&bad).unwrap_err().contains("stats.dir"));
    }

    #[test]
    fn presets_validate_and_migrate_old_local_config() {
        let layout = detect_layout();
        let presets = read_presets(&layout.root);
        let names: Vec<&str> = presets.iter().map(|p| p.name.as_str()).collect();
        assert_eq!(names, vec!["casual", "pro", "streamer", "rage"]);
        for p in &presets {
            validate_config(&p.config).unwrap_or_else(|e| panic!("preset {} inválido: {e}", p.name));
            assert_eq!(p.config["version"], 5);
        }
        assert!(!presets[0].config["triggerbot"]["enabled"].as_bool().unwrap());
        assert!(presets[3].config["triggerbot"]["enabled"].as_bool().unwrap());
        assert_eq!(presets[3].config["keys"]["aim"], "always");
        assert!(load_preset_file(&layout.root, "../evil").is_err());
        assert!(load_preset_file(&layout.root, "inexistente").is_err());

        // local.json v3 antigo: merge com defaults v5 preenche keys/visible_only/etc.
        let default_text = fs::read_to_string(layout.root.join("config").join("default.json")).unwrap();
        let default_config: serde_json::Value = serde_json::from_str(&default_text).unwrap();
        let old_local = serde_json::json!({
            "version": 3,
            "aim": { "enabled": true, "fov_deg": 6.5 },
            "triggerbot": { "enabled": true }
        });
        let mut merged = migrate_merged_config(merge_json(&default_config, &old_local), 3);
        merged["version"] = default_config["version"].clone();
        validate_config(&merged).expect("migração v3->v5 válida");
        assert_eq!(merged["aim"]["fov_deg"], 6.5);
        assert_eq!(merged["aim"]["visible_only"], true);
        assert_eq!(merged["keys"]["aim"], "xbutton2");
        assert_eq!(merged["triggerbot"]["enabled"], true);
        assert_eq!(merged["triggerbot"]["defer_when_user_firing"], true);
        assert_eq!(merged["humanizer"]["override_residual_deg"], 2.5);

        // local.json v4 (override 0.25 por tick) migra para 2.5 acumulado;
        // valor antigo mais alto (3.0) e preservado.
        let old_v4 = serde_json::json!({
            "version": 4,
            "humanizer": { "override_residual_deg": 0.25 }
        });
        let mut m4 = migrate_merged_config(merge_json(&default_config, &old_v4), 4);
        m4["version"] = default_config["version"].clone();
        validate_config(&m4).expect("migração v4->v5 válida");
        assert_eq!(m4["humanizer"]["override_residual_deg"], 2.5);
        let old_v4_hi = serde_json::json!({
            "version": 4,
            "humanizer": { "override_residual_deg": 3.0 }
        });
        let m4_hi = migrate_merged_config(merge_json(&default_config, &old_v4_hi), 4);
        assert_eq!(m4_hi["humanizer"]["override_residual_deg"], 3.0);
    }

    #[test]
    fn local_config_write_is_atomic_and_keeps_backup() {
        let nanos = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0);
        let root = std::env::temp_dir().join(format!("onz-hub-cfg-test-{}-{nanos}", std::process::id()));
        fs::create_dir_all(root.join("config")).unwrap();
        let layout = detect_layout();
        let text = fs::read_to_string(layout.root.join("config").join("default.json")).unwrap();
        let mut cfg: serde_json::Value = serde_json::from_str(&text).unwrap();
        cfg["aim"]["fov_deg"] = serde_json::json!(5.5);
        let (path, backup) = write_local_config(&root, &cfg).unwrap();
        assert!(path.ends_with("local.json"));
        assert!(backup.is_empty());
        assert!(root.join("config").join("local.json").is_file());
        cfg["aim"]["fov_deg"] = serde_json::json!(6.5);
        let (_, backup2) = write_local_config(&root, &cfg).unwrap();
        assert!(backup2.contains("local.json.bak"));
        let saved: serde_json::Value =
            serde_json::from_str(&fs::read_to_string(root.join("config").join("local.json")).unwrap()).unwrap();
        assert_eq!(saved["aim"]["fov_deg"], 6.5);
        let bak: serde_json::Value =
            serde_json::from_str(&fs::read_to_string(root.join("config").join("local.json.bak")).unwrap()).unwrap();
        assert_eq!(bak["aim"]["fov_deg"], 5.5);
        cfg["aim"]["fov_deg"] = serde_json::json!(-1.0);
        assert!(write_local_config(&root, &cfg).is_err());
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn overlay_allies_write_preserves_other_prefs() {
        let nanos = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0);
        let root = std::env::temp_dir().join(format!("onz-hub-overlay-test-{}-{nanos}", std::process::id()));
        fs::create_dir_all(root.join("config")).unwrap();
        let prefs = root.join("config").join("overlay.json");
        fs::write(&prefs, r#"{"show_allies": false, "show_fov": false, "stream_proof": false}"#).unwrap();
        let (path, backup) = write_overlay_allies(&root, true).unwrap();
        assert!(path.ends_with("overlay.json"));
        assert!(backup.contains("overlay.json.bak"));
        assert!(overlay_show_allies(&root));
        let saved: serde_json::Value = serde_json::from_str(&fs::read_to_string(&prefs).unwrap()).unwrap();
        assert_eq!(saved["show_allies"], true);
        assert_eq!(saved["show_fov"], false);
        assert_eq!(saved["stream_proof"], false);
        write_overlay_allies(&root, false).unwrap();
        assert!(!overlay_show_allies(&root));
        let _ = fs::remove_dir_all(&root);
    }
}
