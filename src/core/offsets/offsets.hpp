#pragma once

#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace onz {

struct BuildFileReq {
    std::string logical;
    std::string path;  // relativo a raiz do jogo
    uint64_t size = 0;
    std::string sha256;
};

struct BuildMeta {
    int build = 0;
    int dw_build_number = 0;  // contador interno lido em runtime em dwBuildNumber
    std::string patch_version;
    int64_t client_version = 0;
    int64_t server_version = 0;
    int64_t source_revision = 0;
    std::string version_date;
    std::vector<BuildFileReq> files;
    std::unordered_map<std::string, std::string> steam_inf;

    const BuildFileReq* file(std::string_view logical) const;
};

struct GlobalOffset {
    std::string name;
    std::string module;
    uint32_t offset = 0;
    uint32_t rva = 0;
    bool verified = false;
    std::string method;
    std::string match_rva;
};

struct FieldOffset {
    std::string name;
    std::string module;
    uint32_t offset = 0;
    uint32_t size = 0;
    bool verified = false;
    std::string method;
};

struct Offsets {
    int build = 0;
    std::filesystem::path build_dir;
    std::unordered_map<std::string, GlobalOffset> globals;
    std::unordered_map<std::string, FieldOffset> fields;

    static constexpr uint32_t kMissing = std::numeric_limits<uint32_t>::max();

    const GlobalOffset* global(std::string_view name) const;
    uint32_t global_offset(std::string_view name) const;
    uint32_t field_offset(std::string_view name) const;
    bool has_field(std::string_view name) const { return fields.find(std::string(name)) != fields.end(); }
};

// Resolve a raiz .../offsets: override explicito > env ONZ_OFFSETS_DIR >
// sobe a partir do diretorio do exe (e do cwd) procurando offsets/builds/<n>/build.json.
std::filesystem::path resolve_offsets_root(const std::filesystem::path& start_dir,
                                           const std::string& override_dir, std::string& err);

// Acha a pasta de build mais recente (maior numero) com build.json em <root>/builds.
std::filesystem::path find_latest_build_dir(const std::filesystem::path& offsets_root, std::string& err);

bool load_build_meta(const std::filesystem::path& build_dir, BuildMeta& out, std::string& err);
bool load_offsets(const std::filesystem::path& build_dir, int expected_build, Offsets& out, std::string& err);

}  // namespace onz
