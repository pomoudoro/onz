#pragma once

#include "core/aim/aim.hpp"
#include "core/human/human.hpp"
#include "core/target/target.hpp"

#include <nlohmann/json.hpp>

#include <array>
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

enum class ScopeMode {
    Auto,     // autoscope: alterna botao direito para o zoom alvo enquanto ha alvo
    Scope,    // so mira/dispara com luneta aberta (nao pressiona botao direito)
    Noscope,  // nunca pressiona botao direito; mira/dispara no estado atual
};

const char* scope_mode_name(ScopeMode mode);
bool parse_scope_mode(const std::string& s, ScopeMode& out);

struct RcsSettings {
    bool enabled = true;
    float strength = 1.0f;       // k: fracao do delta de punch compensada
    float max_step_deg = 15.0f;  // clamp por eixo por tick (seguranca)
    float tail_ms = 400.0f;      // continua compensando a recuperacao do punch apos a rajada
    std::array<bool, kWeaponProfileCount> per_weapon{};
};

struct ScopeSettings {
    ScopeMode mode = ScopeMode::Auto;
    int zoom = 1;                    // 1 ou 2
    float toggle_cooldown_ms = 300.0f;  // CS2 ignora 2o toggle < ~255ms depois do primeiro
    float hold_ms = 50.0f;              // RIGHTDOWN->RIGHTUP; CS2 aplica o zoom na soltura
    float release_ms = 250.0f;       // debounce antes de desfazer a luneta sem alvo
    bool respect_manual = true;      // respeita zoom escolhido manualmente pelo usuario
    float manual_override_ms = 1500.0f;  // quanto tempo nao briga com o zoom manual
};

struct TriggerbotSettings {
    bool enabled = false;  // default desligado
    float delay_ms = 35.0f;
    float hold_ms = 25.0f;
    float cooldown_ms = 120.0f;
    float max_distance_m = 60.0f;   // 0 = sem limite
    float min_hitchance = 0.70f;    // 0..1
    float accuracy_zero = 0.25f;    // m_fAccuracyPenalty que zera o hitchance aproximado
    bool defer_when_user_firing = true;  // nao injeta clique se o botao esquerdo fisico esta pressionado
};

struct KeySettings {
    std::string aim = "xbutton2";
    std::string aim_mode = "hold";
    std::string triggerbot = "xbutton1";
    std::string triggerbot_mode = "hold";
    std::string panic = "end";
};

struct StatsSettings {
    std::string dir = "stats";
};

struct Config {
    int version = 5;
    AimSettings aim;
    MouseSettings mouse;
    HumanizerConfig humanizer;
    RcsSettings rcs;
    ScopeSettings scope;
    TriggerbotSettings triggerbot;
    KeySettings keys;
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
// Resolve um preset por nome (config/presets/<nome>.json) ou caminho direto.
std::filesystem::path resolve_preset_path(const std::filesystem::path& exe_dir, const std::filesystem::path& cwd,
                                          const std::string& name);
bool load_config(const std::filesystem::path& path, Config& out, std::string& err);
bool save_config(const std::filesystem::path& path, const Config& cfg, std::string& err);

// JSON canonico do config (mesmo schema de save_config) e parser com as
// mesmas regras/migracoes/clamps de load_config. Usado pelo IPC do painel
// (core dono do config) e pelos testes de roundtrip.
nlohmann::json config_to_json(const Config& cfg);
bool config_from_json(const nlohmann::json& j, Config& out, std::string& err);

std::filesystem::path resolve_stats_dir(const std::filesystem::path& config_path, const std::filesystem::path& cwd,
                                        const Config& cfg);

MouseSensitivity effective_sensitivity(const MouseSettings& m);
std::string now_iso8601();
const char* bone_name(int bone);
int parse_bone(const std::string& name, bool* ok = nullptr);

}  // namespace onz
