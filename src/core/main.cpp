#include "core/aim/aim.hpp"
#include "core/assist/assist.hpp"
#include "core/common.hpp"
#include "core/config/config.hpp"
#include "core/entities/entities.hpp"
#include "core/gate/gate.hpp"
#include "core/human/human.hpp"
#include "core/input/keys.hpp"
#include "core/ipc/ipc.hpp"
#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"
#include "core/proc/proc.hpp"
#include "core/session/session.hpp"
#include "core/stats/stats.hpp"
#include "core/target/target.hpp"

#include <timeapi.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <iterator>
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

struct Args {
    std::string command;
    DWORD pid = 0;
    std::string offsets_dir;
    std::string config_path;
    int soak_seconds = 0;
    int duration_seconds = 0;
    uint64_t seed = 0;
    bool json = false;
    std::string stop_event;  // evento nomeado (hub) que solicita parada graciosa
    std::string preset;      // --preset <nome|arquivo> aplica config/presets/<nome>.json
    std::string pipe;        // --pipe <nome> named pipe do IPC (default \\.\pipe\onz-core)
};

void print_banner() {
    log_line(fmt("onz-core %s (x64 · C++%ld · MSVC _MSC_VER=%d)", kVersion, static_cast<long>(__cplusplus),
                 _MSC_VER));
}

void print_usage() {
    log_line("ONZ / CS2 — onz-core (v0.1, escopo: 100% mira)");
    log_line("");
    log_line("Uso: onz-core <comando> [opcoes]");
    log_line("");
    log_line("Comandos:");
    log_line("  --version           versao e build alvo");
    log_line("  --attach            anexa read-only; processo, modulos, gate de disco e runtime (nao move mouse)");
    log_line("  --verify            smoke S1.4 (gate 2 pontas + passos do games/cs2.md §8)");
    log_line("  --dry-run           le, escolhe alvo, calcula FOV/angulos e loga; NAO chama SendInput");
    log_line("  --run               loop ao vivo (mira humanizada + RCS + scope AWP/SSG + triggerbot)");
    log_line("  --calibrate         mede counts/grau da sensibilidade no jogo em foco e grava no config");
    log_line("  --stats             mostra o resumo da ultima sessao (stats/last-session.json)");
    log_line("");
    log_line("Opcoes:");
    log_line("  --pid <pid>         alvo especifico (default: primeiro cs2.exe)");
    log_line("  --offsets-dir <d>   raiz offsets/ (default: sobe a partir do exe / ONZ_OFFSETS_DIR)");
    log_line("  --config <arquivo>  config alternativo (default: config/default.json)");
    log_line("  --preset <nome>     usa config/presets/<nome>.json (casual/pro/streamer/rage ou caminho arquivo)");
    log_line("  --duration <seg>    (--dry-run/--run) duracao da sessao; default: ate Ctrl+C");
    log_line("  --seed <n>          seed da sessao (default: aleatoria por sessao)");
    log_line("  --soak <segundos>   no --verify, mantem leitura estavel por N segundos (passo 7)");
    log_line("  --stop-event <nome> evento Win32 que encerra --run com release de botoes (usado pelo hub)");
    log_line("  --pipe <nome>       named pipe do IPC com o painel (default: \\\\.\\pipe\\onz-core)");
    log_line("  --json              (--verify/--stats) imprime o resultado tambem em JSON");
    log_line("");
    log_line("Contrato: PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION + ReadProcessMemory. Sem escrita.");
}

bool parse_u64(const char* s, uint64_t& out) {
    if (!s || !*s) return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 0);
    if (end == s) return false;
    out = static_cast<uint64_t>(v);
    return true;
}

bool parse_args(int argc, wchar_t** argv, Args& args, std::string& err) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = narrow(argv[i]);
        if (arg == "--version" || arg == "-v" || arg == "version") {
            args.command = "version";
        } else if (arg == "--help" || arg == "-h" || arg == "help") {
            args.command = "help";
        } else if (arg == "--attach") {
            if (args.command.empty()) args.command = "attach";
        } else if (arg == "--verify") {
            args.command = "verify";
        } else if (arg == "--dry-run") {
            args.command = "dry-run";
        } else if (arg == "--run" || arg == "--live") {
            args.command = "run";
        } else if (arg == "--calibrate") {
            args.command = "calibrate";
        } else if (arg == "--stats") {
            args.command = "stats";
        } else if (arg == "--pid" && i + 1 < argc) {
            args.pid = static_cast<DWORD>(std::wcstoul(argv[++i], nullptr, 10));
        } else if (arg == "--offsets-dir" && i + 1 < argc) {
            args.offsets_dir = narrow(argv[++i]);
        } else if (arg == "--config" && i + 1 < argc) {
            args.config_path = narrow(argv[++i]);
        } else if (arg == "--preset" && i + 1 < argc) {
            args.preset = narrow(argv[++i]);
        } else if (arg == "--soak" && i + 1 < argc) {
            args.soak_seconds = std::atoi(narrow(argv[++i]).c_str());
        } else if (arg == "--duration" && i + 1 < argc) {
            args.duration_seconds = std::atoi(narrow(argv[++i]).c_str());
        } else if (arg == "--seed" && i + 1 < argc) {
            uint64_t v = 0;
            if (!parse_u64(narrow(argv[++i]).c_str(), v)) {
                err = "valor invalido para --seed";
                return false;
            }
            args.seed = v;
        } else if (arg == "--stop-event" && i + 1 < argc) {
            args.stop_event = narrow(argv[++i]);
        } else if (arg == "--pipe" && i + 1 < argc) {
            args.pipe = narrow(argv[++i]);
        } else if (arg == "--json") {
            args.json = true;
        } else {
            err = fmt("argumento desconhecido: %s", arg.c_str());
            return false;
        }
    }
    if (args.command.empty()) args.command = "attach";
    return true;
}

bool attach(const Args& args, Attachment& a, std::string& err, bool verbose) {
    return attach_game(args.pid, args.offsets_dir, verbose, a, err);
}

// ---------------------------------------------------------------- smoke ----

struct SmokeResult {
    bool pass[8]{};
    std::string detail[8];
    bool failed = false;
};

SmokeResult run_smoke(const Attachment& a, const Args& args) {
    SmokeResult r;
    UsermodeReader reader(a.process.handle());
    const uintptr_t client = a.client.base;
    const uintptr_t engine2 = a.engine2.base;
    const auto& off = a.offsets;

    // [1] dwBuildNumber
    r.pass[1] = a.runtime.build_ok;
    r.detail[1] = fmt("memoria=%u dw_build_number=%d (Steam build %d)", a.runtime.build_in_memory,
                      a.meta.dw_build_number, a.meta.build);

    const bool in_match = a.runtime.in_match;
    if (!in_match) {
        for (int i = 2; i <= 7; ++i) {
            r.pass[i] = false;
            r.detail[i] = fmt("SKIP (signOnState=%d, fora de partida)", a.runtime.sign_on_state);
        }
        return r;
    }

    // [2] local controller/pawn
    const auto ctrl = reader.read_pointer(client + off.global_offset("dwLocalPlayerController"));
    const auto pawn = reader.read_pointer(client + off.global_offset("dwLocalPlayerPawn"));
    const bool local_ok = ctrl && pawn && *ctrl >= UsermodeReader::kMinAddress && *pawn >= UsermodeReader::kMinAddress;
    r.pass[2] = local_ok;
    r.detail[2] = local_ok ? fmt("controller=0x%llX pawn=0x%llX", static_cast<unsigned long long>(*ctrl),
                                 static_cast<unsigned long long>(*pawn))
                           : "controller ou pawn nulo/invalido";
    if (!local_ok) r.failed = true;

    // [3] signOnState
    r.pass[3] = a.runtime.sign_on_state >= kSignOnStateFull;
    r.detail[3] = fmt("%d%s", a.runtime.sign_on_state, r.pass[3] ? " (FULL)" : " (nao conectado)");
    if (!r.pass[3]) r.failed = true;

    // [4] entity list em chunks: sistema em dwEntityList; chunks em +0x10 (64 x ptr);
    // descritor CEntityIdentity = chunk + slot*0x70; +0 = CEntityInstance*.
    EntityReader entities(reader, off, client);
    std::string entity_offsets_err;
    const bool entity_offsets_ok = entities.offsets_ok(&entity_offsets_err);
    std::vector<PawnEntity> pawns;  // pawns com health 1..100 e team 2|3 (para o passo 5)
    {
        bool found = false;
        std::string detail = "entity list nula";
        if (!entity_offsets_ok) {
            detail = "offsets de entidade incompletos: " + entity_offsets_err;
        } else {
            const auto walk = entities.walk_all();
            int first_index = -1;
            for (const auto& entry : walk.entries) {
                auto p = entities.read_pawn(entry.entity, 0, static_cast<int>(entry.index),
                                            local_ok ? *pawn : 0, local_ok ? *ctrl : 0);
                if (!p || p->health < 1 || p->health > 100) continue;
                if (first_index < 0) first_index = static_cast<int>(entry.index);
                pawns.push_back(std::move(*p));
            }
            found = !pawns.empty();
            if (found) {
                const auto& p = pawns.front();
                detail = fmt("pawns=%zu chunks=%d primeiro=index %d health=%d team=%d lifeState=%d", pawns.size(),
                             walk.chunks_used, first_index, p.health, p.team, p.life_state);
            } else {
                detail = fmt("nenhum pawn com health 1..100 e team 2|3 (chunks usados=%d, entidades=%d)",
                             walk.chunks_used, walk.entities);
            }
        }
        r.pass[4] = found;
        r.detail[4] = detail;
        if (!found) r.failed = true;
    }

    // [5] dwViewMatrix projeta centro (origem + 64 em z) de algum pawn dentro da tela.
    {
        bool ok = false;
        std::string detail = "view matrix ilegivel";
        const auto m = reader.read<std::array<float, 16>>(client + off.global_offset("dwViewMatrix"));
        bool finite = m.has_value();
        bool nonzero = false;
        if (m) {
            for (const float v : *m) {
                if (!std::isfinite(v)) finite = false;
                if (v != 0.0f) nonzero = true;
            }
        }
        if (m && finite && nonzero) {
            const auto w = reader.read<int32_t>(engine2 + off.global_offset("dwWindowWidth"));
            const auto h = reader.read<int32_t>(engine2 + off.global_offset("dwWindowHeight"));
            if (w && h && *w > 0 && *h > 0) {
                int in_front = 0;
                int on_screen = 0;
                std::string sample;
                for (const auto& p : pawns) {
                    if (!p.has_origin) continue;
                    const Vec3 center{p.origin.x, p.origin.y, p.origin.z + 64.0f};
                    Vec2 screen{};
                    const bool front = static_cast<bool>(world_to_screen(*m, *w, *h, center, screen));
                    const float cw = (*m)[12] * center.x + (*m)[13] * center.y + (*m)[14] * center.z + (*m)[15];
                    if (!front) continue;
                    ++in_front;
                    if (screen.x >= 0.0f && screen.x <= static_cast<float>(*w) && screen.y >= 0.0f &&
                        screen.y <= static_cast<float>(*h)) {
                        ++on_screen;
                        if (sample.empty()) {
                            sample = fmt("ex: pawn=(%.1f, %.1f, %.1f) tela=(%.1f, %.1f) cw=%.1f", center.x,
                                         center.y, center.z, screen.x, screen.y, cw);
                        }
                    }
                }
                ok = on_screen > 0;
                detail = fmt("pawns=%zu na_frente=%d na_tela=%d em %dx%d%s%s", pawns.size(), in_front, on_screen, *w,
                             *h, sample.empty() ? "" : "; ", sample.c_str());
            } else {
                detail = "dwWindowWidth/Height indisponiveis";
            }
        } else if (!m) {
            detail = "view matrix ilegivel";
        } else {
            detail = "view matrix com NaN/inf ou zerada";
        }
        r.pass[5] = ok;
        r.detail[5] = detail;
        if (!ok) r.failed = true;
    }

    // [6] jogadores via controllers 1..64 -> m_hPlayerPawn; team do pawn local 2 ou 3
    {
        bool ok = false;
        std::string detail = "scan de jogadores indisponivel";
        EntitySnapshot snap;
        if (!entity_offsets_ok) {
            detail = "offsets de entidade incompletos: " + entity_offsets_err;
        } else if (!entities.scan_players(snap)) {
            detail = "entity system nulo/ilegivel";
        } else if (const PawnEntity* local = snap.local()) {
            int allies = 0;
            int enemies = 0;
            int spotted_enemies = 0;
            int alive = 0;
            for (const auto& p : snap.players) {
                if (!p.alive) continue;
                ++alive;
                if (p.is_local) continue;
                if (p.team == local->team) {
                    ++allies;
                } else {
                    ++enemies;
                    if (p.spotted) ++spotted_enemies;
                }
            }
            ok = (local->team == 2 || local->team == 3) && snap.players.size() >= 2;
            detail = fmt("team=%u lado=%s local_hp=%d local_vivo=%s players=%zu vivos=%d aliados=%d inimigos=%d "
                         "spotted_inimigos=%d (controllers 1..64 -> m_hPlayerPawn)",
                         static_cast<unsigned>(local->team), team_side_name(local->team), local->health,
                         local->alive ? "sim" : "nao", snap.players.size(), alive, allies, enemies,
                         spotted_enemies);
        } else {
            detail = fmt("pawn local nao resolvido no scan de controllers (players=%zu, controller=0x%llX, pawn=0x%llX)",
                         snap.players.size(), static_cast<unsigned long long>(snap.local_controller),
                         static_cast<unsigned long long>(snap.local_pawn));
        }
        r.pass[6] = ok;
        r.detail[6] = detail;
        if (!ok) r.failed = true;
    }

    // [7] soak: mantem leitura estavel por N segundos
    if (args.soak_seconds <= 0) {
        r.pass[7] = false;
        r.detail[7] = "SKIP (use --soak 60 para o passo 7)";
        return r;
    }
    {
        bool ok = true;
        uint64_t polls = 0;
        uint64_t poll_failures = 0;
        const ULONGLONG start = GetTickCount64();
        const ULONGLONG end = start + static_cast<ULONGLONG>(args.soak_seconds) * 1000ULL;
        while (GetTickCount64() < end) {
            if (g_stop.load() || !check_process_alive(a.process)) {
                ok = false;
                break;
            }
            const auto c = reader.read_pointer(client + off.global_offset("dwLocalPlayerController"));
            const auto p = reader.read_pointer(client + off.global_offset("dwLocalPlayerPawn"));
            const auto b = reader.read<uint32_t>(engine2 + off.global_offset("dwBuildNumber"));
            ++polls;
            if (!c || !p || !b || static_cast<int>(*b) != a.meta.dw_build_number) ++poll_failures;
            Sleep(250);
        }
        const uint64_t bytes = reader.bytes_read() - a.reads_before;
        ok = ok && polls > 0 && poll_failures == 0;
        r.pass[7] = ok;
        r.detail[7] = fmt("%d s, %llu polls, %llu falhas, %llu bytes lidos, processo vivo=%s", args.soak_seconds,
                          static_cast<unsigned long long>(polls), static_cast<unsigned long long>(poll_failures),
                          static_cast<unsigned long long>(bytes), check_process_alive(a.process) ? "sim" : "nao");
        if (!ok) r.failed = true;
    }
    return r;
}

int cmd_verify(const Args& args) {
    Attachment a;
    std::string err;
    if (!attach(args, a, err, true)) {
        log_error("ERRO: " + err);
        return 1;
    }
    SmokeResult r = run_smoke(a, args);
    log_info("");
    log_info("S1.4 smoke (games/cs2.md §8)");
    for (int i = 1; i <= 7; ++i) {
        const char* status = r.pass[i] ? "PASS" : (r.detail[i].rfind("SKIP", 0) == 0 ? "SKIP" : "FAIL");
        log_info(fmt("  [%d] %-4s %s", i, status, r.detail[i].c_str()));
    }
    if (args.json) {
        std::string out = "{\"build\":";
        out += fmt("%d", a.meta.build);
        out += ",\"pid\":";
        out += fmt("%lu", a.process.pid());
        out += ",\"in_match\":";
        out += a.runtime.in_match ? "true" : "false";
        out += ",\"steps\":{";
        for (int i = 1; i <= 7; ++i) {
            if (i > 1) out += ",";
            out += fmt("\"%d\":{\"status\":\"%s\",\"detail\":\"%s\"}", i,
                       r.pass[i] ? "PASS" : (r.detail[i].rfind("SKIP", 0) == 0 ? "SKIP" : "FAIL"),
                       json_escape(r.detail[i]).c_str());
        }
        out += "}}";
        log_info(out);
    }
    if (!a.runtime.in_match) {
        log_info("");
        log_info("estado: gate de disco + runtime (dwBuildNumber) ok; passos 2-7 exigem partida (signOnState FULL).");
        return 0;
    }
    if (r.failed) {
        log_error("SMOKE FALHOU");
        return 1;
    }
    log_info("SMOKE OK");
    return 0;
}

int cmd_attach(const Args& args) {
    Attachment a;
    std::string err;
    if (!attach(args, a, err, true)) {
        log_error("ERRO: " + err);
        return 1;
    }
    log_info("estado: anexado read-only; gate de disco + runtime (dwBuildNumber) ok.");
    if (!a.runtime.in_match) {
        log_info("nota: fora de partida (signOnState < 6); leitura de entidades so em partida.");
    }
    return 0;
}

int cmd_version(const Args& args) {
    print_banner();
    std::string err;
    const auto root = resolve_offsets_root(exe_dir(), args.offsets_dir, err);
    if (!root.empty()) {
        const auto build_dir = find_latest_build_dir(root, err);
        BuildMeta meta;
        if (!build_dir.empty() && load_build_meta(build_dir, meta, err)) {
            log_line(fmt("target: CS2 build %d (Patch %s, %s) - GPL-3.0 - escopo v0.2: mira + RCS/scope/triggerbot + hub", meta.build,
                         meta.patch_version.c_str(), meta.version_date.c_str()));
        } else {
            log_line(fmt("target: offsets nao carregados (%s)", err.c_str()));
        }
    } else {
        log_line(fmt("target: offsets nao encontrados (%s)", err.c_str()));
    }
    return 0;
}

// ---------------------------------------------------------- config helper --

bool load_config_for_run(const Args& args, Config& cfg, std::filesystem::path& cfg_path) {
    cfg = make_default_config();
    cfg_path = resolve_config_path(exe_dir(), std::filesystem::current_path(), args.config_path);
    std::string err;
    bool ok = load_config(cfg_path, cfg, err);
    if (ok) {
        log_info(fmt("config ....... %s (fov=%.1fdeg osso=%s alvo=%s aliados=%s visivel=%s mix_ossos=%s tick=%.0fHz)",
                     narrow(cfg_path.wstring()).c_str(), cfg.aim.target.fov_deg, bone_name(cfg.aim.target.bone),
                     target_mode_name(cfg.aim.target.mode),
                     cfg.aim.target.ignore_teammates ? "ignorados" : "incluidos",
                     cfg.aim.target.visible_only ? "sim" : "nao",
                     cfg.aim.target.bone_mix_enabled ? "sim" : "nao", cfg.aim.tick_hz));
    } else {
        log_warn(fmt("config ....... usando defaults (%s)", err.c_str()));
    }
    if (!args.preset.empty()) {
        const auto preset_path =
            resolve_preset_path(exe_dir(), std::filesystem::current_path(), args.preset);
        Config preset_cfg;
        std::string perr;
        if (preset_path.empty()) {
            log_error(fmt("ERRO: preset '%s' nao encontrado em config/presets/", args.preset.c_str()));
            return false;
        }
        if (!load_config(preset_path, preset_cfg, perr)) {
            log_error(fmt("ERRO: preset '%s' invalido: %s", args.preset.c_str(), perr.c_str()));
            return false;
        }
        cfg = std::move(preset_cfg);
        ok = true;
        log_info(fmt("preset ....... %s aplicado (fov=%.1fdeg osso=%s mix_ossos=%s visivel=%s rcs=%s scope=%s triggerbot=%s)",
                     narrow(preset_path.wstring()).c_str(), cfg.aim.target.fov_deg,
                     bone_name(cfg.aim.target.bone), cfg.aim.target.bone_mix_enabled ? "sim" : "nao",
                     cfg.aim.target.visible_only ? "sim" : "nao", cfg.rcs.enabled ? "sim" : "nao",
                     scope_mode_name(cfg.scope.mode), cfg.triggerbot.enabled ? "sim" : "nao"));
    }
    if (ok) {
        log_info(fmt("assist ....... rcs=%s k=%.2f scope=%s zoom=%d triggerbot=%s delay=%.0fms hold=%.0fms cooldown=%.0fms",
                     cfg.rcs.enabled ? "sim" : "nao", cfg.rcs.strength, scope_mode_name(cfg.scope.mode),
                     cfg.scope.zoom, cfg.triggerbot.enabled ? "sim" : "nao", cfg.triggerbot.delay_ms,
                     cfg.triggerbot.hold_ms, cfg.triggerbot.cooldown_ms));
    }
    return ok;
}

int cmd_stats(const Args& args) {
    Config cfg = make_default_config();
    const auto cfg_path = resolve_config_path(exe_dir(), std::filesystem::current_path(), args.config_path);
    std::string err;
    load_config(cfg_path, cfg, err);
    const auto stats_dir = resolve_stats_dir(cfg_path, std::filesystem::current_path(), cfg);
    const auto last = stats_dir / "last-session.json";
    nlohmann::json j;
    if (!load_json_file(last, j, err)) {
        log_error("ERRO: sem estatisticas de sessao (" + err + ")");
        return 1;
    }
    log_info("ONZ / CS2 — stats da ultima sessao");
    try {
        print_stats_json(j);
    } catch (const std::exception& e) {
        log_error(std::string("ERRO: sessao com formato inesperado: ") + e.what());
        return 1;
    }
    if (args.json) log_info(j.dump());
    return 0;
}

// -------------------------------------------------------------- aim loop ---

int cmd_run(const Args& args, bool live) {
    Attachment a;
    std::string err;
    if (!attach(args, a, err, false)) {
        log_error("ERRO: " + err);
        return 1;
    }
    Config cfg;
    std::filesystem::path cfg_path;
    const bool cfg_ok = load_config_for_run(args, cfg, cfg_path);
    if (!args.preset.empty() && !cfg_ok) {
        log_error("ERRO: preset solicitado nao pode ser carregado");
        return 1;
    }
    if (live && !cfg.aim.enabled && !cfg.triggerbot.enabled) {
        log_error("ERRO: aim.enabled=false e triggerbot.enabled=false no config; nada a executar no modo live");
        return 1;
    }
    KeyBindings bindings;
    {
        std::string kerr;
        if (!parse_key_bindings(cfg.keys.aim, cfg.keys.aim_mode, cfg.keys.triggerbot, cfg.keys.triggerbot_mode,
                                cfg.keys.panic, bindings, kerr)) {
            if (live) {
                log_error("ERRO: keybinds invalidas no config: " + kerr);
                return 1;
            }
            bindings = KeyBindings{};
        }
    }

    UsermodeReader reader(a.process.handle());
    const uintptr_t client = a.client.base;
    const uintptr_t engine2 = a.engine2.base;
    const auto& off = a.offsets;
    EntityReader entities(reader, off, client);
    std::string eerr;
    if (!entities.offsets_ok(&eerr)) {
        log_error("ERRO: offsets de entidade incompletos: " + eerr);
        return 1;
    }
    if (off.global_offset("dwViewAngles") == Offsets::kMissing ||
        off.global_offset("dwViewMatrix") == Offsets::kMissing ||
        off.global_offset("dwWindowWidth") == Offsets::kMissing ||
        off.global_offset("dwWindowHeight") == Offsets::kMissing) {
        log_error("ERRO: globais de view/angulos ausentes no offsets.json");
        return 1;
    }

    TargetConfig tcfg = cfg.aim.target;
    MouseSensitivity sens = effective_sensitivity(cfg.mouse);
    if (!sens.valid()) {
        log_error("ERRO: sensibilidade invalida no config");
        return 1;
    }

    uint64_t seed = args.seed != 0 ? args.seed : cfg.humanizer.seed;
    Humanizer human(cfg.humanizer, seed);
    TargetSelector selector;
    TargetLead lead;
    MouseAccumulator acc;
    MouseAccumulator rcs_acc;
    RcsController rcs;
    ScopeController scope;
    Triggerbot trigger;
    SendInputMouse mouse;
    KeyGate keygate;
    HumanOverrideDetector override_det;
    override_det.configure(cfg.humanizer);

    const std::string mode = live ? "live" : "dry-run";
    SessionReport report;
    report.mode = mode;
    report.build = a.meta.build;
    report.pid = a.process.pid();
    report.started_at = now_iso8601();
    report.seed = human.seed();
    report.bone = tcfg.bone;
    report.target_mode = target_mode_name(tcfg.mode);
    report.fov_limit_deg = tcfg.fov_deg;
    report.calibrated = cfg.mouse.calibrated;
    report.counts_per_degree_x = sens.counts_per_degree_x;
    report.counts_per_degree_y = sens.counts_per_degree_y;
    report.rcs_enabled = cfg.rcs.enabled;
    report.rcs_strength = cfg.rcs.strength;
    report.scope_mode = scope_mode_name(cfg.scope.mode);
    report.triggerbot_enabled = cfg.triggerbot.enabled;
    report.key_aim = live ? bindings.aim.name() : "always";
    report.key_aim_mode = live ? key_mode_name(bindings.aim.mode) : "always";
    report.key_triggerbot = live ? bindings.triggerbot.name() : "always";
    report.key_triggerbot_mode = live ? key_mode_name(bindings.triggerbot.mode) : "always";
    report.key_panic = live ? bindings.panic.name() : "end";
    report.visible_only = tcfg.visible_only;
    report.bone_mix = tcfg.bone_mix_enabled;
    report.lock_stop_only = cfg.humanizer.lock_stop_only;
    report.override_enabled = cfg.humanizer.override_enabled;
    report.respect_manual = cfg.scope.respect_manual;

    log_info(fmt("sessao ....... modo=%s seed=%llu fov=%.1fdeg osso=%s mix_ossos=%s visivel=%s selecao=%s tick=%.0fHz lead=%.0fms cpd=(%.3f,%.3f) %s",
                 mode.c_str(), static_cast<unsigned long long>(report.seed), tcfg.fov_deg, bone_name(tcfg.bone),
                 tcfg.bone_mix_enabled ? "sim" : "nao", tcfg.visible_only ? "sim" : "nao",
                 target_mode_name(tcfg.mode), cfg.aim.tick_hz, cfg.aim.lead_ms, sens.counts_per_degree_x,
                 sens.counts_per_degree_y, cfg.mouse.calibrated ? "[calibrado]" : "[teorico: sens *.022]"));
    if (live) {
        log_info(fmt("teclas ....... mira=%s(%s) triggerbot=%s(%s) panic=%s (segure/solte alterna; panic desarma tudo)",
                     bindings.aim.name().c_str(), key_mode_name(bindings.aim.mode),
                     bindings.triggerbot.name().c_str(), key_mode_name(bindings.triggerbot.mode),
                     bindings.panic.name().c_str()));
        log_info(fmt("humanizer .... tau=%.0fms duracao_jitter=%.0f%% arco=%.0f%% lock_stop_only=%s override=%s(acum %.1fdeg/%.0fms pausa %.0fms) graca=%.0fms",
                     cfg.humanizer.correction_tau_ms, cfg.humanizer.duration_jitter_pct, cfg.humanizer.arc_pct,
                     cfg.humanizer.lock_stop_only ? "sim" : "nao", cfg.humanizer.override_enabled ? "sim" : "nao",
                     cfg.humanizer.override_residual_deg, cfg.humanizer.override_window_ms,
                     cfg.humanizer.override_pause_ms, tcfg.visibility_grace_ms));
        log_info("aviso ........ loop ao vivo: SendInput relativo/botoes so com a janela do CS2 em foco; Ctrl+C encerra e solta botoes.");
    }

    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
    timeBeginPeriod(1);
    HANDLE stop_event = nullptr;
    if (!args.stop_event.empty()) {
        stop_event = OpenEventW(SYNCHRONIZE, FALSE, widen(args.stop_event).c_str());
        if (!stop_event) {
            log_warn(fmt("aviso ........ evento de parada nao encontrado: %s", args.stop_event.c_str()));
        }
    }

    // ---- IPC painel <-> core: named pipe, core dono do config ----
    struct IpcShared {
        std::mutex mu;
        nlohmann::json status = nlohmann::json::object();
        bool have_pending_config = false;
        Config pending_config;
        bool panic_requested = false;
        bool rearm_requested = false;
    };
    IpcShared ipc_shared;
    ipc_shared.status = {{"product", "onz-core"},
                         {"version", kVersion},
                         {"phase", "starting"},
                         {"config", config_to_json(cfg)}};
    std::atomic<bool> ipc_stop{false};
    std::filesystem::path stats_dir = resolve_stats_dir(cfg_path, std::filesystem::current_path(), cfg);
    const auto cfg_write_path = resolve_write_config_path(exe_dir(), std::filesystem::current_path(), args.config_path);
    auto handle_ipc = [&](const nlohmann::json& req) -> nlohmann::json {
        using nlohmann::json;
        const std::string cmd = req.value("cmd", std::string());
        if (cmd == "ping") {
            return {{"ok", true}, {"pong", true}, {"product", "onz-core"}, {"version", kVersion}};
        }
        if (cmd == "status") {
            std::lock_guard<std::mutex> lk(ipc_shared.mu);
            json s = ipc_shared.status.is_object() ? ipc_shared.status : json::object();
            s["ok"] = true;
            return s;
        }
        if (cmd == "get_config") {
            std::lock_guard<std::mutex> lk(ipc_shared.mu);
            json c = ipc_shared.status.is_object() ? ipc_shared.status.value("config", json::object())
                                                   : json::object();
            return {{"ok", true}, {"config", c}};
        }
        if (cmd == "set_config" || cmd == "apply_preset" || cmd == "reset_config") {
            Config next;
            std::string cerr;
            if (cmd == "reset_config") {
                next = make_default_config();
            } else if (cmd == "apply_preset") {
                const std::string name = req.value("name", std::string());
                const auto preset_path = resolve_preset_path(exe_dir(), std::filesystem::current_path(), name);
                if (preset_path.empty()) return {{"ok", false}, {"error", "preset nao encontrado: " + name}};
                if (!load_config(preset_path, next, cerr)) return {{"ok", false}, {"error", cerr}};
            } else {
                if (!req.contains("config") || !req["config"].is_object()) {
                    return {{"ok", false}, {"error", "campo config ausente"}};
                }
                const json& jcfg = req["config"];
                if (jcfg.contains("keys") && jcfg["keys"].is_object()) {
                    const auto& k = jcfg["keys"];
                    KeyBindings kb;
                    std::string kerr;
                    if (!parse_key_bindings(k.value("aim", std::string("xbutton2")),
                                            k.value("aim_mode", std::string("hold")),
                                            k.value("triggerbot", std::string("xbutton1")),
                                            k.value("triggerbot_mode", std::string("hold")),
                                            k.value("panic", std::string("end")), kb, kerr)) {
                        return {{"ok", false}, {"error", "keybinds invalidas: " + kerr}};
                    }
                }
                if (!config_from_json(jcfg, next, cerr)) return {{"ok", false}, {"error", cerr}};
            }
            if (cmd != "set_config") {
                KeyBindings kb;
                std::string kerr;
                if (!parse_key_bindings(next.keys.aim, next.keys.aim_mode, next.keys.triggerbot,
                                        next.keys.triggerbot_mode, next.keys.panic, kb, kerr)) {
                    return {{"ok", false}, {"error", "keybinds invalidas: " + kerr}};
                }
            }
            if (!save_config(cfg_write_path, next, cerr)) return {{"ok", false}, {"error", cerr}};
            json applied = config_to_json(next);
            {
                std::lock_guard<std::mutex> lk(ipc_shared.mu);
                ipc_shared.pending_config = next;
                ipc_shared.have_pending_config = true;
            }
            return {{"ok", true},
                    {"saved", narrow(cfg_write_path.wstring())},
                    {"config", applied},
                    {"applied", true}};
        }
        if (cmd == "panic") {
            std::lock_guard<std::mutex> lk(ipc_shared.mu);
            ipc_shared.panic_requested = true;
            return {{"ok", true}, {"panic", true}};
        }
        if (cmd == "rearm") {
            std::lock_guard<std::mutex> lk(ipc_shared.mu);
            ipc_shared.rearm_requested = true;
            return {{"ok", true}, {"panic", false}};
        }
        if (cmd == "stop") {
            ipc_stop.store(true);
            return {{"ok", true}, {"stopping", true}};
        }
        return {{"ok", false}, {"error", "comando desconhecido: " + cmd}};
    };
    CoreIpcServer ipc_server;
    std::string ipc_err;
    const std::wstring pipe_name = normalize_pipe_name(args.pipe);
    if (ipc_server.start(pipe_name, handle_ipc, &ipc_err)) {
        log_info(fmt("ipc .......... %s (painel onz-panel conecta; config gravado em %s)",
                     narrow(pipe_name).c_str(), narrow(cfg_write_path.wstring()).c_str()));
    } else {
        log_warn("ipc .......... falhou ao iniciar: " + ipc_err);
    }
    auto stop_requested = [&]() {
        return g_stop.load() || ipc_stop.load() ||
               (stop_event != nullptr && WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0);
    };
    const double wall_start = monotonic_ms();
    const double deadline = args.duration_seconds > 0
                                ? wall_start + static_cast<double>(args.duration_seconds) * 1000.0
                                : 0.0;

    double status_last_pub = 0.0;
    std::string status_phase = "starting";
    nlohmann::json status_target = nullptr;
    nlohmann::json status_local = nullptr;
    nlohmann::json status_world = nullptr;
    const bool world_ok = entities.world_offsets_ok();
    WorldSnapshot world_cache;
    double last_world_scan = 0.0;
    KeyFrame status_kf;
    bool status_focused = false;
    int status_sign_on = -1;
    auto publish_ipc_status = [&](bool force) {
        const double now_ms = monotonic_ms();
        if (!force && now_ms - status_last_pub < 200.0) return;
        status_last_pub = now_ms;
        using nlohmann::json;
        json s = {
            {"product", "onz-core"},
            {"version", kVersion},
            {"mode", mode},
            {"phase", status_phase},
            {"pid", static_cast<unsigned long>(GetCurrentProcessId())},
            {"game_pid", static_cast<unsigned long>(a.process.pid())},
            {"build", a.meta.build},
            {"patch_version", a.meta.patch_version},
            {"dw_build_number", a.meta.dw_build_number},
            {"offsets_root", narrow(a.offsets_root.wstring())},
            {"config_path", narrow(cfg_path.wstring())},
            {"stats_dir", narrow(stats_dir.wstring())},
            {"uptime_s", (now_ms - wall_start) / 1000.0},
            {"disk_ok", a.disk.ok},
            {"runtime_ok", a.runtime.build_ok && a.runtime.net_client_ok},
            {"focused", status_focused},
            {"sign_on_state", status_sign_on},
            {"gates",
             {{"disk", a.disk.ok},
              {"runtime", a.runtime.build_ok},
              {"build_in_memory", a.runtime.build_in_memory},
              {"net_client_ok", a.runtime.net_client_ok},
              {"in_match", status_sign_on >= kSignOnStateFull}}},
            {"keys",
             {{"aim", bindings.aim.name()},
              {"aim_mode", key_mode_name(bindings.aim.mode)},
              {"triggerbot", bindings.triggerbot.name()},
              {"triggerbot_mode", key_mode_name(bindings.triggerbot.mode)},
              {"panic", bindings.panic.name()},
              {"aim_open", status_kf.aim},
              {"trigger_open", status_kf.trigger},
              {"panic_active", keygate.panic_active()}}},
            {"target", status_target},
            {"local", status_local},
            {"world", status_world},
            {"counters", counters_to_json(report.counters)},
            {"disk_checks", json::array()},
            {"runtime_checks", json::array()},
            {"config", config_to_json(cfg)}};
        for (const auto& c : a.disk.checks) {
            s["disk_checks"].push_back({{"name", c.name}, {"ok", c.ok}, {"detail", c.detail}});
        }
        for (const auto& c : a.runtime.checks) {
            s["runtime_checks"].push_back({{"name", c.name}, {"ok", c.ok}, {"detail", c.detail}});
        }
        std::lock_guard<std::mutex> lk(ipc_shared.mu);
        ipc_shared.status = std::move(s);
    };

    // Espera a partida (signOnState FULL) se necessario, respeitando o deadline.
    int state = read_sign_on_state(reader, off, engine2);
    status_sign_on = state;
    status_phase = state >= kSignOnStateFull ? "running" : "waiting_match";
    publish_ipc_status(true);
    if (state < kSignOnStateFull) {
        log_info(fmt("aguardando ... signOnState=%d (precisa >= %d/em partida)", state, kSignOnStateFull));
        const double wait_start = monotonic_ms();
        // No modo live sem duracao (hub), espera ate a partida comecar ou o
        // hub/CS2 encerrar; dry-run/verify mantem o limite curto de 10s.
        const double wait_limit = deadline != 0.0 ? deadline : (live ? 0.0 : wait_start + 10000.0);
        while (!stop_requested() && (deadline == 0.0 || monotonic_ms() < deadline) &&
               check_process_alive(a.process)) {
            state = read_sign_on_state(reader, off, engine2);
            status_sign_on = state;
            publish_ipc_status(false);
            if (state >= kSignOnStateFull) break;
            if (wait_limit != 0.0 && monotonic_ms() >= wait_limit) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    if (state < kSignOnStateFull) {
        const bool stopped = stop_requested();
        const bool alive = check_process_alive(a.process);
        status_phase = "fora_de_partida";
        publish_ipc_status(true);
        ipc_server.stop();
        if (stop_event) CloseHandle(stop_event);
        timeEndPeriod(1);
        SetConsoleCtrlHandler(console_ctrl_handler, FALSE);
        if (stopped) {
            log_info("parada ........ solicitada antes da partida");
            return 0;
        }
        if (!alive) {
            log_error("ERRO: cs2 encerrou antes da partida");
            return 1;
        }
        log_error(fmt("ERRO: fora de partida (signOnState=%d); entre em partida para %s", state, mode.c_str()));
        return 1;
    }
    status_phase = "running";
    publish_ipc_status(true);

    int width = 0, height = 0;
    const auto refresh_dims = [&]() {
        if (const auto w = reader.read<int32_t>(engine2 + off.global_offset("dwWindowWidth")); w && *w > 0) width = *w;
        if (const auto h = reader.read<int32_t>(engine2 + off.global_offset("dwWindowHeight")); h && *h > 0) height = *h;
    };
    refresh_dims();
    if (width <= 0 || height <= 0) {
        width = 1920;
        height = 1080;
    }

    double period_ms = 1000.0 / static_cast<double>(cfg.aim.tick_hz);
    double next_tick = monotonic_ms();
    std::array<float, 16> matrix{};
    bool have_matrix = false;
    int last_target = -1;
    int dry_last_target = -1;
    double last_dims = monotonic_ms();
    double last_state = monotonic_ms();
    bool in_match = true;
    double last_log = 0.0;
    bool warned_focus = false;
    bool warned_disabled = false;
    int read_failures = 0;
    bool loop_error = false;
    std::string weapon_final = "other";
    int logged_def = -1;
    int logged_zoom = -1;
    bool logged_scoped = false;
    bool prev_focused = true;
    float sent_yaw_deg = 0.0f;    // graus efetivamente enviados no tick anterior
    float sent_pitch_deg = 0.0f;  // (alimenta o detector de override humano)

    auto release_buttons = [&](double now_ms) {
        if (scope.right_down()) ++report.counters.scope_releases;
        if (trigger.holding()) ++report.counters.trigger_releases;
        scope.cancel(mouse, now_ms);
        trigger.reset(mouse);
        if (mouse.any_down()) (void)mouse.release_all();
    };

    auto apply_runtime_config = [&](const Config& next_cfg, const char* source) -> bool {
        KeyBindings new_bindings = bindings;
        if (live) {
            std::string kerr;
            if (!parse_key_bindings(next_cfg.keys.aim, next_cfg.keys.aim_mode, next_cfg.keys.triggerbot,
                                    next_cfg.keys.triggerbot_mode, next_cfg.keys.panic, new_bindings, kerr)) {
                log_warn(fmt("config ....... recarga ignorada (%s): keybinds invalidas: %s", source, kerr.c_str()));
                return false;
            }
        }
        cfg = next_cfg;
        tcfg = cfg.aim.target;
        const MouseSensitivity new_sens = effective_sensitivity(cfg.mouse);
        if (new_sens.valid()) sens = new_sens;
        period_ms = 1000.0 / static_cast<double>(cfg.aim.tick_hz);
        if (live) {
            bindings = new_bindings;
            const bool was_panic = keygate.panic_active();
            keygate.reset();
            keygate.set_panic(was_panic);
        }
        human.reconfigure(cfg.humanizer);
        override_det.configure(cfg.humanizer);
        stats_dir = resolve_stats_dir(cfg_path, std::filesystem::current_path(), cfg);
        report.fov_limit_deg = cfg.aim.target.fov_deg;
        report.bone = cfg.aim.target.bone;
        report.target_mode = target_mode_name(cfg.aim.target.mode);
        report.rcs_enabled = cfg.rcs.enabled;
        report.rcs_strength = cfg.rcs.strength;
        report.scope_mode = scope_mode_name(cfg.scope.mode);
        report.triggerbot_enabled = cfg.triggerbot.enabled;
        report.visible_only = cfg.aim.target.visible_only;
        report.bone_mix = cfg.aim.target.bone_mix_enabled;
        report.lock_stop_only = cfg.humanizer.lock_stop_only;
        report.override_enabled = cfg.humanizer.override_enabled;
        report.respect_manual = cfg.scope.respect_manual;
        log_info(fmt("config ....... atualizado em runtime via %s (fov=%.1fdeg aliados=%s visivel=%s osso=%s "
                     "tick=%.0fHz rcs=%s scope=%s triggerbot=%s)",
                     source, cfg.aim.target.fov_deg,
                     cfg.aim.target.ignore_teammates ? "ignorados" : "incluidos",
                     cfg.aim.target.visible_only ? "sim" : "nao", bone_name(cfg.aim.target.bone), cfg.aim.tick_hz,
                     cfg.rcs.enabled ? "sim" : "nao", scope_mode_name(cfg.scope.mode),
                     cfg.triggerbot.enabled ? "sim" : "nao"));
        return true;
    };

    std::filesystem::file_time_type last_cfg_mtime{};
    {
        std::error_code mec;
        last_cfg_mtime = std::filesystem::last_write_time(cfg_write_path, mec);
        if (mec) last_cfg_mtime = {};
    }
    double last_cfg_watch = 0.0;

    try {
        while (!stop_requested()) {
            const double now = monotonic_ms();
            if (deadline != 0.0 && now >= deadline) break;
            if (!check_process_alive(a.process)) {
                log_error("ERRO: cs2.exe encerrou durante a sessao");
                break;
            }
            if (now - last_state >= 500) {
                last_state = now;
                const int s = read_sign_on_state(reader, off, engine2);
                if (s >= 0) {
                    status_sign_on = s;
                    const bool now_in_match = s >= kSignOnStateFull;
                    if (in_match && !now_in_match) {
                        in_match = false;
                        status_phase = "waiting_match";
                        log_info(fmt("fora de partida (signOnState=%d); aguardando retorno a partida", s));
                        if (live) {
                            if (!human.idle()) (void)human.abort(now, AbortReason::TargetLost);
                            lead.reset();
                            override_det.reset();
                            sent_yaw_deg = 0.0f;
                            sent_pitch_deg = 0.0f;
                            if (mouse.any_down() || scope.right_down() || trigger.holding()) release_buttons(now);
                        }
                    } else if (!in_match && now_in_match) {
                        in_match = true;
                        status_phase = "running";
                        log_info(fmt("partida retomada (signOnState=%d)", s));
                    }
                }
            }
            if (now - last_dims >= 1000) {
                last_dims = now;
                refresh_dims();
            }

            const bool focused = is_pid_foreground(a.process.pid());
            status_focused = focused;
            KeyFrame kf;
            if (live) {
                kf = poll_keys(bindings, keygate);
                status_kf = kf;
                if (!focused && prev_focused) {
                    if (!human.idle()) {
                        (void)human.abort(now, AbortReason::FocusLost);
                        ++report.counters.focus_aborts;
                        log_warn("pausa ........ CS2 fora de foco: engajamento abortado");
                    }
                    lead.reset();
                    override_det.reset();
                    sent_yaw_deg = 0.0f;
                    sent_pitch_deg = 0.0f;
                    if (mouse.any_down() || scope.right_down() || trigger.holding()) {
                        release_buttons(now);
                        log_warn("aviso ........ CS2 fora de foco: botoes soltos");
                    }
                }
                prev_focused = focused;
                if (kf.panic_toggled) {
                    if (kf.panic) {
                        ++report.counters.panic_events;
                        (void)human.abort(now, AbortReason::Panic);
                        lead.reset();
                        override_det.reset();
                        sent_yaw_deg = 0.0f;
                        sent_pitch_deg = 0.0f;
                        if (mouse.any_down() || scope.right_down() || trigger.holding()) release_buttons(now);
                        log_warn("panic ........ ativado: mira/triggerbot desarmados e botoes soltos (aperte de novo para voltar)");
                    } else {
                        log_info("panic ........ desativado: pressione a tecla de mira/triggerbot para rearmar");
                    }
                }
            } else {
                status_kf = kf;
            }

            // IPC: aplica config pendente / panic / rearm pedidos pelo painel.
            {
                Config next_cfg;
                bool have_next = false;
                bool do_panic = false;
                bool do_rearm = false;
                {
                    std::lock_guard<std::mutex> lk(ipc_shared.mu);
                    if (ipc_shared.have_pending_config) {
                        next_cfg = ipc_shared.pending_config;
                        ipc_shared.have_pending_config = false;
                        have_next = true;
                    }
                    if (ipc_shared.panic_requested) {
                        ipc_shared.panic_requested = false;
                        do_panic = true;
                    }
                    if (ipc_shared.rearm_requested) {
                        ipc_shared.rearm_requested = false;
                        do_rearm = true;
                    }
                }
                if (do_panic && live) {
                    keygate.set_panic(true);
                    kf.panic = true;
                    kf.aim = false;
                    kf.trigger = false;
                    status_kf = kf;
                    ++report.counters.panic_events;
                    (void)human.abort(now, AbortReason::Panic);
                    lead.reset();
                    override_det.reset();
                    sent_yaw_deg = 0.0f;
                    sent_pitch_deg = 0.0f;
                    if (mouse.any_down() || scope.right_down() || trigger.holding()) release_buttons(now);
                    log_warn("panic ........ ativado pelo painel: mira/triggerbot desarmados e botoes soltos");
                }
                if (do_rearm && live) {
                    keygate.set_panic(false);
                    kf.panic = false;
                    status_kf = kf;
                    log_info("panic ........ desarmado pelo painel (aperte a tecla de mira/triggerbot para rearmar)");
                }
                if (have_next) {
                    (void)apply_runtime_config(next_cfg, "painel");
                    std::error_code mec;
                    const auto mt = std::filesystem::last_write_time(cfg_write_path, mec);
                    if (!mec) last_cfg_mtime = mt;
                }
            }

            // Hub/editor externo: recarrega config/local.json se o arquivo mudou.
            if (now - last_cfg_watch >= 400) {
                last_cfg_watch = now;
                std::error_code mec;
                const auto mt = std::filesystem::last_write_time(cfg_write_path, mec);
                if (!mec && mt != last_cfg_mtime) {
                    last_cfg_mtime = mt;
                    Config loaded;
                    std::string lerr;
                    if (load_config(cfg_write_path, loaded, lerr)) {
                        (void)apply_runtime_config(loaded, "arquivo local");
                    } else {
                        log_warn("config ....... recarga ignorada (arquivo local): " + lerr);
                    }
                }
            }

            if (in_match) {
            status_phase = "running";
            const auto m = reader.read<std::array<float, 16>>(client + off.global_offset("dwViewMatrix"));
            if (m) {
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
            if (world_ok && now - last_world_scan >= 200.0) {
                last_world_scan = now;
                WorldSnapshot ws_world;
                if (entities.scan_world(ws_world, &snap)) {
                    world_cache = std::move(ws_world);
                    status_world = world_to_json(world_cache);
                }
            }
            if (!have_matrix || !have_angles || !have_players) {
                ++read_failures;
                if (live) release_buttons(now);
                goto sleep_tick;
            }

            {
                ++report.counters.ticks;
                const PawnEntity* local = snap.local();
                WeaponState ws;
                std::optional<QAngle> punch;
                if (local && local->alive) {
                    ws = entities.read_weapon_state(local->pawn);
                    punch = entities.read_view_punch(local->pawn);
                }
                const WeaponClass wc = ws.valid ? weapon_class_from_def_index(ws.def_index) : WeaponClass::Other;
                human.set_weapon(wc);
                report.counters.weapon_ticks[static_cast<int>(wc)]++;
                weapon_final = weapon_class_name(wc);
                report.weapon_final = weapon_final;

                const int wc_idx = static_cast<int>(wc);
                const bool rcs_armed = cfg.rcs.enabled && wc_idx >= 0 && wc_idx < kWeaponProfileCount &&
                                       cfg.rcs.per_weapon[static_cast<size_t>(wc_idx)];
                bool override_pause = false;
                if (live) {
                    const bool gate_open_now =
                        focused && !kf.panic &&
                        ((cfg.aim.enabled && kf.aim) || (cfg.triggerbot.enabled && kf.trigger));
                    // So detecta takeover quando a assistencia esta de fato
                    // conduzindo a mira (Moving/Correcting/Locked). Em Idle ou
                    // Reacting nada e enviado, entao mexer o mouse nao briga
                    // com o assist e nao deve pausar/abortar o engajamento.
                    const bool steering = !human.idle() && human.phase() != HumanPhase::Reacting;
                    const bool takeover =
                        override_det.update(now, view_angles, sent_yaw_deg, sent_pitch_deg, gate_open_now && steering);
                    sent_yaw_deg = 0.0f;
                    sent_pitch_deg = 0.0f;
                    if (takeover) {
                        ++report.counters.override_pauses;
                        (void)human.abort(now, AbortReason::Override);
                        lead.reset();
                        if (mouse.any_down() || scope.right_down() || trigger.holding()) release_buttons(now);
                        log_info(fmt("override ..... movimento humano detectado: assistencia pausada por %.0fms",
                                     cfg.humanizer.override_pause_ms));
                    }
                    override_pause = override_det.active(now);
                }
                const bool assist_window = live ? (focused && !kf.panic && !override_pause) : true;
                const bool aim_gate_open = live ? (kf.aim && assist_window) : true;
                const bool trigger_gate_open = live ? (kf.trigger && assist_window) : true;
                if (live && !aim_gate_open && !human.idle()) {
                    if (human.abort(now, AbortReason::KeyRelease)) {
                        ++report.counters.key_release_aborts;
                        lead.reset();
                        log_info("solta ........ engajamento abortado (tecla de mira/assistencia fechada)");
                    }
                }
                if (live && ws.valid) {
                    if (ws.def_index != logged_def) {
                        logged_def = ws.def_index;
                        logged_zoom = ws.zoom_level;
                        logged_scoped = ws.is_scoped;
                        log_info(fmt("arma ........ %s def=%d zoom=%d scoped=%s rcs=%s scope=%s",
                                     weapon_class_name(wc), ws.def_index, ws.zoom_level,
                                     ws.is_scoped ? "sim" : "nao", rcs_armed ? "sim" : "nao",
                                     scope_mode_name(cfg.scope.mode)));
                    } else if (weapon_class_is_sniper(wc) &&
                               (ws.zoom_level != logged_zoom || ws.is_scoped != logged_scoped)) {
                        logged_zoom = ws.zoom_level;
                        logged_scoped = ws.is_scoped;
                        log_info(fmt("scope ........ estado zoom=%d scoped=%s arma=%s", ws.zoom_level,
                                     ws.is_scoped ? "sim" : "nao", weapon_class_name(wc)));
                    }
                }

                const float zoom_factor = zoom_sensitivity_factor(wc, ws.zoom_level);
                const MouseSensitivity sens_tick = scale_sensitivity(sens, zoom_factor);

                // RCS por delta de punch (m_vecCsViewPunchAngle).
                RcsStep rstep;
                if (live) {
                    const bool rcs_armed_tick = rcs_armed && assist_window;
                    rstep = rcs.update(now, wc, ws.shots_fired, punch, rcs_armed_tick, cfg.rcs);
                    if (rstep.active) ++report.counters.rcs_ticks;
                    if (rstep.just_started) {
                        ++report.counters.rcs_events;
                        rcs_acc.reset();
                        if (punch) {
                            log_info(fmt("rcs .......... inicio arma=%s punch=(pitch %+.2f yaw %+.2f) k=%.2f",
                                         weapon_class_name(wc), punch->pitch, punch->yaw, cfg.rcs.strength));
                        }
                    }
                    if (rstep.just_ended) {
                        rcs_acc.reset();
                        log_info("rcs .......... fim (recuperacao concluida/sem punch)");
                    }
                    if (rstep.compensating) {
                        if (!focused) {
                            ++report.counters.inputs_suppressed;
                        } else {
                            int dx = 0, dy = 0;
                            rcs_acc.to_counts(rstep.dyaw, rstep.dpitch, sens_tick, dx, dy);
                            if (dx != 0 || dy != 0) {
                                if (mouse.move_relative(dx, dy)) {
                                    ++report.counters.sends;
                                    ++report.counters.rcs_sends;
                                    if (sens_tick.counts_per_degree_x != 0.0f &&
                                        sens_tick.counts_per_degree_y != 0.0f) {
                                        sent_yaw_deg += static_cast<float>(dx) / sens_tick.counts_per_degree_x;
                                        sent_pitch_deg += static_cast<float>(dy) / sens_tick.counts_per_degree_y;
                                    }
                                } else {
                                    ++report.counters.send_failures;
                                }
                            }
                            report.counters.rcs_deg_sum += rstep.delta_deg;
                        }
                    }
                }

                // Angulos efetivos: com RCS armado o punch entra no calculo para o
                // humanizer nao brigar com a compensacao (view + punch = mira real).
                QAngle aim_view = view_angles;
                if (live && rcs_armed && punch.has_value()) {
                    aim_view.pitch = clampf(view_angles.pitch + punch->pitch, -89.0f, 89.0f);
                    aim_view.yaw = normalize_yaw(view_angles.yaw + punch->yaw);
                }

                const TargetView view =
                    selector.select(snap, entities, aim_view, matrix, width, height, tcfg, wc, now);
                status_target =
                    view.valid
                        ? nlohmann::json{{"valid", true},
                                         {"entity_index", view.target.entity_index},
                                         {"name", view.target.name},
                                         {"team", static_cast<int>(view.target.team)},
                                         {"team_name", team_side_name(view.target.team)},
                                         {"health", view.target.health},
                                         {"fov", view.target.fov_deg},
                                         {"dist_m", view.target.distance * 0.0254f},
                                         {"bone", bone_name(view.target.bone)},
                                         {"used_bone", view.target.used_bone},
                                         {"visible", view.target.visible},
                                         {"stuck", view.stuck},
                                         {"grace", view.grace}}
                        : nlohmann::json(nullptr);
                if (local) {
                    status_local =
                        nlohmann::json{{"health", local->health},
                                       {"alive", local->alive},
                                       {"team_name", team_side_name(local->team)},
                                       {"armor", local->has_armor ? local->armor : 0},
                                       {"has_armor", local->has_armor},
                                       {"dormant", local->dormant},
                                       {"weapon", weapon_final},
                                       {"def_index", ws.valid ? ws.def_index : 0},
                                       {"scoped", ws.is_scoped},
                                       {"zoom_level", ws.zoom_level},
                                       {"shots_fired", ws.shots_fired},
                                       {"recoil_index", ws.recoil_index_float},
                                       {"accuracy_penalty", ws.accuracy_penalty},
                                       {"punch", punch ? nlohmann::json{{"pitch", punch->pitch},
                                                                         {"yaw", punch->yaw},
                                                                         {"roll", punch->roll}}
                                                        : nlohmann::json(nullptr)}};
                } else {
                    status_local = nullptr;
                }
                if (view.unseen_skipped > 0) {
                    report.counters.visibility_denials += static_cast<uint64_t>(view.unseen_skipped);
                }
                if (view.grace) ++report.counters.visibility_grace_ticks;
                if (view.dropped_unseen) {
                    ++report.counters.visibility_drops;
                    if (!human.idle()) {
                        (void)human.abort(now, AbortReason::Visibility);
                        lead.reset();
                        log_info("visibilidade . alvo travado saiu de vista: engajamento abortado");
                    }
                }

                ScopeStep sstep;
                if (live) {
                    const bool scope_focus = focused && !kf.panic && !override_pause;
                    const bool scope_assist_armed =
                        (aim_gate_open && cfg.aim.enabled) || (trigger_gate_open && cfg.triggerbot.enabled);
                    sstep = scope.tick(now, wc, ws, view.valid, cfg.scope, mouse, scope_focus, scope_assist_armed);
                    if (sstep.armed) ++report.counters.scope_ticks;
                    if (sstep.clicked) {
                        ++report.counters.scope_clicks;
                        log_info(fmt("scope ........ clique direito arma=%s zoom=%d alvo=%s desejado=%d",
                                     weapon_class_name(wc), ws.zoom_level, view.valid ? "sim" : "nao",
                                     sstep.desired_zoom));
                    }
                    if (sstep.released) ++report.counters.scope_releases;
                    if (sstep.suppressed) ++report.counters.inputs_suppressed;
                    if (sstep.manual_override_started) {
                        ++report.counters.scope_manual_overrides;
                        log_info(fmt("scope ........ zoom manual detectado: respeitando zoom=%d por %.0fms",
                                     sstep.zoom, cfg.scope.manual_override_ms));
                    }
                }

                if (live) {
                    TriggerContext tctx;
                    tctx.snap = &snap;
                    tctx.entities = &entities;
                    tctx.local = local;
                    tctx.ws = &ws;
                    tctx.wc = wc;
                    tctx.scope_allowed = sstep.allowed;
                    tctx.focused = assist_window;
                    tctx.gate_open = trigger_gate_open;
                    tctx.user_firing = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                    tctx.now_ms = now;
                    const TriggerStep tstep = trigger.tick(tctx, cfg.triggerbot, mouse);
                    auto& tc = report.counters;
                    if (tstep.armed) ++tc.trigger_ticks;
                    if (tstep.on_target) ++tc.trigger_on_target_ticks;
                    if (tstep.denied_distance) ++tc.trigger_denied_distance;
                    if (tstep.denied_hitchance) ++tc.trigger_denied_hitchance;
                    if (tstep.denied_scope) ++tc.trigger_denied_scope;
                    if (tstep.denied_cooldown) ++tc.trigger_denied_cooldown;
                    if (tstep.denied_weapon) ++tc.trigger_denied_weapon;
                    if (tstep.denied_user) ++tc.trigger_denied_user;
                    if (tstep.fired) {
                        ++tc.trigger_fires;
                        log_info(fmt("trigger ...... disparo alvo idx=%d dist=%.1fm hitchance=%.2f arma=%s",
                                     tstep.target_entity, tstep.distance_m, tstep.hitchance,
                                     weapon_class_name(wc)));
                    }
                    if (tstep.released) ++tc.trigger_releases;
                    if (tstep.fire_failed) ++tc.send_failures;
                }

                const bool aim_allowed =
                    cfg.aim.enabled && aim_gate_open && !(live && weapon_class_is_sniper(wc) && !sstep.allowed);
                const bool have_target = view.valid && aim_allowed;
                if (have_target) {
                    ++report.counters.target_ticks;
                    if (view.target.entity_index != last_target) {
                        if (last_target != -1) ++report.counters.target_switches;
                        last_target = view.target.entity_index;
                    }
                    auto& c = report.counters;
                    c.fov_sum += view.target.fov_deg;
                    if (!c.have_fov) {
                        c.fov_min = c.fov_max = view.target.fov_deg;
                        c.have_fov = true;
                    } else {
                        if (view.target.fov_deg < c.fov_min) c.fov_min = view.target.fov_deg;
                        if (view.target.fov_deg > c.fov_max) c.fov_max = view.target.fov_deg;
                    }
                    {
                        const int bslot = BoneMixer::bone_slot(view.target.bone);
                        if (bslot >= 0 && bslot < 3) ++c.bone_ticks[bslot];
                    }

                    const float dist_m = view.target.distance * 0.0254f;  // Hammer units -> metros
                    if (!live) {
                        if (view.target.entity_index != dry_last_target || now - last_log >= 250) {
                            dry_last_target = view.target.entity_index;
                            last_log = now;
                            log_info(fmt("[dry-run] alvo idx=%d %s[%s] hp=%d fov=%.2fdeg delta=(yaw %+.2f, pitch %+.2f) tela=(%.0f,%.0f) dist=%.1fm osso=%s%s visivel=%s %s%s",
                                         view.target.entity_index, view.target.name.c_str(),
                                         team_side_name(view.target.team), view.target.health,
                                         view.target.fov_deg, view.target.delta_yaw, view.target.delta_pitch,
                                         view.target.screen.x, view.target.screen.y, dist_m,
                                         bone_name(view.target.bone), view.target.used_bone ? "" : "(fallback)",
                                         view.target.visible ? "sim" : "nao",
                                         view.stuck ? "[histerese]" : "",
                                         view.grace ? "[graca]" : ""));
                        }
                    } else {
                        human.set_bone(view.target.bone);
                        const Vec3 lead_pt = lead.predict_point(view.target.entity_index, view.target.aim_point,
                                                                view.target.velocity, view.target.has_velocity, now,
                                                                cfg.aim.lead_ms);
                        const QAngle aim_goal =
                            (local && local->has_eye) ? angles_to_point(local->eye, lead_pt) : view.target.desired;
                        const HumanStep step = human.tick(now, view.target.entity_index, aim_view,
                                                          view.target.desired, aim_goal, true, view.target.fov_deg);
                        if (step.just_acquired) {
                            const auto& cur = human.current();
                            if (now - last_log >= 100 || step.just_acquired) {
                                last_log = now;
                                log_info(fmt("engaja ....... alvo idx=%d %s[%s] hp=%d fov=%.2fdeg dist=%.1fm arma=%s osso=%s reacao=%.0fms miss=%s",
                                             view.target.entity_index, view.target.name.c_str(),
                                             team_side_name(view.target.team), view.target.health,
                                             view.target.fov_deg, dist_m, weapon_final.c_str(),
                                             bone_name(view.target.bone), cur.reaction_sampled_ms,
                                             cur.miss ? "sim(previsto)" : "nao"));
                            }
                        }
                        if (step.just_started_move) {
                            const auto& cur = human.current();
                            log_info(fmt("move ......... alvo idx=%d erro_inicial=%.2fdeg overshoot_prev=%.3fdeg tempo_prev=%.0fms",
                                         view.target.entity_index, cur.initial_error_deg, cur.overshoot_deg,
                                         cur.move_time_planned_ms));
                        }
                        if (step.just_settled) {
                            const auto& cur = human.current();
                            log_info(fmt("travado ...... alvo idx=%d reacao=%.0fms aquisicao=%.0fms erro_final=%.3fdeg passos=%.2fdeg miss=%s",
                                         view.target.entity_index, cur.reaction_ms, cur.acquire_ms,
                                         cur.final_error_deg, cur.path_deg, cur.miss ? "sim" : "nao"));
                        }
                        if (step.move && (step.dyaw != 0.0f || step.dpitch != 0.0f)) {
                            int dx = 0, dy = 0;
                            acc.to_counts(step.dyaw, step.dpitch, sens_tick, dx, dy);
                            if (dx != 0 || dy != 0) {
                                if (!focused) {
                                    ++report.counters.inputs_suppressed;
                                    if (!warned_focus) {
                                        warned_focus = true;
                                        log_warn("aviso ........ CS2 fora de foco: SendInput suprimido (foque a janela do jogo)");
                                    }
                                } else if (mouse.move_relative(dx, dy)) {
                                    ++report.counters.sends;
                                    if (sens_tick.counts_per_degree_x != 0.0f &&
                                        sens_tick.counts_per_degree_y != 0.0f) {
                                        sent_yaw_deg += static_cast<float>(dx) / sens_tick.counts_per_degree_x;
                                        sent_pitch_deg += static_cast<float>(dy) / sens_tick.counts_per_degree_y;
                                    }
                                } else {
                                    ++report.counters.send_failures;
                                }
                            }
                        }
                    }
                } else {
                    last_target = -1;
                    if (!live) {
                        if (dry_last_target != -1) {
                            dry_last_target = -1;
                            log_info("[dry-run] sem alvo no FOV");
                        }
                    } else {
                        lead.reset();
                        const HumanStep step =
                            human.tick(now, -1, aim_view, aim_view, aim_view, false, 0.0f);
                        if (step.just_ended) {
                            log_info("fim .......... engajamento encerrado (alvo saiu do FOV/morreu)");
                        }
                    }
                }
                if (live && !cfg.aim.enabled && !warned_disabled) {
                    warned_disabled = true;
                    log_warn("aviso ........ aim.enabled=false: sem movimento");
                }
            }
            } else {
                status_phase = "waiting_match";
                status_kf = KeyFrame{};
                status_target = nullptr;
                status_local = nullptr;
            }

        sleep_tick:
            if (live) {
                auto done = human.take_finished();
                if (!done.empty()) {
                    auto& dst = report.engagements;
                    dst.insert(dst.end(), std::make_move_iterator(done.begin()), std::make_move_iterator(done.end()));
                }
            }
            publish_ipc_status(false);
            next_tick += period_ms;
            const double time_now = monotonic_ms();
            if (next_tick > time_now) {
                const double remain = next_tick - time_now;
                if (remain > 0.05) {
                    std::this_thread::sleep_for(std::chrono::microseconds(static_cast<long long>(remain * 1000.0)));
                }
                while (monotonic_ms() < next_tick) {
                    std::this_thread::yield();
                }
            } else if (time_now - next_tick > period_ms * 4.0) {
                next_tick = time_now;
            } else {
                std::this_thread::yield();
            }
        }
    } catch (const std::exception& e) {
        log_error(fmt("ERRO: excecao no loop: %s", e.what()));
        loop_error = true;
    } catch (...) {
        log_error("ERRO: excecao desconhecida no loop");
        loop_error = true;
    }
    if (live) {
        if (stop_event != nullptr && WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
            log_info("parada ........ solicitada pelo hub; soltando botoes");
        } else if (ipc_stop.load()) {
            log_info("parada ........ solicitada pelo painel; soltando botoes");
        }
        release_buttons(monotonic_ms());
    }
    (void)mouse.release_all();
    if (stop_event) CloseHandle(stop_event);
    timeEndPeriod(1);
    SetConsoleCtrlHandler(console_ctrl_handler, FALSE);

    const double wall_end = monotonic_ms();
    if (!human.idle()) (void)human.abort(wall_end, AbortReason::SessionEnd);
    {
        auto done = human.take_finished();
        auto& dst = report.engagements;
        dst.insert(dst.end(), std::make_move_iterator(done.begin()), std::make_move_iterator(done.end()));
    }
    report.ended_at = now_iso8601();
    report.duration_s = static_cast<double>(wall_end - wall_start) / 1000.0;
    report.weapon_final = weapon_final;

    status_phase = "ended";
    status_target = nullptr;
    status_local = nullptr;
    status_world = nullptr;
    publish_ipc_status(true);
    ipc_server.stop();
    std::string stats_err;
    const auto last_path = write_session_stats(stats_dir, report, stats_err);
    log_info("");
    log_info(format_stats_line(report));
    log_info(fmt("sessao fim ... %.1fs ticks=%llu falhas_leitura=%d alvos=%llu sends=%llu send_fail=%llu suprimidos=%llu rcs_sends=%llu scope_cliques=%llu scope_manuais=%llu trigger_disparos=%llu panic=%llu override=%llu key_release=%llu foco=%llu visibilidade_negados=%llu quedas=%llu",
                 report.duration_s, static_cast<unsigned long long>(report.counters.ticks), read_failures,
                 static_cast<unsigned long long>(report.counters.target_ticks),
                 static_cast<unsigned long long>(report.counters.sends),
                 static_cast<unsigned long long>(report.counters.send_failures),
                 static_cast<unsigned long long>(report.counters.inputs_suppressed),
                 static_cast<unsigned long long>(report.counters.rcs_sends),
                 static_cast<unsigned long long>(report.counters.scope_clicks),
                 static_cast<unsigned long long>(report.counters.scope_manual_overrides),
                 static_cast<unsigned long long>(report.counters.trigger_fires),
                 static_cast<unsigned long long>(report.counters.panic_events),
                 static_cast<unsigned long long>(report.counters.override_pauses),
                 static_cast<unsigned long long>(report.counters.key_release_aborts),
                 static_cast<unsigned long long>(report.counters.focus_aborts),
                 static_cast<unsigned long long>(report.counters.visibility_denials),
                 static_cast<unsigned long long>(report.counters.visibility_drops)));
    if (!stats_err.empty()) {
        log_warn("stats ........ falha ao gravar: " + stats_err);
    } else {
        log_info(fmt("stats ........ %s", narrow(last_path.wstring()).c_str()));
    }
    return loop_error ? 1 : 0;
}

int cmd_calibrate(const Args& args) {
    Attachment a;
    std::string err;
    if (!attach(args, a, err, false)) {
        log_error("ERRO: " + err);
        return 1;
    }
    Config cfg;
    std::filesystem::path cfg_path;
    load_config_for_run(args, cfg, cfg_path);
    const std::filesystem::path write_path =
        resolve_write_config_path(exe_dir(), std::filesystem::current_path(), args.config_path);

    UsermodeReader reader(a.process.handle());
    const int state = read_sign_on_state(reader, a.offsets, a.engine2.base);
    if (state < kSignOnStateFull) {
        log_error(fmt("ERRO: calibracao exige partida em andamento (signOnState=%d)", state));
        return 1;
    }
    log_info(fmt("calibra ...... alvo pid=%lu; enviando pulsos relativos com o CS2 em foco", a.process.pid()));
    SendInputMouse mouse;
    CalibrationResult res;
    {
        SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
        res = calibrate_mouse(reader, a.offsets, a.client.base, a.process.pid(), mouse);
        SetConsoleCtrlHandler(console_ctrl_handler, FALSE);
    }
    for (size_t i = 0; i < res.yaw_samples.size(); ++i) {
        const auto& s = res.yaw_samples[i];
        log_info(fmt("  yaw   #%zu: %+.0f counts -> %+.2fdeg = %+.3f counts/deg", i + 1, s.counts, s.delta_deg,
                     s.counts_per_degree));
    }
    for (size_t i = 0; i < res.pitch_samples.size(); ++i) {
        const auto& s = res.pitch_samples[i];
        log_info(fmt("  pitch #%zu: %+.0f counts -> %+.2fdeg = %+.3f counts/deg", i + 1, s.counts, s.delta_deg,
                     s.counts_per_degree));
    }
    if (!res.ok) {
        log_error("CALIBRACAO FALHOU: " + res.detail);
        return 1;
    }
    log_info("resultado .... " + res.detail);
    log_info(fmt("aceite ....... giro previsto=%.1fdeg medido=%.2fdeg erro=%.2fdeg (tolerancia 0.75deg)", res.test_expected_deg,
                 res.test_actual_deg, res.test_error_deg));

    cfg.mouse.counts_per_degree_x = res.cpd_x;
    cfg.mouse.counts_per_degree_y = res.cpd_y;
    cfg.mouse.calibrated = true;
    cfg.mouse.calibrated_at = now_iso8601();
    cfg.mouse.calibration_build = a.meta.build;
    std::string save_err;
    if (!save_config(write_path, cfg, save_err)) {
        log_error("ERRO: calibracao medida mas config nao foi gravado: " + save_err);
        return 1;
    }
    log_info(fmt("config ....... gravado %s (cpd_x=%.3f cpd_y=%.3f calibrado=%s)", narrow(write_path.wstring()).c_str(),
                 res.cpd_x, res.cpd_y, cfg.mouse.calibrated_at.c_str()));
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    Args args;
    std::string err;
    if (!parse_args(argc, argv, args, err)) {
        log_error("ERRO: " + err);
        return 2;
    }
    if (args.command == "help") {
        print_banner();
        print_usage();
        return 0;
    }
    if (args.command == "version") return cmd_version(args);
    if (args.command == "attach") return cmd_attach(args);
    if (args.command == "verify") return cmd_verify(args);
    if (args.command == "dry-run") return cmd_run(args, false);
    if (args.command == "run") return cmd_run(args, true);
    if (args.command == "calibrate") return cmd_calibrate(args);
    if (args.command == "stats") return cmd_stats(args);
    print_usage();
    return 2;
}
