#include "core/aim/aim.hpp"
#include "core/common.hpp"
#include "core/config/config.hpp"
#include "core/entities/entities.hpp"
#include "core/human/human.hpp"
#include "core/ipc/ipc.hpp"
#include "core/mem/mem.hpp"
#include "core/proc/proc.hpp"
#include "core/session/session.hpp"
#include "core/stats/stats.hpp"
#include "core/target/target.hpp"
#include "panel/esp.hpp"
#include "panel/menu.hpp"
#include "panel/overlay.hpp"
#include "panel/panel_ipc.hpp"
#include "panel/panel_state.hpp"

#include <imgui/imgui.h>

#include <timeapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace onz;
using nlohmann::json;
using namespace onz::panel;

std::atomic<bool> g_stop{false};

BOOL WINAPI console_ctrl_handler(DWORD type) {
    switch (type) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            g_stop.store(true);
            return TRUE;
        default:
            return FALSE;
    }
}

struct PanelArgs {
    DWORD pid = 0;
    std::string offsets_dir;
    std::string config_path;
    std::string pipe = kIpcPipeDefault;
    int duration_seconds = 0;
    double fps = 60.0;
    std::optional<bool> show_allies;
    std::optional<bool> show_fov;
    std::optional<bool> show_box;
    std::optional<bool> show_skeleton;
    std::optional<bool> show_snaplines;
    std::optional<bool> show_target;
    bool capture_visible = false;
    bool help = false;
};

void print_usage() {
    log_line("ONZ / CS2 | onz-panel (overlay Dear ImGui + D3D11 + editor de config via IPC)");
    log_line("");
    log_line("Uso: onz-panel [opcoes]");
    log_line("");
    log_line("  --pid <pid>          alvo especifico (default: primeiro cs2.exe)");
    log_line("  --offsets-dir <d>    raiz offsets/ (default: sobe a partir do exe / ONZ_OFFSETS_DIR)");
    log_line("  --config <arquivo>   config alternativo (default: config/local.json ou config/default.json)");
    log_line("  --pipe <nome>        named pipe do core (default: \\\\.\\pipe\\onz-core)");
    log_line("  --duration <seg>     duracao da sessao; default: ate Ctrl+C / fechar");
    log_line("  --fps <n>            taxa do overlay (default: 60)");
    log_line("  --all                inicia mostrando aliados (ciano)");
    log_line("  --no-fov             inicia sem o circulo de FOV");
    log_line("  --no-box             inicia sem caixas/HP");
    log_line("  --no-skeleton        inicia sem ossos/esqueleto");
    log_line("  --no-snaplines       inicia sem linhas do centro inferior");
    log_line("  --no-target          inicia sem destaque do alvo");
    log_line("  --capture-visible    desliga WDA_EXCLUDEFROMCAPTURE (stream-proof OFF; para screenshot)");
    log_line("  --help               mostra esta ajuda");
    log_line("");
    log_line("Teclas: Insert ou Ctrl+M abre/fecha o menu (6 abas: AIM/VISUAL/WORLD/CONFIG/AC/INFO); F8 alterna stream-proof.");
    log_line("Leitura: PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION + ReadProcessMemory. O painel nao envia input.");
    log_line("Config: o core e dono do config (config/local.json), editado via pipe; presets e hotkeys valem em runtime.");
}

bool parse_args(int argc, wchar_t** argv, PanelArgs& args, std::string& err) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = narrow(argv[i]);
        if (arg == "--help" || arg == "-h") {
            args.help = true;
        } else if (arg == "--pid" && i + 1 < argc) {
            args.pid = static_cast<DWORD>(std::wcstoul(argv[++i], nullptr, 10));
        } else if (arg == "--offsets-dir" && i + 1 < argc) {
            args.offsets_dir = narrow(argv[++i]);
        } else if (arg == "--config" && i + 1 < argc) {
            args.config_path = narrow(argv[++i]);
        } else if (arg == "--pipe" && i + 1 < argc) {
            args.pipe = narrow(argv[++i]);
        } else if (arg == "--duration" && i + 1 < argc) {
            args.duration_seconds = std::atoi(narrow(argv[++i]).c_str());
        } else if (arg == "--fps" && i + 1 < argc) {
            args.fps = std::atof(narrow(argv[++i]).c_str());
        } else if (arg == "--all") {
            args.show_allies = std::optional<bool>(true);
        } else if (arg == "--no-fov") {
            args.show_fov = std::optional<bool>(false);
        } else if (arg == "--no-box") {
            args.show_box = std::optional<bool>(false);
        } else if (arg == "--no-skeleton") {
            args.show_skeleton = std::optional<bool>(false);
        } else if (arg == "--no-snaplines") {
            args.show_snaplines = std::optional<bool>(false);
        } else if (arg == "--no-target") {
            args.show_target = std::optional<bool>(false);
        } else if (arg == "--capture-visible") {
            args.capture_visible = true;
        } else {
            err = fmt("argumento desconhecido: %s", arg.c_str());
            return false;
        }
    }
    if (args.fps < 10.0) args.fps = 10.0;
    if (args.fps > 240.0) args.fps = 240.0;
    return true;
}

void enable_dpi_awareness() {
    using Fn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    const auto user32 = GetModuleHandleW(L"user32.dll");
    auto fn = user32 ? reinterpret_cast<Fn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")) : nullptr;
    if (fn) {
        fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    } else {
        SetProcessDPIAware();
    }
}

DWORD foreground_pid() {
    const HWND fg = GetForegroundWindow();
    if (!fg) return 0;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid;
}

struct WinSearch {
    DWORD pid = 0;
    HWND best = nullptr;
    long long best_area = 0;
};

HWND find_game_window(DWORD pid) {
    WinSearch ws;
    ws.pid = pid;
    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            auto* s = reinterpret_cast<WinSearch*>(lp);
            DWORD wpid = 0;
            GetWindowThreadProcessId(hwnd, &wpid);
            if (wpid != s->pid || !IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;
            RECT rc{};
            if (!GetClientRect(hwnd, &rc)) return TRUE;
            const long long area = static_cast<long long>(rc.right - rc.left) * (rc.bottom - rc.top);
            if (area > s->best_area) {
                s->best_area = area;
                s->best = hwnd;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ws));
    return ws.best;
}

struct ToggleKey {
    int vk = 0;
    bool prev = false;
    explicit ToggleKey(int v) : vk(v) {}
    bool tick() {
        const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
        const bool edge = down && !prev;
        prev = down;
        return edge;
    }
};

void refresh_last_session(PanelUi& ui) {
    if (ui.stats_dir.empty()) return;
    json ls;
    std::string err;
    if (load_json_file(std::filesystem::path(widen(ui.stats_dir)) / "last-session.json", ls, err) && ls.is_object()) {
        ui.last_session = std::move(ls);
        ui.have_last_session = true;
    }
}

int cmd_panel(const PanelArgs& args) {
    PanelUi ui;

    // ---- config local (fallback offline) e ultima sessao ----
    std::string err;
    const auto cfg_path = resolve_config_path(exe_dir(), std::filesystem::current_path(), args.config_path);
    const auto overlay_prefs_path = cfg_path.parent_path() / "overlay.json";
    ui.local_cfg_path = narrow(cfg_path.wstring());
    if (load_config(cfg_path, ui.local_cfg, err)) {
        ui.have_local_cfg = true;
        log_info(fmt("config ....... %s (fallback offline; fonte de verdade e o core quando conectado)",
                     ui.local_cfg_path.c_str()));
    } else {
        ui.local_cfg = make_default_config();
        ui.have_local_cfg = true;
        log_warn(fmt("config ....... usando defaults (%s)", err.c_str()));
    }
    ui.stats_dir = narrow(resolve_stats_dir(cfg_path, std::filesystem::current_path(), ui.local_cfg).wstring());
    refresh_last_session(ui);

    // ---- preferencias do overlay (config/overlay.json) + overrides de CLI ----
    std::string last_prefs_dump;
    std::filesystem::file_time_type last_prefs_mtime{};
    {
        json prefs;
        std::string perr;
        if (std::filesystem::exists(overlay_prefs_path)) {
            if (load_json_file(overlay_prefs_path, prefs, perr)) {
                overlay_prefs_from_json(prefs, ui);
                log_info(fmt("overlay ...... preferencias carregadas de %s (aliados=%s stream-proof=%s)",
                             narrow(overlay_prefs_path.wstring()).c_str(), ui.vis.show_allies ? "on" : "off",
                             ui.stream_proof ? "on" : "off"));
            } else {
                log_warn(fmt("overlay ...... preferencias ignoradas (%s)", perr.c_str()));
            }
            std::error_code mec;
            last_prefs_mtime = std::filesystem::last_write_time(overlay_prefs_path, mec);
            if (mec) last_prefs_mtime = {};
        }
        last_prefs_dump = overlay_prefs_to_json(ui).dump(2);
    }
    if (args.show_allies) ui.vis.show_allies = *args.show_allies;
    if (args.show_fov) ui.vis.show_fov = *args.show_fov;
    if (args.show_box) ui.vis.show_box = *args.show_box;
    if (args.show_skeleton) ui.vis.show_skeleton = *args.show_skeleton;
    if (args.show_snaplines) ui.vis.show_snaplines = *args.show_snaplines;
    if (args.show_target) ui.vis.show_target = *args.show_target;
    if (args.capture_visible) ui.stream_proof = false;

    // ---- overlay D3D11 + ImGui ----
    OverlayWindow overlay;
    if (!overlay.create(GetModuleHandleW(nullptr), ui.stream_proof, &err)) {
        log_error("ERRO: overlay: " + err);
        return 1;
    }
    apply_onz_theme();
    bool applied_stream_proof = ui.stream_proof;

    // ---- IPC (thread propria: poll de status + fila de requests) ----
    PanelIpc ipc;
    ipc.start(args.pipe);
    const std::wstring pipe_w = normalize_pipe_name(args.pipe);
    log_info(fmt("ipc .......... cliente em %s (core dono do config)", narrow(pipe_w).c_str()));

    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
    timeBeginPeriod(1);

    TargetSelector selector;
    std::unique_ptr<Attachment> att;
    std::unique_ptr<UsermodeReader> reader;
    std::unique_ptr<EntityReader> entities;
    WorldSnapshot world_cache;
    ULONGLONG last_world_scan = 0;
    bool have_world = false;
    bool world_offsets_ok = false;
    std::string attach_err;
    ULONGLONG last_attach_try = 0;
    ULONGLONG last_alive_check = 0;
    TargetConfig eff_tcfg = ui.local_cfg.aim.target;
    uint64_t eff_cfg_seq = 0;
    int sign_on = -1;
    ULONGLONG last_state_check = 0;
    int width = 0, height = 0;
    HWND game_hwnd = nullptr;
    ULONGLONG last_hwnd_check = 0;
    bool focus_pending = false;
    double fps = 0.0;
    int last_sign_on_drawn = -1;
    ULONGLONG last_prefs_check = 0;

    auto write_overlay_prefs = [&]() {
        const json j = overlay_prefs_to_json(ui);
        const std::string dump = j.dump(2);
        std::error_code ec;
        if (!overlay_prefs_path.parent_path().empty()) {
            std::filesystem::create_directories(overlay_prefs_path.parent_path(), ec);
        }
        std::ofstream out(overlay_prefs_path, std::ios::binary | std::ios::trunc);
        if (!out) {
            log_warn(fmt("overlay ...... falha ao gravar preferencias em %s",
                         narrow(overlay_prefs_path.wstring()).c_str()));
            return;
        }
        out << dump << "\n";
        out.close();
        last_prefs_dump = dump;
        std::error_code mec;
        last_prefs_mtime = std::filesystem::last_write_time(overlay_prefs_path, mec);
        if (mec) last_prefs_mtime = {};
    };

    auto set_menu_open = [&](bool open) {
        if (ui.menu_open == open) return;
        ui.menu_open = open;
        if (open) {
            overlay.set_interactive(true);
            ui.focus_next = true;
            focus_pending = true;
            log_info("painel ...... menu aberto (interativo; Insert ou Ctrl+M fecha e devolve o foco ao CS2)");
        } else {
            overlay.set_interactive(false);
            focus_pending = false;
            if (game_hwnd && IsWindow(game_hwnd)) SetForegroundWindow(game_hwnd);
            log_info("painel ...... menu fechado (click-through)");
        }
        ImGui::GetIO().MouseDrawCursor = open;
    };

    auto detach_game = [&](const char* reason) {
        if (att) log_warn(fmt("jogo ......... desanexado: %s", reason));
        entities.reset();
        reader.reset();
        att.reset();
        ui.attached = false;
        ui.game_pid = 0;
        ui.game_build = 0;
        ui.local_world = nullptr;
        world_cache = WorldSnapshot{};
        have_world = false;
        last_world_scan = 0;
        world_offsets_ok = false;
        sign_on = -1;
        ui.sign_on = -1;
        selector.reset();
        if (ui.menu_open) set_menu_open(false);
        overlay.show(false);
    };

    auto try_attach = [&]() {
        auto a = std::make_unique<Attachment>();
        std::string aerr;
        if (!attach_game(args.pid, args.offsets_dir, false, *a, aerr)) {
            if (aerr != attach_err) {
                attach_err = aerr;
                log_warn("jogo ......... aguardando CS2: " + aerr);
            }
            return false;
        }
        const auto& off = a->offsets;
        if (off.global_offset("dwViewAngles") == Offsets::kMissing ||
            off.global_offset("dwViewMatrix") == Offsets::kMissing ||
            off.global_offset("dwWindowWidth") == Offsets::kMissing ||
            off.global_offset("dwWindowHeight") == Offsets::kMissing) {
            attach_err = "globais de view/angulos ausentes no offsets.json";
            log_error("ERRO: " + attach_err);
            return false;
        }
        auto r = std::make_unique<UsermodeReader>(a->process.handle());
        auto e = std::make_unique<EntityReader>(*r, a->offsets, a->client.base);
        std::string eerr;
        if (!e->offsets_ok(&eerr)) {
            attach_err = "offsets de entidade incompletos: " + eerr;
            log_error("ERRO: " + attach_err);
            return false;
        }
        std::string werr;
        world_offsets_ok = e->world_offsets_ok(&werr);
        if (!world_offsets_ok) {
            log_warn("jogo ......... offsets WORLD ausentes/parciais: " + werr + " (overlay WORLD desativado)");
        }
        world_cache = WorldSnapshot{};
        have_world = false;
        last_world_scan = 0;
        ui.local_world = nullptr;
        att = std::move(a);
        reader = std::move(r);
        entities = std::move(e);
        attach_err.clear();
        ui.attached = true;
        ui.game_pid = att->process.pid();
        ui.game_build = att->meta.build;
        last_state_check = 0;
        log_info(fmt("jogo ......... cs2 pid %lu build %d (leitura read-only para o ESP/WORLD; Ctrl+C encerra)",
                     ui.game_pid, ui.game_build));
        return true;
    };

    const double wall_start = monotonic_ms();
    const double deadline =
        args.duration_seconds > 0 ? wall_start + static_cast<double>(args.duration_seconds) * 1000.0 : 0.0;
    const double period_ms = 1000.0 / args.fps;
    double next_frame = monotonic_ms();
    ToggleKey insert_key(VK_INSERT);
    ToggleKey menu_m_key('M');
    ToggleKey f8_key(VK_F8);

    log_info(fmt("overlay ...... onz-panel ativo (fps=%.0f, stream-proof=%s; Insert/Ctrl+M menu; F8 stream-proof; Ctrl+C encerra)",
                 args.fps, ui.stream_proof ? "on" : "OFF(--capture-visible)"));

    while (!g_stop.load()) {
        const double mono = monotonic_ms();
        if (deadline != 0.0 && mono >= deadline) break;

        // ---- estado do core (snapshot IPC) ----
        {
            const uint64_t sseq = ipc.status_seq();
            if (sseq != ui.status_seq) {
                ui.status_seq = sseq;
                ui.status = ipc.status_copy();
            }
            const bool now_connected = ipc.connected();
            if (now_connected != ui.connected) {
                ui.connected = now_connected;
                if (now_connected) {
                    ui.connected_since_ms = mono;
                    log_info("ipc .......... core online");
                } else {
                    log_info("ipc .......... core offline");
                    refresh_last_session(ui);
                    eff_tcfg = ui.local_cfg.aim.target;
                    // ao reconectar, permite recarregar o editor do core se nao havia edicao pendente
                    if (!ui.editor_dirty) ui.editor_loaded = false;
                }
            }
            ui.ipc_error = ipc.last_error();
            if (ui.connected && ui.status.is_object() && ui.status.contains("config") && ui.status["config"].is_object()) {
                if (eff_cfg_seq != ui.status_seq) {
                    Config scratch;
                    std::string cerr;
                    if (config_from_json(ui.status["config"], scratch, cerr)) {
                        eff_tcfg = scratch.aim.target;
                    }
                }
            } else if (!ui.connected && eff_cfg_seq != ui.status_seq) {
                eff_tcfg = ui.local_cfg.aim.target;
            }
            eff_cfg_seq = ui.status_seq;

            for (const auto& r : ipc.drain_results()) {
                if (r.tag == "config") {
                    ui.pending_tag.clear();
                    ui.pending_seq = 0;
                    if (r.ok) {
                        if (r.resp.contains("config") && r.resp["config"].is_object()) ui.editor_cfg = r.resp["config"];
                        ui.editor_dirty = false;
                        ui.editor_note = "config aplicada e salva em " + r.resp.value("saved", std::string("config/local.json"));
                        ui.editor_note_ok = true;
                        push_toast(ui, mono, true, "config aplicada no core (hot-swap em runtime)");
                    } else {
                        ui.editor_note = "falha ao aplicar: " + r.error;
                        ui.editor_note_ok = false;
                        push_toast(ui, mono, false, "falha ao aplicar config: " + r.error);
                    }
                } else if (r.tag == "panic") {
                    push_toast(ui, mono, r.ok, r.ok ? "panic ativado no core (botoes soltos)" : ("panic falhou: " + r.error));
                } else if (r.tag == "rearm") {
                    push_toast(ui, mono, r.ok, r.ok ? "panic desarmado no core" : ("rearm falhou: " + r.error));
                } else if (r.tag == "stop") {
                    push_toast(ui, mono, r.ok, r.ok ? "parada enviada ao core" : ("stop falhou: " + r.error));
                }
            }
        }

        // ---- anexo read-only ao CS2 (para o ESP) ----
        const ULONGLONG now = GetTickCount64();
        if (!att) {
            if (last_attach_try == 0 || now - last_attach_try >= 2000) {
                last_attach_try = now;
                (void)try_attach();
            }
            if (!att) {
                overlay.show(false);
                std::this_thread::sleep_for(std::chrono::milliseconds(60));
                continue;
            }
            last_attach_try = now;
        }
        if (now - last_alive_check >= 500) {
            last_alive_check = now;
            if (!check_process_alive(att->process)) {
                detach_game("cs2.exe encerrou");
                continue;
            }
        }
        if (now - last_hwnd_check >= 500 || !game_hwnd || !IsWindow(game_hwnd)) {
            last_hwnd_check = now;
            game_hwnd = find_game_window(att->process.pid());
        }

        // ---- teclas globais (overlay): Insert ou Ctrl+M menu / F8 stream-proof ----
        const bool insert_edge = insert_key.tick();
        const bool menu_m_edge = menu_m_key.tick();
        const bool ctrl_down = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        if ((insert_edge || (ctrl_down && menu_m_edge)) && !ImGui::GetIO().WantTextInput) {
            set_menu_open(!ui.menu_open);
        }
        if (f8_key.tick()) {
            ui.stream_proof = !ui.stream_proof;
            push_toast(ui, mono, true, ui.stream_proof ? "stream-proof ON (oculto em capturas)" : "stream-proof OFF (visivel em capturas)");
        }
        if (ui.stream_proof != applied_stream_proof) {
            applied_stream_proof = ui.stream_proof;
            overlay.set_exclude_from_capture(ui.stream_proof);
            log_info(fmt("overlay ...... stream-proof %s", ui.stream_proof ? "ON" : "OFF"));
        }

        // ---- bounds do overlay acompanham a area cliente do CS2 ----
        bool have_bounds = false;
        if (game_hwnd && IsWindow(game_hwnd) && !IsIconic(game_hwnd)) {
            RECT client_rc{};
            POINT origin{0, 0};
            GetClientRect(game_hwnd, &client_rc);
            ClientToScreen(game_hwnd, &origin);
            const int cw = client_rc.right - client_rc.left;
            const int ch = client_rc.bottom - client_rc.top;
            if (cw > 0 && ch > 0) {
                if (!overlay.set_bounds(origin.x, origin.y, cw, ch)) {
                    log_error("ERRO: falha ao dimensionar overlay");
                    break;
                }
                width = cw;
                height = ch;
                have_bounds = true;
            }
        }
        const bool game_fg = foreground_pid() == att->process.pid();
        ui.game_focused = game_fg;
        ui.fps = fps;
        if (!have_bounds || (!game_fg && !ui.menu_open)) {
            overlay.show(false);
            selector.reset();
            if (ui.menu_open && !have_bounds) set_menu_open(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            continue;
        }
        overlay.show(true);
        if (focus_pending && ui.menu_open) {
            overlay.request_focus();
            focus_pending = false;
        }

        // ---- leitura do jogo (read-only) ----
        if (now - last_state_check >= 250) {
            last_state_check = now;
            sign_on = read_sign_on_state(*reader, att->offsets, att->engine2.base);
            ui.sign_on = sign_on;
        }

        const double frame_t0 = monotonic_ms();
        ImGui::GetIO().MouseDrawCursor = ui.menu_open;
        if (!overlay.begin_frame()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        ImDrawList* bg = ImGui::GetBackgroundDrawList();

        // ---- HUD: linhas do core (comum a todos os estados) ----
        auto append_core_lines = [&](std::vector<std::pair<std::string, ImU32>>& hud) {
            if (ui.connected && ui.status.is_object()) {
                const json& st = ui.status;
                const json gates = st.contains("gates") && st["gates"].is_object() ? st["gates"] : json::object();
                json keys = json::object();
                if (st.contains("keys") && st["keys"].is_object()) keys = st["keys"];
                const bool panic_on = keys.value("panic_active", false);
                hud.push_back({fmt("core: online  pid %lu  fase %s  uptime %.0fs", st.value("pid", 0UL),
                                   st.value("phase", std::string("-")).c_str(), st.value("uptime_s", 0.0)),
                               hud_ok()});
                hud.push_back({fmt("gates: disco %s  runtime %s  rede_cliente %s  em partida %s",
                                   gates.value("disk", false) ? "OK" : "FALHA",
                                   gates.value("runtime", false) ? "OK" : "FALHA",
                                   gates.value("net_client_ok", false) ? "OK" : "FALHA",
                                   gates.value("in_match", false) ? "sim" : "nao"),
                               (gates.value("disk", false) && gates.value("runtime", false)) ? hud_normal() : hud_err()});
                hud.push_back({fmt("teclas: mira %s(%s) %s  triggerbot %s(%s) %s  panic %s%s",
                                   keys.value("aim", std::string("-")).c_str(),
                                   keys.value("aim_mode", std::string("-")).c_str(),
                                   keys.value("aim_open", false) ? "[aberta]" : "[fechada]",
                                   keys.value("triggerbot", std::string("-")).c_str(),
                                   keys.value("triggerbot_mode", std::string("-")).c_str(),
                                   keys.value("trigger_open", false) ? "[aberta]" : "[fechada]",
                                   keys.value("panic", std::string("-")).c_str(), panic_on ? "  [PANIC ATIVO]" : ""),
                               panic_on ? hud_err() : hud_dim()});
                if (st.contains("counters") && st["counters"].is_object()) {
                    const json& c = st["counters"];
                    const json safety = c.contains("safety") && c["safety"].is_object() ? c["safety"] : json::object();
                    const json rcs = c.contains("rcs") && c["rcs"].is_object() ? c["rcs"] : json::object();
                    const json scope = c.contains("scope") && c["scope"].is_object() ? c["scope"] : json::object();
                    const json trig = c.contains("triggerbot") && c["triggerbot"].is_object() ? c["triggerbot"]
                                                                                               : json::object();
                    hud.push_back({fmt("sessao: sends %llu  rcs %llu  scope %llu (manual %llu)  trigger %llu  panic %llu  "
                                       "override %llu  quedas %llu",
                                       c.value("sends", 0ULL), rcs.value("sends", 0ULL), scope.value("clicks", 0ULL),
                                       scope.value("manual_overrides", 0ULL), trig.value("fires", 0ULL),
                                       safety.value("panic_events", 0ULL), safety.value("override_pauses", 0ULL),
                                       safety.value("visibility_drops", 0ULL)),
                                   hud_normal()});
                }
            } else {
                hud.push_back({fmt("core: offline - aguardando onz-core (pipe %s)", args.pipe.c_str()), hud_err()});
                if (!ui.ipc_error.empty()) hud.push_back({fmt("pipe: %s", ui.ipc_error.c_str()), hud_dim()});
                if (ui.have_last_session && ui.last_session.is_object()) {
                    const json& s = ui.last_session;
                    const json c = s.contains("counters") && s["counters"].is_object() ? s["counters"] : json::object();
                    const json safety = c.contains("safety") && c["safety"].is_object() ? c["safety"] : json::object();
                    const json trig = c.contains("triggerbot") && c["triggerbot"].is_object() ? c["triggerbot"]
                                                                                               : json::object();
                    hud.push_back({fmt("ultima sessao: modo %s  %.1fs  build %d  sends %llu  trigger %llu  panic %llu",
                                       s.value("mode", std::string("-")).c_str(), s.value("duration_s", 0.0),
                                       s.value("build", 0), c.value("sends", 0ULL), trig.value("fires", 0ULL),
                                       safety.value("panic_events", 0ULL)),
                                   hud_dim()});
                    hud.push_back({fmt("fim: %s  (stats em %s)", s.value("ended_at", std::string("-")).c_str(),
                                       ui.stats_dir.c_str()),
                                   hud_dim()});
                }
            }
            hud.push_back({fmt("overlay: fps %.0f  menu %s (Insert/Ctrl+M)  stream-proof %s (F8)  anexo read-only  visibilidade "
                               "m_bSpottedByMask (aprox.)",
                               fps, ui.menu_open ? "aberto" : "fechado", ui.stream_proof ? "ON" : "OFF"),
                           hud_dim()});
        };

        if (sign_on >= 0 && sign_on < kSignOnStateFull) {
            if (ui.vis.show_hud) {
                std::vector<std::pair<std::string, ImU32>> hud;
                hud.push_back({"aguardando partida (signOnState=" + std::to_string(sign_on) + "; precisa >= 6)",
                               hud_normal()});
                hud.push_back({"entre em partida para desenhar o overlay visual", hud_dim()});
                append_core_lines(hud);
                draw_hud_box(bg, width, fmt("ONZ / CS2  |  painel  |  build %d", ui.game_build), hud);
            }
            last_sign_on_drawn = sign_on;
        } else {
            // ---- coleta de dados do jogo ----
            std::array<float, 16> matrix{};
            bool have_matrix = false;
            if (const auto m = reader->read<std::array<float, 16>>(att->client.base + att->offsets.global_offset("dwViewMatrix"))) {
                bool finite = true;
                for (float v : *m) {
                    if (!std::isfinite(v)) {
                        finite = false;
                        break;
                    }
                }
                if (finite) {
                    matrix = *m;
                    have_matrix = true;
                }
            }
            QAngle view_angles{};
            const bool have_angles = read_view_angles(*reader, att->offsets, att->client.base, view_angles);
            EntitySnapshot snap;
            const bool have_players = entities->scan_players(snap);
            if (world_offsets_ok && (last_world_scan == 0 || now - last_world_scan >= 250)) {
                last_world_scan = now;
                WorldSnapshot w;
                if (entities->scan_world(w, have_players ? &snap : nullptr)) {
                    world_cache = std::move(w);
                    have_world = true;
                    ui.local_world = world_to_json(world_cache);
                }
            }
            const PawnEntity* local = have_players ? snap.local() : nullptr;

            bool have_weapon = false;
            WeaponState ws{};
            std::string weapon_label = "-";
            WeaponClass wc = WeaponClass::Other;
            if (local) {
                ws = entities->read_weapon_state(local->pawn);
                have_weapon = ws.valid;
                if (ws.valid) {
                    wc = weapon_class_from_def_index(ws.def_index);
                    weapon_label = fmt("%s (%d)", def_label(ws.def_index, wc), ws.def_index);
                }
            }

            TargetView target_view;
            if (local && local->alive && have_matrix && have_angles && have_players) {
                target_view = selector.select(snap, *entities, view_angles, matrix, width, height, eff_tcfg, wc,
                                              monotonic_ms());
            } else {
                selector.reset();
            }

            EspFrame ef;
            ef.width = width;
            ef.height = height;
            ef.have_matrix = have_matrix;
            ef.matrix = matrix;
            ef.have_angles = have_angles;
            ef.view_angles = view_angles;
            ef.have_players = have_players;
            ef.snap = &snap;
            ef.entities = entities.get();
            ef.local = local;
            ef.have_weapon = have_weapon;
            ef.weapon = ws;
            ef.target = &target_view;
            ef.fov_deg = eff_tcfg.fov_deg;
            ef.weapon_label = weapon_label;
            ef.world = have_world ? &world_cache : nullptr;
            const bool drew = draw_esp(ef, ui.vis);

            if (ui.vis.show_hud) {
                std::vector<std::pair<std::string, ImU32>> hud;
                if (drew) {
                    int alive_n = 0, enemies_n = 0, vis_enemies = 0, allies_n = 0;
                    for (const auto& p : snap.players) {
                        if (!p.alive) continue;
                        ++alive_n;
                        if (p.is_local || !local) continue;
                        if (p.team == local->team) {
                            ++allies_n;
                        } else {
                            ++enemies_n;
                            if (p.spotted_by_local) ++vis_enemies;
                        }
                    }
                    hud.push_back({fmt("cs2 pid %lu  players %d  vivos %d  aliados %d  inimigos %d  visiveis %d/%d  foco %s",
                                       ui.game_pid, snap.players.size(), alive_n, allies_n, enemies_n, vis_enemies, enemies_n,
                                       game_fg ? "sim" : "nao"),
                                   hud_normal()});
                    if (local) {
                        const std::string armor_txt =
                            local->has_armor ? fmt(" armor=%d", local->armor) : std::string();
                        hud.push_back({fmt("local: %s hp=%d%s  arma=%s  scoped=%s  zoom=%d  shots=%d  recoil=%.2f  acc=%.4f",
                                           team_side_name(local->team), local->health, armor_txt.c_str(),
                                           weapon_label.c_str(), ws.is_scoped ? "sim" : "nao", ws.zoom_level,
                                           ws.shots_fired, ws.recoil_index_float, ws.accuracy_penalty),
                                       hud_normal()});
                    } else {
                        hud.push_back({"local: pawn local nao encontrado no snapshot", hud_dim()});
                    }
                    if (have_world) {
                        const auto& w = world_cache;
                        if (w.c4.present) {
                            std::string c4_txt = fmt("C4 [%s] %s", w.c4.site_label(), w.c4.state_name());
                            if (w.c4.ticking && w.c4.has_blow_time && w.have_curtime) {
                                c4_txt += fmt(" %.1fs", std::max(0.0f, w.c4.time_left(w.curtime)));
                            }
                            if (w.c4.being_defused && w.c4.has_defuse_countdown && w.have_curtime) {
                                c4_txt += fmt(" defuse %.1fs", std::max(0.0f, w.c4.defuse_left(w.curtime)));
                            }
                            hud.push_back({fmt("world: %s  granadas=%zu  armas=%zu", c4_txt.c_str(),
                                               w.grenades.size(), w.ground_weapons.size()),
                                           w.c4.detonating() ? hud_hot() : hud_ok()});
                        } else {
                            hud.push_back({fmt("world: sem C4 plantada  granadas=%zu  armas_no_chao=%zu  entidades=%d",
                                               w.grenades.size(), w.ground_weapons.size(), w.entities_scanned),
                                           hud_normal()});
                        }
                    }
                    if (target_view.valid) {
                        const auto& t = target_view.target;
                        hud.push_back({fmt("alvo: idx=%d %s [%s] hp=%d fov=%.2fdeg dist=%.1fm osso=%s%s %s%s",
                                           t.entity_index, t.name.c_str(), team_side_name(t.team), t.health, t.fov_deg,
                                           t.distance * 0.0254f, bone_name(t.bone), t.used_bone ? "" : "(fallback)",
                                           target_view.stuck ? "[histerese]" : "",
                                           target_view.grace ? "[graca]" : ""),
                                       hud_hot()});
                    } else {
                        hud.push_back({fmt("alvo: nenhum no FOV (%.1f deg, osso=%s, selecao=%s)", eff_tcfg.fov_deg,
                                           bone_name(eff_tcfg.bone), target_mode_name(eff_tcfg.mode)),
                                       hud_dim()});
                    }
                    append_core_lines(hud);
                    draw_hud_box(bg, width, fmt("ONZ / CS2  |  painel  |  build %d", ui.game_build), hud);
                } else {
                    hud.push_back({"leitura falhou/aguardando: view matrix, angulos ou entity list", hud_warn()});
                    hud.push_back({fmt("signOnState=%d  build %d", sign_on, ui.game_build), hud_dim()});
                    append_core_lines(hud);
                    draw_hud_box(bg, width, fmt("ONZ / CS2  |  painel  |  build %d", ui.game_build), hud);
                }
            }
            last_sign_on_drawn = sign_on;
        }
        (void)last_sign_on_drawn;

        // ---- menu (6 abas) ----
        if (ui.menu_open) {
            MenuContext mctx;
            mctx.now_ms = monotonic_ms();
            mctx.core_connected = ui.connected;
            mctx.game_attached = ui.attached;
            mctx.game_pid = ui.game_pid;
            mctx.game_build = ui.game_build;
            mctx.sign_on = sign_on;
            mctx.game_focused = game_fg;
            mctx.pipe_name = args.pipe;
            bool request_close = false;
            draw_menu(ui, ipc, mctx, &request_close);
            if (request_close) set_menu_open(false);
        }

        // ---- preferencias do overlay: recarrega mudancas externas (hub) e persiste as locais ----
        if (now - last_prefs_check >= 400) {
            last_prefs_check = now;
            std::error_code mec;
            const auto mt = std::filesystem::last_write_time(overlay_prefs_path, mec);
            if (!mec && mt != last_prefs_mtime) {
                last_prefs_mtime = mt;
                json ext;
                std::string eerr;
                if (load_json_file(overlay_prefs_path, ext, eerr)) {
                    PanelUi prefs_tmp;
                    prefs_tmp.vis = ui.vis;
                    prefs_tmp.stream_proof = ui.stream_proof;
                    overlay_prefs_from_json(ext, prefs_tmp);
                    const std::string ext_dump = overlay_prefs_to_json(prefs_tmp).dump(2);
                    if (ext_dump != last_prefs_dump) {
                        ui.vis = prefs_tmp.vis;
                        ui.stream_proof = prefs_tmp.stream_proof;
                        last_prefs_dump = ext_dump;
                        log_info(fmt("overlay ...... preferencias recarregadas (aliados=%s stream-proof=%s)",
                                     ui.vis.show_allies ? "on" : "off", ui.stream_proof ? "on" : "off"));
                    }
                }
            }
            if (overlay_prefs_to_json(ui).dump(2) != last_prefs_dump) write_overlay_prefs();
        }

        // ---- toast ----
        {
            const double tm = monotonic_ms();
            if (!ui.toast.text.empty() && tm < ui.toast.expire_ms) {
                ImDrawList* fg = ImGui::GetForegroundDrawList();
                const ImVec2 ts = ImGui::CalcTextSize(ui.toast.text.c_str());
                const float tx = (static_cast<float>(width) - ts.x) * 0.5f;
                const float ty = static_cast<float>(height) - 60.0f;
                const ImVec2 p0(tx - 12.0f, ty - 6.0f);
                const ImVec2 p1(tx + ts.x + 12.0f, ty + ts.y + 8.0f);
                fg->AddRectFilled(p0, p1, IM_COL32(12, 12, 16, 225), 6.0f);
                fg->AddRect(p0, p1, ui.toast.ok ? IM_COL32(96, 224, 128, 225) : IM_COL32(255, 86, 74, 235), 6.0f, 0, 1.5f);
                fg->AddText(ImVec2(tx, ty), ui.toast.ok ? IM_COL32(200, 245, 210, 255) : IM_COL32(255, 190, 180, 255),
                            ui.toast.text.c_str());
            }
        }

        overlay.end_frame();

        const double frame_t1 = monotonic_ms();
        const double dt = std::max(1.0, frame_t1 - frame_t0);
        const double inst = 1000.0 / dt;
        fps = fps <= 0.0 ? inst : fps * 0.9 + inst * 0.1;
        ui.fps = fps;

        next_frame += period_ms;
        const double after = monotonic_ms();
        if (next_frame > after) {
            const double remain = next_frame - after;
            if (remain > 0.05) {
                std::this_thread::sleep_for(std::chrono::microseconds(static_cast<long long>(remain * 1000.0)));
            }
            while (monotonic_ms() < next_frame) std::this_thread::yield();
        } else if (after - next_frame > period_ms * 4.0) {
            next_frame = after;
        } else {
            std::this_thread::yield();
        }
    }

    ipc.stop();
    timeEndPeriod(1);
    SetConsoleCtrlHandler(console_ctrl_handler, FALSE);
    overlay.destroy();
    log_info("painel ....... encerrado");
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    PanelArgs args;
    std::string err;
    if (!parse_args(argc, argv, args, err)) {
        log_error("ERRO: " + err);
        return 2;
    }
    if (args.help) {
        print_usage();
        return 0;
    }
    enable_dpi_awareness();
    return cmd_panel(args);
}
