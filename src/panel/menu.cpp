#include "panel/menu.hpp"

#include "core/common.hpp"
#include "core/config/config.hpp"
#include "core/human/human.hpp"
#include "panel/menu_helpers.hpp"

#include <imgui/imgui.h>

#include <cstring>

namespace onz::panel {

namespace {

using nlohmann::json;
namespace uih = onz::panel::uih;

const char* const kWeaponKeys[] = {"ak", "m4", "awp", "ssg", "pistol", "deagle"};
const char* const kWeaponLabels[] = {"AK-47", "M4A4 / M4A1-S", "AWP", "SSG 08", "Pistola", "Deagle"};

void section_title(const char* title) {
    ImGui::Spacing();
    uih::text_hot("%s", title);
    ImGui::Separator();
}

void draw_human_params(json& p, bool& dirty) {
    uih::slider_f("Reacao media (ms)", p, "reaction_ms", 50.0f, 350.0f, "%.0f", dirty);
    uih::slider_f("Reacao minima (ms)", p, "reaction_min_ms", 30.0f, 350.0f, "%.0f", dirty);
    uih::slider_f("Reacao maxima (ms)", p, "reaction_max_ms", 40.0f, 600.0f, "%.0f", dirty);
    uih::slider_f("Suavizacao (ease)", p, "ease", 1.0f, 10.0f, "%.1f", dirty);
    uih::slider_f("Jitter inicial (deg)", p, "jitter_deg", 0.0f, 1.5f, "%.2f", dirty);
    uih::slider_f("Overshoot (%)", p, "overshoot_pct", 0.0f, 30.0f, "%.1f", dirty);
    uih::slider_f("Raio de parada (deg)", p, "stop_radius_deg", 0.02f, 1.0f, "%.2f", dirty);
    uih::slider_f("Miss artificial (%)", p, "miss_pct", 0.0f, 20.0f, "%.1f", dirty);
    uih::slider_f("Tempo base de movimento (ms)", p, "move_time_base_ms", 0.0f, 300.0f, "%.0f", dirty);
    uih::slider_f("Tempo por grau (ms/deg)", p, "move_time_per_deg_ms", 0.0f, 60.0f, "%.1f", dirty);
    uih::slider_f("Tempo minimo (ms)", p, "move_time_min_ms", 20.0f, 500.0f, "%.0f", dirty);
    uih::slider_f("Tempo maximo (ms)", p, "move_time_max_ms", 40.0f, 1000.0f, "%.0f", dirty);
}

void draw_tab_aim(PanelUi& ui, bool enabled) {
    json& cfg = ui.editor_cfg;
    bool& dirty = ui.editor_dirty;

    if (!enabled) {
        uih::text_err("core offline: leitura apenas. Inicie onz-core --run para editar e aplicar.");
        ImGui::Spacing();
    }
    if (!ui.editor_loaded) {
        uih::text_dim("config ainda nao carregada.");
        return;
    }

    if (ImGui::BeginChild("##aim_scroll", ImVec2(0, 0), ImGuiChildFlags_None,
                          ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        // ---- Mira ----
        section_title("Mira");
        ImGui::PushID("aim");
        json& aim = uih::sec_obj(cfg, "aim");
        uih::checkbox("Mira ativa", aim, "enabled", dirty);
        uih::slider_f("FOV (deg)", aim, "fov_deg", 0.5f, 30.0f, "%.1f", dirty);
        {
            static const char* const kLabels[] = {"Menor FOV (crosshair)", "Menor distancia", "Menor HP"};
            static const char* const kValues[] = {"crosshair", "distance", "lowest_hp"};
            uih::combo_str("Selecao de alvo", aim, "target", kLabels, kValues, 3, dirty);
        }
        {
            static const char* const kLabels[] = {"Cabeca", "Pescoco", "Peito"};
            static const char* const kValues[] = {"head", "neck", "chest"};
            uih::combo_str("Osso principal", aim, "bone", kLabels, kValues, 3, dirty);
        }
        uih::slider_f("Histerese (x)", aim, "hysteresis", 1.0f, 3.0f, "%.2f", dirty);
        uih::slider_f("Margem crosshair (deg)", aim, "hysteresis_margin_deg", 0.0f, 3.0f, "%.2f", dirty);
        uih::slider_f("Troca por distancia (ratio)", aim, "distance_switch_ratio", 0.5f, 1.5f, "%.2f", dirty);
        uih::slider_i("Margem de HP", aim, "hp_switch_margin", 0, 50, dirty);
        uih::checkbox("Ignorar aliados", aim, "ignore_teammates", dirty);
        uih::checkbox("Somente visiveis (m_bSpottedByMask)", aim, "visible_only", dirty);
        uih::slider_f("Graca de visibilidade (ms)", aim, "visibility_grace_ms", 0.0f, 400.0f, "%.0f", dirty);
        uih::slider_f("Distancia maxima (m, 0=sem limite)", aim, "max_distance_m", 0.0f, 120.0f, "%.0f", dirty);
        uih::checkbox("Mix de ossos por engajamento", aim, "bone_mix", dirty);
        uih::checkbox("Vies por distancia no mix", aim, "bone_mix_distance_bias", dirty);
        uih::slider_f("Tick rate (Hz)", aim, "tick_hz", 30.0f, 500.0f, "%.0f", dirty);
        uih::slider_f("Lead de movimento (ms)", aim, "lead_ms", 0.0f, 150.0f, "%.0f", dirty);
        ImGui::PopID();

        // ---- Humanizador ----
        section_title("Humanizador (base)");
        ImGui::PushID("hum");
        json& hum = uih::sec_obj(cfg, "humanizer");
        json& base = uih::sec_obj(hum, "base");
        draw_human_params(base, dirty);
        ImGui::Spacing();
        uih::text_hot("Suavidade / anti-briga (v5)");
        uih::slider_f("Tau da correcao (ms)", hum, "correction_tau_ms", 1.0f, 200.0f, "%.0f", dirty);
        uih::slider_f("Ganho legado de correcao", hum, "correction_gain", 0.0f, 2.0f, "%.2f", dirty);
        uih::slider_f("Jitter de duracao (%)", hum, "duration_jitter_pct", 0.0f, 50.0f, "%.0f", dirty);
        uih::slider_f("Arco lateral (%)", hum, "arc_pct", 0.0f, 50.0f, "%.0f", dirty);
        uih::checkbox("Locked stop-only", hum, "lock_stop_only", dirty);
        uih::slider_f("Graca de alvo perdido (ms)", hum, "lost_grace_ms", 0.0f, 800.0f, "%.0f", dirty);
        uih::checkbox("Override humano (anti-briga)", hum, "override_enabled", dirty);
        uih::slider_f("Residuo acumulado (deg)", hum, "override_residual_deg", 0.5f, 15.0f, "%.1f", dirty);
        uih::slider_f("Janela do residuo (ms)", hum, "override_window_ms", 10.0f, 500.0f, "%.0f", dirty);
        uih::slider_f("Pausa apos override (ms)", hum, "override_pause_ms", 50.0f, 2000.0f, "%.0f", dirty);
        uih::input_u64("Seed (0 = aleatoria por sessao)", hum, "seed", dirty);
        ImGui::PopID();

        // ---- Perfil por arma ----
        section_title("Humanizador por arma");
        ImGui::PushID("hum_weapon");
        {
            static int widx = 0;
            ImGui::Combo("Perfil", &widx, kWeaponLabels, static_cast<int>(sizeof(kWeaponLabels) / sizeof(kWeaponLabels[0])));
            json& weapons = uih::sec_obj(uih::sec_obj(cfg, "humanizer"), "weapons");
            const char* wk = kWeaponKeys[widx];
            json& wp = uih::sec_obj(weapons, wk);
            ImGui::PushID(widx);
            draw_human_params(wp, dirty);
            if (ImGui::Button("Copiar da base")) {
                wp = uih::sec_obj(uih::sec_obj(cfg, "humanizer"), "base");
                dirty = true;
            }
            ImGui::PopID();
        }
        ImGui::PopID();

        // ---- RCS ----
        section_title("RCS (compensacao de recuo)");
        ImGui::PushID("rcs");
        json& rcs = uih::sec_obj(cfg, "rcs");
        uih::checkbox("RCS ativo", rcs, "enabled", dirty);
        uih::slider_f("Forca (k)", rcs, "strength", 0.0f, 2.0f, "%.2f", dirty);
        uih::slider_f("Passo maximo (deg/tick)", rcs, "max_step_deg", 1.0f, 45.0f, "%.1f", dirty);
        uih::slider_f("Cauda pos-rajada (ms)", rcs, "tail_ms", 0.0f, 2000.0f, "%.0f", dirty);
        json& rw = uih::sec_obj(rcs, "weapons");
        for (int i = 0; i < 6; ++i) {
            ImGui::PushID(i);
            char label[64];
            std::snprintf(label, sizeof(label), "%s", kWeaponLabels[i]);
            bool v = uih::getb(rw, kWeaponKeys[i], false);
            char id[96];
            std::snprintf(id, sizeof(id), "%s##%s", label, kWeaponKeys[i]);
            if (ImGui::Checkbox(id, &v)) {
                rw[kWeaponKeys[i]] = v;
                dirty = true;
            }
            if (i % 3 != 2) ImGui::SameLine();
            ImGui::PopID();
        }
        ImGui::PopID();

        // ---- Scope ----
        section_title("Scope (AWP / SSG)");
        ImGui::PushID("scope");
        json& scope = uih::sec_obj(cfg, "scope");
        {
            static const char* const kLabels[] = {"Auto (autoscope)", "Somente com luneta", "Nunca (noscope)"};
            static const char* const kValues[] = {"auto", "scope", "noscope"};
            uih::combo_str("Modo", scope, "mode", kLabels, kValues, 3, dirty);
        }
        {
            int zoom = uih::geti(scope, "zoom", 1);
            int sel = zoom >= 2 ? 1 : 0;
            const char* items[] = {"Zoom 1", "Zoom 2"};
            if (ImGui::Combo("Zoom alvo##zoom", &sel, items, 2)) {
                scope["zoom"] = sel + 1;
                dirty = true;
            }
        }
        uih::slider_f("Cooldown de toggle (ms)", scope, "toggle_cooldown_ms", 20.0f, 2000.0f, "%.0f", dirty);
        uih::slider_f("Hold do botao direito (ms)", scope, "hold_ms", 10.0f, 250.0f, "%.0f", dirty);
        uih::slider_f("Debounce de saida (ms)", scope, "release_ms", 0.0f, 2000.0f, "%.0f", dirty);
        uih::checkbox("Respeitar zoom manual", scope, "respect_manual", dirty);
        uih::slider_f("Janela de override manual (ms)", scope, "manual_override_ms", 50.0f, 5000.0f, "%.0f", dirty);
        ImGui::PopID();

        // ---- Triggerbot ----
        section_title("Triggerbot");
        ImGui::PushID("trigger");
        json& tb = uih::sec_obj(cfg, "triggerbot");
        uih::text_dim("Default desligado. Solta o botao esquerdo em perda de foco/saida da sessao.");
        uih::checkbox("Triggerbot ativo", tb, "enabled", dirty);
        uih::slider_f("Delay (ms)", tb, "delay_ms", 0.0f, 1000.0f, "%.0f", dirty);
        uih::slider_f("Hold (ms)", tb, "hold_ms", 5.0f, 500.0f, "%.0f", dirty);
        uih::slider_f("Cooldown (ms)", tb, "cooldown_ms", 0.0f, 2000.0f, "%.0f", dirty);
        uih::slider_f("Distancia maxima (m)", tb, "max_distance_m", 0.0f, 500.0f, "%.0f", dirty);
        uih::slider_f("Hitchance minimo", tb, "min_hitchance", 0.0f, 1.0f, "%.2f", dirty);
        uih::slider_f("Accuracy penalty zero", tb, "accuracy_zero", 0.01f, 2.0f, "%.3f", dirty);
        uih::checkbox("Adiar quando o usuario esta disparando", tb, "defer_when_user_firing", dirty);
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void draw_tab_visual(PanelUi& ui) {
    VisualConfig& v = ui.vis;
    if (ImGui::BeginChild("##vis_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        section_title("Overlay e stream-proof");
        uih::text_dim("Preferencias locais do painel (runtime-only, nao vao para o config do core).");
        if (ImGui::Checkbox("Stream-proof (WDA_EXCLUDEFROMCAPTURE)  [F8]", &ui.stream_proof)) {
            // o main detecta a mudanca e aplica no overlay
        }
        ImGui::Spacing();
        section_title("ESP");
        ImGui::Checkbox("Circulo de FOV", &v.show_fov);
        ImGui::Checkbox("Mira central (crosshair)", &v.show_crosshair);
        ImGui::Checkbox("Caixas", &v.show_box);
        ImGui::Checkbox("Barra de HP", &v.show_hp_bar);
        ImGui::Checkbox("Esqueleto", &v.show_skeleton);
        ImGui::Checkbox("Snaplines", &v.show_snaplines);
        ImGui::Checkbox("Textos (nome/time/HP/arma/distancia)", &v.show_labels);
        ImGui::Checkbox("Destacar alvo selecionado", &v.show_target);
        ImGui::Checkbox("Mostrar aliados", &v.show_allies);
        ImGui::Spacing();
        section_title("HUD");
        ImGui::Checkbox("HUD de status e sessao", &v.show_hud);
        ImGui::Checkbox("Marca d'agua ONZ / CS2", &v.show_watermark);
        ImGui::Spacing();
        section_title("Legenda");
        uih::text_hot("Vermelho solido = inimigo visivel (spotted)");
        uih::text_err("Rosa tracejado = inimigo sem visibilidade confirmada");
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.35f, 0.80f, 1.0f, 1.0f));
        ImGui::TextUnformatted("Ciano = aliado");
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.87f, 0.27f, 1.0f));
        ImGui::TextUnformatted("Amarelo = alvo atual do seletor");
        ImGui::PopStyleColor();
        uih::text_dim("Visibilidade = m_bSpottedByMask bit local (aprox. S2; raycast real fica no S3).");
    }
    ImGui::EndChild();
}

void draw_tab_world(PanelUi& ui) {
    (void)ui;
    if (ImGui::BeginChild("##world_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        section_title("WORLD (S2.2 - em construcao)");
        uih::text_dim("Esta aba existe no layout aprovado das 6 abas e sera preenchida no S2.2");
        uih::text_dim("(Tier A #5). Nada aqui e simulado ou decorativo: sem dados reais, sem botoes ativos.");
        ImGui::Spacing();
        uih::text_hot("Planejado para o S2.2:");
        ImGui::BulletText("Bomba: estado (plantada/queda/explodida), timer e local aproximado");
        ImGui::BulletText("Granadas: utilidade do local, inventario do time e alertas");
        ImGui::BulletText("Economia do time (dinheiro, equipamento) e radar/mini-mapa");
        ImGui::BulletText("Opcoes VISUAL adicionais ligadas ao WORLD quando os dados existirem");
        ImGui::Spacing();
        section_title("Dados que o core ja publica hoje");
        if (ui.connected && ui.status.is_object()) {
            const json& st = ui.status;
            uih::text_dim("fase: %s  |  signOnState: %d  |  em partida: %s",
                          st.value("phase", std::string("-")).c_str(), st.value("sign_on_state", -1),
                          (st.contains("gates") && st["gates"].is_object() && st["gates"].value("in_match", false)) ? "sim"
                                                                                                                  : "nao");
            if (st.contains("local") && st["local"].is_object()) {
                const json& l = st["local"];
                uih::text_dim("local: time %s  hp %d  arma %s  scoped %s  zoom %d", l.value("team_name", std::string("-")).c_str(),
                              l.value("health", 0), l.value("weapon", std::string("-")).c_str(),
                              l.value("scoped", false) ? "sim" : "nao", l.value("zoom_level", 0));
            } else {
                uih::text_dim("local: sem snapshot no momento");
            }
            if (st.contains("target") && st["target"].is_object()) {
                const json& t = st["target"];
                uih::text_hot("alvo: %s [%s] hp %d  fov %.2f deg  dist %.1f m  osso %s%s",
                              t.value("name", std::string("?")).c_str(), t.value("team_name", std::string("-")).c_str(),
                              t.value("health", 0), t.value("fov", 0.0f), t.value("dist_m", 0.0f),
                              t.value("bone", std::string("-")).c_str(),
                              (t.contains("used_bone") && !t.value("used_bone", true)) ? " (fallback)" : "");
            } else {
                uih::text_dim("alvo: nenhum no FOV");
            }
        } else {
            uih::text_err("core offline: dados de partida indisponiveis (mostrando apenas leitura local do ESP).");
        }
    }
    ImGui::EndChild();
}

}  // namespace

void apply_onz_theme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 8.0f;
    s.ChildRounding = 6.0f;
    s.FrameRounding = 4.0f;
    s.GrabRounding = 4.0f;
    s.PopupRounding = 4.0f;
    s.TabRounding = 4.0f;
    s.ScrollbarRounding = 6.0f;
    s.WindowPadding = ImVec2(14.0f, 12.0f);
    s.FramePadding = ImVec2(8.0f, 5.0f);
    s.ItemSpacing = ImVec2(10.0f, 7.0f);
    s.ScrollbarSize = 12.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.050f, 0.053f, 0.064f, 0.96f);
    c[ImGuiCol_ChildBg] = ImVec4(0.072f, 0.077f, 0.092f, 0.88f);
    c[ImGuiCol_PopupBg] = ImVec4(0.070f, 0.074f, 0.088f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(1.0f, 0.294f, 0.18f, 0.35f);
    c[ImGuiCol_FrameBg] = ImVec4(0.130f, 0.138f, 0.165f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.220f, 0.160f, 0.150f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.300f, 0.160f, 0.130f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.190f, 0.145f, 0.135f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(1.0f, 0.294f, 0.18f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.820f, 0.210f, 0.120f, 1.0f);
    c[ImGuiCol_CheckMark] = ImVec4(1.0f, 0.294f, 0.18f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(1.0f, 0.294f, 0.18f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.0f, 0.450f, 0.320f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.300f, 0.160f, 0.130f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.800f, 0.240f, 0.150f, 1.0f);
    c[ImGuiCol_HeaderActive] = ImVec4(1.0f, 0.294f, 0.18f, 1.0f);
    c[ImGuiCol_Tab] = ImVec4(0.120f, 0.128f, 0.155f, 1.0f);
    c[ImGuiCol_TabHovered] = ImVec4(1.0f, 0.294f, 0.18f, 0.85f);
    c[ImGuiCol_TabSelected] = ImVec4(0.520f, 0.190f, 0.130f, 1.0f);
    c[ImGuiCol_TitleBg] = ImVec4(0.090f, 0.094f, 0.110f, 1.0f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.300f, 0.130f, 0.100f, 1.0f);
    c[ImGuiCol_Separator] = ImVec4(1.0f, 0.294f, 0.18f, 0.32f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(1.0f, 0.294f, 0.18f, 0.35f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.060f, 0.064f, 0.076f, 1.0f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.300f, 0.220f, 0.200f, 1.0f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1.0f, 0.294f, 0.18f, 0.85f);
}

void draw_menu(PanelUi& ui, PanelIpc& ipc, const MenuContext& ctx, bool* request_close) {
    (void)ipc;
    const bool have_core_cfg = ui.status.is_object() && ui.status.contains("config") && ui.status["config"].is_object();
    const bool editor_enabled = ctx.core_connected && have_core_cfg;

    // Sincroniza o editor com o core (fonte de verdade) quando nao ha edicao local pendente.
    if (editor_enabled) {
        const json& sc = ui.status["config"];
        if (!ui.editor_loaded) {
            ui.editor_cfg = sc;
            ui.editor_loaded = true;
            ui.editor_dirty = false;
        } else if (!ui.editor_dirty && ui.pending_tag.empty() && ui.editor_cfg != sc) {
            ui.editor_cfg = sc;
        }
    } else if (!ui.editor_loaded && ui.have_local_cfg) {
        ui.editor_cfg = config_to_json(ui.local_cfg);
        ui.editor_loaded = true;
        ui.editor_dirty = false;
    }

    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 disp = io.DisplaySize;
    const float w = (disp.x > 900.0f) ? 900.0f : (disp.x - 40.0f);
    const float h = (disp.y > 700.0f) ? 700.0f : (disp.y - 40.0f);
    if (ui.focus_next) {
        ImGui::SetNextWindowPos(ImVec2((disp.x - w) * 0.5f, (disp.y - h) * 0.5f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    } else {
        ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImVec2(60.0f, 60.0f), ImGuiCond_FirstUseEver);
    }
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    bool open = true;
    if (ImGui::Begin("ONZ / CS2  -  painel###onz_menu", &open, flags)) {
        // Cabecalho
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.294f, 0.18f, 1.0f));
        ImGui::TextUnformatted("ONZ / CS2");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        uih::text_dim("de primeira.  |  v%s  |  Insert fecha  |  F8 stream-proof", kVersion);
        ImGui::SameLine();
        if (ctx.core_connected) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.48f, 0.86f, 0.56f, 1.0f));
            ImGui::TextUnformatted("core online");
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.48f, 0.38f, 1.0f));
            ImGui::TextUnformatted("core offline");
            ImGui::PopStyleColor();
        }
        ImGui::Separator();

        if (ImGui::BeginTabBar("##onz_tabs", ImGuiTabBarFlags_None)) {
            if (ImGui::BeginTabItem("AIM")) {
                ui.tab = 0;
                draw_tab_aim(ui, editor_enabled);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("VISUAL")) {
                ui.tab = 1;
                draw_tab_visual(ui);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("WORLD")) {
                ui.tab = 2;
                draw_tab_world(ui);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("CONFIG")) {
                ui.tab = 3;
                draw_tab_config(ui, ipc, ctx);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("AC")) {
                ui.tab = 4;
                draw_tab_ac(ui, ctx);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("INFO")) {
                ui.tab = 5;
                draw_tab_info(ui, ctx);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        if (ImGui::Button("Fechar menu (Insert)")) {
            if (request_close) *request_close = true;
        }
    } else {
        if (request_close) *request_close = true;
    }
    ImGui::End();
    if (!open && request_close) *request_close = true;
    ui.focus_next = false;
}

}  // namespace onz::panel
