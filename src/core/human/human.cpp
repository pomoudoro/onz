#include "core/human/human.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace onz {

const char* weapon_class_name(WeaponClass c) {
    switch (c) {
        case WeaponClass::AK: return "ak";
        case WeaponClass::M4: return "m4";
        case WeaponClass::AWP: return "awp";
        case WeaponClass::SSG: return "ssg";
        case WeaponClass::Pistol: return "pistol";
        case WeaponClass::Deagle: return "deagle";
        case WeaponClass::Other: return "other";
    }
    return "other";
}

WeaponClass weapon_class_from_def_index(int def_index) {
    switch (def_index) {
        case 7: return WeaponClass::AK;
        case 16:  // M4A4
        case 60:  // M4A1-S
            return WeaponClass::M4;
        case 9: return WeaponClass::AWP;
        case 40: return WeaponClass::SSG;
        case 1:   // Deagle
            return WeaponClass::Deagle;
        case 2:   // Dual Berettas
        case 3:   // Five-SeveN
        case 4:   // Glock-18
        case 30:  // Tec-9
        case 32:  // P2000
        case 36:  // P250
        case 61:  // USP-S
        case 63:  // CZ75-Auto
        case 64:  // R8 Revolver
            return WeaponClass::Pistol;
        default: return WeaponClass::Other;
    }
}

bool weapon_class_is_sniper(WeaponClass c) { return c == WeaponClass::AWP || c == WeaponClass::SSG; }

float zoom_sensitivity_factor(WeaponClass c, int zoom_level) {
    if (zoom_level <= 0) return 1.0f;
    if (c == WeaponClass::AWP) {
        if (zoom_level == 1) return 2.25f;
        if (zoom_level >= 2) return 9.0f;
    } else if (c == WeaponClass::SSG) {
        if (zoom_level == 1) return 2.25f;
        if (zoom_level >= 2) return 6.0f;
    }
    return 1.0f;
}

HumanParams HumanizerConfig::params_for(WeaponClass w) const {
    const int idx = static_cast<int>(w);
    if (idx >= 0 && idx < kWeaponProfileCount) return per_weapon[static_cast<size_t>(idx)];
    return base;
}

const char* human_phase_name(HumanPhase p) {
    switch (p) {
        case HumanPhase::Idle: return "idle";
        case HumanPhase::Reacting: return "reacting";
        case HumanPhase::Moving: return "moving";
        case HumanPhase::Correcting: return "correcting";
        case HumanPhase::Locked: return "locked";
    }
    return "idle";
}

Humanizer::Humanizer(const HumanizerConfig& cfg, uint64_t seed_override) : cfg_(cfg) {
    if (seed_override != 0) {
        seed_ = seed_override;
    } else if (cfg_.seed != 0) {
        seed_ = cfg_.seed;
    } else {
        // Seed por sessao: relogio de alta resolucao + random_device.
        uint64_t t = static_cast<uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        std::random_device rd;
        seed_ = (static_cast<uint64_t>(rd()) << 32) ^ static_cast<uint64_t>(rd()) ^ (t * 0x9E3779B97F4A7C15ULL);
        if (seed_ == 0) seed_ = 0x0A25EED5ULL;
    }
    rng_.seed(seed_);
}

float Humanizer::next_unit() {
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    return dist(rng_);
}

float Humanizer::next_range(float lo, float hi) {
    if (hi <= lo) return lo;
    return lo + (hi - lo) * next_unit();
}

float Humanizer::next_normal(float mean, float stddev) {
    if (stddev <= 0.0f) return mean;
    std::normal_distribution<float> dist(mean, stddev);
    return dist(rng_);
}

HumanParams Humanizer::active_params() const { return cfg_.params_for(weapon_); }

void Humanizer::begin_engagement(uint64_t now_ms, int target_id, const QAngle& desired_true, float fov_deg) {
    params_ = active_params();
    target_id_ = target_id;
    current_ = EngagementRecord{};
    current_.entity_index = target_id;
    current_.weapon_class = static_cast<int>(weapon_);
    current_.start_ms = now_ms;
    current_.stop_radius_deg = std::max(0.03f, params_.stop_radius_deg);
    current_.jitter_deg = std::max(0.0f, params_.jitter_deg);
    current_.overshoot_pct = std::max(0.0f, params_.overshoot_pct);
    current_.fov_at_acquire_deg = fov_deg;
    last_fov_deg_ = fov_deg;

    // Reacao: normal centrada no default, limitada a [min, max].
    const float span = std::max(0.0f, params_.reaction_max_ms - params_.reaction_min_ms);
    const float sd = span > 0.0f ? span / 6.0f : 0.0f;
    float reaction = next_normal(params_.reaction_ms, sd);
    reaction = clampf(reaction, params_.reaction_min_ms, params_.reaction_max_ms);
    if (reaction < 0.0f) reaction = 0.0f;
    reaction_due_ms_ = reaction;
    current_.reaction_sampled_ms = reaction;

    // Miss chance por engajamento: desloca o ponto de mira para longe da cabeca.
    current_.miss = (next_unit() * 100.0f) < params_.miss_pct;
    bias_yaw_ = 0.0f;
    bias_pitch_ = 0.0f;
    if (current_.miss) {
        const float mag = next_range(1.8f, 3.2f);
        const float ang = next_range(0.0f, 2.0f * kPi);
        bias_yaw_ = mag * std::cos(ang);
        bias_pitch_ = mag * std::sin(ang);
    }

    // Jitter do ponto de mira: disco uniforme de raio jitter_deg.
    jitter_yaw_ = 0.0f;
    jitter_pitch_ = 0.0f;
    const float jr = std::max(0.0f, params_.jitter_deg);
    if (jr > 0.0f) {
        const float mag = jr * std::sqrt(next_unit());
        const float ang = next_range(0.0f, 2.0f * kPi);
        jitter_yaw_ = mag * std::cos(ang);
        jitter_pitch_ = mag * std::sin(ang);
    }

    (void)desired_true;
    start_angles_ = {};
    goal_ = {};
    endpoint_ = {};
    initial_err_yaw_ = 0.0f;
    initial_err_pitch_ = 0.0f;
    initial_error_deg_ = 0.0f;
    move_time_ms_ = 0.0f;
    s_prev_ = 0.0f;
    phase_ = HumanPhase::Reacting;
    last_valid_ms_ = now_ms;
}

void Humanizer::finalize(uint64_t now_ms, bool aborted) {
    if (phase_ == HumanPhase::Idle) return;
    current_.end_ms = now_ms;
    current_.locked = (phase_ == HumanPhase::Locked);
    current_.aborted = aborted;
    if (current_.settled && current_.acquire_ms <= 0.0f) {
        current_.acquire_ms = static_cast<float>(now_ms - current_.start_ms);
    }
    finished_.push_back(current_);
    phase_ = HumanPhase::Idle;
    target_id_ = -1;
    current_ = EngagementRecord{};
}

void Humanizer::finish(uint64_t now_ms) {
    if (phase_ != HumanPhase::Idle) {
        // Nao conta como abortado se ja estava travado; senao marca aborted.
        finalize(now_ms, phase_ != HumanPhase::Idle && !current_.settled);
    }
}

std::vector<EngagementRecord> Humanizer::take_finished() {
    std::vector<EngagementRecord> out;
    out.swap(finished_);
    return out;
}

HumanStep Humanizer::tick(uint64_t now_ms, int target_entity_index, const QAngle& current, const QAngle& desired_true,
                          const QAngle& desired_aim, bool target_valid, float fov_deg) {
    HumanStep step;
    step.phase = phase_;
    step.miss = current_.miss;

    if (!target_valid) {
        if (phase_ == HumanPhase::Idle) return step;
        step.miss = current_.miss;
        const float gone = static_cast<float>(now_ms - last_valid_ms_);
        if (gone <= cfg_.lost_grace_ms) {
            step.reacting = phase_ == HumanPhase::Reacting;
            step.locked = phase_ == HumanPhase::Locked;
            return step;
        }
        const bool was_settled = current_.settled;
        finalize(now_ms, !was_settled);
        step.just_ended = true;
        step.phase = HumanPhase::Idle;
        return step;
    }

    last_valid_ms_ = now_ms;
    last_fov_deg_ = fov_deg;

    // Troca de alvo: finaliza o engajamento anterior e comeca outro.
    if (target_entity_index != target_id_) {
        if (phase_ != HumanPhase::Idle) {
            const bool was_settled = current_.settled;
            finalize(now_ms, !was_settled);
            step.just_ended = true;
        }
        begin_engagement(now_ms, target_entity_index, desired_aim, fov_deg);
        step.just_acquired = true;
        step.reacting = true;
        step.miss = current_.miss;
        step.phase = phase_;
        return step;
    }

    const float stop = std::max(0.03f, params_.stop_radius_deg);
    // Tracking fino no estado Locked: micro-correcoes continuas contra o
    // ponto real (sem jitter), abaixo do stop radius.
    const float deadband = std::max(0.015f, stop * 0.45f);
    const float gain = clampf(cfg_.correction_gain > 0.0f ? cfg_.correction_gain : 0.55f, 0.05f, 0.9f);
    const float tremor_sigma = std::max(0.0f, params_.jitter_deg) * 0.04f;

    // jitter_scale=1 no inicio do movimento (humano); 0 na correcao/lock
    // para a mira convergir exatamente no ponto desejado (head do alvo).
    auto goal_for = [&](float jitter_scale) {
        QAngle g;
        g.pitch = desired_aim.pitch + bias_pitch_ + jitter_pitch_ * jitter_scale;
        g.yaw = normalize_yaw(desired_aim.yaw + bias_yaw_ + jitter_yaw_ * jitter_scale);
        g.roll = 0.0f;
        return g;
    };

    switch (phase_) {
        case HumanPhase::Idle:
            begin_engagement(now_ms, target_entity_index, desired_aim, fov_deg);
            step.just_acquired = true;
            step.reacting = true;
            step.miss = current_.miss;
            break;

        case HumanPhase::Reacting: {
            step.reacting = true;
            const float elapsed = static_cast<float>(now_ms - current_.start_ms);
            if (elapsed < reaction_due_ms_) break;

            current_.react_done_ms = now_ms;
            current_.reaction_ms = elapsed;
            start_angles_ = current;
            goal_ = goal_for(1.0f);
            initial_err_yaw_ = angle_delta(goal_.yaw, start_angles_.yaw);
            initial_err_pitch_ = goal_.pitch - start_angles_.pitch;
            initial_error_deg_ = std::sqrt(initial_err_yaw_ * initial_err_yaw_ +
                                           initial_err_pitch_ * initial_err_pitch_);
            current_.initial_error_deg = initial_error_deg_;
            current_.overshoot_deg = initial_error_deg_ * (std::max(0.0f, params_.overshoot_pct) / 100.0f);
            const float over_mul = 1.0f + std::max(0.0f, params_.overshoot_pct) / 100.0f;
            endpoint_.yaw = normalize_yaw(start_angles_.yaw + initial_err_yaw_ * over_mul);
            endpoint_.pitch = clampf(start_angles_.pitch + initial_err_pitch_ * over_mul, -89.0f, 89.0f);

            // Trava direto so se ja esta dentro do stop tanto no ponto com
            // jitter quanto no ponto real (sem jitter).
            const QAngle true_goal = goal_for(0.0f);
            const float true_err = std::sqrt(
                std::pow(angle_delta(true_goal.yaw, current.yaw), 2.0f) +
                std::pow(true_goal.pitch - current.pitch, 2.0f));
            if (initial_error_deg_ <= stop && true_err <= stop) {
                phase_ = HumanPhase::Locked;
                current_.settled = true;
                current_.settle_ms = now_ms;
                current_.acquire_ms = static_cast<float>(now_ms - current_.start_ms);
                current_.final_error_deg = angle_error_deg(current, desired_true);
                current_.final_goal_error_deg = true_err;
                current_.locked = true;
                step.just_settled = true;
                step.locked = true;
                break;
            }

            move_time_ms_ = clampf(params_.move_time_base_ms + params_.move_time_per_deg_ms * initial_error_deg_,
                                   params_.move_time_min_ms, params_.move_time_max_ms);
            current_.move_time_planned_ms = move_time_ms_;
            current_.move_start_ms = now_ms;
            s_prev_ = 0.0f;
            phase_ = HumanPhase::Moving;
            step.just_started_move = true;
            break;
        }

        case HumanPhase::Moving: {
            const float elapsed = static_cast<float>(now_ms - current_.move_start_ms);
            const float p = clampf(elapsed / std::max(1.0f, move_time_ms_), 0.0f, 1.0f);
            const float ease = std::max(0.1f, params_.ease);
            const float s = 1.0f - std::pow(1.0f - p, ease);
            const float denom = 1.0f - s_prev_;
            float frac = denom > 1e-4f ? (s - s_prev_) / denom : 1.0f;
            frac = clampf(frac, 0.0f, 1.0f);
            s_prev_ = s;

            const float err_yaw = angle_delta(endpoint_.yaw, current.yaw);
            const float err_pitch = endpoint_.pitch - current.pitch;
            float dy = err_yaw * frac;
            float dp = err_pitch * frac;
            if (tremor_sigma > 0.0f) {
                dy += next_normal(0.0f, tremor_sigma);
                dp += next_normal(0.0f, tremor_sigma);
            }
            if (std::fabs(dy) > 1e-4f || std::fabs(dp) > 1e-4f) {
                step.move = true;
                step.dyaw = dy;
                step.dpitch = dp;
                current_.path_deg += std::sqrt(dy * dy + dp * dp);
            }
            current_.final_error_deg = angle_error_deg(current, desired_true);
            if (p >= 1.0f) {
                phase_ = HumanPhase::Correcting;
                current_.move_ms = elapsed;
                step.just_started_move = false;
            }
            break;
        }

        case HumanPhase::Correcting: {
            goal_ = goal_for(0.0f);
            const float err_yaw = angle_delta(goal_.yaw, current.yaw);
            const float err_pitch = goal_.pitch - current.pitch;
            const float dist = std::sqrt(err_yaw * err_yaw + err_pitch * err_pitch);
            current_.final_goal_error_deg = dist;
            if (dist <= stop) {
                phase_ = HumanPhase::Locked;
                current_.final_error_deg = angle_error_deg(current, desired_true);
                // Primeiro travamento fecha a aquisicao; re-travamentos por
                // movimento do alvo so mantem o lock sem reiniciar as metricas.
                if (!current_.settled) {
                    current_.settled = true;
                    current_.settle_ms = now_ms;
                    current_.acquire_ms = static_cast<float>(now_ms - current_.start_ms);
                    step.just_settled = true;
                }
                current_.locked = true;
                step.locked = true;
                step.phase = phase_;
                break;
            }
            float dy = err_yaw * gain;
            float dp = err_pitch * gain;
            step.move = true;
            step.dyaw = dy;
            step.dpitch = dp;
            current_.path_deg += std::sqrt(dy * dy + dp * dp);
            current_.final_error_deg = angle_error_deg(current, desired_true);
            break;
        }

        case HumanPhase::Locked: {
            goal_ = goal_for(0.0f);
            const float err_yaw = angle_delta(goal_.yaw, current.yaw);
            const float err_pitch = goal_.pitch - current.pitch;
            const float dist = std::sqrt(err_yaw * err_yaw + err_pitch * err_pitch);
            current_.final_error_deg = angle_error_deg(current, desired_true);
            current_.final_goal_error_deg = dist;
            if (dist > stop) {
                // Saiu da tolerancia: volta a corrigir e ja aplica o passo
                // neste tick (sem perder um frame).
                phase_ = HumanPhase::Correcting;
                step.move = true;
                step.dyaw = err_yaw * gain;
                step.dpitch = err_pitch * gain;
            } else if (dist > deadband) {
                // Tracking fino: mantem a mira colada no ponto real.
                step.move = true;
                step.dyaw = err_yaw * gain;
                step.dpitch = err_pitch * gain;
            }
            break;
        }
    }

    step.phase = phase_;
    step.locked = phase_ == HumanPhase::Locked;
    step.reacting = phase_ == HumanPhase::Reacting;
    step.miss = current_.miss;
    return step;
}

}  // namespace onz
