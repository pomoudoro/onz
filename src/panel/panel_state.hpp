#pragma once

#include "core/config/config.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>

namespace onz::panel {

// Preferencias de visualizacao do overlay: runtime-only, nao vao para o
// config do core (que guarda apenas o que altera o comportamento do loop).
struct VisualConfig {
    bool show_allies = false;
    bool show_fov = true;
    bool show_crosshair = true;
    bool show_box = true;
    bool show_hp_bar = true;
    bool show_skeleton = true;
    bool show_snaplines = true;
    bool show_labels = true;
    bool show_target = true;
    bool show_hud = true;
    bool show_watermark = true;

    // S2.2 VISUAL
    bool show_armor = true;
    bool skip_dormant = true;
    int box_style = 0;  // 0 = contorno, 1 = cantos, 2 = preenchida + contorno
    bool box_custom_color = false;
    float box_color[3] = {1.0f, 0.33f, 0.22f};
    float max_dist_m = 0.0f;  // 0 = sem limite

    // S2.2 WORLD (overlay)
    bool show_c4 = true;
    bool show_c4_timer_hud = true;
    bool show_grenades = true;
    bool show_ground_weapons = true;
};

struct Toast {
    double expire_ms = 0.0;
    bool ok = true;
    std::string text;
};

struct PanelUi {
    // ---- menu ----
    bool menu_open = false;
    int tab = 0;
    bool focus_next = false;

    VisualConfig vis;
    bool stream_proof = true;

    // ---- editor de config (core e a fonte de verdade quando conectado) ----
    nlohmann::json editor_cfg;
    bool editor_dirty = false;
    bool editor_loaded = false;
    std::string editor_note;
    bool editor_note_ok = true;
    std::string pending_tag;
    uint64_t pending_seq = 0;

    // ---- fallback offline (arquivo local + ultima sessao) ----
    onz::Config local_cfg;
    bool have_local_cfg = false;
    std::string local_cfg_path;
    std::string stats_dir;
    nlohmann::json last_session;
    bool have_last_session = false;

    // ---- snapshot do IPC ----
    nlohmann::json status;
    uint64_t status_seq = 0;
    bool connected = false;
    std::string ipc_error;
    double connected_since_ms = 0.0;

    // ---- WORLD lido direto pelo painel (fallback quando o core nao publica) ----
    nlohmann::json local_world;

    // ---- jogo (anexo read-only do painel para o ESP) ----
    bool attached = false;
    unsigned long game_pid = 0;
    int game_build = 0;
    int sign_on = -1;
    bool game_focused = false;

    // ---- metricas ----
    double fps = 0.0;
    uint64_t requests_sent = 0;

    Toast toast;
};

// Preferencias do overlay (config/overlay.json): visual + stream-proof.
// O hub tambem escreve show_allies nesse arquivo para o modo DM.
inline nlohmann::json overlay_prefs_to_json(const PanelUi& ui) {
    using nlohmann::json;
    const VisualConfig& v = ui.vis;
    json j = json::object();
    j["show_allies"] = v.show_allies;
    j["show_fov"] = v.show_fov;
    j["show_crosshair"] = v.show_crosshair;
    j["show_box"] = v.show_box;
    j["show_hp_bar"] = v.show_hp_bar;
    j["show_skeleton"] = v.show_skeleton;
    j["show_snaplines"] = v.show_snaplines;
    j["show_labels"] = v.show_labels;
    j["show_target"] = v.show_target;
    j["show_hud"] = v.show_hud;
    j["show_watermark"] = v.show_watermark;
    j["show_armor"] = v.show_armor;
    j["skip_dormant"] = v.skip_dormant;
    j["box_style"] = v.box_style;
    j["box_custom_color"] = v.box_custom_color;
    j["box_color"] = json::array({v.box_color[0], v.box_color[1], v.box_color[2]});
    j["max_dist_m"] = v.max_dist_m;
    j["show_c4"] = v.show_c4;
    j["show_c4_timer_hud"] = v.show_c4_timer_hud;
    j["show_grenades"] = v.show_grenades;
    j["show_ground_weapons"] = v.show_ground_weapons;
    j["stream_proof"] = ui.stream_proof;
    return j;
}

inline void overlay_prefs_from_json(const nlohmann::json& j, PanelUi& ui) {
    if (!j.is_object()) return;
    VisualConfig& v = ui.vis;
    auto rb = [&](const char* k, bool& dst) {
        if (j.contains(k) && j[k].is_boolean()) dst = j[k].get<bool>();
    };
    auto ri = [&](const char* k, int& dst) {
        if (j.contains(k) && j[k].is_number_integer()) dst = j[k].get<int>();
    };
    auto rf = [&](const char* k, float& dst) {
        if (j.contains(k) && j[k].is_number()) dst = j[k].get<float>();
    };
    rb("show_allies", v.show_allies);
    rb("show_fov", v.show_fov);
    rb("show_crosshair", v.show_crosshair);
    rb("show_box", v.show_box);
    rb("show_hp_bar", v.show_hp_bar);
    rb("show_skeleton", v.show_skeleton);
    rb("show_snaplines", v.show_snaplines);
    rb("show_labels", v.show_labels);
    rb("show_target", v.show_target);
    rb("show_hud", v.show_hud);
    rb("show_watermark", v.show_watermark);
    rb("show_armor", v.show_armor);
    rb("skip_dormant", v.skip_dormant);
    ri("box_style", v.box_style);
    rb("box_custom_color", v.box_custom_color);
    if (j.contains("box_color") && j["box_color"].is_array() && j["box_color"].size() == 3 &&
        j["box_color"][0].is_number() && j["box_color"][1].is_number() && j["box_color"][2].is_number()) {
        v.box_color[0] = j["box_color"][0].get<float>();
        v.box_color[1] = j["box_color"][1].get<float>();
        v.box_color[2] = j["box_color"][2].get<float>();
    }
    rf("max_dist_m", v.max_dist_m);
    rb("show_c4", v.show_c4);
    rb("show_c4_timer_hud", v.show_c4_timer_hud);
    rb("show_grenades", v.show_grenades);
    rb("show_ground_weapons", v.show_ground_weapons);
    rb("stream_proof", ui.stream_proof);
}

inline void push_toast(PanelUi& ui, double now_ms, bool ok, std::string text) {
    ui.toast.expire_ms = now_ms + 3500.0;
    ui.toast.ok = ok;
    ui.toast.text = std::move(text);
}

}  // namespace onz::panel
