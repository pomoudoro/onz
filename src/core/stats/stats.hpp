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
    uint64_t weapon_ticks[6] = {0, 0, 0, 0, 0, 0};
    double fov_sum = 0.0;
    float fov_min = 0.0f;
    float fov_max = 0.0f;
    bool have_fov = false;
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
    SessionCounters counters;
    std::vector<EngagementRecord> engagements;
};

nlohmann::json engagement_to_json(const EngagementRecord& r);
nlohmann::json session_to_json(const SessionReport& report);
std::filesystem::path write_session_stats(const std::filesystem::path& dir, const SessionReport& report,
                                          std::string& err);
bool load_json_file(const std::filesystem::path& path, nlohmann::json& out, std::string& err);
void print_stats_json(const nlohmann::json& j);
std::string format_stats_line(const SessionReport& report);

}  // namespace onz
