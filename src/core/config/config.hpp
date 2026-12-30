#pragma once

#include "core/aim/aim.hpp"
#include "core/human/human.hpp"
#include "core/target/target.hpp"

#include <filesystem>
#include <string>

namespace onz {

struct AimSettings {
    bool enabled = true;
    float tick_hz = 125.0f;
    float lead_ms = 20.0f;  // predicao de movimento do alvo (0 = desliga)
    TargetConfig target;
};

struct MouseSettings {
    float sensitivity = 2.0f;
    float m_yaw = 0.022f;
    float m_pitch = 0.022f;
    float counts_per_degree_x = 0.0f;  // assinado; 0 = usar fallback teorico
    float counts_per_degree_y = 0.0f;
    bool calibrated = false;
    std::string calibrated_at;
    int calibration_build = 0;
};

struct StatsSettings {
    std::string dir = "stats";
};

struct Config {
    int version = 2;
    AimSettings aim;
    MouseSettings mouse;
    HumanizerConfig humanizer;
    StatsSettings stats;
};

Config make_default_config();

// Resolve o caminho do config para leitura: override > ONZ_CONFIG > config/local.json
// (se existir) > config/default.json, subindo a partir do exe e do cwd.
std::filesystem::path resolve_config_path(const std::filesystem::path& exe_dir, const std::filesystem::path& cwd,
                                          const std::string& override_path);
// Caminho para gravacao (--calibrate): override > ONZ_CONFIG > config/local.json.
std::filesystem::path resolve_write_config_path(const std::filesystem::path& exe_dir, const std::filesystem::path& cwd,
                                                const std::string& override_path);
bool load_config(const std::filesystem::path& path, Config& out, std::string& err);
bool save_config(const std::filesystem::path& path, const Config& cfg, std::string& err);

std::filesystem::path resolve_stats_dir(const std::filesystem::path& config_path, const std::filesystem::path& cwd,
                                        const Config& cfg);

MouseSensitivity effective_sensitivity(const MouseSettings& m);
std::string now_iso8601();
const char* bone_name(int bone);
int parse_bone(const std::string& name, bool* ok = nullptr);

}  // namespace onz
