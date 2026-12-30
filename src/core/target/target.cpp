#include "core/target/target.hpp"

#include "core/common.hpp"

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
    vyaw_ = 0.0f;
    vpitch_ = 0.0f;
    last_ms_ = 0;
}

QAngle TargetLead::predict(int entity_index, const QAngle& desired, uint64_t now_ms, float lead_ms) {
    if (entity_index != entity_index_ || !have_ || now_ms <= last_ms_) {
        entity_index_ = entity_index;
        have_ = true;
        last_ = desired;
        last_ms_ = now_ms;
        vyaw_ = 0.0f;
        vpitch_ = 0.0f;
        return desired;
    }
    const float dt = static_cast<float>(now_ms - last_ms_) / 1000.0f;
    last_ms_ = now_ms;
    // Intervalos grandes (perda/troca de alvo) nao alimentam a velocidade.
    if (dt > 0.0f && dt <= 0.12f) {
        constexpr float kMaxSpeedDegS = 360.0f;
        constexpr float kAlpha = 0.35f;
        const float inst_yaw = clampf(angle_delta(desired.yaw, last_.yaw) / dt, -kMaxSpeedDegS, kMaxSpeedDegS);
        const float inst_pitch = clampf((desired.pitch - last_.pitch) / dt, -kMaxSpeedDegS, kMaxSpeedDegS);
        vyaw_ += (inst_yaw - vyaw_) * kAlpha;
        vpitch_ += (inst_pitch - vpitch_) * kAlpha;
    }
    last_ = desired;

    QAngle out = desired;
    const float lead_s = clampf(lead_ms, 0.0f, 150.0f) / 1000.0f;
    if (lead_s > 0.0f) {
        out.yaw = normalize_yaw(desired.yaw + vyaw_ * lead_s);
        out.pitch = clampf(desired.pitch + vpitch_ * lead_s, -89.0f, 89.0f);
    }
    return out;
}

bool TargetSelector::build_candidate(const PawnEntity& p, const PawnEntity& local, const EntityReader& reader,
                                     const QAngle& view_angles, const std::array<float, 16>& view_matrix,
                                     int width, int height, const TargetConfig& cfg, TargetCandidate& out) const {
    if (!p.has_eye || !local.has_eye) return false;

    const int bone = cfg.bone;
    Vec3 aim{};
    bool used_bone = false;
    if (const auto b = reader.read_bone(p.pawn, p.scene, bone); b && (*b - p.origin).finite() &&
                                                                   length(*b - p.origin) < 200.0f) {
        aim = *b;
        used_bone = true;
    } else {
        // Fallback: altura aproximada do osso sobre a origem.
        float dz = 64.0f;
        if (bone == kBoneNeck) dz = 58.0f;
        if (bone == kBoneChest) dz = 46.0f;
        aim = {p.origin.x, p.origin.y, p.origin.z + dz};
    }

    const QAngle desired = angles_to_point(local.eye, aim);
    if (!std::isfinite(desired.pitch) || !std::isfinite(desired.yaw)) return false;

    out.entity_index = p.entity_index;
    out.pawn = p.pawn;
    out.name = p.name;
    out.team = p.team;
    out.health = p.health;
    out.aim_point = aim;
    out.distance = length(aim - local.eye);
    out.desired = desired;
    out.delta_yaw = angle_delta(desired.yaw, view_angles.yaw);
    out.delta_pitch = desired.pitch - view_angles.pitch;
    out.fov_deg = angular_distance_deg(view_angles, desired);
    out.used_bone = used_bone;
    out.on_screen = world_to_screen(view_matrix, width, height, aim, out.screen);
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
                                  const TargetConfig& cfg) {
    TargetView out;
    const PawnEntity* local = snap.local();
    // So opera com lado definido: T (2) ou CT (3). Espectador/sem time nao mira.
    if (!local || !local->alive || !local->has_eye || !is_playing_team(local->team)) {
        reset();
        return out;
    }

    const float fov = cfg.fov_deg > 0.5f ? cfg.fov_deg : 0.5f;
    const float extended_fov = fov * (cfg.hysteresis > 1.0f ? cfg.hysteresis : 1.0f);

    std::vector<TargetCandidate> in_fov;
    std::optional<TargetCandidate> locked;

    for (const auto& p : snap.players) {
        if (p.is_local || !p.alive || p.health <= 0) continue;
        if (!is_playing_team(p.team)) continue;
        if (cfg.ignore_teammates && p.team == local->team) continue;
        TargetCandidate c;
        if (!build_candidate(p, *local, reader, view_angles, view_matrix, width, height, cfg, c)) continue;
        ++out.considered;

        const bool is_locked =
            (locked_entity_index_ >= 0 && p.entity_index == locked_entity_index_ && p.pawn == locked_pawn_);
        if (c.fov_deg <= fov) {
            ++out.in_fov;
            in_fov.push_back(c);
        }
        if (is_locked && c.fov_deg <= extended_fov) {
            locked = std::move(c);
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

    if (locked) {
        if (!best || (best->entity_index == locked->entity_index && best->pawn == locked->pawn)) {
            out.target = *locked;
            out.valid = true;
        } else if (better(cfg.mode, *best, *locked, cfg)) {
            out.target = *best;
            out.valid = true;
        } else {
            out.target = *locked;
            out.valid = true;
            out.stuck = true;
        }
    } else if (best) {
        out.target = *best;
        out.valid = true;
    }

    if (out.valid) {
        locked_entity_index_ = out.target.entity_index;
        locked_pawn_ = out.target.pawn;
    } else {
        reset();
    }
    return out;
}

}  // namespace onz
