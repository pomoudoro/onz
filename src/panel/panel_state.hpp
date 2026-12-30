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

inline void push_toast(PanelUi& ui, double now_ms, bool ok, std::string text) {
    ui.toast.expire_ms = now_ms + 3500.0;
    ui.toast.ok = ok;
    ui.toast.text = std::move(text);
}

}  // namespace onz::panel
