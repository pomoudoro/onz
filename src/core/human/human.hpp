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
    Deagle = 5,
    Other = 6,
};

inline constexpr int kWeaponProfileCount = 6;  // AK, M4, AWP, SSG, Pistol, Deagle (Other usa base)

const char* weapon_class_name(WeaponClass c);
WeaponClass weapon_class_from_def_index(int def_index);
bool weapon_class_is_sniper(WeaponClass c);
// True para def indices de armas de fogo (rifles, SMGs, shotguns, pistolas,
// sniper e metralhadoras); false para facas, granadas, C4, taser e outros.
bool weapon_def_is_firearm(int def_index);

// Fator de escala dos counts/grau sob luneta, medido em runtime na build
// 27459479: zoom 1 = 2.25x para AWP/SSG; zoom 2 = 9x (AWP) e 6x (SSG).
float zoom_sensitivity_factor(WeaponClass c, int zoom_level);

struct HumanParams {
    float reaction_ms = 180.0f;  // media da reacao (default do plano)
    float reaction_min_ms = 150.0f;
    float reaction_max_ms = 300.0f;
    float ease = 4.0f;
    // Jitter inicial do ponto de mira (disco uniforme). Decai ate zero durante
    // a correcao: a mira converge para o ponto real.
    float jitter_deg = 0.35f;
    float overshoot_pct = 2.0f;
    // Tolerancia de travamento (graus). Quanto menor, mais preciso o lock.
    float stop_radius_deg = 0.12f;
    // Deslocamento artificial de "miss" por engajamento (0 = mira precisa).
    float miss_pct = 0.0f;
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
    float correction_gain = 0.55f;       // fallback se correction_tau_ms <= 0
    float correction_tau_ms = 35.0f;     // constante de tempo da correcao (ms)
    float duration_jitter_pct = 12.0f;   // variacao percentual do tempo de movimento
    float arc_pct = 10.0f;               // arco lateral (% do erro inicial)
    bool lock_stop_only = true;          // Locked nao faz micro-tracking
    // Anti-briga: detector de takeover humano. override_residual_deg e o
    // deslocamento manual acumulado (graus) dentro de override_window_ms.
    bool override_enabled = true;
    float override_residual_deg = 2.5f;
    float override_window_ms = 80.0f;
    float override_pause_ms = 300.0f;

    HumanParams params_for(WeaponClass w) const;
};

enum class HumanPhase : int { Idle = 0, Reacting, Moving, Correcting, Locked };

const char* human_phase_name(HumanPhase p);

enum class AbortReason : int {
    None = 0,
    TargetLost,
    KeyRelease,
    FocusLost,
    Panic,
    Override,
    Visibility,
    SessionEnd,
};

const char* abort_reason_name(AbortReason r);

struct EngagementRecord {
    int entity_index = -1;
    int weapon_class = static_cast<int>(WeaponClass::Other);
    int bone = 7;  // osso efetivamente mirado (head/neck/chest)
    uint8_t abort_reason = static_cast<uint8_t>(AbortReason::None);
    bool miss = false;
    bool settled = false;
    bool locked = false;
    bool aborted = false;
    bool paused_by_override = false;  // sofreu takeover humano durante o engajamento
    uint32_t override_pauses = 0;
    uint32_t visibility_drops = 0;
    double start_ms = 0.0;
    double react_done_ms = 0.0;
    double move_start_ms = 0.0;
    double settle_ms = 0.0;
    double end_ms = 0.0;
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

// Humanizer v5: reacao 150-300 ms por arma, trajetoria em sino (acelera e
// desacelera, velocidade zero nas pontas) com arco lateral, overshoot e
// jitter inicial como desvios suaves que zeram no fim (sem puxada abrupta),
// tremor senoidal de baixa frequencia, goal atualizado a cada tick (segue
// alvo em movimento), correcao por constante de tempo tau (~35 ms) usando
// dt real de alta resolucao, Locked stop-only (sem micro-tracking) e seed
// por sessao. Trabalha em graus; quem converte em counts e o modulo aim.
class Humanizer {
public:
    explicit Humanizer(const HumanizerConfig& cfg, uint64_t seed_override = 0);

    uint64_t seed() const noexcept { return seed_; }
    void set_weapon(WeaponClass w) noexcept { weapon_ = w; }
    WeaponClass weapon() const noexcept { return weapon_; }
    void set_bone(int bone) noexcept { bone_ = bone; }
    int bone() const noexcept { return bone_; }

    // desired_true = ponto real do alvo (cabeca/osso) para metricas de erro.
    // desired_aim  = ponto desejado com lead de movimento (pode ser igual).
    // now_ms usa relogio monotonico de alta resolucao (monotonic_ms/QPC).
    HumanStep tick(double now_ms, int target_entity_index, const QAngle& current, const QAngle& desired_true,
                   const QAngle& desired_aim, bool target_valid, float fov_deg);

    // Encerra o engajamento atual (fim natural: alvo perdido/sessao).
    void finish(double now_ms);
    // Aborta o engajamento ativo registrando o motivo (tecla/foco/panic/override).
    bool abort(double now_ms, AbortReason reason);

    HumanPhase phase() const noexcept { return phase_; }
    bool idle() const noexcept { return phase_ == HumanPhase::Idle; }
    int target_id() const noexcept { return target_id_; }
    const EngagementRecord& current() const noexcept { return current_; }
    std::vector<EngagementRecord> take_finished();

    const HumanizerConfig& config() const noexcept { return cfg_; }
    // Troca a configuracao em runtime (IPC do painel). O engajamento em
    // andamento mantem os parametros sorteados; o proximo usa a config nova.
    void reconfigure(const HumanizerConfig& cfg) noexcept { cfg_ = cfg; }

private:
    void finalize(double now_ms, bool aborted, AbortReason reason);
    void begin_engagement(double now_ms, int target_id, const QAngle& desired_true, float fov_deg);
    HumanParams active_params() const;
    float next_unit();
    float next_range(float lo, float hi);
    float next_normal(float mean, float stddev);
    float correction_alpha(double now_ms) const;

    HumanizerConfig cfg_;
    uint64_t seed_ = 0;
    std::mt19937_64 rng_;
    WeaponClass weapon_ = WeaponClass::Other;
    int bone_ = 7;

    HumanPhase phase_ = HumanPhase::Idle;
    int target_id_ = -1;
    EngagementRecord current_{};
    std::vector<EngagementRecord> finished_;

    // Estado do engajamento atual. O movimento e uma trajetoria absoluta
    // integrada em commanded_ (sino com aceleracao/desaceleracao + arco,
    // overshoot e jitter que zeram nas pontas), com goal dinamico a cada tick.
    HumanParams params_{};
    float reaction_due_ms_ = 0.0f;
    float bias_yaw_ = 0.0f;
    float bias_pitch_ = 0.0f;
    float jitter_yaw_ = 0.0f;
    float jitter_pitch_ = 0.0f;
    QAngle start_angles_{};
    QAngle move_origin_{};
    QAngle commanded_{};
    QAngle goal_{};
    QAngle prev_goal_{};
    bool have_prev_goal_ = false;
    float initial_err_yaw_ = 0.0f;
    float initial_err_pitch_ = 0.0f;
    float initial_error_deg_ = 0.0f;
    float move_time_ms_ = 0.0f;
    float arc_vec_yaw_ = 0.0f;
    float arc_vec_pitch_ = 0.0f;
    float over_vec_yaw_ = 0.0f;
    float over_vec_pitch_ = 0.0f;
    float tremor_freq_yaw_ = 0.0f;
    float tremor_freq_pitch_ = 0.0f;
    float tremor_phase_yaw_ = 0.0f;
    float tremor_phase_pitch_ = 0.0f;
    double last_valid_ms_ = 0.0;
    double last_tick_ms_ = 0.0;
    bool have_last_tick_ = false;
    float last_fov_deg_ = 0.0f;
};

// Anti-briga (camada 3): detecta movimento humano comparando os angulos
// observados (view angles crus) com a referencia esperada (ultimo angulo
// sincronizado + graus que NOS enviamos via SendInput). Se o residuo passar
// de residual_deg dentro da janela window_ms, dispara pausa de pause_ms.
class HumanOverrideDetector {
public:
    void configure(const HumanizerConfig& cfg) noexcept;
    // Retorna true no tick em que um takeover humano foi detectado.
    // O residuo humano e acumulado vetorialmente ao longo de window_ms e so
    // dispara quando o deslocamento resultante passa de residual_deg (evita
    // falso positivo por micro-ajuste ou ruido de 1 tick).
    // assist_active=false (sem tecla/foco/fora de pausa/em reacao) zera a referencia.
    bool update(double now_ms, const QAngle& view_angles, float sent_yaw_deg, float sent_pitch_deg,
                bool assist_active) noexcept;
    bool active(double now_ms) const noexcept { return now_ms < until_ms_; }
    void reset() noexcept;
    uint64_t pauses() const noexcept { return pauses_; }
    double until_ms() const noexcept { return until_ms_; }
    bool enabled() const noexcept { return enabled_; }

private:
    static constexpr int kMaxPending = 16;
    static constexpr int kMaxHistory = 512;
    void clear_history() noexcept { history_count_ = 0; }
    bool enabled_ = true;
    float residual_deg_ = 2.5f;
    float window_ms_ = 80.0f;
    float pause_ms_ = 300.0f;
    bool have_ = false;
    QAngle ref_{};
    double last_ms_ = 0.0;
    double until_ms_ = 0.0;
    uint64_t pauses_ = 0;
    // Fila de deltas enviados que o jogo ainda pode nao ter aplicado (latencia
    // de 1+ frames/ticks). A referencia esperada considera prefixos aplicados.
    float pending_yaw_[kMaxPending]{};
    float pending_pitch_[kMaxPending]{};
    int pending_count_ = 0;
    // Historico de residuos (delta humano nao explicado pelos nossos envios)
    // dentro da janela deslizante.
    double hist_time_[kMaxHistory]{};
    float hist_yaw_[kMaxHistory]{};
    float hist_pitch_[kMaxHistory]{};
    int history_count_ = 0;
};

}  // namespace onz
