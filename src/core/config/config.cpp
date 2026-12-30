#include "core/config/config.hpp"

#include "core/common.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <system_error>

namespace onz {

using nlohmann::json;

namespace {

HumanParams default_params() { return HumanParams{}; }

void set_reaction(HumanParams& p, float mean, float ease, float jitter, float overshoot, float stop, float miss,
                  float per_deg = 14.0f, float base_ms = 60.0f) {
    p.reaction_ms = mean;
    p.ease = ease;
    p.jitter_deg = jitter;
    p.overshoot_pct = overshoot;
    p.stop_radius_deg = stop;
    p.miss_pct = miss;
    p.move_time_per_deg_ms = per_deg;
    p.move_time_base_ms = base_ms;
}

HumanParams params_from_json(const json& j, const HumanParams& def) {
    HumanParams p = def;
    if (!j.is_object()) return p;
    auto getf = [&](const char* key, float& dst) {
        if (j.contains(key) && j[key].is_number()) dst = j[key].get<float>();
    };
    getf("reaction_ms", p.reaction_ms);
    getf("reaction_min_ms", p.reaction_min_ms);
    getf("reaction_max_ms", p.reaction_max_ms);
    getf("ease", p.ease);
    getf("jitter_deg", p.jitter_deg);
    getf("overshoot_pct", p.overshoot_pct);
    getf("stop_radius_deg", p.stop_radius_deg);
    getf("miss_pct", p.miss_pct);
    getf("move_time_base_ms", p.move_time_base_ms);
    getf("move_time_per_deg_ms", p.move_time_per_deg_ms);
    getf("move_time_min_ms", p.move_time_min_ms);
    getf("move_time_max_ms", p.move_time_max_ms);
    return p;
}

json params_to_json(const HumanParams& p) {
    return json{{"reaction_ms", p.reaction_ms},       {"reaction_min_ms", p.reaction_min_ms},
                {"reaction_max_ms", p.reaction_max_ms}, {"ease", p.ease},
                {"jitter_deg", p.jitter_deg},          {"overshoot_pct", p.overshoot_pct},
                {"stop_radius_deg", p.stop_radius_deg}, {"miss_pct", p.miss_pct},
                {"move_time_base_ms", p.move_time_base_ms}, {"move_time_per_deg_ms", p.move_time_per_deg_ms},
                {"move_time_min_ms", p.move_time_min_ms}, {"move_time_max_ms", p.move_time_max_ms}};
}

const char* kWeaponKeys[kWeaponProfileCount] = {"ak", "m4", "awp", "ssg", "pistol"};

}  // namespace

Config make_default_config() {
    Config c;
    c.version = 2;
    c.aim.enabled = true;
    c.aim.tick_hz = 125.0f;
    c.aim.lead_ms = 20.0f;
    c.aim.target.fov_deg = 8.0f;
    c.aim.target.bone = kBoneHead;
    c.aim.target.mode = TargetMode::Crosshair;
    c.aim.target.hysteresis = 1.35f;
    c.aim.target.hysteresis_margin_deg = 0.75f;
    c.aim.target.distance_switch_ratio = 0.85f;
    c.aim.target.hp_switch_margin = 15;
    c.aim.target.ignore_teammates = true;

    c.mouse.sensitivity = 2.0f;
    c.mouse.m_yaw = 0.022f;
    c.mouse.m_pitch = 0.022f;

    c.humanizer.seed = 0;
    c.humanizer.lost_grace_ms = 150.0f;
    c.humanizer.correction_gain = 0.55f;
    c.humanizer.base = default_params();
    const HumanParams base = c.humanizer.base;

    // Perfil por arma (humanizer v2 / precisao): reacao 150-300 ms, ease
    // ease-out, jitter inicial que decai ate zero, overshoot %, stop radius
    // apertado, miss 0% (mira converge no ponto real).
    HumanParams ak = base;
    set_reaction(ak, 180.0f, 4.0f, 0.35f, 2.0f, 0.12f, 0.0f);
    HumanParams m4 = base;
    set_reaction(m4, 175.0f, 4.2f, 0.32f, 2.0f, 0.12f, 0.0f);
    HumanParams awp = base;
    set_reaction(awp, 230.0f, 5.0f, 0.18f, 1.5f, 0.10f, 0.0f, 16.0f, 65.0f);
    HumanParams ssg = base;
    set_reaction(ssg, 210.0f, 4.5f, 0.20f, 1.5f, 0.10f, 0.0f, 15.0f, 62.0f);
    HumanParams pistol = base;
    set_reaction(pistol, 165.0f, 3.5f, 0.40f, 2.5f, 0.15f, 0.0f, 12.0f, 55.0f);
    c.humanizer.per_weapon = {ak, m4, awp, ssg, pistol};
    c.stats.dir = "stats";
    return c;
}

const char* bone_name(int bone) {
    switch (bone) {
        case kBoneHead: return "head";
        case kBoneNeck: return "neck";
        case kBoneChest: return "chest";
        default: return "head";
    }
}

int parse_bone(const std::string& name, bool* ok) {
    const std::string v = lower(trim(name));
    if (v == "head" || v == "cabeca" || v == "cabeca_7") {
        if (ok) *ok = true;
        return kBoneHead;
    }
    if (v == "neck" || v == "pescoco") {
        if (ok) *ok = true;
        return kBoneNeck;
    }
    if (v == "chest" || v == "peito" || v == "torax") {
        if (ok) *ok = true;
        return kBoneChest;
    }
    if (ok) *ok = false;
    return kBoneHead;
}

MouseSensitivity effective_sensitivity(const MouseSettings& m) {
    if (m.calibrated && m.counts_per_degree_x != 0.0f && m.counts_per_degree_y != 0.0f) {
        MouseSensitivity s;
        s.counts_per_degree_x = m.counts_per_degree_x;
        s.counts_per_degree_y = m.counts_per_degree_y;
        return s;
    }
    return MouseSensitivity::from_cs(m.sensitivity, m.m_yaw, m.m_pitch);
}

std::string now_iso8601() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    gmtime_s(&tm, &t);
    char buf[32]{};
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

namespace {

std::string env_override_path(const char* name) {
    char* env = nullptr;
    size_t env_len = 0;
    if (_dupenv_s(&env, &env_len, name) == 0 && env != nullptr) {
        std::string value = env;
        std::free(env);
        return value;
    }
    return {};
}

// Procura a pasta config/ (que contem default.json) subindo a partir de dir.
std::filesystem::path find_config_dir(std::filesystem::path dir) {
    std::error_code ec;
    for (int i = 0; i < 8 && !dir.empty(); ++i) {
        if (std::filesystem::is_regular_file(dir / "config" / "default.json", ec)) return dir / "config";
        const auto parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

std::filesystem::path find_repo_config_dir(std::filesystem::path dir) {
    std::error_code ec;
    for (int i = 0; i < 8 && !dir.empty(); ++i) {
        if (std::filesystem::is_directory(dir / "offsets" / "builds", ec)) return dir / "config";
        const auto parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

}  // namespace

std::filesystem::path resolve_config_path(const std::filesystem::path& exe_dir, const std::filesystem::path& cwd,
                                          const std::string& override_path) {
    if (!override_path.empty()) return std::filesystem::path(widen(override_path));
    if (const auto env = env_override_path("ONZ_CONFIG"); !env.empty()) return std::filesystem::path(widen(env));

    std::error_code ec;
    for (const auto& base : {exe_dir, cwd}) {
        const auto dir = find_config_dir(base);
        if (!dir.empty()) {
            const auto local = dir / "local.json";
            if (std::filesystem::is_regular_file(local, ec)) return local;
            return dir / "default.json";
        }
    }
    for (const auto& base : {exe_dir, cwd}) {
        const auto dir = find_repo_config_dir(base);
        if (!dir.empty()) return dir / "default.json";
    }
    return cwd / "config" / "default.json";
}

std::filesystem::path resolve_write_config_path(const std::filesystem::path& exe_dir, const std::filesystem::path& cwd,
                                                const std::string& override_path) {
    if (!override_path.empty()) return std::filesystem::path(widen(override_path));
    if (const auto env = env_override_path("ONZ_CONFIG"); !env.empty()) return std::filesystem::path(widen(env));
    for (const auto& base : {exe_dir, cwd}) {
        const auto dir = find_config_dir(base);
        if (!dir.empty()) return dir / "local.json";
    }
    for (const auto& base : {exe_dir, cwd}) {
        const auto dir = find_repo_config_dir(base);
        if (!dir.empty()) return dir / "local.json";
    }
    return cwd / "config" / "local.json";
}

bool load_config(const std::filesystem::path& path, Config& out, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = "config nao encontrado: " + narrow(path.wstring());
        return false;
    }
    json j;
    try {
        in >> j;
    } catch (const std::exception& e) {
        err = fmt("JSON invalido em %s: %s", narrow(path.wstring()).c_str(), e.what());
        return false;
    }
    try {
        Config c = make_default_config();  // v2
        const int src_version = j.value("version", 1);
        if (j.contains("aim") && j["aim"].is_object()) {
            const auto& a = j["aim"];
            c.aim.enabled = a.value("enabled", c.aim.enabled);
            c.aim.tick_hz = a.value("tick_hz", c.aim.tick_hz);
            c.aim.lead_ms = a.value("lead_ms", c.aim.lead_ms);
            if (a.contains("fov_deg")) c.aim.target.fov_deg = a["fov_deg"].get<float>();
            if (a.contains("bone")) {
                bool ok = false;
                const int b = parse_bone(a["bone"].get<std::string>(), &ok);
                if (ok) c.aim.target.bone = b;
            }
            if (a.contains("target")) {
                TargetMode m;
                if (parse_target_mode(a["target"].get<std::string>(), m)) c.aim.target.mode = m;
            }
            if (a.contains("hysteresis")) c.aim.target.hysteresis = a["hysteresis"].get<float>();
            if (a.contains("hysteresis_margin_deg"))
                c.aim.target.hysteresis_margin_deg = a["hysteresis_margin_deg"].get<float>();
            if (a.contains("distance_switch_ratio"))
                c.aim.target.distance_switch_ratio = a["distance_switch_ratio"].get<float>();
            if (a.contains("hp_switch_margin"))
                c.aim.target.hp_switch_margin = a["hp_switch_margin"].get<int>();
            if (a.contains("ignore_teammates") && a["ignore_teammates"].is_boolean())
                c.aim.target.ignore_teammates = a["ignore_teammates"].get<bool>();
        }
        if (j.contains("mouse") && j["mouse"].is_object()) {
            const auto& m = j["mouse"];
            c.mouse.sensitivity = m.value("sensitivity", c.mouse.sensitivity);
            c.mouse.m_yaw = m.value("m_yaw", c.mouse.m_yaw);
            c.mouse.m_pitch = m.value("m_pitch", c.mouse.m_pitch);
            c.mouse.counts_per_degree_x = m.value("counts_per_degree_x", c.mouse.counts_per_degree_x);
            c.mouse.counts_per_degree_y = m.value("counts_per_degree_y", c.mouse.counts_per_degree_y);
            c.mouse.calibrated = m.value("calibrated", c.mouse.calibrated);
            c.mouse.calibrated_at = m.value("calibrated_at", c.mouse.calibrated_at);
            c.mouse.calibration_build = m.value("calibration_build", c.mouse.calibration_build);
        }
        // Config v1 -> v2: o bloco humanizer v1 (jitter 0.5, stop 0.4, miss 3%)
        // e descartado; os perfis novos (precisao) vem dos defaults v2.
        if (src_version >= 2 && j.contains("humanizer") && j["humanizer"].is_object()) {
            const auto& h = j["humanizer"];
            c.humanizer.seed = h.value("seed", static_cast<uint64_t>(0));
            c.humanizer.lost_grace_ms = h.value("lost_grace_ms", c.humanizer.lost_grace_ms);
            c.humanizer.correction_gain = h.value("correction_gain", c.humanizer.correction_gain);
            if (h.contains("base")) {
                c.humanizer.base = params_from_json(h["base"], c.humanizer.base);
                // Perfis ausentes/incompletos herdam o base atual.
                for (int i = 0; i < kWeaponProfileCount; ++i) {
                    const char* key = kWeaponKeys[i];
                    if (!h.contains("weapons") || !h["weapons"].contains(key)) {
                        c.humanizer.per_weapon[static_cast<size_t>(i)] = c.humanizer.base;
                    }
                }
            }
            if (h.contains("weapons") && h["weapons"].is_object()) {
                for (int i = 0; i < kWeaponProfileCount; ++i) {
                    const char* key = kWeaponKeys[i];
                    if (h["weapons"].contains(key)) {
                        c.humanizer.per_weapon[static_cast<size_t>(i)] =
                            params_from_json(h["weapons"][key], c.humanizer.per_weapon[static_cast<size_t>(i)]);
                    }
                }
            }
        }
        if (j.contains("stats") && j["stats"].is_object()) {
            c.stats.dir = j["stats"].value("dir", c.stats.dir);
        }
        if (c.aim.tick_hz < 10.0f) c.aim.tick_hz = 10.0f;
        if (c.aim.tick_hz > 500.0f) c.aim.tick_hz = 500.0f;
        if (c.aim.lead_ms < 0.0f) c.aim.lead_ms = 0.0f;
        if (c.aim.lead_ms > 150.0f) c.aim.lead_ms = 150.0f;
        if (c.aim.target.fov_deg < 0.5f) c.aim.target.fov_deg = 0.5f;
        if (c.aim.target.fov_deg > 90.0f) c.aim.target.fov_deg = 90.0f;
        if (c.aim.target.bone != kBoneHead && c.aim.target.bone != kBoneNeck && c.aim.target.bone != kBoneChest) {
            c.aim.target.bone = kBoneHead;
        }
        out = std::move(c);
        return true;
    } catch (const std::exception& e) {
        err = fmt("config invalido em %s: %s", narrow(path.wstring()).c_str(), e.what());
        return false;
    }
}

bool save_config(const std::filesystem::path& path, const Config& cfg, std::string& err) {
    try {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        json j;
        j["version"] = cfg.version;
        j["aim"] = {{"enabled", cfg.aim.enabled},
                    {"tick_hz", cfg.aim.tick_hz},
                    {"lead_ms", cfg.aim.lead_ms},
                    {"fov_deg", cfg.aim.target.fov_deg},
                    {"bone", bone_name(cfg.aim.target.bone)},
                    {"target", target_mode_name(cfg.aim.target.mode)},
                    {"hysteresis", cfg.aim.target.hysteresis},
                    {"hysteresis_margin_deg", cfg.aim.target.hysteresis_margin_deg},
                    {"distance_switch_ratio", cfg.aim.target.distance_switch_ratio},
                    {"hp_switch_margin", cfg.aim.target.hp_switch_margin},
                    {"ignore_teammates", cfg.aim.target.ignore_teammates}};
        j["mouse"] = {{"sensitivity", cfg.mouse.sensitivity},
                      {"m_yaw", cfg.mouse.m_yaw},
                      {"m_pitch", cfg.mouse.m_pitch},
                      {"counts_per_degree_x", cfg.mouse.counts_per_degree_x},
                      {"counts_per_degree_y", cfg.mouse.counts_per_degree_y},
                      {"calibrated", cfg.mouse.calibrated},
                      {"calibrated_at", cfg.mouse.calibrated_at},
                      {"calibration_build", cfg.mouse.calibration_build}};
        json weapons = json::object();
        for (int i = 0; i < kWeaponProfileCount; ++i) {
            weapons[kWeaponKeys[i]] = params_to_json(cfg.humanizer.per_weapon[static_cast<size_t>(i)]);
        }
        j["humanizer"] = {{"seed", cfg.humanizer.seed},
                          {"lost_grace_ms", cfg.humanizer.lost_grace_ms},
                          {"correction_gain", cfg.humanizer.correction_gain},
                          {"base", params_to_json(cfg.humanizer.base)},
                          {"weapons", weapons}};
        j["stats"] = {{"dir", cfg.stats.dir}};
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            err = "nao consegui escrever " + narrow(path.wstring());
            return false;
        }
        out << j.dump(2) << "\n";
        return out.good();
    } catch (const std::exception& e) {
        err = fmt("falha ao gravar config: %s", e.what());
        return false;
    }
}

std::filesystem::path resolve_stats_dir(const std::filesystem::path& config_path, const std::filesystem::path& cwd,
                                        const Config& cfg) {
    std::filesystem::path dir = std::filesystem::path(widen(cfg.stats.dir));
    if (dir.is_absolute()) return dir;
    if (!config_path.empty()) {
        const auto base = config_path.parent_path().parent_path();
        if (!base.empty()) return base / dir;
    }
    return cwd / dir;
}

}  // namespace onz
