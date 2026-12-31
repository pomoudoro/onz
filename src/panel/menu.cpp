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

void draw_tab_aim(PanelUi& ui, bool enabled, PanelIpc& ipc) {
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
    auto auto_apply = [&]() {
        if (enabled && ui.pending_tag.empty()) {
            if (apply_editor_config(ui, ipc)) {
                push_toast(ui, monotonic_ms(), true, "aplicando no core (hot-swap em runtime)...");
            }
        }
    };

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
        if (uih::checkbox("Ignorar aliados", aim, "ignore_teammates", dirty)) auto_apply();
        if (uih::checkbox("Somente visiveis (m_bSpottedByMask)", aim, "visible_only", dirty)) auto_apply();
        uih::text_dim("As duas opcoes acima aplicam na hora no core (salva local.json + hot-swap).");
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
        uih::text_dim("Preferencias do overlay salvas automaticamente em config/overlay.json (aplicam na hora).");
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
        ImGui::Checkbox("Mostrar aliados (ciano) - ESP dois lados", &v.show_allies);
        ImGui::Spacing();
        section_title("Jogadores (S2.2)");
        ImGui::Checkbox("Mostrar armadura", &v.show_armor);
        ImGui::Checkbox("Ocultar entidades dormant", &v.skip_dormant);
        ImGui::SliderFloat("Distancia maxima (m, 0=sem limite)##vis_max_dist", &v.max_dist_m, 0.0f, 200.0f, "%.0f",
                           ImGuiSliderFlags_AlwaysClamp);
        {
            static const char* const kStyles[] = {"Contorno", "Cantos", "Preenchida + contorno"};
            int style = (v.box_style < 0 || v.box_style > 2) ? 0 : v.box_style;
            if (ImGui::Combo("Estilo da caixa", &style, kStyles, 3)) v.box_style = style;
        }
        ImGui::Checkbox("Cor personalizada (inimigos)", &v.box_custom_color);
        ImGui::BeginDisabled(!v.box_custom_color);
        ImGui::ColorEdit3("Cor da caixa/skeleton", v.box_color, ImGuiColorEditFlags_NoInputs);
        ImGui::EndDisabled();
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
    VisualConfig& v = ui.vis;
    if (ImGui::BeginChild("##world_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        section_title("WORLD overlay (runtime-only)");
        ImGui::Checkbox("Bomba C4 (marcador no mundo)", &v.show_c4);
        ImGui::Checkbox("HUD do timer da bomba (topo da tela)", &v.show_c4_timer_hud);
        ImGui::Checkbox("Granadas no chao / projeteis", &v.show_grenades);
        ImGui::Checkbox("Armas no chao", &v.show_ground_weapons);
        ImGui::Spacing();

        const json* wp = nullptr;
        const char* source = "nenhum";
        if (ui.status.is_object() && ui.status.contains("world") && ui.status["world"].is_object()) {
            wp = &ui.status["world"];
            source = "core (IPC)";
        } else if (ui.local_world.is_object()) {
            wp = &ui.local_world;
            source = "leitura local do painel (read-only)";
        }
        if (!wp) {
            uih::text_err("sem dados WORLD: core offline e jogo nao anexado (ou offsets WORLD ausentes).");
            ImGui::EndChild();
            return;
        }
        const json& world = *wp;
        auto jnum = [](const json& o, const char* k, double* out) -> bool {
            if (!o.is_object() || !o.contains(k) || !o[k].is_number()) return false;
            if (out) *out = o[k].get<double>();
            return true;
        };
        uih::text_dim("fonte: %s  |  entidades varridas: %d  |  curtime: %s", source,
                      uih::geti(world, "entities_scanned", 0),
                      uih::getb(world, "have_curtime", false) ? fmt("%.2f", uih::getf(world, "curtime", 0.0f)).c_str()
                                                             : "indisponivel");
        ImGui::Spacing();

        section_title("Regras da rodada (C_CSGameRules)");
        if (world.contains("rules") && world["rules"].is_object()) {
            const json& r = world["rules"];
            uih::text_dim("freeze=%s  round_time=%ds  game_phase=%d  bomb_target=%s  planted=%s  dropped=%s  win=%d",
                          uih::getb(r, "freeze_period", false) ? "sim" : "nao", uih::geti(r, "round_time", 0),
                          uih::geti(r, "game_phase", 0), uih::getb(r, "map_has_bomb_target", false) ? "sim" : "nao",
                          uih::getb(r, "bomb_planted", false) ? "sim" : "nao",
                          uih::getb(r, "bomb_dropped", false) ? "sim" : "nao", uih::geti(r, "round_win_status", 0));
        } else {
            uih::text_dim("sem leitura de C_CSGameRules no snapshot.");
        }
        ImGui::Spacing();

        section_title("Bomba (C4)");
        if (world.contains("c4") && world["c4"].is_object()) {
            const json& c4 = world["c4"];
            const bool ticking = uih::getb(c4, "ticking", false);
            const bool defused = uih::getb(c4, "defused", false);
            const bool exploded = uih::getb(c4, "exploded", false);
            const bool defusing = uih::getb(c4, "being_defused", false);
            const bool cannot = uih::getb(c4, "cannot_be_defused", false);
            const std::string state = uih::gets(c4, "state", "?");
            const std::string site = uih::gets(c4, "site_label", "?");
            const std::string defuser = uih::gets(c4, "defuser_name", "");
            if (exploded) {
                uih::text_err("C4 [%s]: EXPLODIU (estado=%s)", site.c_str(), state.c_str());
            } else if (defused) {
                uih::text_ok("C4 [%s]: DESARMADA (estado=%s)", site.c_str(), state.c_str());
            } else if (ticking || defusing) {
                uih::text_hot("C4 [%s]: %s  ticking=%s", site.c_str(),
                              defusing ? "DESARMANDO" : "PLANTADA", ticking ? "sim" : "nao");
            } else {
                uih::text_dim("C4 [%s]: estado=%s", site.c_str(), state.c_str());
            }
            double tv = 0.0;
            if (jnum(c4, "time_left", &tv)) {
                uih::text_dim("timer bomba: %.1fs restantes  (blow=%.2f  timer_length=%.1fs)", tv,
                              c4.contains("blow_time") && c4["blow_time"].is_number() ? c4["blow_time"].get<double>() : 0.0,
                              c4.contains("timer_length") && c4["timer_length"].is_number()
                                  ? c4["timer_length"].get<double>()
                                  : 0.0);
            } else {
                uih::text_dim("timer bomba: indisponivel (sem curtime ou m_flC4Blow)");
            }
            if (defusing || cannot) {
                double dv = 0.0;
                const bool have_dl = jnum(c4, "defuse_left", &dv);
                if (cannot) {
                    uih::text_err("defuse: NAO PODE DESARMAR (m_bCannotBeDefused)");
                } else {
                    uih::text_dim("defuse: em andamento  restante=%s  defuser=%s",
                                  have_dl ? fmt("%.1fs", dv).c_str() : "?", defuser.empty() ? "?" : defuser.c_str());
                }
            }
            uih::text_dim("flags: cannot_defuse=%s activated=%s ten_sec=%s dormant=%s", cannot ? "sim" : "nao",
                          uih::getb(c4, "c4_activated", false) ? "sim" : "nao",
                          uih::getb(c4, "ten_sec_warning", false) ? "sim" : "nao",
                          uih::getb(c4, "dormant", false) ? "sim" : "nao");
            if (c4.contains("origin") && c4["origin"].is_array() && c4["origin"].size() == 3 &&
                c4["origin"][0].is_number()) {
                uih::text_dim("origem C4: (%.1f, %.1f, %.1f)", c4["origin"][0].get<double>(),
                              c4["origin"][1].get<double>(), c4["origin"][2].get<double>());
            } else {
                uih::text_dim("origem C4: indisponivel");
            }
        } else {
            uih::text_dim("nenhuma C4 plantada/ativa no snapshot (dwPlantedC4 nulo).");
        }
        ImGui::Spacing();

        const json gs = world.contains("grenades") && world["grenades"].is_array() ? world["grenades"]
                                                                                  : json::array();
        section_title(fmt("Granadas no chao / projeteis (%zu)", gs.size()).c_str());
        if (gs.empty()) {
            uih::text_dim("nenhuma granada no chao ou projetil no snapshot.");
        } else {
            int shown = 0;
            for (const auto& g : gs) {
                if (shown >= 32) break;
                if (!g.is_object()) continue;
                ++shown;
                double dl = 0.0;
                const bool have_dl = jnum(g, "detonate_left", &dl);
                const std::string thrower = uih::gets(g, "thrower_name", "");
                uih::text_dim("#%d %s %s  idx=%d  live=%s  detonate=%s  thrower=%s  dormant=%s",
                              shown, uih::gets(g, "kind", "?").c_str(),
                              uih::getb(g, "projectile", false) ? "proj" : "item", uih::geti(g, "entity_index", -1),
                              uih::getb(g, "live", false) ? "sim" : "nao",
                              have_dl ? fmt("%.1fs", dl).c_str() : "-",
                              thrower.empty() ? "-" : thrower.c_str(),
                              uih::getb(g, "dormant", false) ? "sim" : "nao");
            }
            if (static_cast<int>(gs.size()) > shown) {
                uih::text_dim("... +%d granadas", static_cast<int>(gs.size()) - shown);
            }
        }
        ImGui::Spacing();

        const json ws = world.contains("ground_weapons") && world["ground_weapons"].is_array()
                            ? world["ground_weapons"]
                            : json::array();
        section_title(fmt("Armas no chao (%zu)", ws.size()).c_str());
        if (ws.empty()) {
            uih::text_dim("nenhuma arma no chao no snapshot (m_hOwnerEntity invalido).");
        } else {
            int shown = 0;
            for (const auto& w : ws) {
                if (shown >= 40) break;
                if (!w.is_object()) continue;
                ++shown;
                double ox = 0.0, oy = 0.0, oz = 0.0;
                bool have_o = false;
                if (w.contains("origin") && w["origin"].is_array() && w["origin"].size() == 3 &&
                    w["origin"][0].is_number()) {
                    ox = w["origin"][0].get<double>();
                    oy = w["origin"][1].get<double>();
                    oz = w["origin"][2].get<double>();
                    have_o = true;
                }
                const std::string label = uih::gets(w, "label", "?");
                const std::string designer = uih::gets(w, "designer_name", "?");
                uih::text_dim("%s (%s)  idx=%d  def=%d  dormant=%s  orig=%s", label.c_str(), designer.c_str(),
                              uih::geti(w, "entity_index", -1), uih::geti(w, "def_index", 0),
                              uih::getb(w, "dormant", false) ? "sim" : "nao",
                              have_o ? fmt("(%.0f, %.0f, %.0f)", ox, oy, oz).c_str() : "-");
            }
            if (static_cast<int>(ws.size()) > shown) {
                uih::text_dim("... +%d armas", static_cast<int>(ws.size()) - shown);
            }
        }
        ImGui::Spacing();

        section_title("Sessao");
        if (ui.connected && ui.status.is_object()) {
            const json& st = ui.status;
            uih::text_dim("fase: %s  |  signOnState: %d  |  em partida: %s",
                          st.value("phase", std::string("-")).c_str(), st.value("sign_on_state", -1),
                          (st.contains("gates") && st["gates"].is_object() && st["gates"].value("in_match", false)) ? "sim"
                                                                                                                  : "nao");
            if (st.contains("local") && st["local"].is_object()) {
                const json& l = st["local"];
                uih::text_dim("local: time %s  hp %d  armor %d  arma %s  scoped %s  zoom %d",
                              l.value("team_name", std::string("-")).c_str(), l.value("health", 0),
                              l.value("armor", 0), l.value("weapon", std::string("-")).c_str(),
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
            uih::text_err("core offline: dados de sessao indisponiveis (WORLD acima vem da leitura local do painel).");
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
        uih::text_dim("de primeira.  |  v%s  |  Insert/Ctrl+M fecha  |  F8 stream-proof", kVersion);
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

        // ---- atalho rapido: mata-mata com aim + ESP nos dois lados ----
        {
            const bool have_cfg = ui.editor_loaded && ui.editor_cfg.is_object();
            json aim = json::object();
            if (have_cfg && ui.editor_cfg.contains("aim") && ui.editor_cfg["aim"].is_object()) {
                aim = ui.editor_cfg["aim"];
            }
            const bool aim_ignores = have_cfg ? uih::getb(aim, "ignore_teammates", true) : true;
            const bool aim_vis_only = have_cfg ? uih::getb(aim, "visible_only", true) : true;
            const bool dm_on = ui.vis.show_allies && !aim_ignores && !aim_vis_only;
            bool dm_new = dm_on;
            if (ImGui::Checkbox("DM: todos os lados (aim + ESP)##quick_dm", &dm_new)) {
                ui.vis.show_allies = dm_new;
                if (have_cfg) {
                    json& am = uih::sec_obj(ui.editor_cfg, "aim");
                    am["ignore_teammates"] = !dm_new;
                    am["visible_only"] = !dm_new;
                    ui.editor_dirty = true;
                    if (ctx.core_connected && ui.pending_tag.empty()) {
                        if (apply_editor_config(ui, ipc)) {
                            push_toast(ui, ctx.now_ms, true,
                                       dm_new ? "DM ligado: aim + ESP nos dois lados" : "DM desligado: aim + ESP padrao");
                        }
                    } else if (!ctx.core_connected) {
                        ui.editor_note = "core offline: mudanca local pendente";
                        ui.editor_note_ok = false;
                    }
                } else {
                    ui.editor_note = "config nao carregada: apenas ESP alterado";
                    ui.editor_note_ok = false;
                }
            }
            ImGui::SameLine();
            uih::text_dim("aim: aliados=%s, so vistos=%s | ESP: aliados=%s", aim_ignores ? "ignorados" : "incluidos",
                          aim_vis_only ? "sim" : "nao", ui.vis.show_allies ? "on" : "off");
        }
        ImGui::Separator();

        if (ImGui::BeginTabBar("##onz_tabs", ImGuiTabBarFlags_None)) {
            if (ImGui::BeginTabItem("AIM")) {
                ui.tab = 0;
                draw_tab_aim(ui, editor_enabled, ipc);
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
        if (ImGui::Button("Fechar menu (Insert/Ctrl+M)")) {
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
