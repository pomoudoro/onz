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

bool weapon_def_is_firearm(int def_index) {
    switch (def_index) {
        case 1:   // Deagle
        case 2:   // Dual Berettas
        case 3:   // Five-SeveN
        case 4:   // Glock-18
        case 7:   // AK-47
        case 8:   // AUG
        case 9:   // AWP
        case 10:  // FAMAS
        case 11:  // G3SG1
        case 13:  // Galil AR
        case 14:  // M4A1 (legado)
        case 16:  // M4A4
        case 17:  // MAC-10
        case 19:  // P90
        case 23:  // MP5-SD
        case 24:  // UMP-45
        case 25:  // XM1014
        case 26:  // PP-Bizon
        case 27:  // MAG-7
        case 28:  // Negev
        case 29:  // Sawed-Off
        case 30:  // Tec-9
        case 32:  // P2000
        case 33:  // MP7
        case 34:  // MP9
        case 35:  // Nova
        case 36:  // P250
        case 38:  // SCAR-20
        case 39:  // SG 553
        case 40:  // SSG 08
        case 60:  // M4A1-S
        case 61:  // USP-S
        case 63:  // CZ75-Auto
        case 64:  // R8 Revolver
            return true;
        default:
            // Facas (42/59/500+), granadas (43-48), C4, taser (31), healthshot
            // e qualquer def index desconhecido nao disparam triggerbot.
            return false;
    }
}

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

const char* abort_reason_name(AbortReason r) {
    switch (r) {
        case AbortReason::None: return "none";
        case AbortReason::TargetLost: return "target_lost";
        case AbortReason::KeyRelease: return "key_release";
        case AbortReason::FocusLost: return "focus_lost";
        case AbortReason::Panic: return "panic";
        case AbortReason::Override: return "override";
        case AbortReason::Visibility: return "visibility";
        case AbortReason::SessionEnd: return "session_end";
    }
    return "none";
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

float Humanizer::correction_alpha(double now_ms) const {
    float dt = 8.0f;
    if (have_last_tick_) {
        if (now_ms <= last_tick_ms_) return 0.0f;
        dt = static_cast<float>(now_ms - last_tick_ms_);
    }
    dt = clampf(dt, 0.25f, 50.0f);
    if (cfg_.correction_tau_ms <= 0.0f) {
        const float g = clampf(cfg_.correction_gain > 0.0f ? cfg_.correction_gain : 0.55f, 0.05f, 0.9f);
        return clampf(g * (dt / 8.0f), 0.0f, 0.35f);
    }
    const float tau = std::max(1.0f, cfg_.correction_tau_ms);
    return clampf(1.0f - std::exp(-dt / tau), 0.0f, 0.35f);
}

namespace {

// Perfil de velocidade em sino (min-jerk suavizado) com aceleracao e
// desaceleracao: s(0)=0, s(1)=1, s'(0)=s'(1)=0. O parametro ease das armas
// (3.6..5.0) enviesa levemente o pico (maior = aceleracao um pouco mais
// tardia, movimento mais deliberado).
float bell_profile(float p, float ease) {
    p = clampf(p, 0.0f, 1.0f);
    const float gamma = clampf(1.0f + (ease - 4.0f) * 0.08f, 0.85f, 1.35f);
    const float q = std::pow(p, gamma);
    return q * q * q * (10.0f + q * (-15.0f + 6.0f * q));
}

}  // namespace

void Humanizer::begin_engagement(double now_ms, int target_id, const QAngle& desired_true, float fov_deg) {
    params_ = active_params();
    target_id_ = target_id;
    current_ = EngagementRecord{};
    current_.entity_index = target_id;
    current_.weapon_class = static_cast<int>(weapon_);
    current_.bone = bone_;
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
    move_origin_ = {};
    commanded_ = {};
    goal_ = {};
    prev_goal_ = {};
    have_prev_goal_ = false;
    initial_err_yaw_ = 0.0f;
    initial_err_pitch_ = 0.0f;
    initial_error_deg_ = 0.0f;
    move_time_ms_ = 0.0f;
    arc_vec_yaw_ = 0.0f;
    arc_vec_pitch_ = 0.0f;
    over_vec_yaw_ = 0.0f;
    over_vec_pitch_ = 0.0f;
    // Tremor suave de baixa frequencia (nao e ruido branco por tick): duas
    // senoides independentes em yaw/pitch, moduladas para zerar nas pontas.
    tremor_freq_yaw_ = next_range(4.5f, 8.5f);
    tremor_freq_pitch_ = next_range(4.5f, 8.5f);
    tremor_phase_yaw_ = next_range(0.0f, 2.0f * kPi);
    tremor_phase_pitch_ = next_range(0.0f, 2.0f * kPi);
    phase_ = HumanPhase::Reacting;
    last_valid_ms_ = now_ms;
}

void Humanizer::finalize(double now_ms, bool aborted, AbortReason reason) {
    if (phase_ == HumanPhase::Idle) return;
    current_.end_ms = now_ms;
    current_.locked = (phase_ == HumanPhase::Locked);
    current_.aborted = aborted;
    // O motivo registra como o engajamento terminou mesmo quando ja estava
    // travado (ex.: override humano depois de Locked); aborted indica se
    // terminou antes de travar.
    current_.abort_reason = static_cast<uint8_t>(reason);
    if (current_.settled && current_.acquire_ms <= 0.0f) {
        current_.acquire_ms = static_cast<float>(now_ms - current_.start_ms);
    }
    finished_.push_back(current_);
    phase_ = HumanPhase::Idle;
    target_id_ = -1;
    current_ = EngagementRecord{};
}

void Humanizer::finish(double now_ms) {
    if (phase_ != HumanPhase::Idle) {
        // Nao conta como abortado se ja estava travado; senao marca aborted.
        finalize(now_ms, !current_.settled, AbortReason::SessionEnd);
    }
}

bool Humanizer::abort(double now_ms, AbortReason reason) {
    if (phase_ == HumanPhase::Idle) return false;
    if (reason == AbortReason::Override) {
        current_.paused_by_override = true;
        ++current_.override_pauses;
    } else if (reason == AbortReason::Visibility) {
        ++current_.visibility_drops;
    }
    finalize(now_ms, !current_.settled, reason);
    return true;
}

std::vector<EngagementRecord> Humanizer::take_finished() {
    std::vector<EngagementRecord> out;
    out.swap(finished_);
    return out;
}

HumanStep Humanizer::tick(double now_ms, int target_entity_index, const QAngle& current, const QAngle& desired_true,
                          const QAngle& desired_aim, bool target_valid, float fov_deg) {
    HumanStep step;
    step.phase = phase_;
    step.miss = current_.miss;

    if (!target_valid) {
        if (phase_ == HumanPhase::Idle) return step;
        step.miss = current_.miss;
        const double gone = now_ms - last_valid_ms_;
        if (gone <= static_cast<double>(cfg_.lost_grace_ms)) {
            step.reacting = phase_ == HumanPhase::Reacting;
            step.locked = phase_ == HumanPhase::Locked;
            return step;
        }
        const bool was_settled = current_.settled;
        finalize(now_ms, !was_settled, AbortReason::TargetLost);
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
            finalize(now_ms, !was_settled, AbortReason::TargetLost);
            step.just_ended = true;
        }
        begin_engagement(now_ms, target_entity_index, desired_aim, fov_deg);
        last_tick_ms_ = now_ms;
        have_last_tick_ = true;
        step.just_acquired = true;
        step.reacting = true;
        step.miss = current_.miss;
        step.phase = phase_;
        return step;
    }

    const float stop = std::max(0.03f, params_.stop_radius_deg);

    // Ponto de mira real: alvo + vies de miss (sem jitter; o jitter inicial
    // e um desvio suave que zera antes do fim do movimento).
    auto goal_for = [&]() {
        QAngle g;
        g.pitch = desired_aim.pitch + bias_pitch_;
        g.yaw = normalize_yaw(desired_aim.yaw + bias_yaw_);
        g.roll = 0.0f;
        return g;
    };

    switch (phase_) {
        case HumanPhase::Idle:
            begin_engagement(now_ms, target_entity_index, desired_aim, fov_deg);
            last_tick_ms_ = now_ms;
            have_last_tick_ = true;
            step.just_acquired = true;
            step.reacting = true;
            step.miss = current_.miss;
            break;

        case HumanPhase::Reacting: {
            step.reacting = true;
            const double elapsed_d = now_ms - current_.start_ms;
            const float elapsed = static_cast<float>(std::max(0.0, elapsed_d));
            if (elapsed < reaction_due_ms_) break;

            current_.react_done_ms = now_ms;
            current_.reaction_ms = elapsed;
            start_angles_ = current;
            move_origin_ = current;
            commanded_ = current;
            goal_ = goal_for();
            initial_err_yaw_ = angle_delta(goal_.yaw, start_angles_.yaw);
            initial_err_pitch_ = goal_.pitch - start_angles_.pitch;
            initial_error_deg_ = std::sqrt(initial_err_yaw_ * initial_err_yaw_ +
                                           initial_err_pitch_ * initial_err_pitch_);
            current_.initial_error_deg = initial_error_deg_;
            const float overshoot_pct = std::max(0.0f, params_.overshoot_pct);
            current_.overshoot_deg = initial_error_deg_ * (overshoot_pct / 100.0f);

            // Os desvios (arco lateral, overshoot e jitter inicial) entram
            // como uma protuberancia suave multiplicada por sin(pi*p), que
            // zera no inicio e no fim do movimento: sem cotovelo e sem
            // puxada abrupta na fase de correcao.
            arc_vec_yaw_ = 0.0f;
            arc_vec_pitch_ = 0.0f;
            const float arc_pct = std::max(0.0f, cfg_.arc_pct);
            if (initial_error_deg_ > 1e-4f && arc_pct > 0.0f) {
                const float arc_deg = initial_error_deg_ * (arc_pct / 100.0f) * next_range(-1.0f, 1.0f);
                const float uy = initial_err_yaw_ / initial_error_deg_;
                const float up = initial_err_pitch_ / initial_error_deg_;
                arc_vec_yaw_ = -up * arc_deg;
                arc_vec_pitch_ = uy * arc_deg;
            }
            over_vec_yaw_ = initial_err_yaw_ * (overshoot_pct / 100.0f);
            over_vec_pitch_ = initial_err_pitch_ * (overshoot_pct / 100.0f);

            // Trava direto se ja esta dentro do stop.
            if (initial_error_deg_ <= stop) {
                phase_ = HumanPhase::Locked;
                current_.settled = true;
                current_.settle_ms = now_ms;
                current_.acquire_ms = static_cast<float>(now_ms - current_.start_ms);
                current_.final_error_deg = angle_error_deg(current, desired_true);
                current_.final_goal_error_deg = initial_error_deg_;
                current_.locked = true;
                step.just_settled = true;
                step.locked = true;
                break;
            }

            move_time_ms_ = clampf(params_.move_time_base_ms + params_.move_time_per_deg_ms * initial_error_deg_,
                                   params_.move_time_min_ms, params_.move_time_max_ms);
            const float dur_jit = clampf(cfg_.duration_jitter_pct, 0.0f, 50.0f) / 100.0f;
            if (dur_jit > 0.0f) {
                move_time_ms_ *= next_range(1.0f - dur_jit, 1.0f + dur_jit);
            }
            move_time_ms_ = clampf(move_time_ms_, 4.0f, 2000.0f);
            current_.move_time_planned_ms = move_time_ms_;
            current_.move_start_ms = now_ms;
            prev_goal_ = goal_;
            have_prev_goal_ = true;
            phase_ = HumanPhase::Moving;
            step.just_started_move = true;
            break;
        }

        case HumanPhase::Moving: {
            const double elapsed_d = std::max(0.0, now_ms - current_.move_start_ms);
            const float elapsed = static_cast<float>(elapsed_d);
            const float p = clampf(elapsed / std::max(1.0f, move_time_ms_), 0.0f, 1.0f);
            const float s = bell_profile(p, params_.ease);
            const float env = std::sin(kPi * p);  // 0 nas duas pontas

            goal_ = goal_for();
            prev_goal_ = goal_;
            have_prev_goal_ = true;
            const float to_yaw = angle_delta(goal_.yaw, start_angles_.yaw);
            const float to_pitch = goal_.pitch - start_angles_.pitch;

            // Tremor senoidal suave, modulado pelo envelope (some nas pontas).
            const float trem_amp = std::max(0.0f, params_.jitter_deg) * 0.04f;
            float trem_yaw = 0.0f;
            float trem_pitch = 0.0f;
            if (trem_amp > 0.0f && env > 0.0f) {
                const double ts = elapsed_d / 1000.0;
                const double w_y = 2.0 * 3.14159265358979323846 * static_cast<double>(tremor_freq_yaw_);
                const double w_p = 2.0 * 3.14159265358979323846 * static_cast<double>(tremor_freq_pitch_);
                trem_yaw = trem_amp * env * static_cast<float>(std::sin(w_y * ts + tremor_phase_yaw_));
                trem_pitch = trem_amp * env * static_cast<float>(std::sin(w_p * ts + tremor_phase_pitch_));
            }

            const float bump_yaw = (arc_vec_yaw_ + over_vec_yaw_ + jitter_yaw_) * env + trem_yaw;
            const float bump_pitch = (arc_vec_pitch_ + over_vec_pitch_ + jitter_pitch_) * env + trem_pitch;
            const QAngle target_abs{
                clampf(start_angles_.pitch + to_pitch * s + bump_pitch, -89.0f, 89.0f),
                normalize_yaw(start_angles_.yaw + to_yaw * s + bump_yaw), 0.0f};

            // Passo absoluto: diferenca entre a trajetoria e o que ja foi
            // comandado (independe de atraso/arredondamento do jogo).
            const float dy = angle_delta(target_abs.yaw, commanded_.yaw);
            const float dp = target_abs.pitch - commanded_.pitch;
            commanded_.yaw = normalize_yaw(commanded_.yaw + dy);
            commanded_.pitch = clampf(commanded_.pitch + dp, -89.0f, 89.0f);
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
            goal_ = goal_for();
            const float ff_yaw = have_prev_goal_ ? angle_delta(goal_.yaw, prev_goal_.yaw) : 0.0f;
            const float ff_pitch = have_prev_goal_ ? (goal_.pitch - prev_goal_.pitch) : 0.0f;
            prev_goal_ = goal_;
            have_prev_goal_ = true;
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
            const float alpha = correction_alpha(now_ms);
            // Feedforward do movimento do alvo + correcao proporcional do erro
            // real: acompanha alvo em movimento sem atraso sistematico e sem
            // puxada em V quando o alvo muda de direcao devagar.
            const float ff_mag = std::sqrt(ff_yaw * ff_yaw + ff_pitch * ff_pitch);
            const float ff_scale = ff_mag > 2.5f ? 2.5f / ff_mag : 1.0f;
            const float dy = ff_yaw * ff_scale + err_yaw * alpha;
            const float dp = ff_pitch * ff_scale + err_pitch * alpha;
            if (std::fabs(dy) > 1e-5f || std::fabs(dp) > 1e-5f) {
                step.move = true;
                step.dyaw = dy;
                step.dpitch = dp;
                current_.path_deg += std::sqrt(dy * dy + dp * dp);
            }
            current_.final_error_deg = angle_error_deg(current, desired_true);
            break;
        }

        case HumanPhase::Locked: {
            goal_ = goal_for();
            const float ff_yaw = have_prev_goal_ ? angle_delta(goal_.yaw, prev_goal_.yaw) : 0.0f;
            const float ff_pitch = have_prev_goal_ ? (goal_.pitch - prev_goal_.pitch) : 0.0f;
            prev_goal_ = goal_;
            have_prev_goal_ = true;
            const float ff_mag = std::sqrt(ff_yaw * ff_yaw + ff_pitch * ff_pitch);
            const float ff_scale = ff_mag > 2.5f ? 2.5f / ff_mag : 1.0f;
            const float f_yaw = ff_yaw * ff_scale;
            const float f_pitch = ff_pitch * ff_scale;
            const float err_yaw = angle_delta(goal_.yaw, current.yaw);
            const float err_pitch = goal_.pitch - current.pitch;
            const float dist = std::sqrt(err_yaw * err_yaw + err_pitch * err_pitch);
            current_.final_error_deg = angle_error_deg(current, desired_true);
            current_.final_goal_error_deg = dist;
            if (cfg_.lock_stop_only) {
                // Stop-only: dentro do stop nao envia nada (sem micro-tracking);
                // so volta a corrigir quando o alvo sai da tolerancia.
                if (dist > stop) {
                    phase_ = HumanPhase::Correcting;
                    const float alpha = correction_alpha(now_ms);
                    const float dy = f_yaw + err_yaw * alpha;
                    const float dp = f_pitch + err_pitch * alpha;
                    if (std::fabs(dy) > 1e-5f || std::fabs(dp) > 1e-5f) {
                        step.move = true;
                        step.dyaw = dy;
                        step.dpitch = dp;
                        current_.path_deg += std::sqrt(dy * dy + dp * dp);
                    }
                }
            } else {
                const float deadband = std::max(0.015f, stop * 0.45f);
                if (dist > deadband) {
                    if (dist > stop) phase_ = HumanPhase::Correcting;
                    const float alpha = correction_alpha(now_ms);
                    const float dy = f_yaw + err_yaw * alpha;
                    const float dp = f_pitch + err_pitch * alpha;
                    if (std::fabs(dy) > 1e-5f || std::fabs(dp) > 1e-5f) {
                        step.move = true;
                        step.dyaw = dy;
                        step.dpitch = dp;
                        current_.path_deg += std::sqrt(dy * dy + dp * dp);
                    }
                }
            }
            break;
        }
    }

    if (phase_ != HumanPhase::Idle) {
        last_tick_ms_ = now_ms;
        have_last_tick_ = true;
    }
    step.phase = phase_;
    step.locked = phase_ == HumanPhase::Locked;
    step.reacting = phase_ == HumanPhase::Reacting;
    step.miss = current_.miss;
    return step;
}

// ------------------------------------------------------ override detector ---

namespace {

double wrap_angle_delta(double target, double current) noexcept {
    double d = std::fmod(target - current + 180.0, 360.0);
    if (d < 0.0) d += 360.0;
    return d - 180.0;
}

}  // namespace

void HumanOverrideDetector::configure(const HumanizerConfig& cfg) noexcept {
    enabled_ = cfg.override_enabled;
    residual_deg_ = clampf(cfg.override_residual_deg, 0.5f, 15.0f);
    window_ms_ = clampf(cfg.override_window_ms, 10.0f, 500.0f);
    pause_ms_ = clampf(cfg.override_pause_ms, 50.0f, 2000.0f);
    have_ = false;
    until_ms_ = 0.0;
    last_ms_ = 0.0;
    pending_count_ = 0;
    history_count_ = 0;
}

void HumanOverrideDetector::reset() noexcept {
    have_ = false;
    ref_ = {};
    last_ms_ = 0.0;
    pending_count_ = 0;
    history_count_ = 0;
}

bool HumanOverrideDetector::update(double now_ms, const QAngle& view_angles, float sent_yaw_deg,
                                   float sent_pitch_deg, bool assist_active) noexcept {
    if (!enabled_) {
        have_ = false;
        pending_count_ = 0;
        history_count_ = 0;
        return false;
    }
    if (active(now_ms)) {
        have_ = false;
        pending_count_ = 0;
        history_count_ = 0;
        return false;
    }
    if (!assist_active) {
        have_ = false;
        pending_count_ = 0;
        history_count_ = 0;
        return false;
    }
    if (!have_) {
        ref_ = view_angles;
        last_ms_ = now_ms;
        have_ = true;
        pending_count_ = 0;
        history_count_ = 0;
        return false;
    }

    const double dt = now_ms - last_ms_;
    const double gap_limit = std::max(static_cast<double>(window_ms_) * 2.0, 200.0);
    if (!(dt >= 0.0) || dt > gap_limit) {
        // Buraco grande (perda de frame/foco): re-sincroniza sem disparar.
        ref_ = view_angles;
        last_ms_ = now_ms;
        pending_count_ = 0;
        history_count_ = 0;
        return false;
    }

    // Registra o que NOS enviamos desde o ultimo tick. O jogo pode aplicar o
    // movimento com atraso (1+ frames/ticks), entao a referencia esperada e o
    // minimo entre ref + prefixos dos envios pendentes.
    const float sent_abs = std::fabs(sent_yaw_deg) + std::fabs(sent_pitch_deg);
    if (sent_abs > 1e-6f) {
        if (pending_count_ < kMaxPending) {
            pending_yaw_[pending_count_] = sent_yaw_deg;
            pending_pitch_[pending_count_] = sent_pitch_deg;
            ++pending_count_;
        } else {
            // Fila cheia: descarta o mais antigo.
            for (int i = 1; i < kMaxPending; ++i) {
                pending_yaw_[i - 1] = pending_yaw_[i];
                pending_pitch_[i - 1] = pending_pitch_[i];
            }
            pending_yaw_[kMaxPending - 1] = sent_yaw_deg;
            pending_pitch_[kMaxPending - 1] = sent_pitch_deg;
        }
    }

    // Residuo assinado deste tick: sobra entre o angulo observado e o prefixo
    // de envios que melhor explica ele.
    float best_mag = 0.0f;
    float best_dyaw = 0.0f;
    float best_dpitch = 0.0f;
    int applied = 0;
    {
        QAngle expected = ref_;
        auto consider = [&](int prefix) {
            const double dyw = wrap_angle_delta(static_cast<double>(view_angles.yaw),
                                                static_cast<double>(expected.yaw));
            const double dpt = static_cast<double>(view_angles.pitch) - static_cast<double>(expected.pitch);
            const float mag = static_cast<float>(std::sqrt(dyw * dyw + dpt * dpt));
            if (prefix == 0 || mag < best_mag) {
                best_mag = mag;
                best_dyaw = static_cast<float>(dyw);
                best_dpitch = static_cast<float>(dpt);
                applied = prefix;
            }
        };
        consider(0);
        for (int i = 0; i < pending_count_; ++i) {
            expected.yaw = normalize_yaw(expected.yaw + pending_yaw_[i]);
            expected.pitch = clampf(expected.pitch + pending_pitch_[i], -89.0f, 89.0f);
            consider(i + 1);
        }
    }

    // Consome os envios que o jogo ja aplicou. Os restantes seguem pendentes.
    if (applied > 0) {
        for (int i = applied; i < pending_count_; ++i) {
            pending_yaw_[i - applied] = pending_yaw_[i];
            pending_pitch_[i - applied] = pending_pitch_[i];
        }
        pending_count_ -= applied;
    }

    // Acumula o residuo vetorialmente dentro da janela deslizante. Um
    // micro-ajuste (ou ruido de arredondamento) de 1 tick nao dispara nada;
    // so um deslocamento manual acumulado acima do limiar configura takeover.
    while (history_count_ > 0 && (now_ms - hist_time_[0]) > static_cast<double>(window_ms_)) {
        for (int i = 1; i < history_count_; ++i) {
            hist_time_[i - 1] = hist_time_[i];
            hist_yaw_[i - 1] = hist_yaw_[i];
            hist_pitch_[i - 1] = hist_pitch_[i];
        }
        --history_count_;
    }
    if (history_count_ >= kMaxHistory) {
        for (int i = 1; i < history_count_; ++i) {
            hist_time_[i - 1] = hist_time_[i];
            hist_yaw_[i - 1] = hist_yaw_[i];
            hist_pitch_[i - 1] = hist_pitch_[i];
        }
        --history_count_;
    }
    hist_time_[history_count_] = now_ms;
    hist_yaw_[history_count_] = best_dyaw;
    hist_pitch_[history_count_] = best_dpitch;
    ++history_count_;

    double sum_yaw = 0.0;
    double sum_pitch = 0.0;
    for (int i = 0; i < history_count_; ++i) {
        sum_yaw += static_cast<double>(hist_yaw_[i]);
        sum_pitch += static_cast<double>(hist_pitch_[i]);
    }
    const double accum_mag = std::sqrt(sum_yaw * sum_yaw + sum_pitch * sum_pitch);

    ref_ = view_angles;
    last_ms_ = now_ms;
    if (accum_mag > static_cast<double>(residual_deg_)) {
        until_ms_ = now_ms + static_cast<double>(pause_ms_);
        ++pauses_;
        pending_count_ = 0;
        history_count_ = 0;
        return true;
    }
    return false;
}

}  // namespace onz
