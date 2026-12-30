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
use std::sync::Mutex;
use std::time::{Duration, SystemTime, UNIX_EPOCH};
use tauri::menu::{Menu, MenuItem, PredefinedMenuItem};
use tauri::tray::{MouseButton, MouseButtonState, TrayIconBuilder, TrayIconEvent};
use tauri::{AppHandle, Manager, RunEvent, State, WindowEvent};
use tauri_plugin_updater::UpdaterExt;
use windows_sys::Win32::Foundation::{CloseHandle, HANDLE, INVALID_HANDLE_VALUE};
use windows_sys::Win32::System::Diagnostics::ToolHelp::{
    CreateToolhelp32Snapshot, Process32FirstW, Process32NextW, PROCESSENTRY32W, TH32CS_SNAPPROCESS,
};
use windows_sys::Win32::System::Threading::{CreateEventW, SetEvent};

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
    log_dir: String,
    target_build: u32,
    updater_configured: bool,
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
    last_action: String,
    last_log: String,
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

fn read_config_summary(path: &Path) -> Option<ConfigSummary> {
    let text = fs::read_to_string(path).ok()?;
    let j: serde_json::Value = serde_json::from_str(&text).ok()?;
    let aim = j.get("aim");
    let rcs = j.get("rcs");
    let scope = j.get("scope");
    let trigger = j.get("triggerbot");
    let mouse = j.get("mouse");
    Some(ConfigSummary {
        version: j.get("version").and_then(|v| v.as_i64()).unwrap_or(1),
        aim_enabled: aim.and_then(|a| a.get("enabled")).and_then(|v| v.as_bool()).unwrap_or(true),
        fov_deg: aim.and_then(|a| a.get("fov_deg")).and_then(|v| v.as_f64()).unwrap_or(8.0),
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
        path: path.to_string_lossy().to_string(),
    })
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
fn hub_state(state: State<'_, Mutex<HubRuntime>>) -> HubState {
    let layout = detect_layout();
    let cs2_pids = find_processes("cs2.exe");
    let mut rt = state.lock().unwrap();
    rt.reap();
    let core_pid = rt.core.as_ref().map(|c| c.id());
    let panel_pid = rt.panel.as_ref().map(|c| c.id());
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
        core_running: rt.core_running(),
        core_pid,
        panel_running: rt.panel_running(),
        panel_pid,
        config: read_config_summary(&layout.config),
        log_dir: log_dir().to_string_lossy().to_string(),
        target_build: TARGET_BUILD,
        updater_configured: true,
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

fn build_log_files(name: &str) -> Result<(File, File), String> {
    let dir = log_dir();
    let out = OpenOptions::new()
        .create(true)
        .append(true)
        .open(dir.join(format!("{name}.out.log")))
        .map_err(|e| format!("log {name}.out.log: {e}"))?;
    let err = OpenOptions::new()
        .create(true)
        .append(true)
        .open(dir.join(format!("{name}.err.log")))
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
}

fn attach_runtime(rt: &mut HubRuntime) -> ActionResult {
    rt.reap();
    if rt.core_running() {
        return ActionResult { ok: true, message: "ONZ já está anexado".into(), log: String::new() };
    }
    let layout = detect_layout();
    if !layout.core.is_file() {
        return ActionResult { ok: false, message: format!("onz-core.exe não encontrado em {}", layout.core.display()), log: String::new() };
    }
    if find_processes("cs2.exe").is_empty() {
        return ActionResult { ok: false, message: "Abra o CS2 e entre em um mapa antes de anexar".into(), log: String::new() };
    }
    let (event_name, event) = match make_stop_event() {
        Ok(v) => v,
        Err(e) => return ActionResult { ok: false, message: e, log: String::new() },
    };
    let (core_out, core_err) = match build_log_files("core") {
        Ok(f) => f,
        Err(e) => return ActionResult { ok: false, message: e, log: String::new() },
    };
    let mut cmd = Command::new(&layout.core);
    cmd.args(["--run", "--stop-event", &event_name])
        .current_dir(&layout.root)
        .stdin(Stdio::null())
        .stdout(Stdio::from(core_out))
        .stderr(Stdio::from(core_err))
        .creation_flags(CREATE_NO_WINDOW);
    let core_child = match cmd.spawn() {
        Ok(c) => c,
        Err(e) => return ActionResult { ok: false, message: format!("falha ao iniciar onz-core: {e}"), log: String::new() },
    };
    rt.core = Some(core_child);
    rt.stop_event = Some(event);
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
    ActionResult {
        ok: true,
        message: format!("Anexado read-only (aim + assist) — {} — logs em {}", panel_note, log_dir().display()),
        log: String::new(),
    }
}

#[tauri::command]
fn attach(state: State<'_, Mutex<HubRuntime>>) -> ActionResult {
    let mut rt = state.lock().unwrap();
    attach_runtime(&mut rt)
}

#[tauri::command]
fn detach(state: State<'_, Mutex<HubRuntime>>) -> ActionResult {
    let mut rt = state.lock().unwrap();
    let was = rt.core_running() || rt.panel_running();
    stop_runtime(&mut rt);
    ActionResult {
        ok: true,
        message: if was { "Desanexado; botões soltos e processos encerrados".into() } else { "Nada estava anexado".into() },
        log: String::new(),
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

fn build_tray(app: &tauri::App) -> tauri::Result<()> {
    let show = MenuItem::with_id(app, "show", "Abrir ONZ Hub", true, None::<&str>)?;
    let attach_item = MenuItem::with_id(app, "attach", "Jogar agora (anexar)", true, None::<&str>)?;
    let detach_item = MenuItem::with_id(app, "detach", "Desanexar", true, None::<&str>)?;
    let quit_item = MenuItem::with_id(app, "quit", "Sair", true, None::<&str>)?;
    let sep = PredefinedMenuItem::separator(app)?;
    let menu = Menu::with_items(app, &[&show, &attach_item, &sep, &detach_item, &sep, &quit_item])?;
    let mut builder = TrayIconBuilder::new()
        .menu(&menu)
        .tooltip("ONZ / CS2")
        .show_menu_on_left_click(false)
        .on_menu_event(|app, event| match event.id.as_ref() {
            "show" => show_main(app),
            "attach" => {
                let state = app.state::<Mutex<HubRuntime>>();
                let mut rt = state.lock().unwrap();
                let res = attach_runtime(&mut rt);
                rt.last_action = res.message.clone();
                rt.last_log = res.log;
            }
            "detach" => {
                let state = app.state::<Mutex<HubRuntime>>();
                let mut rt = state.lock().unwrap();
                stop_runtime(&mut rt);
                rt.last_action = "Desanexado pelo tray".into();
            }
            "quit" => {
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

pub fn run() {
    let app = tauri::Builder::default()
        .plugin(tauri_plugin_updater::Builder::new().build())
        .manage(Mutex::new(HubRuntime::default()))
        .invoke_handler(tauri::generate_handler![
            hub_state,
            check_build,
            sync_offsets,
            launch_cs2,
            attach,
            detach,
            open_path,
            check_update,
            install_update
        ])
        .setup(|app| {
            build_tray(app)?;
            Ok(())
        })
        .on_window_event(|window, event| {
            if let WindowEvent::CloseRequested { api, .. } = event {
                api.prevent_close();
                let _ = window.hide();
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
}
