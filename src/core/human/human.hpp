#pragma once

#include "core/math/angles.hpp"

#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace onz {

enum class WeaponClass : int {
    AK = 0,
    M4 = 1,
    AWP = 2,
    SSG = 3,
    Pistol = 4,
    Other = 5,
};

inline constexpr int kWeaponProfileCount = 5;  // AK, M4, AWP, SSG, Pistol (Other usa base)

const char* weapon_class_name(WeaponClass c);
WeaponClass weapon_class_from_def_index(int def_index);

struct HumanParams {
    float reaction_ms = 180.0f;  // media da reacao (default do plano)
    float reaction_min_ms = 150.0f;
    float reaction_max_ms = 300.0f;
    float ease = 4.0f;
    float jitter_deg = 0.5f;
    float overshoot_pct = 2.0f;
    float stop_radius_deg = 0.4f;
    float miss_pct = 3.0f;
    float move_time_base_ms = 60.0f;
    float move_time_per_deg_ms = 14.0f;
    float move_time_min_ms = 70.0f;
    float move_time_max_ms = 220.0f;
};

struct HumanizerConfig {
    HumanParams base;
    std::array<HumanParams, kWeaponProfileCount> per_weapon{};
    uint64_t seed = 0;  // 0 = seed aleatoria por sessao
    float lost_grace_ms = 150.0f;
    float correction_gain = 0.5f;

    HumanParams params_for(WeaponClass w) const;
};

enum class HumanPhase : int { Idle = 0, Reacting, Moving, Correcting, Locked };

const char* human_phase_name(HumanPhase p);

struct EngagementRecord {
    int entity_index = -1;
    int weapon_class = static_cast<int>(WeaponClass::Other);
    bool miss = false;
    bool settled = false;
    bool locked = false;
    bool aborted = false;
    uint64_t start_ms = 0;
    uint64_t react_done_ms = 0;
    uint64_t move_start_ms = 0;
    uint64_t settle_ms = 0;
    uint64_t end_ms = 0;
    float reaction_ms = 0.0f;
    float reaction_sampled_ms = 0.0f;
    float move_ms = 0.0f;
    float acquire_ms = 0.0f;  // settle - start (reacao + movimento + correcao)
    float initial_error_deg = 0.0f;
    float final_error_deg = 0.0f;       // erro angular real (contra o alvo, sem bias)
    float final_goal_error_deg = 0.0f;  // erro contra o ponto de mira (com bias/jitter)
    float path_deg = 0.0f;              // soma dos passos enviados em graus
    float overshoot_deg = 0.0f;
    float overshoot_pct = 0.0f;
    float stop_radius_deg = 0.0f;
    float jitter_deg = 0.0f;
    float fov_at_acquire_deg = 0.0f;
    float move_time_planned_ms = 0.0f;
};

struct HumanStep {
    bool move = false;
    float dyaw = 0.0f;    // passo a somar no yaw atual (graus)
    float dpitch = 0.0f;  // passo a somar no pitch atual (graus)
    bool reacting = false;
    bool locked = false;
    bool miss = false;
    bool just_acquired = false;
    bool just_started_move = false;
    bool just_settled = false;
    bool just_ended = false;
    HumanPhase phase = HumanPhase::Idle;
};

// Humanizer v1: reacao 150-300 ms (default 180), ease 4 (ease-out), jitter
// 0.5 grau, overshoot 2% + correcao, stop radius 0.4 grau, miss 3%, perfil
// por arma, seed por sessao. Trabalha em graus; quem converte em counts e o
// modulo aim.
class Humanizer {
public:
    explicit Humanizer(const HumanizerConfig& cfg, uint64_t seed_override = 0);

    uint64_t seed() const noexcept { return seed_; }
    void set_weapon(WeaponClass w) noexcept { weapon_ = w; }
    WeaponClass weapon() const noexcept { return weapon_; }

    HumanStep tick(uint64_t now_ms, int target_entity_index, const QAngle& current, const QAngle& desired_true,
                   bool target_valid, float fov_deg);

    void finish(uint64_t now_ms);

    HumanPhase phase() const noexcept { return phase_; }
    bool idle() const noexcept { return phase_ == HumanPhase::Idle; }
    int target_id() const noexcept { return target_id_; }
    const EngagementRecord& current() const noexcept { return current_; }
    std::vector<EngagementRecord> take_finished();

    const HumanizerConfig& config() const noexcept { return cfg_; }

private:
    void finalize(uint64_t now_ms, bool aborted);
    void begin_engagement(uint64_t now_ms, int target_id, const QAngle& desired_true, float fov_deg);
    HumanParams active_params() const;
    float next_unit();
    float next_range(float lo, float hi);
    float next_normal(float mean, float stddev);

    HumanizerConfig cfg_;
    uint64_t seed_ = 0;
    std::mt19937_64 rng_;
    WeaponClass weapon_ = WeaponClass::Other;

    HumanPhase phase_ = HumanPhase::Idle;
    int target_id_ = -1;
    EngagementRecord current_{};
    std::vector<EngagementRecord> finished_;

    // Estado do engajamento atual.
    HumanParams params_{};
    float reaction_due_ms_ = 0.0f;
    float bias_yaw_ = 0.0f;
    float bias_pitch_ = 0.0f;
    float jitter_yaw_ = 0.0f;
    float jitter_pitch_ = 0.0f;
    QAngle start_angles_{};
    QAngle goal_{};
    QAngle endpoint_{};
    float initial_err_yaw_ = 0.0f;
    float initial_err_pitch_ = 0.0f;
    float initial_error_deg_ = 0.0f;
    float move_time_ms_ = 0.0f;
    float s_prev_ = 0.0f;
    uint64_t last_valid_ms_ = 0;
    float last_fov_deg_ = 0.0f;
};

}  // namespace onz
