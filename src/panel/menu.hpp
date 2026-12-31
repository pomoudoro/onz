#pragma once

#include "panel/panel_ipc.hpp"
#include "panel/panel_state.hpp"

#include <string>

namespace onz::panel {

struct MenuContext {
    double now_ms = 0.0;
    bool core_connected = false;
    bool game_attached = false;
    unsigned long game_pid = 0;
    int game_build = 0;
    int sign_on = -1;
    bool game_focused = false;
    std::string pipe_name;
};

void apply_onz_theme();

// Desenha a janela do menu com as 6 abas (AIM/VISUAL/WORLD/CONFIG/AC/INFO).
// *request_close e setado pelo botao "Fechar menu" (o main devolve o foco).
void draw_menu(PanelUi& ui, PanelIpc& ipc, const MenuContext& ctx, bool* request_close);

// Abas definidas em menu_config.cpp.
// Valida o editor_cfg, envia set_config ao core (salva local.json + hot-swap)
// e marca pending_tag/pending_seq. Retorna false (com editor_note) se invalido.
bool apply_editor_config(PanelUi& ui, PanelIpc& ipc);
void draw_tab_config(PanelUi& ui, PanelIpc& ipc, const MenuContext& ctx);
void draw_tab_ac(PanelUi& ui, const MenuContext& ctx);
void draw_tab_info(PanelUi& ui, const MenuContext& ctx);

}  // namespace onz::panel
