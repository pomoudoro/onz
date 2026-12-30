#pragma once

#include "core/entities/entities.hpp"
#include "core/human/human.hpp"
#include "core/target/target.hpp"
#include "panel/panel_state.hpp"

#include <imgui/imgui.h>

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace onz::panel {

struct EspFrame {
    int width = 0;
    int height = 0;
    bool have_matrix = false;
    std::array<float, 16> matrix{};
    bool have_angles = false;
    QAngle view_angles{};
    bool have_players = false;
    const EntitySnapshot* snap = nullptr;
    const EntityReader* entities = nullptr;
    const PawnEntity* local = nullptr;
    bool have_weapon = false;
    WeaponState weapon{};
    const TargetView* target = nullptr;
    float fov_deg = 8.0f;
    std::string weapon_label;
    const WorldSnapshot* world = nullptr;
};

// Desenha FOV, crosshair, ESP (caixas/HP/esqueleto/snaplines/textos) no
// background draw list do ImGui. Retorna true se desenhou o frame completo.
bool draw_esp(const EspFrame& in, const VisualConfig& vis);

// Helpers usados pelo HUD/toast.
void draw_text_shadow(ImDrawList* dl, ImVec2 pos, ImU32 col, const std::string& text);
void draw_hud_box(ImDrawList* dl, int width, const std::string& heading,
                  const std::vector<std::pair<std::string, ImU32>>& lines, float x = 12.0f, float y = 12.0f);
ImU32 hud_rgba(int r, int g, int b, int a);
const char* def_label(int def, WeaponClass wc);

inline ImU32 hud_normal() { return IM_COL32(235, 236, 240, 245); }
inline ImU32 hud_dim() { return IM_COL32(178, 186, 196, 215); }
inline ImU32 hud_hot() { return IM_COL32(255, 150, 120, 255); }
inline ImU32 hud_ok() { return IM_COL32(120, 224, 140, 255); }
inline ImU32 hud_warn() { return IM_COL32(250, 210, 70, 255); }
inline ImU32 hud_err() { return IM_COL32(255, 96, 82, 255); }

}  // namespace onz::panel
