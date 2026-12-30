#include "core/target/target.hpp"

#include "core/common.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <optional>

namespace onz {

const char* target_mode_name(TargetMode mode) {
    switch (mode) {
        case TargetMode::Crosshair: return "crosshair";
        case TargetMode::Distance: return "distance";
        case TargetMode::LowestHp: return "lowest_hp";
    }
    return "crosshair";
}

bool parse_target_mode(const std::string& s, TargetMode& out) {
    const std::string v = lower(trim(s));
    if (v == "crosshair" || v == "fov" || v == "menor_fov") {
        out = TargetMode::Crosshair;
        return true;
    }
    if (v == "distance" || v == "distancia" || v == "dist") {
        out = TargetMode::Distance;
        return true;
    }
    if (v == "lowest_hp" || v == "lowesthp" || v == "hp" || v == "menor_hp") {
        out = TargetMode::LowestHp;
        return true;
    }
    return false;
}

// --------------------------------------------------------------- BoneMixer --

BoneWeights BoneMixer::weights_for(WeaponClass wc, bool distance_bias, float distance_m) noexcept {
    BoneWeights w;
    switch (wc) {
        case WeaponClass::AK:
        case WeaponClass::M4:
            w = {65.0f, 15.0f, 20.0f};
            break;
        case WeaponClass::AWP:
        case WeaponClass::SSG:
            w = {80.0f, 10.0f, 10.0f};
            break;
        case WeaponClass::Pistol:
            w = {35.0f, 20.0f, 45.0f};
            break;
        case WeaponClass::Deagle:
            w = {55.0f, 15.0f, 30.0f};
            break;
        case WeaponClass::Other:
        default:
            w = {30.0f, 25.0f, 45.0f};  // Other / SMG / shotgun
            break;
    }
    if (distance_bias && distance_m > 0.0f) {
        if (distance_m >= 30.0f) {
            const float move = w.chest * 0.5f;
            w.chest -= move;
            w.head += move;
        } else if (distance_m <= 12.0f) {
            const float move = w.head * 0.5f;
            w.head -= move;
            w.chest += move;
        }
    }
    return w;
}

int BoneMixer::pick(WeaponClass wc, float distance_m, bool distance_bias, float u1, float u2,
                    int last_bone) noexcept {
    const BoneWeights w = weights_for(wc, distance_bias, distance_m);
    auto choose = [](float head, float neck, float chest, float u) -> int {
        const float total = head + neck + chest;
        if (total <= 0.0f) return kBoneHead;
        const float target = clampf(u, 0.0f, 0.999999f) * total;
        if (target < head) return kBoneHead;
        if (target < head + neck) return kBoneNeck;
        return kBoneChest;
    };
    int picked = choose(w.head, w.neck, w.chest, u1);
    if (picked != last_bone) return picked;
    // Trava de repeticao: evita o mesmo osso em engajamentos consecutivos
    // quando ha alternativa com peso.
    const float h = picked == kBoneHead ? 0.0f : w.head;
    const float n = picked == kBoneNeck ? 0.0f : w.neck;
    const float c = picked == kBoneChest ? 0.0f : w.chest;
    if (h + n + c <= 0.0f) return picked;
    const int alt = choose(h, n, c, u2);
    return alt;
}

int BoneMixer::fallback_chain(int desired_bone, int out[4]) noexcept {
    switch (desired_bone) {
        case kBoneHead:
            out[0] = kBoneHead;
            out[1] = kBoneNeck;
            out[2] = kBoneChest;
            out[3] = -1;
            break;
        case kBoneNeck:
            out[0] = kBoneNeck;
            out[1] = kBoneChest;
            out[2] = kBoneHead;
            out[3] = -1;
            break;
        case kBoneChest:
            out[0] = kBoneChest;
            out[1] = kBoneSpine2;
            out[2] = kBoneNeck;
            out[3] = kBoneHead;
            break;
        default:
            out[0] = kBoneHead;
            out[1] = kBoneNeck;
            out[2] = kBoneChest;
            out[3] = -1;
            break;
    }
    return 4;
}

int BoneMixer::bone_slot(int bone) noexcept {
    switch (bone) {
        case kBoneHead: return 0;
        case kBoneNeck: return 1;
        case kBoneChest: return 2;
        default: return -1;
    }
}

// ------------------------------------------------------------------ target --

bool world_to_screen(const std::array<float, 16>& m, int width, int height, const Vec3& world, Vec2& out) {
    if (!world.finite() || width <= 0 || height <= 0) return false;
    const float x = world.x, y = world.y, z = world.z;
    const float cx = m[0] * x + m[1] * y + m[2] * z + m[3];
    const float cy = m[4] * x + m[5] * y + m[6] * z + m[7];
    const float cw = m[12] * x + m[13] * y + m[14] * z + m[15];
    if (!(cw > 0.1f) || !std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cw)) return false;
    const float fw = static_cast<float>(width);
    const float fh = static_cast<float>(height);
    out.x = fw * 0.5f + (cx / cw) * fw * 0.5f;
    out.y = fh * 0.5f - (cy / cw) * fh * 0.5f;
    return true;
}

bool read_view_angles(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base, QAngle& out) {
    const uint32_t off = offsets.global_offset("dwViewAngles");
    if (off == Offsets::kMissing) return false;
    const auto a = reader.read<QAngle>(client_base + off);
    if (!a || !std::isfinite(a->pitch) || !std::isfinite(a->yaw) || !std::isfinite(a->roll)) return false;
    // Sanidade: pitch de CS fica em [-89, 89] e yaw em [-180, 180].
    if (a->pitch < -90.0f || a->pitch > 90.0f) return false;
    if (a->yaw < -360.0f || a->yaw > 360.0f) return false;
    out = *a;
    return true;
}

void TargetLead::reset() noexcept {
    entity_index_ = -1;
    have_ = false;
    vel_ = {};
    last_ms_ = 0.0;
}

Vec3 TargetLead::predict_point(int entity_index, const Vec3& aim_point, const Vec3& velocity, bool has_velocity,
                               double now_ms, float lead_ms) {
    const float lead_s = clampf(lead_ms, 0.0f, 150.0f) / 1000.0f;
    if (!has_velocity || !velocity.finite() || lead_s <= 0.0f) {
        if (entity_index != entity_index_) {
            entity_index_ = entity_index;
            have_ = false;
            vel_ = {};
            last_ms_ = now_ms;
        }
        return aim_point;
    }
    if (entity_index != entity_index_ || !have_) {
        entity_index_ = entity_index;
        have_ = true;
        vel_ = velocity;
        last_ms_ = now_ms;
    } else {
        const double dt = now_ms >= last_ms_ ? now_ms - last_ms_ : 0.0;
        last_ms_ = now_ms;
        if (dt <= 150.0) {
            constexpr float kAlpha = 0.35f;
            vel_.x += (velocity.x - vel_.x) * kAlpha;
            vel_.y += (velocity.y - vel_.y) * kAlpha;
            vel_.z += (velocity.z - vel_.z) * kAlpha;
        } else {
            vel_ = velocity;
        }
    }
    const float speed = length(vel_);
    const Vec3 clamped = speed > 1200.0f ? vel_ * (1200.0f / speed) : vel_;
    return aim_point + clamped * lead_s;
}

TargetSelector::TargetSelector(uint64_t seed) {
    if (seed == 0) {
        const uint64_t t =
            static_cast<uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
        seed = (t * 0x9E3779B97F4A7C15ULL) ^ 0xA5A5A5A5A5A5A5A5ULL;
    }
    rng_.seed(seed);
}

void TargetSelector::set_seed(uint64_t seed) noexcept { rng_.seed(seed); }

bool TargetSelector::build_candidate(const PawnEntity& p, const PawnEntity& local, const EntityReader& reader,
                                     const QAngle& view_angles, const std::array<float, 16>& view_matrix,
                                     int width, int height, const TargetConfig& cfg, int bone,
                                     TargetCandidate& out) const {
    if (!p.has_eye || !local.has_eye) return false;

    // Fallback em cadeia: tenta o osso escolhido e, se a leitura falhar ou o
    // ponto for implausivel, cai para os proximos da cadeia.
    int chain[4]{};
    BoneMixer::fallback_chain(bone, chain);
    Vec3 aim{};
    bool used_bone = false;
    int used = bone;
    for (int i = 0; i < 4 && chain[i] >= 0; ++i) {
        const auto b = reader.read_bone(p.pawn, p.scene, chain[i]);
        if (b && (*b - p.origin).finite() && length(*b - p.origin) < 200.0f) {
            aim = *b;
            used_bone = true;
            used = chain[i];
            break;
        }
    }
    if (!used_bone) {
        // Fallback final: altura aproximada do osso sobre a origem.
        float dz = 64.0f;
        if (bone == kBoneNeck) dz = 58.0f;
        if (bone == kBoneChest || bone == kBoneSpine2) dz = 46.0f;
        aim = {p.origin.x, p.origin.y, p.origin.z + dz};
        used = bone;
    }

    const QAngle desired = angles_to_point(local.eye, aim);
    if (!std::isfinite(desired.pitch) || !std::isfinite(desired.yaw)) return false;

    out.entity_index = p.entity_index;
    out.pawn = p.pawn;
    out.name = p.name;
    out.team = p.team;
    out.health = p.health;
    out.aim_point = aim;
    out.velocity = p.velocity;
    out.has_velocity = p.has_velocity;
    out.distance = length(aim - local.eye);
    out.desired = desired;
    out.delta_yaw = angle_delta(desired.yaw, view_angles.yaw);
    out.delta_pitch = desired.pitch - view_angles.pitch;
    out.fov_deg = angular_distance_deg(view_angles, desired);
    out.used_bone = used_bone;
    out.bone = used;
    out.requested_bone = bone;
    out.on_screen = world_to_screen(view_matrix, width, height, aim, out.screen);
    (void)cfg;
    return true;
}

bool TargetSelector::better(TargetMode mode, const TargetCandidate& a, const TargetCandidate& b,
                            const TargetConfig& cfg) {
    switch (mode) {
        case TargetMode::Crosshair:
            return a.fov_deg < b.fov_deg - cfg.hysteresis_margin_deg;
        case TargetMode::Distance:
            return a.distance < b.distance * cfg.distance_switch_ratio;
        case TargetMode::LowestHp:
            if (a.health < b.health - cfg.hp_switch_margin) return true;
            if (std::abs(a.health - b.health) <= cfg.hp_switch_margin) {
                return a.fov_deg < b.fov_deg - cfg.hysteresis_margin_deg;
            }
            return false;
    }
    return false;
}

TargetView TargetSelector::select(const EntitySnapshot& snap, const EntityReader& reader, const QAngle& view_angles,
                                  const std::array<float, 16>& view_matrix, int width, int height,
                                  const TargetConfig& cfg, WeaponClass wc, double now_ms) {
    TargetView out;
    const PawnEntity* local = snap.local();
    // So opera com lado definido: T (2) ou CT (3). Espectador/sem time nao mira.
    if (!local || !local->alive || !local->has_eye || !is_playing_team(local->team)) {
        reset();
        return out;
    }

    const float fov = cfg.fov_deg > 0.5f ? cfg.fov_deg : 0.5f;
    const float extended_fov = fov * (cfg.hysteresis > 1.0f ? cfg.hysteresis : 1.0f);
    const float grace_ms = std::max(0.0f, cfg.visibility_grace_ms);
    const bool mix = cfg.bone_mix_enabled;

    std::vector<TargetCandidate> in_fov;
    std::optional<TargetCandidate> locked;
    bool locked_grace = false;
    bool locked_unseen_drop = false;

    for (const auto& p : snap.players) {
        if (p.is_local || !p.alive || p.health <= 0) continue;
        if (!is_playing_team(p.team)) continue;
        if (cfg.ignore_teammates && p.team == local->team) continue;

        const bool is_locked =
            (locked_entity_index_ >= 0 && p.entity_index == locked_entity_index_ && p.pawn == locked_pawn_);
        bool visible = true;
        bool grace_now = false;
        if (cfg.visible_only) {
            visible = p.spotted_by_local;
            if (is_locked) {
                if (visible) {
                    locked_last_visible_ms_ = now_ms;
                    have_locked_visible_ = true;
                } else {
                    const bool grace_ok =
                        have_locked_visible_ && now_ms >= locked_last_visible_ms_ &&
                        (now_ms - locked_last_visible_ms_) <= static_cast<double>(grace_ms);
                    if (grace_ok) {
                        grace_now = true;
                    } else {
                        ++out.unseen_skipped;
                        locked_unseen_drop = true;
                        continue;
                    }
                }
            } else if (!visible) {
                ++out.unseen_skipped;
                continue;
            }
        }

        const int bone = (mix && is_locked && have_locked_bone_) ? locked_bone_ : cfg.bone;
        TargetCandidate c;
        if (!build_candidate(p, *local, reader, view_angles, view_matrix, width, height, cfg, bone, c)) continue;
        ++out.considered;
        if (cfg.max_distance_m > 0.0f && c.distance * 0.0254f > cfg.max_distance_m) {
            ++out.far_skipped;
            continue;
        }
        c.visible = visible;
        if (c.fov_deg <= fov) {
            ++out.in_fov;
            in_fov.push_back(c);
        }
        if (is_locked && c.fov_deg <= extended_fov) {
            locked = c;
            locked_grace = grace_now;
        }
    }

    std::optional<TargetCandidate> best;
    for (const auto& c : in_fov) {
        if (!best) {
            best = c;
            continue;
        }
        switch (cfg.mode) {
            case TargetMode::Crosshair:
                if (c.fov_deg < best->fov_deg) best = c;
                break;
            case TargetMode::Distance:
                if (c.distance < best->distance) best = c;
                break;
            case TargetMode::LowestHp:
                if (c.health < best->health ||
                    (c.health == best->health && c.fov_deg < best->fov_deg)) {
                    best = c;
                }
                break;
        }
    }

    std::optional<TargetCandidate> chosen;
    bool chosen_from_locked = false;
    if (locked) {
        if (!best || (best->entity_index == locked->entity_index && best->pawn == locked->pawn)) {
            chosen = locked;
            chosen_from_locked = true;
            out.grace = locked_grace;
        } else if (better(cfg.mode, *best, *locked, cfg)) {
            chosen = best;
        } else {
            chosen = locked;
            chosen_from_locked = true;
            out.stuck = true;
            out.grace = locked_grace;
        }
    } else if (best) {
        chosen = best;
    }
    if (locked_unseen_drop && !locked) out.dropped_unseen = true;

    if (chosen) {
        out.valid = true;
        out.target = *chosen;

        const bool same_lock = have_locked_bone_ && locked_entity_index_ == out.target.entity_index &&
                               locked_pawn_ == out.target.pawn;
        if (mix) {
            if (!same_lock) {
                const float dist_m = out.target.distance * 0.0254f;
                std::uniform_real_distribution<float> unit(0.0f, 1.0f);
                const int picked = BoneMixer::pick(wc, dist_m, cfg.bone_mix_distance_bias, unit(rng_), unit(rng_),
                                                   last_bone_);
                locked_bone_ = picked;
                have_locked_bone_ = true;
                last_bone_ = picked;
                // Recalcula o candidato com o osso sorteado (o ponto muda) e
                // revalida distancia/FOV; se falhar, mantem o alvo anterior sem
                // trocar o osso registrado.
                bool rebuilt_ok = false;
                const float fov_limit = chosen_from_locked ? extended_fov : fov;
                for (const auto& p : snap.players) {
                    if (p.entity_index != out.target.entity_index || p.pawn != out.target.pawn) continue;
                    TargetCandidate rebuilt;
                    if (build_candidate(p, *local, reader, view_angles, view_matrix, width, height, cfg, picked,
                                        rebuilt)) {
                        const bool dist_ok =
                            !(cfg.max_distance_m > 0.0f && rebuilt.distance * 0.0254f > cfg.max_distance_m);
                        if (dist_ok && rebuilt.fov_deg <= fov_limit) {
                            rebuilt.visible = out.target.visible;
                            out.target = rebuilt;
                            rebuilt_ok = true;
                        }
                    }
                    break;
                }
                if (!rebuilt_ok) {
                    locked_bone_ = out.target.requested_bone;
                    have_locked_bone_ = true;
                    last_bone_ = locked_bone_;
                }
            }
        } else {
            have_locked_bone_ = false;
            locked_bone_ = cfg.bone;
        }

        locked_entity_index_ = out.target.entity_index;
        locked_pawn_ = out.target.pawn;
        if (!cfg.visible_only || out.target.visible) {
            locked_last_visible_ms_ = now_ms;
            have_locked_visible_ = true;
        }
    } else {
        reset();
    }
    return out;
}

}  // namespace onz
