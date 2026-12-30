#include "core/common.hpp"
#include "core/gate/gate.hpp"
#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"
#include "core/proc/proc.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

namespace {

using namespace onz;

struct Args {
    std::string command;
    DWORD pid = 0;
    std::string offsets_dir;
    int soak_seconds = 0;
    bool json = false;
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
    log_line("  --attach            anexa read-only; processa, modulos, gate de disco e runtime");
    log_line("  --verify            smoke S1.4 (gate 2 pontas + passos do games/cs2.md §8)");
    log_line("");
    log_line("Opcoes:");
    log_line("  --pid <pid>         alvo especifico (default: primeiro cs2.exe)");
    log_line("  --offsets-dir <d>   raiz offsets/ (default: sobe a partir do exe / ONZ_OFFSETS_DIR)");
    log_line("  --soak <segundos>   no --verify, mantem leitura estavel por N segundos (passo 7)");
    log_line("  --json              (--verify) imprime o resultado tambem em JSON");
    log_line("");
    log_line("Contrato: PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION + ReadProcessMemory. Sem escrita.");
}

bool parse_args(int argc, wchar_t** argv, Args& args, std::string& err) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = narrow(argv[i]);
        if (arg == "--version" || arg == "-v" || arg == "version") {
            args.command = "version";
        } else if (arg == "--help" || arg == "-h" || arg == "help") {
            args.command = "help";
        } else if (arg == "--attach") {
            args.command = "attach";
        } else if (arg == "--verify") {
            args.command = "verify";
        } else if (arg == "--dry-run" || arg == "--calibrate" || arg == "--stats") {
            args.command = arg.substr(2);
        } else if (arg == "--pid" && i + 1 < argc) {
            args.pid = static_cast<DWORD>(std::wcstoul(argv[++i], nullptr, 10));
        } else if (arg == "--offsets-dir" && i + 1 < argc) {
            args.offsets_dir = narrow(argv[++i]);
        } else if (arg == "--soak" && i + 1 < argc) {
            args.soak_seconds = std::atoi(narrow(argv[++i]).c_str());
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

struct Attachment {
    std::filesystem::path offsets_root;
    BuildMeta meta;
    Offsets offsets;
    ProcessHandle process;
    ModuleInfo client;
    ModuleInfo engine2;
    DiskGateResult disk;
    RuntimeGateResult runtime;
    std::filesystem::path game_dir;
    uint64_t reads_before = 0;
};

void print_disk_gate(const DiskGateResult& disk) {
    for (const auto& c : disk.checks) {
        log_info(fmt("  %-4s %-34s %s", c.ok ? "ok" : "FAIL", c.name.c_str(), c.detail.c_str()));
    }
}

void print_runtime_gate(const RuntimeGateResult& rt) {
    for (const auto& c : rt.checks) {
        log_info(fmt("  %-4s %-34s %s", c.ok ? "ok" : "FAIL", c.name.c_str(), c.detail.c_str()));
    }
}

bool attach(const Args& args, Attachment& a, std::string& err) {
    // 1) offsets/build do disco
    a.offsets_root = resolve_offsets_root(exe_dir(), args.offsets_dir, err);
    if (a.offsets_root.empty()) return false;
    const auto build_dir = find_latest_build_dir(a.offsets_root, err);
    if (build_dir.empty()) return false;
    if (!load_build_meta(build_dir, a.meta, err)) return false;
    if (!load_offsets(build_dir, a.meta.build, a.offsets, err)) return false;
    log_info(fmt("target ....... build %d (Patch %s, %s) dwBuildNumber %d  offsets %s", a.meta.build,
                 a.meta.patch_version.c_str(), a.meta.version_date.c_str(), a.meta.dw_build_number,
                 narrow(build_dir.wstring()).c_str()));

    // 2) processo
    std::vector<DWORD> pids;
    if (args.pid != 0) {
        pids.push_back(args.pid);
    } else {
        pids = find_pids(L"cs2.exe", err);
        if (!err.empty()) return false;
        if (pids.empty()) {
            err = "cs2.exe nao encontrado (abra o jogo primeiro ou passe --pid)";
            return false;
        }
    }
    if (args.pid != 0) {
        // confirma que o PID e cs2.exe
        std::string list_err;
        const auto cs2_pids = find_pids(L"cs2.exe", list_err);
        bool is_cs2 = false;
        for (const DWORD p : cs2_pids) {
            if (p == args.pid) is_cs2 = true;
        }
        if (!is_cs2) {
            err = fmt("pid %lu nao corresponde a um cs2.exe em execucao", args.pid);
            return false;
        }
    }
    if (!open_process(pids.front(), a.process, err)) return false;
    log_info(fmt("attach ....... ok   pid %lu   cs2.exe   (acesso 0x%lX = PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION)",
                 a.process.pid(), static_cast<unsigned long>(kProcessAccess)));
    log_info(fmt("path ......... %s", narrow(a.process.exe_path()).c_str()));

    // 3) modulos
    if (!find_module(a.process.handle(), L"client.dll", a.client, err)) return false;
    if (!find_module(a.process.handle(), L"engine2.dll", a.engine2, err)) return false;
    log_info(fmt("modules ...... client.dll base 0x%llX size 0x%X   |   engine2.dll base 0x%llX size 0x%X",
                 static_cast<unsigned long long>(a.client.base), a.client.size,
                 static_cast<unsigned long long>(a.engine2.base), a.engine2.size));

    // 4) gate de disco (antes de qualquer leitura de memoria do jogo)
    a.game_dir = game_root_from_exe(std::filesystem::path(a.process.exe_path()));
    a.disk = run_disk_gate(a.meta, a.game_dir);
    log_info(fmt("disk gate .... %s   game_dir %s", a.disk.ok ? "ok" : "FALHOU",
                 narrow(a.game_dir.wstring()).c_str()));
    print_disk_gate(a.disk);
    if (!a.disk.ok) {
        err = "gate de disco falhou: binarios/steam.inf nao batem com build.json — recusando ler memoria";
        return false;
    }

    // 5) gate de runtime (dwBuildNumber + signOnState)
    UsermodeReader reader(a.process.handle());
    a.runtime = run_runtime_gate(reader, a.engine2.base, a.meta.build, a.meta.dw_build_number, a.offsets);
    log_info(fmt("runtime gate . build %s   signOnState=%d%s", a.runtime.build_ok ? "ok" : "FALHOU",
                 a.runtime.sign_on_state, a.runtime.in_match ? " (em partida)" : " (fora de partida)"));
    print_runtime_gate(a.runtime);
    a.reads_before = reader.bytes_read();
    if (!a.runtime.build_ok) {
        err = fmt("gate de runtime falhou: dwBuildNumber em memoria (%u) != build.json dw_build_number (%d) — "
                  "recusando ler entidade",
                  a.runtime.build_in_memory, a.meta.dw_build_number);
        return false;
    }
    return true;
}

bool check_process_alive(const ProcessHandle& p) {
    DWORD code = 0;
    if (p.handle() == nullptr) return false;
    if (!GetExitCodeProcess(p.handle(), &code)) return false;
    return code == STILL_ACTIVE;
}

struct SmokeResult {
    bool pass[8]{};  // 1..7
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
    struct PawnSnap {
        uintptr_t entity = 0;
        int health = 0;
        int team = 0;
        int life_state = 0;
        bool has_origin = false;
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };
    std::vector<PawnSnap> pawns;
    {
        bool found = false;
        std::string detail = "entity list nula";
        const auto list = reader.read_pointer(client + off.global_offset("dwEntityList"));
        const uint32_t hp_off = off.field_offset("C_BaseEntity.m_iHealth");
        const uint32_t team_off = off.field_offset("C_BaseEntity.m_iTeamNum");
        const uint32_t life_off = off.field_offset("C_BaseEntity.m_lifeState");
        const uint32_t scene_off = off.field_offset("C_BaseEntity.m_pGameSceneNode");
        const uint32_t origin_off = off.field_offset("CGameSceneNode.m_vecAbsOrigin");
        if (list && *list >= UsermodeReader::kMinAddress && hp_off != Offsets::kMissing &&
            team_off != Offsets::kMissing) {
            int chunks_used = 0;
            int first_index = -1;
            for (uint32_t ci = 0; ci < 64; ++ci) {
                const auto chunk = reader.read_pointer(*list + 0x10 + static_cast<uintptr_t>(ci) * sizeof(uintptr_t));
                if (!chunk || *chunk < UsermodeReader::kMinAddress) continue;
                ++chunks_used;
                for (uint32_t slot = 0; slot < 512; ++slot) {
                    const auto entity =
                        reader.read_pointer(*chunk + static_cast<uintptr_t>(slot) * 0x70);
                    if (!entity || *entity < UsermodeReader::kMinAddress) continue;
                    const auto hp = reader.read<int32_t>(*entity + hp_off);
                    if (!hp || *hp < 1 || *hp > 100) continue;
                    const auto team = reader.read<uint8_t>(*entity + team_off);
                    if (!team || (*team != 2 && *team != 3)) continue;
                    PawnSnap snap;
                    snap.entity = *entity;
                    snap.health = *hp;
                    snap.team = *team;
                    if (life_off != Offsets::kMissing) {
                        if (const auto life = reader.read<uint8_t>(*entity + life_off)) snap.life_state = *life;
                    }
                    if (scene_off != Offsets::kMissing && origin_off != Offsets::kMissing) {
                        if (const auto scene = reader.read_pointer(*entity + scene_off)) {
                            struct Vec3 {
                                float x, y, z;
                            };
                            if (const auto o = reader.read<Vec3>(*scene + origin_off)) {
                                if (std::isfinite(o->x) && std::isfinite(o->y) && std::isfinite(o->z)) {
                                    snap.has_origin = true;
                                    snap.x = o->x;
                                    snap.y = o->y;
                                    snap.z = o->z;
                                }
                            }
                        }
                    }
                    if (first_index < 0) first_index = static_cast<int>(ci * 512 + slot);
                    pawns.push_back(snap);
                }
            }
            found = !pawns.empty();
            if (found) {
                const auto& p = pawns.front();
                detail = fmt("pawns=%zu chunks=%d primeiro=index %d health=%d team=%d lifeState=%d", pawns.size(),
                             chunks_used, first_index, p.health, p.team, p.life_state);
            } else {
                detail = fmt("nenhum pawn com health 1..100 e team 2|3 (chunks usados=%d)", chunks_used);
            }
        }
        r.pass[4] = found;
        r.detail[4] = detail;
        if (!found) r.failed = true;
    }

    // [5] dwViewMatrix projeta centro (origem + 64 em z) de algum pawn dentro da tela.
    // Layout confirmado em runtime: linhas 0,4,12 da matriz 4x4 row-major.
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
                    const float x = p.x, y = p.y, z = p.z + 64.0f;
                    const float cx = (*m)[0] * x + (*m)[1] * y + (*m)[2] * z + (*m)[3];
                    const float cy = (*m)[4] * x + (*m)[5] * y + (*m)[6] * z + (*m)[7];
                    const float cw = (*m)[12] * x + (*m)[13] * y + (*m)[14] * z + (*m)[15];
                    if (!(cw > 0.1f) || !std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cw)) continue;
                    ++in_front;
                    const float sx = static_cast<float>(*w) * 0.5f + (cx / cw) * static_cast<float>(*w) * 0.5f;
                    const float sy = static_cast<float>(*h) * 0.5f - (cy / cw) * static_cast<float>(*h) * 0.5f;
                    if (sx >= 0.0f && sx <= static_cast<float>(*w) && sy >= 0.0f && sy <= static_cast<float>(*h)) {
                        ++on_screen;
                        if (sample.empty()) {
                            sample = fmt("ex: pawn=(%.1f, %.1f, %.1f) tela=(%.1f, %.1f) cw=%.1f", p.x, p.y, p.z + 64.0f,
                                         sx, sy, cw);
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

    // [6] team do pawn local 2 ou 3
    {
        bool ok = false;
        std::string detail = "pawn local invalido";
        const uint32_t team_off = off.field_offset("C_BaseEntity.m_iTeamNum");
        if (local_ok && team_off != Offsets::kMissing) {
            const auto team = reader.read<uint8_t>(*pawn + team_off);
            if (team) {
                ok = *team == 2 || *team == 3;
                detail = fmt("team=%u", static_cast<unsigned>(*team));
            } else {
                detail = "m_iTeamNum ilegivel";
            }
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
            if (!check_process_alive(a.process)) {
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
    if (!attach(args, a, err)) {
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
    if (!attach(args, a, err)) {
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
            log_line(fmt("target: CS2 build %d (Patch %s, %s) — GPL-3.0 — escopo v0.1: 100%% mira", meta.build,
                         meta.patch_version.c_str(), meta.version_date.c_str()));
        } else {
            log_line(fmt("target: offsets nao carregados (%s)", err.c_str()));
        }
    } else {
        log_line(fmt("target: offsets nao encontrados (%s)", err.c_str()));
    }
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
    if (args.command == "dry-run" || args.command == "calibrate" || args.command == "stats") {
        log_error(fmt("--%s ainda nao implementado nesta etapa (chega em S1.5+).", args.command.c_str()));
        return 2;
    }
    print_usage();
    return 2;
}
