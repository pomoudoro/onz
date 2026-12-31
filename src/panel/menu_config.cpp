#include "panel/menu.hpp"

#include "core/config/config.hpp"
#include "core/input/keys.hpp"
#include "panel/menu_helpers.hpp"

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include <cstdio>
#include <string>

namespace onz::panel {

namespace {

using nlohmann::json;
namespace uih = onz::panel::uih;

void section_title(const char* title) {
    ImGui::Spacing();
    uih::text_hot("%s", title);
    ImGui::Separator();
}

const char* mode_items(int i) {
    switch (i) {
        case 0: return "hold";
        case 1: return "toggle";
        default: return "always";
    }
}

}  // namespace

bool apply_editor_config(PanelUi& ui, PanelIpc& ipc) {
    if (!ui.editor_loaded || !ui.editor_cfg.is_object()) {
        ui.editor_note = "config nao carregada";
        ui.editor_note_ok = false;
        return false;
    }
    KeyBindings kb;
    std::string kerr;
    const json& keys = uih::sec_obj(ui.editor_cfg, "keys");
    if (!parse_key_bindings(uih::gets(keys, "aim", ""), uih::gets(keys, "aim_mode", "hold"),
                            uih::gets(keys, "triggerbot", ""), uih::gets(keys, "triggerbot_mode", "hold"),
                            uih::gets(keys, "panic", ""), kb, kerr)) {
        ui.editor_note = "keybinds invalidas: " + (kerr.empty() ? std::string("config nao carregada") : kerr);
        ui.editor_note_ok = false;
        return false;
    }
    Config tmp;
    std::string cerr;
    if (!config_from_json(ui.editor_cfg, tmp, cerr)) {
        ui.editor_note = cerr.empty() ? "config invalida" : cerr;
        ui.editor_note_ok = false;
        return false;
    }
    ui.pending_tag = "config";
    ui.pending_seq = ipc.request("config", json{{"cmd", "set_config"}, {"config", ui.editor_cfg}});
    ++ui.requests_sent;
    ui.editor_note = "enviando config ao core...";
    ui.editor_note_ok = true;
    return true;
}

void draw_tab_config(PanelUi& ui, PanelIpc& ipc, const MenuContext& ctx) {
    json& cfg = ui.editor_cfg;
    bool& dirty = ui.editor_dirty;
    const bool have_core_cfg =
        ui.status.is_object() && ui.status.contains("config") && ui.status["config"].is_object();
    const bool can_apply = ctx.core_connected && have_core_cfg && ui.editor_loaded;
    const bool busy = !ui.pending_tag.empty();

    // ---- barra de acoes fixa ----
    if (!ctx.core_connected) {
        uih::text_err("core offline: Aplicar/Salvar e presets exigem onz-core rodando (pipe %s).",
                      ctx.pipe_name.c_str());
    } else if (busy) {
        uih::text_dim("aguardando resposta do core...");
    } else if (dirty) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.87f, 0.27f, 1.0f));
        ImGui::TextUnformatted("alteracoes locais pendentes (ainda nao aplicadas)");
        ImGui::PopStyleColor();
    } else {
        uih::text_ok("config sincronizada com o core (fonte de verdade)");
    }
    ImGui::BeginDisabled(!can_apply || busy || !dirty);
    if (ImGui::Button("Aplicar e salvar (core)")) {
        (void)apply_editor_config(ui, ipc);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Descartar alteracoes")) {
        if (have_core_cfg && ctx.core_connected) {
            ui.editor_cfg = ui.status["config"];
        } else if (ui.have_local_cfg) {
            ui.editor_cfg = config_to_json(ui.local_cfg);
        }
        ui.editor_dirty = false;
        ui.editor_note.clear();
    }
    ImGui::SameLine();
    if (ui.editor_loaded) {
        uih::text_dim("secoes: %s", cfg.contains("version") ? std::to_string(cfg.value("version", 0)).c_str() : "?");
    }
    if (!ui.editor_note.empty()) {
        if (ui.editor_note_ok)
            uih::text_ok("%s", ui.editor_note.c_str());
        else
            uih::text_err("%s", ui.editor_note.c_str());
    }
    ImGui::Separator();

    if (!ImGui::BeginChild("##cfg_scroll", ImVec2(0, 0), ImGuiChildFlags_None,
                           ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        ImGui::EndChild();
        return;
    }

    // ---- presets ----
    section_title("Presets (aplicam e salvam via core)");
    uih::text_dim("Preset substitui o config atual e grava em disco. Alteracoes locais pendentes sao descartadas.");
    struct PresetBtn {
        const char* name;
        const char* desc;
    };
    static const PresetBtn kPresets[] = {{"casual", "suave e conservador"},
                                         {"pro", "equilibrado"},
                                         {"streamer", "discreto"},
                                         {"rage", "agressivo"}};
    ImGui::BeginDisabled(!can_apply || busy);
    for (int i = 0; i < 4; ++i) {
        if (i > 0) ImGui::SameLine();
        if (ImGui::Button(kPresets[i].name)) {
            ui.pending_tag = "config";
            ui.pending_seq = ipc.request("config", json{{"cmd", "apply_preset"}, {"name", kPresets[i].name}});
            ++ui.requests_sent;
            ui.editor_note = std::string("aplicando preset ") + kPresets[i].name + "...";
            ui.editor_note_ok = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kPresets[i].desc);
    }
    if (ImGui::Button("Resetar defaults (v5)")) {
        ui.pending_tag = "config";
        ui.pending_seq = ipc.request("config", json{{"cmd", "reset_config"}});
        ++ui.requests_sent;
        ui.editor_note = "restaurando defaults v5...";
        ui.editor_note_ok = true;
    }
    ImGui::EndDisabled();

    // ---- hotkeys ----
    section_title("Teclas (hotkeys do core)");
    ImGui::PushID("keys");
    json& keys = uih::sec_obj(cfg, "keys");
    const bool keys_enabled = can_apply && !busy && ui.editor_loaded;

    auto input_key = [&](const char* label, const char* key, const char* hint) {
        std::string s = uih::gets(keys, key, "");
        char id[96];
        std::snprintf(id, sizeof(id), "%s##%s", label, key);
        if (ImGui::InputTextWithHint(id, hint, &s, ImGuiInputTextFlags_AutoSelectAll)) {
            keys[key] = s;
            dirty = true;
        }
    };
    auto mode_combo = [&](const char* label, const char* key) {
        const std::string cur = uih::gets(keys, key, "hold");
        int idx = 0;
        for (int i = 0; i < 3; ++i) {
            if (cur == mode_items(i)) idx = i;
        }
        char id[96];
        std::snprintf(id, sizeof(id), "%s##%s", label, key);
        if (ImGui::BeginCombo(id, mode_items(idx))) {
            for (int i = 0; i < 3; ++i) {
                const bool sel = (i == idx);
                if (ImGui::Selectable(mode_items(i), sel)) {
                    keys[key] = mode_items(i);
                    dirty = true;
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    };

    ImGui::BeginDisabled(!keys_enabled);
    ImGui::SetNextItemWidth(220.0f);
    input_key("Mira", "aim", "xbutton2");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0f);
    mode_combo("Modo##aim_mode", "aim_mode");
    ImGui::SetNextItemWidth(220.0f);
    input_key("Triggerbot", "triggerbot", "xbutton1");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0f);
    mode_combo("Modo##triggerbot_mode", "triggerbot_mode");
    ImGui::SetNextItemWidth(220.0f);
    input_key("Panic", "panic", "end");
    ImGui::EndDisabled();

    KeyBindings kb;
    std::string kerr;
    if (parse_key_bindings(uih::gets(keys, "aim", ""), uih::gets(keys, "aim_mode", "hold"),
                           uih::gets(keys, "triggerbot", ""), uih::gets(keys, "triggerbot_mode", "hold"),
                           uih::gets(keys, "panic", ""), kb, kerr)) {
        uih::text_ok("validacao: mira=%s (%s)  triggerbot=%s (%s)  panic=%s", kb.aim.name().c_str(),
                     key_mode_name(kb.aim.mode), kb.triggerbot.name().c_str(), key_mode_name(kb.triggerbot.mode),
                     kb.panic.name().c_str());
    } else {
        uih::text_err("validacao: %s", kerr.c_str());
    }
    uih::text_dim("aceitas: xbutton1/xbutton2, mbutton, end/home/insert/delete/pgup/pgdn/f1..f16, letras, digitos, "
                  "setas, shift/ctrl/alt, espaco/tab/esc; 'always' apenas em mira/triggerbot (modo always); "
                  "botao esquerdo/direito sao reservados.");
    ImGui::PopID();

    // ---- mouse / stats ----
    section_title("Mouse e estatisticas");
    ImGui::PushID("misc");
    ImGui::BeginDisabled(!keys_enabled);
    json& mouse = uih::sec_obj(cfg, "mouse");
    uih::slider_f("Sensibilidade do CS", mouse, "sensitivity", 0.1f, 10.0f, "%.2f", dirty);
    uih::slider_f("m_yaw", mouse, "m_yaw", 0.005f, 0.1f, "%.3f", dirty);
    uih::slider_f("m_pitch", mouse, "m_pitch", 0.005f, 0.1f, "%.3f", dirty);
    {
        std::string sdir = uih::gets(uih::sec_obj(cfg, "stats"), "dir", "stats");
        char id[] = "Pasta de estatisticas##dir";
        if (ImGui::InputText(id, &sdir)) {
            uih::sec_obj(cfg, "stats")["dir"] = sdir;
            dirty = true;
        }
    }
    ImGui::EndDisabled();
    uih::text_dim("calibrado: %s  counts/deg x=%.2f y=%.2f  (calibre com onz-core --calibrate)",
                  uih::getb(mouse, "calibrated", false) ? "sim" : "nao", uih::getf(mouse, "counts_per_degree_x", 0.0f),
                  uih::getf(mouse, "counts_per_degree_y", 0.0f));
    ImGui::PopID();

    // ---- sessao / controle ----
    section_title("Sessao e controle do core");
    if (ctx.core_connected && ui.status.is_object()) {
        const json& st = ui.status;
        const bool panic_active = st.contains("keys") && st["keys"].is_object() && st["keys"].value("panic_active", false);
        uih::text_dim("fase: %s  |  core pid %lu  |  uptime %.1fs  |  foco CS2: %s  |  gates: disco %s runtime %s",
                      st.value("phase", std::string("-")).c_str(), st.value("pid", 0UL), st.value("uptime_s", 0.0),
                      st.value("focused", false) ? "sim" : "nao",
                      (st.contains("gates") && st["gates"].is_object() && st["gates"].value("disk", false)) ? "OK"
                                                                                                             : "FALHA",
                      (st.contains("gates") && st["gates"].is_object() && st["gates"].value("runtime", false)) ? "OK"
                                                                                                              : "FALHA");
        if (panic_active)
            uih::text_err("panic ATIVO: mira e triggerbot desarmados ate rearmar");
        else
            uih::text_ok("panic inativo");
    } else {
        uih::text_dim("core offline");
    }
    ImGui::BeginDisabled(!ctx.core_connected);
    if (ImGui::Button("Panic (desarmar agora)")) {
        ++ui.requests_sent;
        (void)ipc.request("panic", json{{"cmd", "panic"}});
        push_toast(ui, ctx.now_ms, true, "panic solicitado ao core");
    }
    ImGui::SameLine();
    if (ImGui::Button("Rearmar")) {
        ++ui.requests_sent;
        (void)ipc.request("rearm", json{{"cmd", "rearm"}});
        push_toast(ui, ctx.now_ms, true, "rearm solicitado ao core");
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.12f, 0.10f, 1.0f));
    if (ImGui::Button("Parar core")) {
        ++ui.requests_sent;
        (void)ipc.request("stop", json{{"cmd", "stop"}});
        push_toast(ui, ctx.now_ms, true, "parada solicitada ao core (solta botoes e grava stats)");
    }
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    uih::text_dim("Aplicar envia set_config pelo pipe; o core valida, grava config/local.json e aplica em runtime "
                  "(hot-swap no proximo tick, sem reiniciar a sessao).");

    ImGui::EndChild();
}

}  // namespace onz::panel
