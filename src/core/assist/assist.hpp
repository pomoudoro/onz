#pragma once

#include "core/aim/aim.hpp"
#include "core/config/config.hpp"
#include "core/entities/entities.hpp"
#include "core/human/human.hpp"

#include <cstdint>
#include <optional>

namespace onz {

// RCS por delta de m_vecCsViewPunchAngle: compensa -delta(punch) * strength,
// com clamp por eixo e cauda de recuperacao apos a rajada. Nao escreve memoria
// nem angulos: devolve o passo relativo que o loop converte em SendInput.
struct RcsStep {
    bool active = false;
    bool compensating = false;
    bool just_started = false;
    bool just_ended = false;
    float dyaw = 0.0f;
    float dpitch = 0.0f;
    float delta_deg = 0.0f;  // |dyaw| + |dpitch| pedidos neste tick
};

class RcsController {
public:
    RcsStep update(uint64_t now_ms, WeaponClass wc, int shots_fired, const std::optional<QAngle>& punch,
                   bool armed, const RcsSettings& cfg);
    void reset() noexcept;
    bool active() const noexcept { return active_; }

private:
    bool have_prev_ = false;
    WeaponClass prev_wc_ = WeaponClass::Other;
    QAngle prev_punch_{};
    bool active_ = false;
    uint64_t last_shot_ms_ = 0;
};

// Scope mode (AWP/SSG): Auto cicla o botao direito ate o zoom alvo enquanto ha
// alvo (e volta a 0 depois de release_ms sem alvo); Scope so libera mira/tiro
// com luneta ja aberta sem pressionar botao; Noscope nunca pressiona.
struct ScopeStep {
    bool armed = false;
    bool allowed = true;
    bool clicked = false;
    bool released = false;
    bool suppressed = false;
    bool manual_override = false;
    bool manual_override_started = false;
    int zoom = 0;
    int desired_zoom = 0;
};

class ScopeController {
public:
    // assist_armed = alguma assistencia armada (tecla de mira ou triggerbot);
    // sem ela o autoscope nao inicia clique. Em Auto, mudancas de zoom que nao
    // vieram do nosso clique sao tratadas como escolha manual do usuario e
    // respeitadas por manual_override_ms (respect_manual).
    ScopeStep tick(uint64_t now_ms, WeaponClass wc, const WeaponState& ws, bool has_target,
                   const ScopeSettings& cfg, IMouseSink& mouse, bool focused, bool assist_armed = true);
    void cancel(IMouseSink& mouse, uint64_t now_ms);
    void reset() noexcept;
    bool right_down() const noexcept { return down_; }
    uint64_t manual_events() const noexcept { return manual_events_; }

private:
    bool down_ = false;
    bool pending_ = false;  // clique enviado sem efeito confirmado no zoom
    int click_from_zoom_ = -1;
    uint64_t down_at_ms_ = 0;
    uint64_t last_click_ms_ = 0;
    uint64_t last_target_ms_ = 0;
    int desired_zoom_ = 0;
    bool ever_target_ = false;
    int last_zoom_ = -1;
    bool have_zoom_ = false;
    uint64_t manual_until_ms_ = 0;
    uint64_t manual_events_ = 0;
};

// Triggerbot por m_iIDEntIndex: resolve o indice para o pawn, valida inimigo
// vivo no snapshot, alcance e hitchance aproximado por m_fAccuracyPenalty;
// delay/hold/cooldown e release forcado em perda de foco/desligamento.
struct TriggerContext {
    const EntitySnapshot* snap = nullptr;
    const EntityReader* entities = nullptr;
    const PawnEntity* local = nullptr;
    const WeaponState* ws = nullptr;
    WeaponClass wc = WeaponClass::Other;
    bool scope_allowed = true;
    bool focused = true;
    bool gate_open = true;      // tecla do triggerbot aberta (hold/toggle/always) e sem panic/override
    bool user_firing = false;   // botao esquerdo fisico pressionado (nao injeta clique por cima)
    uint64_t now_ms = 0;
};

struct TriggerStep {
    bool armed = false;
    bool on_target = false;
    bool denied_distance = false;
    bool denied_hitchance = false;
    bool denied_scope = false;
    bool denied_cooldown = false;
    bool denied_weapon = false;  // arma ativa nao e arma de fogo (faca/granela/etc.)
    bool denied_user = false;    // defer_when_user_firing: usuario ja esta atirando
    bool fired = false;
    bool holding = false;
    bool released = false;
    bool fire_failed = false;
    float distance_m = 0.0f;
    float hitchance = 0.0f;
    int target_entity = -1;
};

class Triggerbot {
public:
    TriggerStep tick(const TriggerContext& ctx, const TriggerbotSettings& cfg, IMouseSink& mouse);
    void reset(IMouseSink& mouse);
    bool holding() const noexcept { return holding_; }

private:
    bool holding_ = false;
    uint64_t press_ms_ = 0;
    uint64_t cooldown_until_ms_ = 0;
    uint64_t pending_since_ms_ = 0;
    int pending_entity_ = -1;
};

}  // namespace onz
