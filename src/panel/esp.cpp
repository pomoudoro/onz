#include "panel/esp.hpp"

#include "core/common.hpp"

#include <imgui/imgui.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace onz::panel {

namespace {

struct Rgb {
    int r, g, b;
};

constexpr Rgb kColAlly{64, 200, 255};
constexpr Rgb kColVis{255, 84, 56};
constexpr Rgb kColWall{236, 72, 150};
constexpr Rgb kColTarget{255, 222, 70};
constexpr Rgb kColArmor{96, 180, 255};
constexpr Rgb kColC4{255, 84, 56};
constexpr Rgb kColWeapon{235, 225, 180};

// Alguns builds trazem ossos outlier (~1000u da origem do pawn) na array do
// esqueleto. Projetar esses pontos estoura o bbox e as barras de HP/armadura.
constexpr float kMaxBoneOffsetUnits = 120.0f;

ImU32 rgba(const Rgb& c, int a) { return IM_COL32(c.r, c.g, c.b, a); }

Rgb rgb_from_floats(const float c[3]) {
    auto f = [](float v) { return static_cast<int>(clampf(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return Rgb{f(c[0]), f(c[1]), f(c[2])};
}

void dashed_line(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, float thick, float dash = 6.0f, float gap = 4.0f);

void corner_box(ImDrawList* dl, ImVec2 p0, ImVec2 p1, ImU32 col, float thick, bool solid) {
    const float w = p1.x - p0.x;
    const float h = p1.y - p0.y;
    if (w < 2.0f || h < 2.0f) return;
    const float lx = std::max(4.0f, w * 0.22f);
    const float ly = std::max(4.0f, h * 0.22f);
    auto seg = [&](ImVec2 a, ImVec2 b) {
        if (solid) {
            dl->AddLine(a, b, col, thick);
        } else {
            dashed_line(dl, a, b, col, thick);
        }
    };
    seg(p0, ImVec2(p0.x + lx, p0.y));
    seg(p0, ImVec2(p0.x, p0.y + ly));
    seg(ImVec2(p1.x, p0.y), ImVec2(p1.x - lx, p0.y));
    seg(ImVec2(p1.x, p0.y), ImVec2(p1.x, p0.y + ly));
    seg(p1, ImVec2(p1.x - lx, p1.y));
    seg(p1, ImVec2(p1.x, p1.y - ly));
    seg(ImVec2(p0.x, p1.y), ImVec2(p0.x + lx, p1.y));
    seg(ImVec2(p0.x, p1.y), ImVec2(p0.x, p1.y - ly));
}

Rgb grenade_color(GrenadeKind kind) {
    switch (kind) {
        case GrenadeKind::HE: return Rgb{255, 140, 60};
        case GrenadeKind::Flashbang: return Rgb{250, 230, 90};
        case GrenadeKind::Smoke: return Rgb{190, 200, 210};
        case GrenadeKind::Molotov: return Rgb{255, 90, 50};
        case GrenadeKind::Decoy: return Rgb{120, 200, 255};
        default: return Rgb{230, 230, 230};
    }
}

void dashed_line(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, float thick, float dash, float gap) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.5f) return;
    const float ux = dx / len;
    const float uy = dy / len;
    float t = 0.0f;
    while (t < len) {
        const float t1 = std::min(len, t + dash);
        dl->AddLine(ImVec2(a.x + ux * t, a.y + uy * t), ImVec2(a.x + ux * t1, a.y + uy * t1), col, thick);
        t = t1 + gap;
    }
}

void dashed_rect(ImDrawList* dl, ImVec2 p0, ImVec2 p1, ImU32 col, float thick) {
    dashed_line(dl, p0, ImVec2(p1.x, p0.y), col, thick);
    dashed_line(dl, ImVec2(p1.x, p0.y), p1, col, thick);
    dashed_line(dl, p1, ImVec2(p0.x, p1.y), col, thick);
    dashed_line(dl, ImVec2(p0.x, p1.y), p0, col, thick);
}

void dashed_circle(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float thick) {
    constexpr int kSegs = 80;
    constexpr float kTau = 6.283185307179586f;
    const float step = kTau / static_cast<float>(kSegs);
    int i = 0;
    while (i < kSegs) {
        const int run = 2;
        if ((i / run) % 2 == 0) {
            for (int k = 0; k < run && i + k < kSegs; ++k) {
                const float a0 = step * static_cast<float>(i + k);
                const float a1 = a0 + step;
                dl->AddLine(ImVec2(c.x + std::cos(a0) * r, c.y + std::sin(a0) * r),
                            ImVec2(c.x + std::cos(a1) * r, c.y + std::sin(a1) * r), col, thick);
            }
        }
        i += run;
    }
}

float fov_radius_px(const Vec3& eye, const QAngle& angles, float fov_deg, const std::array<float, 16>& matrix, int width,
                    int height) {
    const Vec3 fwd = forward_from_angles(angles);
    const Vec3 up{0.0f, 0.0f, 1.0f};
    const Vec3 right = normalized(Vec3{fwd.y * up.z - fwd.z * up.y, fwd.z * up.x - fwd.x * up.z,
                                       fwd.x * up.y - fwd.y * up.x});
    const float rad = deg2rad(std::max(0.5f, fov_deg));
    const Vec3 dir = fwd * std::cos(rad) + right * std::sin(rad);
    Vec2 sp{};
    if (!world_to_screen(matrix, width, height, eye + dir * 1000.0f, sp)) return 0.0f;
    const float cx = static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(height) * 0.5f;
    return std::hypot(sp.x - cx, sp.y - cy);
}

struct RenderedPlayer {
    const PawnEntity* pawn = nullptr;
    bool ally = false;
    bool visible = false;
    bool is_target = false;
    std::optional<Skeleton> skeleton;
    std::array<Vec2, skel::kCount> screen{};
    std::array<bool, skel::kCount> proj{};
    bool has_box = false;
    float min_x = 0.0f, min_y = 0.0f, max_x = 0.0f, max_y = 0.0f;
    float dist_m = 0.0f;
};

}  // namespace

ImU32 hud_rgba(int r, int g, int b, int a) { return IM_COL32(r, g, b, a); }

const char* def_label(int def, WeaponClass wc) {
    switch (def) {
        case 1: return "Deagle";
        case 2: return "Dual Berettas";
        case 4: return "Glock-18";
        case 7: return "AK-47";
        case 9: return "AWP";
        case 16: return "M4A4";
        case 40: return "SSG 08";
        case 60: return "M4A1-S";
        case 61: return "USP-S";
        case 59:
        case 42:
        case 41: return "Knife";
        default: return weapon_class_name(wc);
    }
}

void draw_text_shadow(ImDrawList* dl, ImVec2 pos, ImU32 col, const std::string& text) {
    dl->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 200), text.c_str());
    dl->AddText(pos, col, text.c_str());
}

void draw_hud_box(ImDrawList* dl, int width, const std::string& heading,
                  const std::vector<std::pair<std::string, ImU32>>& lines, float x, float y) {
    const float line_h = 17.0f;
    float max_w = ImGui::CalcTextSize(heading.c_str()).x;
    for (const auto& l : lines) max_w = std::max(max_w, ImGui::CalcTextSize(l.first.c_str()).x);
    const float box_w = std::min(static_cast<float>(width) - 24.0f, max_w + 22.0f);
    const float box_h = 14.0f + line_h * static_cast<float>(lines.size() + 1);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + box_w, y + box_h), IM_COL32(8, 8, 12, 178), 4.0f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + box_w, y + box_h), IM_COL32(255, 75, 46, 190), 4.0f, 0, 1.0f);
    draw_text_shadow(dl, ImVec2(x + 10.0f, y + 6.0f), IM_COL32(255, 120, 96, 255), heading);
    float ty = y + 6.0f + line_h;
    for (const auto& l : lines) {
        draw_text_shadow(dl, ImVec2(x + 10.0f, ty), l.second, l.first);
        ty += line_h;
    }
}

bool draw_esp(const EspFrame& in, const VisualConfig& vis) {
    if (!in.have_matrix || !in.have_angles || !in.have_players || !in.snap || !in.entities) return false;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const int width = in.width;
    const int height = in.height;
    const auto& matrix = in.matrix;
    const EntitySnapshot& snap = *in.snap;
    const EntityReader& entities = *in.entities;
    const PawnEntity* local = in.local;
    const TargetView* target_view = in.target;

    const float cx = static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(height) * 0.5f;

    // ---- FOV circle + crosshair ----
    if (vis.show_fov && local && local->has_eye) {
        const float radius = fov_radius_px(local->eye, in.view_angles, in.fov_deg, matrix, width, height);
        if (radius > 2.0f) dashed_circle(dl, ImVec2(cx, cy), radius, IM_COL32(255, 75, 46, 130), 1.4f);
    }
    if (vis.show_crosshair) {
        const ImU32 cross = IM_COL32(255, 255, 255, 150);
        dl->AddLine(ImVec2(cx - 5.0f, cy), ImVec2(cx - 1.5f, cy), cross, 1.0f);
        dl->AddLine(ImVec2(cx + 1.5f, cy), ImVec2(cx + 5.0f, cy), cross, 1.0f);
        dl->AddLine(ImVec2(cx, cy - 5.0f), ImVec2(cx, cy - 1.5f), cross, 1.0f);
        dl->AddLine(ImVec2(cx, cy + 1.5f), ImVec2(cx, cy + 5.0f), cross, 1.0f);
    }

    // ---- WORLD (S2.2): granadas, armas no chao, C4 e timer ----
    if (const WorldSnapshot* world = in.world) {
        auto project_marker = [&](const Vec3& origin, float dz, Vec2& out_sp) -> bool {
            Vec3 p = origin;
            p.z += dz;
            if (!world_to_screen(matrix, width, height, p, out_sp)) return false;
            return out_sp.x > -80.0f && out_sp.x < static_cast<float>(width) + 80.0f && out_sp.y > -40.0f &&
                   out_sp.y < static_cast<float>(height) + 40.0f;
        };
        auto dist_to = [&](const Vec3& p) -> float {
            if (!local || !local->has_eye) return -1.0f;
            return length(p - local->eye) * 0.0254f;
        };
        auto over_max_dist = [&](float d) { return vis.max_dist_m > 0.0f && d >= 0.0f && d > vis.max_dist_m; };

        if (vis.show_ground_weapons) {
            for (const auto& wp : world->ground_weapons) {
                if (!wp.has_origin) continue;
                if (vis.skip_dormant && wp.has_dormant && wp.dormant) continue;
                const float d = dist_to(wp.origin);
                if (over_max_dist(d)) continue;
                Vec2 sp{};
                if (!project_marker(wp.origin, 4.0f, sp)) continue;
                const ImU32 col = rgba(kColWeapon, 235);
                dl->AddRect(ImVec2(sp.x - 4.0f, sp.y - 4.0f), ImVec2(sp.x + 4.0f, sp.y + 4.0f), col, 0.0f, 0, 1.4f);
                std::string lbl = wp.label.empty() ? wp.designer_name : wp.label;
                if (d >= 0.0f) lbl += fmt(" %.0fm", d);
                draw_text_shadow(dl, ImVec2(sp.x + 7.0f, sp.y - 7.0f), col, lbl);
            }
        }
        if (vis.show_grenades) {
            for (const auto& g : world->grenades) {
                if (!g.has_origin) continue;
                if (vis.skip_dormant && g.has_dormant && g.dormant) continue;
                const float d = dist_to(g.origin);
                if (over_max_dist(d)) continue;
                Vec2 sp{};
                if (!project_marker(g.origin, g.projectile ? 8.0f : 4.0f, sp)) continue;
                const Rgb gc = grenade_color(g.kind);
                const ImU32 col = rgba(gc, 240);
                dl->AddCircleFilled(ImVec2(sp.x, sp.y), 4.5f, col);
                dl->AddCircle(ImVec2(sp.x, sp.y), 6.5f, IM_COL32(0, 0, 0, 190), 0, 1.5f);
                std::string lbl = fmt("%s %s", grenade_kind_name(g.kind), g.projectile ? "proj" : "item");
                if (d >= 0.0f) lbl += fmt(" %.0fm", d);
                if (g.projectile && g.has_detonate_time && world->have_curtime) {
                    const float left = g.detonate_left(world->curtime);
                    if (left > 0.0f && left < 60.0f) lbl += fmt(" %.1fs", left);
                }
                draw_text_shadow(dl, ImVec2(sp.x + 8.0f, sp.y - 7.0f), col, lbl);
            }
        }
        const auto& c4 = world->c4;
        if (vis.show_c4 && c4.present && c4.has_origin) {
            Vec2 sp{};
            if (project_marker(c4.origin, 8.0f, sp)) {
                const ImU32 col = rgba(kColC4, 255);
                dl->AddQuad(ImVec2(sp.x, sp.y - 8.0f), ImVec2(sp.x + 7.0f, sp.y), ImVec2(sp.x, sp.y + 8.0f),
                            ImVec2(sp.x - 7.0f, sp.y), col, 2.0f);
                std::string lbl = fmt("C4 [%s]", c4.site_label());
                if (c4.ticking && c4.has_blow_time && world->have_curtime) {
                    lbl += fmt(" %.1fs", std::max(0.0f, c4.time_left(world->curtime)));
                } else if (c4.defused) {
                    lbl += " DEFUSED";
                } else if (c4.exploded) {
                    lbl += " EXPLODED";
                }
                if (c4.being_defused && c4.has_defuse_countdown && world->have_curtime) {
                    lbl += fmt(" | DEFUSE %.1fs", std::max(0.0f, c4.defuse_left(world->curtime)));
                }
                draw_text_shadow(dl, ImVec2(sp.x + 10.0f, sp.y - 7.0f), col, lbl);
            }
        }
        if (vis.show_c4_timer_hud && c4.present && (c4.ticking || c4.being_defused || c4.defused || c4.exploded)) {
            const char* state_txt = c4.defused ? "DESARMADA"
                                    : c4.exploded ? "EXPLODIU"
                                    : c4.being_defused ? "DESARMANDO"
                                    : c4.ticking ? "PLANTADA"
                                                 : "INATIVA";
            std::string head = fmt("C4 [%s] %s", c4.site_label(), state_txt);
            std::string l1;
            if (c4.defused) {
                l1 = "BOMBA DESARMADA";
            } else if (c4.exploded) {
                l1 = "BOMBA EXPLODIU";
            } else if (c4.has_blow_time && world->have_curtime) {
                l1 = fmt("BOMBA %.1fs", std::max(0.0f, c4.time_left(world->curtime)));
            } else {
                l1 = "timer indisponivel";
            }
            std::string l2;
            if (c4.cannot_be_defused) {
                l2 = "nao pode desarmar";
            } else if (c4.being_defused && c4.has_defuse_countdown && world->have_curtime) {
                l2 = fmt("DEFUSE %.1fs", std::max(0.0f, c4.defuse_left(world->curtime)));
            }
            const ImVec2 ts_head = ImGui::CalcTextSize(head.c_str());
            const ImVec2 ts_l1 = ImGui::CalcTextSize(l1.c_str());
            const ImVec2 ts_l2 = l2.empty() ? ImVec2(0.0f, 0.0f) : ImGui::CalcTextSize(l2.c_str());
            const float box_w = std::max({ts_head.x, ts_l1.x, ts_l2.x}) + 22.0f;
            const float line_h = 17.0f;
            const float box_h = 12.0f + line_h * (l2.empty() ? 2.0f : 3.0f);
            const float bx = (static_cast<float>(width) - box_w) * 0.5f;
            const float by = 12.0f;
            const ImU32 accent = c4.defused ? IM_COL32(120, 224, 140, 255)
                                : c4.exploded ? IM_COL32(255, 86, 74, 255)
                                : (c4.being_defused || c4.ten_sec_warning) ? IM_COL32(250, 210, 70, 255)
                                                                           : IM_COL32(255, 96, 82, 255);
            dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + box_w, by + box_h), IM_COL32(8, 8, 12, 188), 4.0f);
            dl->AddRect(ImVec2(bx, by), ImVec2(bx + box_w, by + box_h), accent, 4.0f, 0, 1.4f);
            draw_text_shadow(dl, ImVec2(bx + 10.0f, by + 5.0f), accent, head);
            draw_text_shadow(dl, ImVec2(bx + 10.0f, by + 5.0f + line_h),
                             c4.ten_sec_warning ? IM_COL32(250, 210, 70, 255) : IM_COL32(235, 236, 240, 245), l1);
            if (!l2.empty()) {
                draw_text_shadow(dl, ImVec2(bx + 10.0f, by + 5.0f + line_h * 2.0f), IM_COL32(250, 210, 70, 255), l2);
            }
            if (c4.ticking && !c4.defused && !c4.exploded && c4.has_timer_length && c4.timer_length > 0.0f &&
                c4.has_blow_time && world->have_curtime) {
                const float frac =
                    clampf(std::max(0.0f, c4.time_left(world->curtime)) / c4.timer_length, 0.0f, 1.0f);
                const float bar_y = by + box_h - 3.5f;
                dl->AddRectFilled(ImVec2(bx + 10.0f, bar_y), ImVec2(bx + box_w - 10.0f, bar_y + 2.5f),
                                  IM_COL32(255, 255, 255, 36));
                dl->AddRectFilled(ImVec2(bx + 10.0f, bar_y),
                                  ImVec2(bx + 10.0f + (box_w - 20.0f) * frac, bar_y + 2.5f), accent);
            }
        }
    }

    // ---- coleta de jogadores para desenhar ----
    std::vector<RenderedPlayer> draw_list;
    draw_list.reserve(snap.players.size());
    for (const auto& p : snap.players) {
        if (p.is_local || !p.alive || p.health <= 0) continue;
        if (vis.skip_dormant && p.has_dormant && p.dormant) continue;
        const bool ally = local && p.team == local->team;
        if (ally && !vis.show_allies) continue;
        if (!local && !vis.show_allies && !is_playing_team(p.team)) continue;

        RenderedPlayer rp;
        rp.pawn = &p;
        rp.ally = ally;
        rp.visible = p.spotted_by_local;
        rp.is_target = vis.show_target && target_view && target_view->valid &&
                       target_view->target.entity_index == p.entity_index && target_view->target.pawn == p.pawn;
        if (local && local->has_eye && p.has_origin) {
            rp.dist_m = length(p.origin + Vec3{0.0f, 0.0f, 64.0f} - local->eye) * 0.0254f;
            if (vis.max_dist_m > 0.0f && rp.dist_m > vis.max_dist_m) continue;
        }
        if (vis.show_skeleton || vis.show_box) {
            rp.skeleton = entities.read_skeleton(p.pawn, p.scene);
            if (rp.skeleton) {
                const float wf = static_cast<float>(width);
                const float hf = static_cast<float>(height);
                for (int b = 0; b < skel::kCount; ++b) {
                    if (!rp.skeleton->has(b)) continue;
                    if (p.has_origin && length(rp.skeleton->get(b) - p.origin) > kMaxBoneOffsetUnits) continue;
                    Vec2 sp{};
                    if (!world_to_screen(matrix, width, height, rp.skeleton->get(b), sp)) continue;
                    rp.screen[b] = sp;
                    rp.proj[b] = sp.x > -wf && sp.x < wf * 2.0f && sp.y > -hf && sp.y < hf * 2.0f;
                }
                float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
                int used = 0;
                for (int b = 0; b < skel::kCount; ++b) {
                    if (!rp.proj[b]) continue;
                    if (rp.screen[b].x < 0.0f || rp.screen[b].x > wf || rp.screen[b].y < 0.0f || rp.screen[b].y > hf) {
                        continue;
                    }
                    minx = std::min(minx, rp.screen[b].x);
                    miny = std::min(miny, rp.screen[b].y);
                    maxx = std::max(maxx, rp.screen[b].x);
                    maxy = std::max(maxy, rp.screen[b].y);
                    ++used;
                }
                if (used >= 2 && maxx > minx && maxy > miny) {
                    const float pad = std::max(3.0f, (maxy - miny) * 0.06f);
                    rp.min_x = minx - pad;
                    rp.min_y = miny - pad;
                    rp.max_x = maxx + pad;
                    rp.max_y = maxy + pad;
                    rp.has_box = true;
                }
            }
        }
        draw_list.push_back(std::move(rp));
    }
    // aliados primeiro, inimigos depois, alvo por ultimo
    std::sort(draw_list.begin(), draw_list.end(), [](const RenderedPlayer& a, const RenderedPlayer& b) {
        const int ka = a.is_target ? 3 : (a.ally ? 1 : 2);
        const int kb = b.is_target ? 3 : (b.ally ? 1 : 2);
        return ka < kb;
    });

    for (const auto& rp : draw_list) {
        if (!rp.pawn) continue;
        const PawnEntity& p = *rp.pawn;
        Rgb base = rp.ally ? kColAlly : (rp.visible ? kColVis : kColWall);
        if (!rp.ally && vis.box_custom_color) base = rgb_from_floats(vis.box_color);
        const bool solid = rp.ally || rp.visible;

        // snaplines
        if (vis.show_snaplines) {
            if (rp.has_box) {
                const ImVec2 dst(cx, static_cast<float>(height));
                const ImVec2 head(0.5f * (rp.min_x + rp.max_x), rp.min_y);
                if (solid) {
                    dl->AddLine(dst, head, rgba(base, rp.ally ? 80 : 110), 1.0f);
                } else {
                    dashed_line(dl, dst, head, rgba(base, 120), 1.0f);
                }
            } else if (p.has_eye) {
                Vec2 sp{};
                if (world_to_screen(matrix, width, height, p.eye, sp)) {
                    const ImVec2 dst(cx, static_cast<float>(height));
                    if (solid) {
                        dl->AddLine(dst, ImVec2(sp.x, sp.y), rgba(base, 70), 1.0f);
                    } else {
                        dashed_line(dl, dst, ImVec2(sp.x, sp.y), rgba(base, 80), 1.0f);
                    }
                }
            }
        }

        // esqueleto
        if (vis.show_skeleton && rp.skeleton) {
            const ImU32 bone = rgba(base, solid ? 245 : 200);
            for (const auto& link : skeleton_links()) {
                if (!rp.proj[link.a] || !rp.proj[link.b]) continue;
                const ImVec2 a(rp.screen[link.a].x, rp.screen[link.a].y);
                const ImVec2 b(rp.screen[link.b].x, rp.screen[link.b].y);
                if (solid) {
                    dl->AddLine(a, b, bone, 2.0f);
                } else {
                    dashed_line(dl, a, b, bone, 2.0f);
                }
            }
            if (rp.proj[skel::kHead]) {
                const ImVec2 hp(rp.screen[skel::kHead].x, rp.screen[skel::kHead].y);
                dl->AddCircleFilled(hp, 2.5f, rgba(base, 255));
            }
        } else if (p.has_eye) {
            Vec2 sp{};
            if (world_to_screen(matrix, width, height, p.eye, sp)) {
                dl->AddRect(ImVec2(sp.x - 5.0f, sp.y - 5.0f), ImVec2(sp.x + 5.0f, sp.y + 5.0f), rgba(base, 220), 0.0f, 0,
                            2.0f);
            }
        }

        // caixa + HP/armor + textos
        if (rp.has_box) {
            const float bh = rp.max_y - rp.min_y;
            const float bar_w = 4.0f;
            const float bar_x = rp.min_x - 8.0f;
            const float bar_top = rp.min_y;
            const float bar_h = std::max(18.0f, bh);
            if (vis.show_box) {
                const ImVec2 p0(rp.min_x, rp.min_y);
                const ImVec2 p1(rp.max_x, rp.max_y);
                if (vis.box_style == 1) {
                    corner_box(dl, p0, p1, rgba(base, solid ? 220 : 170), 1.6f, solid);
                } else {
                    if (vis.box_style == 2) {
                        dl->AddRectFilled(p0, p1, rgba(base, solid ? 26 : 14));
                    }
                    if (solid) {
                        dl->AddRect(p0, p1, rgba(base, rp.visible ? 190 : 130), 0.0f, 0, 1.3f);
                    } else {
                        dashed_rect(dl, p0, p1, rgba(base, 150), 1.3f);
                    }
                }
            }
            if (vis.show_hp_bar) {
                dl->AddRectFilled(ImVec2(bar_x - 1.0f, bar_top - 1.0f), ImVec2(bar_x + bar_w + 1.0f, bar_top + bar_h + 1.0f),
                                  IM_COL32(0, 0, 0, 185));
                const float frac = clampf(static_cast<float>(p.health) / 100.0f, 0.0f, 1.0f);
                const ImU32 hp_col = p.health > 60 ? IM_COL32(96, 224, 128, 255)
                                                   : (p.health > 30 ? IM_COL32(250, 210, 70, 255)
                                                                    : IM_COL32(255, 86, 74, 255));
                dl->AddRectFilled(ImVec2(bar_x, bar_top + bar_h * (1.0f - frac)), ImVec2(bar_x + bar_w, bar_top + bar_h),
                                  hp_col);
            }
            if (vis.show_armor && p.has_armor) {
                const float abar_x = rp.max_x + 4.0f;
                dl->AddRectFilled(ImVec2(abar_x - 1.0f, bar_top - 1.0f), ImVec2(abar_x + bar_w + 1.0f, bar_top + bar_h + 1.0f),
                                  IM_COL32(0, 0, 0, 185));
                const float afrac = clampf(static_cast<float>(p.armor) / 100.0f, 0.0f, 1.0f);
                dl->AddRectFilled(ImVec2(abar_x, bar_top + bar_h * (1.0f - afrac)),
                                  ImVec2(abar_x + bar_w, bar_top + bar_h), rgba(kColArmor, 255));
            }
            if (rp.is_target) {
                const float e = 3.0f;
                dl->AddRect(ImVec2(rp.min_x - e, rp.min_y - e), ImVec2(rp.max_x + e, rp.max_y + e),
                            rgba(kColTarget, 255), 0.0f, 0, 2.2f);
            }
            if (vis.show_labels) {
                const std::string side = team_side_name(p.team);
                std::string armor_txt;
                if (vis.show_armor && p.has_armor) armor_txt = fmt(" A%d", p.armor);
                const std::string line1 =
                    fmt("%s [%s] %d%s", p.name.empty() ? "?" : p.name.c_str(), side.c_str(), p.health, armor_txt.c_str());
                const float tx = clampf(rp.min_x, 4.0f, std::max(4.0f, static_cast<float>(width) - 170.0f));
                const float ty = clampf(rp.min_y - 16.0f, 2.0f, static_cast<float>(height) - 16.0f);
                const ImU32 c1 = rp.is_target ? rgba(kColTarget, 255) : rgba(base, 255);
                draw_text_shadow(dl, ImVec2(tx, ty), c1, line1);
                if (rp.is_target) {
                    // reforca o alvo com um segundo passe deslocado (texto "bold" barato)
                    draw_text_shadow(dl, ImVec2(tx + 0.7f, ty), c1, line1);
                }

                const WeaponClass pwc = weapon_class_from_def_index(p.weapon_def_index);
                const std::string vis_txt = rp.ally ? "ALLY" : (rp.visible ? "VIS" : "WALL");
                const std::string line2 = fmt("%.0fm %s %s", rp.dist_m, def_label(p.weapon_def_index, pwc), vis_txt.c_str());
                const float ly = clampf(rp.max_y + 3.0f, 2.0f, static_cast<float>(height) - 16.0f);
                draw_text_shadow(dl, ImVec2(tx, ly), rgba(base, 225), line2);
            }
        } else if (vis.show_labels && p.has_origin) {
            const Vec3 top = p.origin + Vec3{0.0f, 0.0f, 72.0f};
            Vec2 sp{};
            if (world_to_screen(matrix, width, height, top, sp) && sp.x > -100.0f && sp.x < width + 100.0f &&
                sp.y > -100.0f && sp.y < height + 100.0f) {
                std::string armor_txt;
                if (vis.show_armor && p.has_armor) armor_txt = fmt(" A%d", p.armor);
                const std::string label = fmt("%s [%s] %d%s %s", p.name.empty() ? "?" : p.name.c_str(),
                                              team_side_name(p.team), p.health, armor_txt.c_str(),
                                              rp.visible ? "VIS" : "WALL");
                const ImU32 c1 = rp.is_target ? rgba(kColTarget, 255) : rgba(base, 255);
                draw_text_shadow(dl, ImVec2(sp.x - 60.0f, sp.y - 14.0f), c1, label);
            }
        }
    }
    return true;
}

}  // namespace onz::panel
