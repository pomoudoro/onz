#include "core/assist/assist.hpp"

#include <algorithm>
#include <cmath>

namespace onz {

// ------------------------------------------------------------------- RCS ---

RcsStep RcsController::update(uint64_t now_ms, WeaponClass wc, int shots_fired, const std::optional<QAngle>& punch,
                              bool armed, const RcsSettings& cfg) {
    RcsStep out;
    if (!punch) {
        if (active_) {
            active_ = false;
            out.just_ended = true;
        }
        have_prev_ = false;
        return out;
    }

    // Primeira leitura ou troca de arma: ancora o punch atual sem compensar
    // um salto que nao veio de tiro desta arma.
    if (!have_prev_ || wc != prev_wc_) {
        have_prev_ = true;
        prev_wc_ = wc;
        prev_punch_ = *punch;
        if (active_) {
            active_ = false;
            out.just_ended = true;
        }
        last_shot_ms_ = now_ms;
        return out;
    }

    if (shots_fired > 0) last_shot_ms_ = now_ms;

    const float pmag = std::fabs(punch->pitch) + std::fabs(punch->yaw);
    const uint64_t tail_ms =
        static_cast<uint64_t>(std::max(0.0f, std::min(cfg.tail_ms, 10000.0f)));
    const bool tail_ok = active_ && last_shot_ms_ != 0 && (now_ms - last_shot_ms_) <= tail_ms && pmag > 0.015f;
    const bool should = armed && (shots_fired > 0 || tail_ok);

    if (should && !active_) {
        active_ = true;
        out.just_started = true;
    } else if (!should && active_) {
        active_ = false;
        out.just_ended = true;
    }
    out.active = active_;

    if (active_) {
        const float dyaw = angle_delta(punch->yaw, prev_punch_.yaw);
        const float dpitch = punch->pitch - prev_punch_.pitch;
        const float k = cfg.strength;
        const float max_step = std::max(0.01f, cfg.max_step_deg);
        const float comp_yaw = clampf(dyaw * k, -max_step, max_step);
        const float comp_pitch = clampf(dpitch * k, -max_step, max_step);
        out.dyaw = -comp_yaw;
        out.dpitch = -comp_pitch;
        out.delta_deg = std::fabs(out.dyaw) + std::fabs(out.dpitch);
        out.compensating = out.delta_deg > 1e-5f;
    }
    prev_punch_ = *punch;
    return out;
}

void RcsController::reset() noexcept {
    have_prev_ = false;
    prev_wc_ = WeaponClass::Other;
    prev_punch_ = QAngle{};
    active_ = false;
    last_shot_ms_ = 0;
}

// ----------------------------------------------------------------- Scope ---

ScopeStep ScopeController::tick(uint64_t now_ms, WeaponClass wc, const WeaponState& ws, bool has_target,
                                const ScopeSettings& cfg, IMouseSink& mouse, bool focused, bool assist_armed) {
    ScopeStep out;
    out.zoom = ws.valid ? ws.zoom_level : 0;

    auto release_right = [&]() {
        if (!down_) return;
        if (mouse.button(MouseButton::Right, false)) out.released = true;
        down_ = false;
    };

    // Fecha o hold do clique direito ja iniciado.
    if (down_) {
        const uint64_t hold_ms =
            static_cast<uint64_t>(std::max(5.0f, std::min(cfg.hold_ms, 500.0f)));
        if (!focused || (now_ms - down_at_ms_) >= hold_ms) release_right();
    }

    const bool sniper = weapon_class_is_sniper(wc) && ws.valid;
    if (!sniper || cfg.mode == ScopeMode::Noscope) {
        release_right();
        out.armed = false;
        out.allowed = true;
        desired_zoom_ = 0;
        ever_target_ = false;
        last_target_ms_ = 0;
        pending_ = false;
        click_from_zoom_ = -1;
        have_zoom_ = false;
        last_zoom_ = -1;
        manual_until_ms_ = 0;
        return out;
    }

    out.armed = true;

    // CS2 aplica o toggle de zoom na soltura do botao direito; o clique so e
    // confirmado quando m_zoomLevel muda. Enquanto pendente, nao reenvia.
    const int cur_zoom = ws.zoom_level;
    bool caused_by_us = false;
    if (pending_ && cur_zoom != click_from_zoom_) {
        pending_ = false;
        caused_by_us = true;
    }
    const bool zoom_changed = have_zoom_ && cur_zoom != last_zoom_;
    last_zoom_ = cur_zoom;
    have_zoom_ = true;

    if (cfg.mode == ScopeMode::Scope) {
        desired_zoom_ = cur_zoom;
        out.desired_zoom = desired_zoom_;
        out.allowed = ws.is_scoped && cur_zoom >= 1;
        return out;
    }

    // Auto (autoscope): mudanca de zoom que nao veio do nosso clique e escolha
    // manual do usuario. Com respect_manual, nao brigamos com ela por
    // manual_override_ms e liberamos mira/trigger no estado escolhido.
    const uint64_t manual_ms =
        static_cast<uint64_t>(std::max(50.0f, std::min(cfg.manual_override_ms, 5000.0f)));
    if (cfg.respect_manual && zoom_changed && !caused_by_us) {
        manual_until_ms_ = now_ms + manual_ms;
        ++manual_events_;
        out.manual_override_started = true;
        ever_target_ = false;
        last_target_ms_ = 0;
        desired_zoom_ = 0;
    }
    const bool manual = manual_until_ms_ != 0 && now_ms < manual_until_ms_;
    if (manual_until_ms_ != 0 && now_ms >= manual_until_ms_) {
        manual_until_ms_ = 0;
        ever_target_ = false;
        last_target_ms_ = 0;
    }
    if (manual) {
        out.manual_override = true;
        desired_zoom_ = cur_zoom;
        out.desired_zoom = cur_zoom;
        out.allowed = true;  // respeita o estado atual do usuario
        return out;
    }

    const bool want_target = has_target && assist_armed;
    if (want_target) {
        last_target_ms_ = now_ms;
        ever_target_ = true;
        desired_zoom_ = cfg.zoom > 0 ? cfg.zoom : 1;
    } else if (ever_target_ && now_ms - last_target_ms_ >=
                                  static_cast<uint64_t>(std::max(0.0f, std::min(cfg.release_ms, 10000.0f)))) {
        desired_zoom_ = 0;
        ever_target_ = false;
    } else if (!ever_target_) {
        desired_zoom_ = 0;
    }
    out.desired_zoom = desired_zoom_;

    const uint64_t cooldown_ms =
        static_cast<uint64_t>(std::max(0.0f, std::min(cfg.toggle_cooldown_ms, 10000.0f)));
    const bool cooldown_ok = last_click_ms_ == 0 || (now_ms - last_click_ms_) >= cooldown_ms;
    // CS2 ignora o botao direito durante a recuperacao do tiro (m_bIsScoped=0
    // com zoom residual): so clica quando a luneta esta de fato aberta, ou
    // quando esta fechada em zoom 0 e o alvo pede luneta.
    const bool can_toggle = ws.is_scoped ? (ws.zoom_level != desired_zoom_)
                                         : (desired_zoom_ > 0 && ws.zoom_level == 0);
    const bool click_allowed = assist_armed || desired_zoom_ == 0;
    if (!pending_ && !down_ && cooldown_ok && can_toggle && click_allowed) {
        if (!focused) {
            out.suppressed = true;
        } else if (mouse.button(MouseButton::Right, true)) {
            down_ = true;
            down_at_ms_ = now_ms;
            last_click_ms_ = now_ms;
            pending_ = true;
            click_from_zoom_ = ws.zoom_level;
            out.clicked = true;
        }
    } else if (pending_ && !down_ && (now_ms - last_click_ms_) >= 450) {
        // Clique sem efeito dentro de 450 ms: libera nova tentativa (o
        // cooldown continua valendo a partir do ultimo clique).
        pending_ = false;
    }

    out.allowed = desired_zoom_ == 0 ? true : (ws.is_scoped && ws.zoom_level == desired_zoom_);
    return out;
}

void ScopeController::cancel(IMouseSink& mouse, uint64_t now_ms) {
    if (!down_) return;
    (void)mouse.button(MouseButton::Right, false);
    down_ = false;
    pending_ = false;
    click_from_zoom_ = -1;
    last_click_ms_ = now_ms;
}

void ScopeController::reset() noexcept {
    down_ = false;
    pending_ = false;
    click_from_zoom_ = -1;
    down_at_ms_ = 0;
    last_click_ms_ = 0;
    last_target_ms_ = 0;
    desired_zoom_ = 0;
    ever_target_ = false;
    last_zoom_ = -1;
    have_zoom_ = false;
    manual_until_ms_ = 0;
}

// --------------------------------------------------------------- Trigger ---

TriggerStep Triggerbot::tick(const TriggerContext& ctx, const TriggerbotSettings& cfg, IMouseSink& mouse) {
    TriggerStep out;
    const uint64_t now = ctx.now_ms;

    const uint64_t cooldown_ms_cfg = static_cast<uint64_t>(std::max(0.0f, std::min(cfg.cooldown_ms, 10000.0f)));

    if (!cfg.enabled || !ctx.gate_open) {
        if (holding_) {
            (void)mouse.button(MouseButton::Left, false);
            holding_ = false;
            out.released = true;
            cooldown_until_ms_ = now + cooldown_ms_cfg;
        }
        pending_since_ms_ = 0;
        pending_entity_ = -1;
        out.armed = cfg.enabled && ctx.gate_open;
        return out;
    }
    out.armed = true;

    if (holding_) {
        out.holding = true;
        const uint64_t hold_ms =
            static_cast<uint64_t>(std::max(1.0f, std::min(cfg.hold_ms, 1000.0f)));
        if (now - press_ms_ >= hold_ms) {
            (void)mouse.button(MouseButton::Left, false);
            holding_ = false;
            out.holding = false;
            out.released = true;
            cooldown_until_ms_ = now + cooldown_ms_cfg;
        }
    }

    if (!ctx.focused) {
        if (holding_) {
            (void)mouse.button(MouseButton::Left, false);
            holding_ = false;
            out.holding = false;
            out.released = true;
            cooldown_until_ms_ = now + cooldown_ms_cfg;
        }
        pending_since_ms_ = 0;
        pending_entity_ = -1;
        return out;
    }

    auto clear_pending = [&]() {
        pending_since_ms_ = 0;
        pending_entity_ = -1;
    };

    if (!ctx.local || !ctx.entities || !ctx.snap || !ctx.ws || !ctx.ws->valid) {
        clear_pending();
        return out;
    }

    // Seguranca: so dispara com arma de fogo (nunca faca/granela/taser/C4).
    if (!weapon_def_is_firearm(ctx.ws->def_index)) {
        if (holding_) {
            (void)mouse.button(MouseButton::Left, false);
            holding_ = false;
            out.holding = false;
            out.released = true;
            cooldown_until_ms_ = now + cooldown_ms_cfg;
        }
        out.denied_weapon = true;
        clear_pending();
        return out;
    }
    const int raw = ctx.local->ident_index;
    if (raw <= 0) {
        clear_pending();
        return out;
    }
    const auto resolved = ctx.entities->resolve_entity_handle_value(raw);
    if (!resolved) {
        clear_pending();
        return out;
    }

    const PawnEntity* cand = nullptr;
    for (const auto& p : ctx.snap->players) {
        if (p.pawn == *resolved) {
            cand = &p;
            break;
        }
    }
    if (!cand || cand->is_local || !cand->alive || cand->health <= 0 || !is_playing_team(cand->team) ||
        cand->team == ctx.local->team) {
        clear_pending();
        return out;
    }

    out.on_target = true;
    out.target_entity = cand->entity_index;
    if (ctx.local->has_eye && cand->has_eye) {
        out.distance_m = length(cand->eye - ctx.local->eye) * 0.0254f;
    } else if (ctx.local->has_origin && cand->has_origin) {
        out.distance_m = length(cand->origin - ctx.local->origin) * 0.0254f;
    }

    bool ok = true;
    if (cfg.max_distance_m > 0.0f && out.distance_m > cfg.max_distance_m) {
        out.denied_distance = true;
        ok = false;
    }
    if (!ctx.scope_allowed) {
        out.denied_scope = true;
        ok = false;
    }
    float hc = 1.0f;
    if (cfg.accuracy_zero > 0.0f) {
        const float pen = std::max(0.0f, ctx.ws->accuracy_penalty);
        hc = clampf(1.0f - pen / cfg.accuracy_zero, 0.0f, 1.0f);
    }
    out.hitchance = hc;
    if (hc + 1e-4f < cfg.min_hitchance) {
        out.denied_hitchance = true;
        ok = false;
    }
    if (!ok) {
        clear_pending();
        return out;
    }
    if (holding_) return out;
    // Nao injeta clique por cima do botao esquerdo fisico do usuario.
    if (cfg.defer_when_user_firing && ctx.user_firing) {
        out.denied_user = true;
        clear_pending();
        return out;
    }
    if (now < cooldown_until_ms_) {
        out.denied_cooldown = true;
        return out;
    }

    if (pending_since_ms_ == 0 || pending_entity_ != cand->entity_index) {
        pending_since_ms_ = now;
        pending_entity_ = cand->entity_index;
    }
    const uint64_t delay_ms =
        static_cast<uint64_t>(std::max(0.0f, std::min(cfg.delay_ms, 5000.0f)));
    if (now - pending_since_ms_ < delay_ms) return out;

    if (mouse.button(MouseButton::Left, true)) {
        holding_ = true;
        press_ms_ = now;
        pending_since_ms_ = 0;
        pending_entity_ = -1;
        out.fired = true;
        out.holding = true;
    } else {
        out.fire_failed = true;
        pending_since_ms_ = now;
    }
    return out;
}

void Triggerbot::reset(IMouseSink& mouse) {
    if (holding_) {
        (void)mouse.button(MouseButton::Left, false);
        holding_ = false;
    }
    pending_since_ms_ = 0;
    pending_entity_ = -1;
}

}  // namespace onz
