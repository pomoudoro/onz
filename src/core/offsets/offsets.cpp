#include "core/offsets/offsets.hpp"

#include "core/common.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <system_error>

namespace onz {

using nlohmann::json;

namespace {

bool read_json(const std::filesystem::path& path, json& out, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = fmt("nao consegui abrir %s", narrow(path.wstring()).c_str());
        return false;
    }
    try {
        in >> out;
    } catch (const std::exception& e) {
        err = fmt("JSON invalido em %s: %s", narrow(path.wstring()).c_str(), e.what());
        return false;
    }
    return true;
}

bool has_build_json(const std::filesystem::path& offsets_root) {
    std::error_code ec;
    const auto builds = offsets_root / "builds";
    if (!std::filesystem::is_directory(builds, ec)) return false;
    for (const auto& entry : std::filesystem::directory_iterator(builds, ec)) {
        if (!entry.is_directory(ec)) continue;
        if (std::filesystem::is_regular_file(entry.path() / "build.json", ec)) return true;
    }
    return false;
}

}  // namespace

const BuildFileReq* BuildMeta::file(std::string_view logical) const {
    for (const auto& f : files) {
        if (f.logical == logical) return &f;
    }
    return nullptr;
}

const GlobalOffset* Offsets::global(std::string_view name) const {
    const auto it = globals.find(std::string(name));
    return it == globals.end() ? nullptr : &it->second;
}

uint32_t Offsets::global_offset(std::string_view name) const {
    const auto* g = global(name);
    return g ? g->offset : kMissing;
}

uint32_t Offsets::field_offset(std::string_view name) const {
    const auto it = fields.find(std::string(name));
    return it == fields.end() ? kMissing : it->second.offset;
}

std::filesystem::path resolve_offsets_root(const std::filesystem::path& start_dir,
                                           const std::string& override_dir, std::string& err) {
    auto looks_like_root = [](const std::filesystem::path& dir) {
        if (has_build_json(dir)) return true;
        // aceita tambem se apontarem direto para .../offsets/builds/<n>
        std::error_code ec;
        return std::filesystem::is_regular_file(dir / "build.json", ec) && dir.has_parent_path() &&
               dir.parent_path().filename() == "builds";
    };

    auto normalize_candidate = [&](const std::filesystem::path& candidate) -> std::filesystem::path {
        std::error_code ec;
        if (looks_like_root(candidate)) return candidate;
        if (looks_like_root(candidate / "offsets")) return candidate / "offsets";
        return {};
    };

    if (!override_dir.empty()) {
        const auto candidate = std::filesystem::path(widen(override_dir));
        const auto root = normalize_candidate(candidate);
        if (!root.empty()) return root;
        err = fmt("--offsets-dir invalido: %s (esperado <dir> com builds/<build>/build.json)",
                  override_dir.c_str());
        return {};
    }

    char* env = nullptr;
    size_t env_len = 0;
    if (_dupenv_s(&env, &env_len, "ONZ_OFFSETS_DIR") == 0 && env != nullptr) {
        const std::string env_str(env);
        std::free(env);
        if (!env_str.empty()) {
            const auto root = normalize_candidate(std::filesystem::path(widen(env_str)));
            if (!root.empty()) return root;
        }
    }

    std::vector<std::filesystem::path> starts;
    if (!start_dir.empty()) starts.push_back(start_dir);
    std::error_code ec;
    const auto cwd = std::filesystem::current_path(ec);
    if (!ec && !cwd.empty()) starts.push_back(cwd);

    for (const auto& start : starts) {
        std::filesystem::path dir = start;
        for (int depth = 0; depth < 8 && !dir.empty(); ++depth) {
            if (const auto root = normalize_candidate(dir / "offsets"); !root.empty()) return root;
            if (const auto root = normalize_candidate(dir); !root.empty()) return root;
            const auto parent = dir.parent_path();
            if (parent == dir) break;
            dir = parent;
        }
    }

    err = "pasta offsets/ nao encontrada (rode da raiz do repo ou passe --offsets-dir)";
    return {};
}

std::filesystem::path find_latest_build_dir(const std::filesystem::path& offsets_root, std::string& err) {
    std::error_code ec;
    const auto builds = offsets_root / "builds";
    if (!std::filesystem::is_directory(builds, ec)) {
        err = fmt("diretorio inexistente: %s", narrow(builds.wstring()).c_str());
        return {};
    }
    int best = -1;
    std::filesystem::path best_dir;
    for (const auto& entry : std::filesystem::directory_iterator(builds, ec)) {
        if (!entry.is_directory(ec)) continue;
        const auto name = narrow(entry.path().filename().wstring());
        if (name.empty() || !std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isdigit(c); })) {
            continue;
        }
        if (!std::filesystem::is_regular_file(entry.path() / "build.json", ec)) continue;
        const int id = std::atoi(name.c_str());
        if (id > best) {
            best = id;
            best_dir = entry.path();
        }
    }
    if (best < 0) {
        err = fmt("nenhuma build com build.json em %s", narrow(builds.wstring()).c_str());
        return {};
    }
    return best_dir;
}

bool load_build_meta(const std::filesystem::path& build_dir, BuildMeta& out, std::string& err) {
    json j;
    if (!read_json(build_dir / "build.json", j, err)) return false;
    try {
        BuildMeta meta;
        meta.build = j.at("build").get<int>();
        meta.dw_build_number = j.value("dw_build_number", 0);
        meta.patch_version = j.value("patch_version", std::string{});
        meta.client_version = j.value("client_version", int64_t{0});
        meta.server_version = j.value("server_version", int64_t{0});
        meta.source_revision = j.value("source_revision", int64_t{0});
        meta.version_date = j.value("version_date", std::string{});
        for (const auto& f : j.at("files")) {
            BuildFileReq req;
            req.logical = f.at("logical").get<std::string>();
            req.path = f.at("path").get<std::string>();
            req.size = f.at("size").get<uint64_t>();
            req.sha256 = f.at("sha256").get<std::string>();
            meta.files.push_back(std::move(req));
        }
        if (j.contains("steam_inf") && j["steam_inf"].is_object()) {
            for (auto it = j["steam_inf"].begin(); it != j["steam_inf"].end(); ++it) {
                meta.steam_inf[it.key()] = it.value().get<std::string>();
            }
        }
        if (meta.build <= 0 || meta.files.empty() || meta.dw_build_number <= 0) {
            err = "build.json sem build, dw_build_number ou files";
            return false;
        }
        out = std::move(meta);
        return true;
    } catch (const std::exception& e) {
        err = fmt("build.json com campos ausentes/invalidos: %s", e.what());
        return false;
    }
}

bool load_offsets(const std::filesystem::path& build_dir, int expected_build, Offsets& out, std::string& err) {
    json j;
    if (!read_json(build_dir / "offsets.json", j, err)) return false;
    try {
        Offsets offsets;
        offsets.build = j.at("build").get<int>();
        offsets.build_dir = build_dir;
        if (offsets.build != expected_build) {
            err = fmt("offsets.json declara build %d, esperado %d", offsets.build, expected_build);
            return false;
        }
        for (auto it = j.at("globals").begin(); it != j.at("globals").end(); ++it) {
            const auto& g = it.value();
            GlobalOffset go;
            go.name = it.key();
            go.module = g.at("module").get<std::string>();
            go.offset = static_cast<uint32_t>(g.at("offset").get<uint64_t>());
            go.rva = g.contains("rva") ? static_cast<uint32_t>(std::stoul(g.at("rva").get<std::string>(), nullptr, 16)) : 0;
            go.verified = g.value("verified", false);
            go.method = g.value("method", std::string{});
            go.match_rva = g.value("match_rva", std::string{});
            if (!go.verified) {
                err = fmt("global %s nao verificado no offsets.json", go.name.c_str());
                return false;
            }
            if (go.offset == 0 || go.module.empty()) {
                err = fmt("global %s invalido (offset=0 ou modulo vazio)", go.name.c_str());
                return false;
            }
            offsets.globals.emplace(go.name, std::move(go));
        }
        for (auto it = j.at("fields").begin(); it != j.at("fields").end(); ++it) {
            const auto& f = it.value();
            FieldOffset fo;
            fo.name = it.key();
            fo.module = f.value("module", std::string{});
            fo.offset = static_cast<uint32_t>(f.at("offset").get<uint64_t>());
            fo.size = f.value("size", 0);
            fo.verified = f.value("verified", false);
            fo.method = f.value("method", std::string{});
            if (!fo.verified) {
                err = fmt("campo %s nao verificado no offsets.json", fo.name.c_str());
                return false;
            }
            offsets.fields.emplace(fo.name, std::move(fo));
        }
        out = std::move(offsets);
        return true;
    } catch (const std::exception& e) {
        err = fmt("offsets.json com campos ausentes/invalidos: %s", e.what());
        return false;
    }
}

}  // namespace onz
