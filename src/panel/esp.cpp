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

ImU32 rgba(const Rgb& c, int a) { return IM_COL32(c.r, c.g, c.b, a); }

void dashed_line(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, float thick, float dash = 6.0f, float gap = 4.0f) {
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

    // ---- coleta de jogadores para desenhar ----
    std::vector<RenderedPlayer> draw_list;
    draw_list.reserve(snap.players.size());
    for (const auto& p : snap.players) {
        if (p.is_local || !p.alive || p.health <= 0) continue;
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
        }
        if (vis.show_skeleton || vis.show_box) {
            rp.skeleton = entities.read_skeleton(p.pawn, p.scene);
            if (rp.skeleton) {
                const float wf = static_cast<float>(width);
                const float hf = static_cast<float>(height);
                for (int b = 0; b < skel::kCount; ++b) {
                    if (!rp.skeleton->has(b)) continue;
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
        const Rgb base = rp.ally ? kColAlly : (rp.visible ? kColVis : kColWall);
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

        // caixa + HP + textos
        if (rp.has_box) {
            const float bh = rp.max_y - rp.min_y;
            if (vis.show_box) {
                const ImVec2 p0(rp.min_x, rp.min_y);
                const ImVec2 p1(rp.max_x, rp.max_y);
                if (solid) {
                    dl->AddRect(p0, p1, rgba(base, rp.visible ? 190 : 130), 0.0f, 0, 1.3f);
                } else {
                    dashed_rect(dl, p0, p1, rgba(base, 150), 1.3f);
                }
            }
            if (vis.show_hp_bar) {
                const float bar_w = 4.0f;
                const float bar_x = rp.min_x - 8.0f;
                const float bar_top = rp.min_y;
                const float bar_h = std::max(18.0f, bh);
                dl->AddRectFilled(ImVec2(bar_x - 1.0f, bar_top - 1.0f), ImVec2(bar_x + bar_w + 1.0f, bar_top + bar_h + 1.0f),
                                  IM_COL32(0, 0, 0, 185));
                const float frac = clampf(static_cast<float>(p.health) / 100.0f, 0.0f, 1.0f);
                const ImU32 hp_col = p.health > 60 ? IM_COL32(96, 224, 128, 255)
                                                   : (p.health > 30 ? IM_COL32(250, 210, 70, 255)
                                                                    : IM_COL32(255, 86, 74, 255));
                dl->AddRectFilled(ImVec2(bar_x, bar_top + bar_h * (1.0f - frac)), ImVec2(bar_x + bar_w, bar_top + bar_h),
                                  hp_col);
            }
            if (rp.is_target) {
                const float e = 3.0f;
                dl->AddRect(ImVec2(rp.min_x - e, rp.min_y - e), ImVec2(rp.max_x + e, rp.max_y + e),
                            rgba(kColTarget, 255), 0.0f, 0, 2.2f);
            }
            if (vis.show_labels) {
                const std::string side = team_side_name(p.team);
                const std::string line1 = fmt("%s [%s] %d", p.name.empty() ? "?" : p.name.c_str(), side.c_str(), p.health);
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
                const std::string label = fmt("%s [%s] %d %s", p.name.empty() ? "?" : p.name.c_str(), team_side_name(p.team),
                                              p.health, rp.visible ? "VIS" : "WALL");
                const ImU32 c1 = rp.is_target ? rgba(kColTarget, 255) : rgba(base, 255);
                draw_text_shadow(dl, ImVec2(sp.x - 60.0f, sp.y - 14.0f), c1, label);
            }
        }
    }
    return true;
}

}  // namespace onz::panel
