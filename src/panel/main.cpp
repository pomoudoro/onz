#include "panel/overlay.hpp"

#include "core/aim/aim.hpp"
#include "core/common.hpp"
#include "core/config/config.hpp"
#include "core/entities/entities.hpp"
#include "core/human/human.hpp"
#include "core/mem/mem.hpp"
#include "core/proc/proc.hpp"
#include "core/session/session.hpp"
#include "core/target/target.hpp"

#include <timeapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace onz;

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
    int duration_seconds = 0;
    double fps = 60.0;
    bool show_allies = false;
    bool show_fov = true;
    bool show_box = true;
    bool show_skeleton = true;
    bool show_snaplines = true;
    bool show_target = true;
    bool capture_visible = false;
    bool help = false;
};

void print_usage() {
    log_line("ONZ / CS2 — onz-panel (overlay ESP read-only, bootstrap S2.1)");
    log_line("");
    log_line("Uso: onz-panel [opcoes]");
    log_line("");
    log_line("  --pid <pid>          alvo especifico (default: primeiro cs2.exe)");
    log_line("  --offsets-dir <d>    raiz offsets/ (default: sobe a partir do exe / ONZ_OFFSETS_DIR)");
    log_line("  --config <arquivo>   config alternativo (default: config/default.json)");
    log_line("  --duration <seg>     duracao da sessao; default: ate Ctrl+C / fechar");
    log_line("  --fps <n>            taxa do overlay (default: 60)");
    log_line("  --all                mostra aliados tambem (ciano)");
    log_line("  --no-fov             esconde o circulo de FOV");
    log_line("  --no-box             esconde caixas/HP");
    log_line("  --no-skeleton        esconde ossos/linhas do esqueleto");
    log_line("  --no-snaplines       esconde as linhas do centro inferior");
    log_line("  --no-target          nao destaca o alvo selecionado");
    log_line("  --capture-visible    desliga WDA_EXCLUDEFROMCAPTURE (para screenshot de validacao)");
    log_line("  --help               mostra esta ajuda");
    log_line("");
    log_line("Leitura: PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION + ReadProcessMemory. Sem escrita/input.");
    log_line("Visibilidade: m_bSpottedByMask (aprox., S2); raycast real de oclusao fica no S3.");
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
        } else if (arg == "--duration" && i + 1 < argc) {
            args.duration_seconds = std::atoi(narrow(argv[++i]).c_str());
        } else if (arg == "--fps" && i + 1 < argc) {
            args.fps = std::atof(narrow(argv[++i]).c_str());
        } else if (arg == "--all") {
            args.show_allies = true;
        } else if (arg == "--no-fov") {
            args.show_fov = false;
        } else if (arg == "--no-box") {
            args.show_box = false;
        } else if (arg == "--no-skeleton") {
            args.show_skeleton = false;
        } else if (arg == "--no-snaplines") {
            args.show_snaplines = false;
        } else if (arg == "--no-target") {
            args.show_target = false;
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

const char* def_label(int def, WeaponClass wc) {
    switch (def) {
        case 1: return "Deagle";
        case 2: return "Dual Berettas";
        case 4: return "Glock-18";
        case 7: return "AK-47";
        case 9: return "AWP";
        case 16: return "M4A4";
        case 40: return "SSG 08";
        case 60: return "M4A1-S";
        case 61: return "USP-S";
        case 59:
        case 42:
        case 41: return "Knife";
        default: return weapon_class_name(wc);
    }
}

Gdiplus::Color rgba(int r, int g, int b, int a) {
    return Gdiplus::Color(static_cast<BYTE>(a), static_cast<BYTE>(r), static_cast<BYTE>(g), static_cast<BYTE>(b));
}

float draw_text(Gdiplus::Graphics& g, const std::string& text, float x, float y, float px, const Gdiplus::Color& color,
                bool bold = false) {
    const std::wstring w = widen(text);
    Gdiplus::Font font(L"Consolas", px, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush shadow(rgba(0, 0, 0, 190));
    Gdiplus::SolidBrush brush(color);
    g.DrawString(w.c_str(), -1, &font, Gdiplus::PointF(x + 1.0f, y + 1.0f), &shadow);
    g.DrawString(w.c_str(), -1, &font, Gdiplus::PointF(x, y), &brush);
    return static_cast<float>(w.size()) * px * 0.56f;
}

struct RenderedPlayer {
    const PawnEntity* pawn = nullptr;
    bool ally = false;
    bool visible = false;
    bool is_target = false;
    std::optional<Skeleton> skeleton;
    std::array<Vec2, skel::kCount> screen{};
    std::array<bool, skel::kCount> proj{};
    bool has_box = false;
    float min_x = 0, min_y = 0, max_x = 0, max_y = 0;
    float dist_m = 0;
};

float fov_radius_px(const Vec3& eye, const QAngle& angles, float fov_deg, const std::array<float, 16>& matrix, int width,
                    int height) {
    const Vec3 fwd = forward_from_angles(angles);
    Vec3 up{0.0f, 0.0f, 1.0f};
    Vec3 right = normalized(Vec3{fwd.y * up.z - fwd.z * up.y, fwd.z * up.x - fwd.x * up.z, fwd.x * up.y - fwd.y * up.x});
    const float rad = deg2rad(std::max(0.5f, fov_deg));
    const Vec3 dir = fwd * std::cos(rad) + right * std::sin(rad);
    Vec2 sp{};
    if (!world_to_screen(matrix, width, height, eye + dir * 1000.0f, sp)) return 0.0f;
    const float cx = static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(height) * 0.5f;
    return std::hypot(sp.x - cx, sp.y - cy);
}

void draw_panel_hud(Gdiplus::Graphics& g, int width, int /*height*/, const std::string& heading,
                    const std::vector<std::string>& lines, const std::vector<Gdiplus::Color>& colors) {
    const float line_h = 17.0f;
    size_t max_len = heading.size();
    for (const auto& s : lines) max_len = std::max(max_len, s.size());
    const float box_w = std::min(static_cast<float>(width) - 24.0f, 24.0f + static_cast<float>(max_len) * 7.5f);
    const float box_h = 14.0f + line_h * static_cast<float>(lines.size() + 1);
    Gdiplus::SolidBrush bg(rgba(8, 8, 12, 175));
    Gdiplus::Pen edge(rgba(255, 75, 46, 190), 1.0f);
    g.FillRectangle(&bg, 12.0f, 12.0f, box_w, box_h);
    g.DrawRectangle(&edge, 12.0f, 12.0f, box_w, box_h);
    draw_text(g, heading, 22.0f, 19.0f, 13.0f, rgba(255, 120, 96, 255), true);
    float y = 19.0f + line_h;
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto c = i < colors.size() ? colors[i] : Gdiplus::Color(230, 235, 240, 244);
        draw_text(g, lines[i], 22.0f, y, 12.0f, c);
        y += line_h;
    }
}

int cmd_panel(const PanelArgs& args) {
    Attachment a;
    std::string err;
    if (!attach_game(args.pid, args.offsets_dir, false, a, err)) {
        log_error("ERRO: " + err);
        return 1;
    }

    Config cfg = make_default_config();
    const auto cfg_path = resolve_config_path(exe_dir(), std::filesystem::current_path(), args.config_path);
    if (load_config(cfg_path, cfg, err)) {
        log_info(fmt("config ....... %s (fov=%.1fdeg osso=%s alvo=%s aliados=%s)",
                     narrow(cfg_path.wstring()).c_str(), cfg.aim.target.fov_deg, bone_name(cfg.aim.target.bone),
                     target_mode_name(cfg.aim.target.mode),
                     cfg.aim.target.ignore_teammates ? "ignorados" : "incluidos"));
    } else {
        log_warn(fmt("config ....... usando defaults (%s)", err.c_str()));
    }

    UsermodeReader reader(a.process.handle());
    const uintptr_t client = a.client.base;
    const uintptr_t engine2 = a.engine2.base;
    const auto& off = a.offsets;
    if (off.global_offset("dwViewAngles") == Offsets::kMissing ||
        off.global_offset("dwViewMatrix") == Offsets::kMissing ||
        off.global_offset("dwWindowWidth") == Offsets::kMissing ||
        off.global_offset("dwWindowHeight") == Offsets::kMissing) {
        log_error("ERRO: globais de view/angulos ausentes no offsets.json");
        return 1;
    }
    EntityReader entities(reader, off, client);
    std::string eerr;
    if (!entities.offsets_ok(&eerr)) {
        log_error("ERRO: offsets de entidade incompletos: " + eerr);
        return 1;
    }

    OverlayWindow overlay;
    if (!overlay.create(GetModuleHandleW(nullptr), !args.capture_visible, &err)) {
        log_error("ERRO: overlay: " + err);
        return 1;
    }
    log_info(fmt("overlay ...... onz-panel ativo (fps=%.0f, stream-proof=%s, aliados=%s; Ctrl+C encerra)", args.fps,
                 args.capture_visible ? "OFF(--capture-visible)" : "on", args.show_allies ? "sim" : "nao"));

    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
    timeBeginPeriod(1);

    TargetSelector selector;
    const TargetConfig tcfg = cfg.aim.target;
    const ULONGLONG wall_start = GetTickCount64();
    const ULONGLONG deadline =
        args.duration_seconds > 0 ? wall_start + static_cast<ULONGLONG>(args.duration_seconds) * 1000ULL : 0;
    const double period_ms = 1000.0 / args.fps;

    HWND game_hwnd = nullptr;
    ULONGLONG last_hwnd_check = 0;
    ULONGLONG last_state_check = 0;
    int sign_on = -1;
    int width = 0, height = 0;
    int screen_x = 0, screen_y = 0;
    double fps = 0.0;
    ULONGLONG last_frame = GetTickCount64();
    bool warned_wait = false;
    std::string last_weapon = "-";

    while (!g_stop.load()) {
        const ULONGLONG now = GetTickCount64();
        if (deadline != 0 && now >= deadline) break;
        if (!check_process_alive(a.process)) {
            log_error("ERRO: cs2.exe encerrou durante a sessao");
            break;
        }

        if (now - last_hwnd_check >= 500 || !IsWindow(game_hwnd)) {
            last_hwnd_check = now;
            game_hwnd = find_game_window(a.process.pid());
        }
        const bool fg = foreground_pid() == a.process.pid();
        if (!game_hwnd || !fg) {
            overlay.show(false);
            selector.reset();
            if (!warned_wait && fg == false) {
                warned_wait = true;
                log_info("aguardando ... janela do CS2 em primeiro plano para mostrar o overlay");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            continue;
        }
        warned_wait = false;

        RECT client_rc{};
        POINT origin{0, 0};
        GetClientRect(game_hwnd, &client_rc);
        ClientToScreen(game_hwnd, &origin);
        const int cw = client_rc.right - client_rc.left;
        const int ch = client_rc.bottom - client_rc.top;
        if (cw <= 0 || ch <= 0) {
            overlay.show(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            continue;
        }
        screen_x = origin.x;
        screen_y = origin.y;
        width = cw;
        height = ch;
        if (!overlay.set_bounds(screen_x, screen_y, width, height)) {
            log_error("ERRO: falha ao dimensionar overlay");
            break;
        }
        overlay.show(true);

        if (now - last_state_check >= 250) {
            last_state_check = now;
            sign_on = read_sign_on_state(reader, off, engine2);
        }

        const ULONGLONG frame_t0 = GetTickCount64();
        auto& g = overlay.begin_frame();

        if (sign_on >= 0 && sign_on < kSignOnStateFull) {
            std::vector<std::string> lines = {
                "aguardando partida (signOnState=" + std::to_string(sign_on) + ", precisa >= 6)",
                "entre em partida para desenhar esqueleto/ESP",
            };
            draw_panel_hud(g, width, height, fmt("ONZ / CS2 · ESP · build %d", a.meta.build), lines, {});
            overlay.end_frame();
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            continue;
        }

        std::array<float, 16> matrix{};
        bool have_matrix = false;
        if (const auto m = reader.read<std::array<float, 16>>(client + off.global_offset("dwViewMatrix"))) {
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
        const bool have_angles = read_view_angles(reader, off, client, view_angles);
        EntitySnapshot snap;
        const bool have_players = entities.scan_players(snap);

        if (have_matrix && have_angles && have_players) {
            const PawnEntity* local = snap.local();
            WeaponState ws;
            QAngle punch{};
            bool have_punch = false;
            if (local) {
                ws = entities.read_weapon_state(local->pawn);
                if (const auto p = entities.read_view_punch(local->pawn)) {
                    punch = *p;
                    have_punch = true;
                }
            }
            const WeaponClass wc = ws.valid ? weapon_class_from_def_index(ws.def_index) : WeaponClass::Other;
            if (ws.valid) {
                last_weapon = fmt("%s (%d)", def_label(ws.def_index, wc), ws.def_index);
            }

            TargetView target_view;
            if (local && local->alive) {
                target_view = selector.select(snap, entities, view_angles, matrix, width, height, tcfg, wc,
                                              static_cast<uint64_t>(GetTickCount64()));
            } else {
                selector.reset();
            }

            // ---- FOV circle + crosshair ----
            if (args.show_fov && local && local->has_eye) {
                const float radius = fov_radius_px(local->eye, view_angles, tcfg.fov_deg, matrix, width, height);
                if (radius > 2.0f) {
                    Gdiplus::Pen fov_pen(rgba(255, 75, 46, 120), 1.4f);
                    fov_pen.SetDashStyle(Gdiplus::DashStyleDash);
                    const float cx = static_cast<float>(width) * 0.5f;
                    const float cy = static_cast<float>(height) * 0.5f;
                    g.DrawEllipse(&fov_pen, cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
                }
            }
            {
                const float cx = static_cast<float>(width) * 0.5f;
                const float cy = static_cast<float>(height) * 0.5f;
                Gdiplus::Pen cross(rgba(255, 255, 255, 150), 1.0f);
                g.DrawLine(&cross, cx - 5.0f, cy, cx - 1.5f, cy);
                g.DrawLine(&cross, cx + 1.5f, cy, cx + 5.0f, cy);
                g.DrawLine(&cross, cx, cy - 5.0f, cx, cy - 1.5f);
                g.DrawLine(&cross, cx, cy + 1.5f, cx, cy + 5.0f);
            }

            // ---- coleta de jogadores para desenhar ----
            std::vector<RenderedPlayer> draw_list;
            draw_list.reserve(snap.players.size());
            for (const auto& p : snap.players) {
                if (p.is_local || !p.alive || p.health <= 0) continue;
                const bool ally = local && p.team == local->team;
                if (ally && !args.show_allies) continue;
                if (!local && !args.show_allies && !is_playing_team(p.team)) continue;

                RenderedPlayer rp;
                rp.pawn = &p;
                rp.ally = ally;
                rp.visible = p.spotted_by_local;
                rp.is_target = args.show_target && target_view.valid && target_view.target.entity_index == p.entity_index &&
                               target_view.target.pawn == p.pawn;
                if (local && local->has_eye && p.has_origin) {
                    rp.dist_m = length(p.origin + Vec3{0.0f, 0.0f, 64.0f} - local->eye) * 0.0254f;
                }
                if (args.show_skeleton || args.show_box) {
                    rp.skeleton = entities.read_skeleton(p.pawn, p.scene);
                    if (rp.skeleton) {
                        const float cx = static_cast<float>(width);
                        const float cy = static_cast<float>(height);
                        for (int b = 0; b < skel::kCount; ++b) {
                            if (!rp.skeleton->has(b)) continue;
                            Vec2 sp{};
                            if (!world_to_screen(matrix, width, height, rp.skeleton->get(b), sp)) continue;
                            rp.screen[b] = sp;
                            rp.proj[b] = sp.x > -cx && sp.x < cx * 2.0f && sp.y > -cy && sp.y < cy * 2.0f;
                        }
                        float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
                        int used = 0;
                        for (int b = 0; b < skel::kCount; ++b) {
                            if (!rp.proj[b]) continue;
                            if (rp.screen[b].x < 0.0f || rp.screen[b].x > cx || rp.screen[b].y < 0.0f ||
                                rp.screen[b].y > cy) {
                                continue;
                            }
                            minx = std::min(minx, rp.screen[b].x);
                            miny = std::min(miny, rp.screen[b].y);
                            maxx = std::max(maxx, rp.screen[b].x);
                            maxy = std::max(maxy, rp.screen[b].y);
                            ++used;
                        }
                        if (used >= 2 && maxx > minx && maxy > miny) {
                            const float pad = std::max(3.0f, (maxy - miny) * 0.06f);
                            rp.min_x = minx - pad;
                            rp.min_y = miny - pad;
                            rp.max_x = maxx + pad;
                            rp.max_y = maxy + pad;
                            rp.has_box = true;
                        }
                    }
                }
                draw_list.push_back(std::move(rp));
            }
            // aliados primeiro, inimigos depois, alvo por ultimo
            std::sort(draw_list.begin(), draw_list.end(), [](const RenderedPlayer& a, const RenderedPlayer& b) {
                const int ka = a.is_target ? 3 : (a.ally ? 1 : 2);
                const int kb = b.is_target ? 3 : (b.ally ? 1 : 2);
                return ka < kb;
            });

            const Gdiplus::Color col_enemy_vis = rgba(255, 84, 56, 255);
            const Gdiplus::Color col_enemy_wall = rgba(236, 72, 150, 210);
            const Gdiplus::Color col_ally = rgba(64, 200, 255, 205);
            const Gdiplus::Color col_target = rgba(255, 222, 70, 255);

            for (const auto& rp : draw_list) {
                if (!rp.pawn) continue;
                const PawnEntity& p = *rp.pawn;
                const Gdiplus::Color base =
                    rp.ally ? col_ally : (rp.visible ? col_enemy_vis : col_enemy_wall);

                // snapline do centro inferior ate a base da caixa/cabeca
                if (args.show_snaplines && have_matrix) {
                    Vec2 dst{static_cast<float>(width) * 0.5f, static_cast<float>(height) * 0.5f};
                    if (rp.has_box) {
                        dst = {static_cast<float>(width) * 0.5f, static_cast<float>(height)};
                        const Vec2 head{0.5f * (rp.min_x + rp.max_x), rp.min_y};
                        Gdiplus::Pen snap_pen(Gdiplus::Color(static_cast<BYTE>(rp.ally ? 80 : 110), base.GetR(), base.GetG(),
                                                             base.GetB()),
                                              1.0f);
                        g.DrawLine(&snap_pen, dst.x, dst.y, head.x, head.y);
                    } else if (p.has_eye) {
                        Vec2 sp{};
                        if (world_to_screen(matrix, width, height, p.eye, sp)) {
                            Gdiplus::Pen snap_pen(Gdiplus::Color(70, base.GetR(), base.GetG(), base.GetB()), 1.0f);
                            g.DrawLine(&snap_pen, static_cast<float>(width) * 0.5f, static_cast<float>(height), sp.x, sp.y);
                        }
                    }
                }

                // esqueleto (ossos)
                if (args.show_skeleton && rp.skeleton) {
                    Gdiplus::Pen bone(rgba(base.GetR(), base.GetG(), base.GetB(), rp.visible ? 245 : 200), 2.0f);
                    if (!rp.visible && !rp.ally) bone.SetDashStyle(Gdiplus::DashStyleDash);
                    for (const auto& link : skeleton_links()) {
                        if (!rp.proj[link.a] || !rp.proj[link.b]) continue;
                        g.DrawLine(&bone, rp.screen[link.a].x, rp.screen[link.a].y, rp.screen[link.b].x,
                                   rp.screen[link.b].y);
                    }
                    if (rp.proj[skel::kHead]) {
                        Gdiplus::SolidBrush head_brush(rgba(base.GetR(), base.GetG(), base.GetB(), 255));
                        const float rr = 2.5f;
                        const auto& hp = rp.screen[skel::kHead];
                        g.FillEllipse(&head_brush, hp.x - rr, hp.y - rr, rr * 2.0f, rr * 2.0f);
                    }
                } else if (p.has_eye && have_matrix) {
                    // Fallback sem esqueleto: marca a cabeca na tela.
                    Vec2 sp{};
                    if (world_to_screen(matrix, width, height, p.eye, sp)) {
                        Gdiplus::Pen marker(rgba(base.GetR(), base.GetG(), base.GetB(), 220), 2.0f);
                        g.DrawRectangle(&marker, sp.x - 5.0f, sp.y - 5.0f, 10.0f, 10.0f);
                    }
                }

                // caixa + barra de HP + textos
                if (rp.has_box) {
                    const float bw = rp.max_x - rp.min_x;
                    const float bh = rp.max_y - rp.min_y;
                    if (args.show_box) {
                        Gdiplus::Pen box(rgba(base.GetR(), base.GetG(), base.GetB(), rp.visible ? 190 : 130), 1.3f);
                        if (!rp.visible && !rp.ally) box.SetDashStyle(Gdiplus::DashStyleDash);
                        g.DrawRectangle(&box, rp.min_x, rp.min_y, bw, bh);

                        // barra de HP a esquerda
                        const float bar_w = 4.0f;
                        const float bar_x = rp.min_x - 8.0f;
                        const float bar_top = rp.min_y;
                        const float bar_h = std::max(18.0f, bh);
                        Gdiplus::SolidBrush bar_bg(rgba(0, 0, 0, 185));
                        g.FillRectangle(&bar_bg, bar_x - 1.0f, bar_top - 1.0f, bar_w + 2.0f, bar_h + 2.0f);
                        const float frac = clampf(static_cast<float>(p.health) / 100.0f, 0.0f, 1.0f);
                        const Gdiplus::Color hp_col = p.health > 60 ? rgba(96, 224, 128, 255)
                                                                    : (p.health > 30 ? rgba(250, 210, 70, 255)
                                                                                     : rgba(255, 86, 74, 255));
                        Gdiplus::SolidBrush bar_fill(hp_col);
                        g.FillRectangle(&bar_fill, bar_x, bar_top + bar_h * (1.0f - frac), bar_w, bar_h * frac);
                    }
                    if (rp.is_target) {
                        Gdiplus::Pen tpen(col_target, 2.2f);
                        const float e = 3.0f;
                        g.DrawRectangle(&tpen, rp.min_x - e, rp.min_y - e, bw + e * 2.0f, bh + e * 2.0f);
                    }

                    const std::string side = team_side_name(p.team);
                    const std::string line1 = fmt("%s [%s] %d", p.name.empty() ? "?" : p.name.c_str(), side.c_str(),
                                                  p.health);
                    const float tx = clampf(rp.min_x, 4.0f, std::max(4.0f, static_cast<float>(width) - 170.0f));
                    const float ty = clampf(rp.min_y - 16.0f, 2.0f, static_cast<float>(height) - 16.0f);
                    draw_text(g, line1, tx, ty, 12.0f,
                              rp.is_target ? col_target : rgba(base.GetR(), base.GetG(), base.GetB(), 255), rp.is_target);

                    const WeaponClass pwc = weapon_class_from_def_index(p.weapon_def_index);
                    const std::string vis = rp.ally ? "ALLY" : (rp.visible ? "VIS" : "WALL");
                    const std::string line2 = fmt("%.0fm %s %s", rp.dist_m, def_label(p.weapon_def_index, pwc),
                                                  vis.c_str());
                    const float ly = clampf(rp.max_y + 3.0f, 2.0f, static_cast<float>(height) - 16.0f);
                    draw_text(g, line2, tx, ly, 11.0f, rgba(base.GetR(), base.GetG(), base.GetB(), 225));
                } else if (p.has_origin) {
                    Vec3 top = p.origin + Vec3{0.0f, 0.0f, 72.0f};
                    Vec2 sp{};
                    if (world_to_screen(matrix, width, height, top, sp) && sp.x > -100 && sp.x < width + 100 &&
                        sp.y > -100 && sp.y < height + 100) {
                        const std::string label = fmt("%s [%s] %d %s", p.name.empty() ? "?" : p.name.c_str(),
                                                      team_side_name(p.team), p.health,
                                                      rp.visible ? "VIS" : "WALL");
                        draw_text(g, label, sp.x - 60.0f, sp.y - 14.0f, 12.0f, base, rp.is_target);
                    }
                }
            }

            // ---- HUD ----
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
            std::vector<std::string> hud;
            std::vector<Gdiplus::Color> hc;
            const Gdiplus::Color c_norm(235, 236, 240, 245);
            const Gdiplus::Color c_dim(180, 190, 198, 208);
            const Gdiplus::Color c_hot(255, 150, 120, 255);
            hud.push_back(fmt("pid %lu  fps %.0f  players %d  vivos %d  aliados %d  inimigos %d  visiveis %d/%d",
                              a.process.pid(), fps, snap.players.size(), alive_n, allies_n, enemies_n, vis_enemies,
                              enemies_n));
            hc.push_back(c_norm);
            if (local) {
                hud.push_back(fmt("local: %s hp=%d  arma=%s  scoped=%s  shots=%d  recoil=%.2f  acc=%.4f",
                                  team_side_name(local->team), local->health, last_weapon.c_str(),
                                  ws.is_scoped ? "sim" : "nao", ws.shots_fired, ws.recoil_index_float,
                                  ws.accuracy_penalty));
                hc.push_back(c_norm);
                hud.push_back(fmt("punch: pitch=%+.2f yaw=%+.2f roll=%+.2f  shots(pawn)=%d  ident=%d  ctrl_idx=%d slot=%d",
                                  punch.pitch, punch.yaw, punch.roll, local->shots_fired, local->ident_index,
                                  snap.local_controller_index,
                                  snap.local_controller_index > 0 ? snap.local_controller_index - 1 : -1));
                hc.push_back(have_punch ? c_norm : c_dim);
            } else {
                hud.push_back("local: pawn local nao encontrado no snapshot");
                hc.push_back(c_dim);
            }
            if (target_view.valid) {
                const auto& t = target_view.target;
                hud.push_back(fmt("alvo: idx=%d %s [%s] hp=%d fov=%.2fdeg dist=%.1fm osso=%s%s %s",
                                  t.entity_index, t.name.c_str(), team_side_name(t.team), t.health, t.fov_deg,
                                  t.distance * 0.0254f, bone_name(tcfg.bone), t.used_bone ? "" : "(fallback)",
                                  target_view.stuck ? "[histerese]" : ""));
                hc.push_back(c_hot);
            } else {
                hud.push_back(fmt("alvo: nenhum no FOV (%.1fdeg, osso=%s, selecao=%s)", tcfg.fov_deg,
                                  bone_name(tcfg.bone), target_mode_name(tcfg.mode)));
                hc.push_back(c_dim);
            }
            hud.push_back("legenda: vermelho=inimigo VIS  rosa tracejado=WALL/aprox spotted  ciano=aliado  amarelo=alvo");
            hc.push_back(c_dim);
            hud.push_back(fmt("overlay=%s  visibilidade=m_bSpottedByMask bit local (aprox S2; raycast real S3)  --help",
                              args.capture_visible ? "capture-visible" : "stream-proof"));
            hc.push_back(c_dim);
            draw_panel_hud(g, width, height, fmt("ONZ / CS2 · ESP · build %d · %s", a.meta.build, kVersion), hud, hc);
        } else {
            std::vector<std::string> hud = {"leitura falhou/aguardando: view matrix, angulos ou entity list",
                                            fmt("signOnState=%d", sign_on)};
            draw_panel_hud(g, width, height, fmt("ONZ / CS2 · ESP · build %d", a.meta.build), hud, {});
        }

        overlay.end_frame();

        const ULONGLONG frame_t1 = GetTickCount64();
        const double dt = static_cast<double>(std::max<ULONGLONG>(1, frame_t1 - last_frame));
        fps = fps <= 0.0 ? 1000.0 / dt : fps * 0.9 + (1000.0 / dt) * 0.1;
        last_frame = frame_t1;
        const double elapsed = static_cast<double>(frame_t1 - frame_t0);
        const double remain = period_ms - elapsed;
        if (remain > 1.0) {
            std::this_thread::sleep_for(std::chrono::microseconds(static_cast<long long>(remain * 1000.0)));
        } else {
            std::this_thread::yield();
        }
    }

    timeEndPeriod(1);
    SetConsoleCtrlHandler(console_ctrl_handler, FALSE);
    overlay.destroy();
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
