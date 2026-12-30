#pragma once

#include "core/human/human.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace onz {

struct SessionCounters {
    uint64_t ticks = 0;
    uint64_t target_ticks = 0;
    uint64_t target_switches = 0;
    uint64_t sends = 0;
    uint64_t send_failures = 0;
    uint64_t inputs_suppressed = 0;
    uint64_t weapon_ticks[kWeaponProfileCount + 1] = {};  // AK..Deagle + Other
    double fov_sum = 0.0;
    float fov_min = 0.0f;
    float fov_max = 0.0f;
    bool have_fov = false;
    uint64_t bone_ticks[3] = {};  // head, neck, chest (osso efetivamente mirado)

    // Keybinds / safety (v4)
    uint64_t key_release_aborts = 0;
    uint64_t focus_aborts = 0;
    uint64_t panic_events = 0;
    uint64_t override_pauses = 0;
    uint64_t visibility_denials = 0;
    uint64_t visibility_grace_ticks = 0;
    uint64_t visibility_drops = 0;

    // RCS (punch / m_vecCsViewPunchAngle)
    uint64_t rcs_ticks = 0;
    uint64_t rcs_events = 0;
    uint64_t rcs_sends = 0;
    double rcs_deg_sum = 0.0;

    // Scope (AWP/SSG)
    uint64_t scope_ticks = 0;
    uint64_t scope_clicks = 0;
    uint64_t scope_releases = 0;
    uint64_t scope_manual_overrides = 0;

    // Triggerbot (m_iIDEntIndex)
    uint64_t trigger_ticks = 0;
    uint64_t trigger_on_target_ticks = 0;
    uint64_t trigger_fires = 0;
    uint64_t trigger_releases = 0;
    uint64_t trigger_denied_distance = 0;
    uint64_t trigger_denied_hitchance = 0;
    uint64_t trigger_denied_scope = 0;
    uint64_t trigger_denied_cooldown = 0;
    uint64_t trigger_denied_weapon = 0;
    uint64_t trigger_denied_user = 0;
};

struct SessionReport {
    std::string mode;  // dry-run | live
    int build = 0;
    unsigned long pid = 0;
    std::string started_at;
    std::string ended_at;
    double duration_s = 0.0;
    uint64_t seed = 0;
    std::string weapon_final = "other";
    int bone = 7;
    std::string target_mode = "crosshair";
    float fov_limit_deg = 8.0f;
    bool calibrated = false;
    float counts_per_degree_x = 0.0f;
    float counts_per_degree_y = 0.0f;
    bool rcs_enabled = false;
    float rcs_strength = 0.0f;
    std::string scope_mode = "noscope";
    bool triggerbot_enabled = false;
    // v4: keybinds e gates ativos
    std::string key_aim = "always";
    std::string key_aim_mode = "always";
    std::string key_triggerbot = "always";
    std::string key_triggerbot_mode = "always";
    std::string key_panic = "end";
    bool visible_only = true;
    bool bone_mix = true;
    bool lock_stop_only = true;
    bool override_enabled = true;
    bool respect_manual = true;
    SessionCounters counters;
    std::vector<EngagementRecord> engagements;
};

nlohmann::json engagement_to_json(const EngagementRecord& r);
nlohmann::json counters_to_json(const SessionCounters& c);
nlohmann::json session_to_json(const SessionReport& report);
std::filesystem::path write_session_stats(const std::filesystem::path& dir, const SessionReport& report,
                                          std::string& err);
bool load_json_file(const std::filesystem::path& path, nlohmann::json& out, std::string& err);
void print_stats_json(const nlohmann::json& j);
std::string format_stats_line(const SessionReport& report);

}  // namespace onz
