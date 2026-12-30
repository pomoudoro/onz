#include "core/session/session.hpp"

#include "core/common.hpp"

#include <vector>

namespace onz {

namespace {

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

}  // namespace

bool attach_game(DWORD pid_arg, const std::string& offsets_dir, bool verbose, Attachment& a, std::string& err) {
    // 1) offsets/build do disco
    a.offsets_root = resolve_offsets_root(exe_dir(), offsets_dir, err);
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
    if (pid_arg != 0) {
        pids.push_back(pid_arg);
    } else {
        pids = find_pids(L"cs2.exe", err);
        if (!err.empty()) return false;
        if (pids.empty()) {
            err = "cs2.exe nao encontrado (abra o jogo primeiro ou passe --pid)";
            return false;
        }
    }
    if (pid_arg != 0) {
        // confirma que o PID e cs2.exe
        std::string list_err;
        const auto cs2_pids = find_pids(L"cs2.exe", list_err);
        bool is_cs2 = false;
        for (const DWORD p : cs2_pids) {
            if (p == pid_arg) is_cs2 = true;
        }
        if (!is_cs2) {
            err = fmt("pid %lu nao corresponde a um cs2.exe em execucao", pid_arg);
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
    if (verbose) print_disk_gate(a.disk);
    if (!a.disk.ok) {
        err = "gate de disco falhou: binarios/steam.inf nao batem com build.json — recusando ler memoria";
        return false;
    }

    // 5) gate de runtime (dwBuildNumber + signOnState)
    UsermodeReader reader(a.process.handle());
    a.runtime = run_runtime_gate(reader, a.engine2.base, a.meta.build, a.meta.dw_build_number, a.offsets);
    log_info(fmt("runtime gate . build %s   signOnState=%d%s", a.runtime.build_ok ? "ok" : "FALHOU",
                 a.runtime.sign_on_state, a.runtime.in_match ? " (em partida)" : " (fora de partida)"));
    if (verbose) print_runtime_gate(a.runtime);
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

int read_sign_on_state(const IMemoryReader& reader, const Offsets& offsets, uintptr_t engine2_base) {
    const uint32_t client_off = offsets.global_offset("dwNetworkGameClient");
    const uint32_t state_off = offsets.field_offset("dwNetworkGameClient_signOnState");
    if (client_off == Offsets::kMissing || state_off == Offsets::kMissing) return -1;
    const auto ptr = reader.read_pointer(engine2_base + client_off);
    if (!ptr) return -1;
    const auto st = reader.read<int32_t>(*ptr + state_off);
    return st ? *st : -1;
}

}  // namespace onz
