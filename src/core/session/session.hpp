#pragma once

#include "core/gate/gate.hpp"
#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"
#include "core/proc/proc.hpp"

#include <windows.h>

#include <cstdint>
#include <filesystem>
#include <string>

namespace onz {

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

// Anexa read-only ao cs2.exe (pid especifico ou primeiro encontrado), carrega
// offsets e roda os dois gates (disco + runtime). Nunca abre com direitos de
// escrita. Loga o mesmo cabecalho usado pelo onz-core e pelo onz-panel.
bool attach_game(DWORD pid, const std::string& offsets_dir, bool verbose, Attachment& a, std::string& err);

bool check_process_alive(const ProcessHandle& p);
int read_sign_on_state(const IMemoryReader& reader, const Offsets& offsets, uintptr_t engine2_base);

}  // namespace onz
