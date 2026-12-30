#pragma once

#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace onz {

struct GateCheck {
    std::string name;
    bool ok = false;
    std::string detail;
};

struct DiskGateResult {
    bool ok = false;
    std::filesystem::path game_dir;
    std::vector<GateCheck> checks;
};

struct RuntimeGateResult {
    bool build_ok = false;
    uint32_t build_in_memory = 0;
    bool net_client_ok = false;
    uintptr_t network_game_client = 0;
    int32_t sign_on_state = -1;
    bool in_match = false;
    std::vector<GateCheck> checks;
};

// Source: SIGNONSTATE_FULL.
inline constexpr int32_t kSignOnStateFull = 6;

bool sha256_file_hex(const std::filesystem::path& path, std::string& out_hex, std::string& err);

// Gate de disco: tamanho + sha256 de todos os arquivos do build.json contra
// a raiz do jogo + valores de csgo/steam.inf.
DiskGateResult run_disk_gate(const BuildMeta& meta, const std::filesystem::path& game_dir);

// Gate de runtime: dwBuildNumber (engine2, contador interno do engine) == expected_dw_build_number
// e dwNetworkGameClient + signOnState. expected_steam_build so entra no texto de diagnostico.
RuntimeGateResult run_runtime_gate(const IMemoryReader& reader, uintptr_t engine2_base, int expected_steam_build,
                                   int expected_dw_build_number, const Offsets& offsets);

}  // namespace onz
