#pragma once

#include <windows.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace onz {

// Direitos usados em todo o produto: leitura + consulta limitada. Nunca escrita.
inline constexpr DWORD kProcessAccess = PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION;

class ProcessHandle {
public:
    ProcessHandle() = default;
    ~ProcessHandle();

    ProcessHandle(const ProcessHandle&) = delete;
    ProcessHandle& operator=(const ProcessHandle&) = delete;
    ProcessHandle(ProcessHandle&& other) noexcept;
    ProcessHandle& operator=(ProcessHandle&& other) noexcept;

    void close();
    bool valid() const { return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE; }
    HANDLE handle() const { return handle_; }
    DWORD pid() const { return pid_; }
    const std::wstring& exe_path() const { return exe_path_; }

    bool adopt(DWORD pid, HANDLE handle, std::wstring exe_path);

private:
    DWORD pid_ = 0;
    HANDLE handle_ = nullptr;
    std::wstring exe_path_;
};

struct ModuleInfo {
    std::wstring name;
    uintptr_t base = 0;
    uint32_t size = 0;
    std::wstring path;
};

// Lista os PIDs de processos cujo nome de imagem casa (case-insensitive).
std::vector<DWORD> find_pids(const std::wstring& exe_name, std::string& err);

// Abre o processo com kProcessAccess (nunca inclui direitos de escrita).
bool open_process(DWORD pid, ProcessHandle& out, std::string& err);

// Enumera modulos carregados (EnumProcessModulesEx, fallback ToolHelp32).
bool enum_modules(HANDLE process, std::vector<ModuleInfo>& out, std::string& err);

// Localiza um modulo pelo nome (case-insensitive).
bool find_module(HANDLE process, const std::wstring& module_name, ModuleInfo& out, std::string& err);

// Raiz da instalacao do CS2 a partir do caminho de cs2.exe
// (<game>/bin/win64/cs2.exe -> <game>).
std::filesystem::path game_root_from_exe(const std::filesystem::path& cs2_exe);

}  // namespace onz
