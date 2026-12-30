#include "core/proc/proc.hpp"

#include "core/common.hpp"

#include <psapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <vector>

namespace onz {

ProcessHandle::~ProcessHandle() {
    close();
}

ProcessHandle::ProcessHandle(ProcessHandle&& other) noexcept
    : pid_(other.pid_), handle_(other.handle_), exe_path_(std::move(other.exe_path_)) {
    other.pid_ = 0;
    other.handle_ = nullptr;
}

ProcessHandle& ProcessHandle::operator=(ProcessHandle&& other) noexcept {
    if (this != &other) {
        close();
        pid_ = other.pid_;
        handle_ = other.handle_;
        exe_path_ = std::move(other.exe_path_);
        other.pid_ = 0;
        other.handle_ = nullptr;
    }
    return *this;
}

void ProcessHandle::close() {
    if (handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(handle_);
    }
    handle_ = nullptr;
    pid_ = 0;
    exe_path_.clear();
}

bool ProcessHandle::adopt(DWORD pid, HANDLE handle, std::wstring exe_path) {
    close();
    if (handle == nullptr || handle == INVALID_HANDLE_VALUE) return false;
    pid_ = pid;
    handle_ = handle;
    exe_path_ = std::move(exe_path);
    return true;
}

std::vector<DWORD> find_pids(const std::wstring& exe_name, std::string& err) {
    std::vector<DWORD> pids;
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        err = fmt("CreateToolhelp32Snapshot falhou (erro %lu)", GetLastError());
        return pids;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snap, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, exe_name.c_str()) == 0) {
                pids.push_back(entry.th32ProcessID);
            }
        } while (Process32NextW(snap, &entry));
    }
    CloseHandle(snap);
    return pids;
}

bool open_process(DWORD pid, ProcessHandle& out, std::string& err) {
    const HANDLE handle = OpenProcess(kProcessAccess, FALSE, pid);
    if (handle == nullptr) {
        err = fmt("OpenProcess(pid=%lu, acesso=0x%lX) falhou (erro %lu)", pid,
                  static_cast<unsigned long>(kProcessAccess), GetLastError());
        return false;
    }

    std::wstring exe(MAX_PATH, L'\0');
    for (;;) {
        DWORD size = static_cast<DWORD>(exe.size());
        if (QueryFullProcessImageNameW(handle, 0, exe.data(), &size)) {
            exe.resize(size);
            break;
        }
        if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && exe.size() < 32768) {
            exe.resize(exe.size() * 2);
            continue;
        }
        exe.clear();
        break;
    }
    out.adopt(pid, handle, std::move(exe));
    return true;
}

static bool enum_modules_psapi(HANDLE process, std::vector<ModuleInfo>& out, std::string& err) {
    constexpr size_t kMaxModules = 100000;
    std::vector<HMODULE> modules(1024);
    DWORD needed = 0;
    for (;;) {
        DWORD got = 0;
        const BOOL ok = EnumProcessModulesEx(process, modules.data(),
                                             static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &got,
                                             LIST_MODULES_ALL);
        if (!ok) {
            const DWORD e = GetLastError();
            if (e == ERROR_INSUFFICIENT_BUFFER && got > 0) {
                const size_t required = static_cast<size_t>(got / sizeof(HMODULE)) + 1;
                if (required > kMaxModules) {
                    err = fmt("EnumProcessModulesEx: lista de modulos excede o limite (%zu)", required);
                    return false;
                }
                const size_t grown = std::max(required, modules.size() * 2);
                modules.resize(std::min(grown, kMaxModules));
                continue;
            }
            err = fmt("EnumProcessModulesEx falhou (erro %lu)", e);
            return false;
        }
        needed = got;
        const size_t fit_capacity = modules.size();
        if (static_cast<size_t>(needed) > fit_capacity * sizeof(HMODULE) && fit_capacity < kMaxModules) {
            const size_t required = static_cast<size_t>(needed) / sizeof(HMODULE) + 1;
            modules.resize(std::min(std::max(required, fit_capacity * 2), kMaxModules));
            continue;
        }
        break;
    }
    const size_t count = std::min<size_t>(modules.size(), needed / sizeof(HMODULE));
    out.clear();
    out.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        MODULEINFO info{};
        if (!GetModuleInformation(process, modules[i], &info, sizeof(info))) continue;
        wchar_t name[MAX_PATH]{};
        const DWORD name_len = GetModuleBaseNameW(process, modules[i], name, MAX_PATH);
        wchar_t path[MAX_PATH]{};
        const DWORD path_len = GetModuleFileNameExW(process, modules[i], path, MAX_PATH);
        ModuleInfo mi;
        mi.name.assign(name, std::min<size_t>(name_len, MAX_PATH - 1));
        mi.base = reinterpret_cast<uintptr_t>(info.lpBaseOfDll);
        mi.size = static_cast<uint32_t>(info.SizeOfImage);
        mi.path.assign(path, std::min<size_t>(path_len, MAX_PATH - 1));
        out.push_back(std::move(mi));
    }
    return true;
}

static bool enum_modules_toolhelp(DWORD pid, std::vector<ModuleInfo>& out, std::string& err) {
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) {
        err = fmt("CreateToolhelp32Snapshot(modulos) falhou (erro %lu)", GetLastError());
        return false;
    }
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    out.clear();
    if (Module32FirstW(snap, &entry)) {
        do {
            ModuleInfo mi;
            mi.name = entry.szModule;
            mi.base = reinterpret_cast<uintptr_t>(entry.modBaseAddr);
            mi.size = entry.modBaseSize;
            mi.path = entry.szExePath;
            out.push_back(std::move(mi));
        } while (Module32NextW(snap, &entry));
    }
    CloseHandle(snap);
    return !out.empty();
}

bool enum_modules(HANDLE process, std::vector<ModuleInfo>& out, std::string& err) {
    std::string psapi_err;
    if (enum_modules_psapi(process, out, psapi_err)) return true;
    std::string th_err;
    if (enum_modules_toolhelp(GetProcessId(process), out, th_err)) {
        err = fmt("%s; fallback ToolHelp32 ok (%zu modulos)", psapi_err.c_str(), out.size());
        return true;
    }
    err = fmt("%s; fallback ToolHelp32 falhou: %s", psapi_err.c_str(), th_err.c_str());
    return false;
}

bool find_module(HANDLE process, const std::wstring& module_name, ModuleInfo& out, std::string& err) {
    std::vector<ModuleInfo> modules;
    std::string enum_err;
    if (!enum_modules(process, modules, enum_err)) {
        err = enum_err;
        return false;
    }
    for (const auto& m : modules) {
        if (_wcsicmp(m.name.c_str(), module_name.c_str()) == 0) {
            out = m;
            return true;
        }
    }
    err = fmt("modulo %ls nao encontrado no processo", module_name.c_str());
    return false;
}

std::filesystem::path game_root_from_exe(const std::filesystem::path& cs2_exe) {
    // <game>/bin/win64/cs2.exe
    const auto win64 = cs2_exe.parent_path();
    const auto bin = win64.parent_path();
    const auto game = bin.parent_path();
    return game;
}

}  // namespace onz
