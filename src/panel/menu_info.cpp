#include "panel/menu.hpp"

#include "core/common.hpp"
#include "panel/menu_helpers.hpp"

#include <imgui/imgui.h>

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

void draw_gate_list(const char* id, const json& st, const char* key) {
    if (!st.contains(key) || !st[key].is_array()) return;
    ImGui::PushID(id);
    for (const auto& c : st[key]) {
        if (!c.is_object()) continue;
        const bool ok = c.value("ok", false);
        ImGui::PushID(static_cast<int>(ImGui::GetID(c.value("name", std::string("-")).c_str())));
        if (ok)
            uih::text_ok("[OK]    %s - %s", c.value("name", std::string("-")).c_str(),
                         c.value("detail", std::string("")).c_str());
        else
            uih::text_err("[FALHA] %s - %s", c.value("name", std::string("-")).c_str(),
                          c.value("detail", std::string("")).c_str());
        ImGui::PopID();
    }
    ImGui::PopID();
}

}  // namespace

void draw_tab_ac(PanelUi& ui, const MenuContext& ctx) {
    if (ImGui::BeginChild("##ac_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        section_title("Contrato read-only");
        ImGui::BulletText("Core: OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION = 0x1010) + ReadProcessMemory.");
        ImGui::BulletText("Nenhuma escrita de memoria, injecao de codigo, hook ou driver no jogo.");
        ImGui::BulletText("SendInput relativo/botoes fica so no core, com gate de tecla/foco/panic e release ao sair.");
        ImGui::BulletText("Painel: overlay read-only + editor de config via named pipe; o painel nao envia input.");
        ImGui::BulletText("Zero rede/telemetria: sem sockets, HTTP ou analytics em core, painel e hub.");
        ImGui::BulletText("Gate em duas pontas: sha256 dos arquivos em disco + dwBuildNumber/signOnState em runtime.");

        section_title("Gates do attach (reportados pelo core)");
        if (ctx.core_connected && ui.status.is_object()) {
            const json& st = ui.status;
            const json gates = st.contains("gates") && st["gates"].is_object() ? st["gates"] : json::object();
            uih::text_dim("jogo pid %lu  |  build %d  |  patch %s  |  dwBuildNumber %u  |  signOnState %d",
                          st.value("game_pid", 0UL), st.value("build", 0), st.value("patch_version", std::string("-")).c_str(),
                          st.value("dw_build_number", 0u), st.value("sign_on_state", -1));
            if (gates.value("disk", false))
                uih::text_ok("disco: OK");
            else
                uih::text_err("disco: FALHA");
            if (gates.value("runtime", false))
                uih::text_ok("runtime (dwBuildNumber): OK  [build em memoria %u]", gates.value("build_in_memory", 0u));
            else
                uih::text_err("runtime (dwBuildNumber): FALHA  [build em memoria %u]", gates.value("build_in_memory", 0u));
            if (gates.value("net_client_ok", false))
                uih::text_ok("dwNetworkGameClient: OK");
            else
                uih::text_err("dwNetworkGameClient: indisponivel");
            if (gates.value("in_match", false))
                uih::text_ok("em partida (signOnState >= 6): sim");
            else
                uih::text_err("em partida: nao");
            ImGui::Spacing();
            draw_gate_list("disk_checks", st, "disk_checks");
            draw_gate_list("runtime_checks", st, "runtime_checks");
        } else {
            uih::text_err("core offline: os gates sao medidos e publicados pelo onz-core via status do pipe.");
            if (!ui.ipc_error.empty()) uih::text_dim("ultimo erro do pipe: %s", ui.ipc_error.c_str());
        }

        section_title("Hardening S2.4");
        ImGui::BulletText("Scanner estatico + dinamico: tools/hardening_audit.py (fonte, strings neutras, APIs proibidas).");
        ImGui::BulletText("Evidencias e baseline: docs/hardening.md e docs/validation.md.");
        ImGui::BulletText("Pacote ONZ-Setup-0.2.0.exe assinado; updater confere assinatura antes de aplicar.");
        ImGui::BulletText("Strings dos binarios neutras (marca ONZ / CS2, sem termos de terceiros).");

        section_title("Escopo desta versao (B1)");
        ImGui::BulletText("Roda apenas com CS2 build 27459479 e gates OK; nao roda em FACEIT/GC 2.0.");
        ImGui::BulletText("Mira/triggerbot/RCS/scope sao assistencia local legit-mode; sem funcoes visuais intrusivas.");
        ImGui::BulletText("Visibilidade usa m_bSpottedByMask; raycast real de oclusao fica no S3.");
    }
    ImGui::EndChild();
}

void draw_tab_info(PanelUi& ui, const MenuContext& ctx) {
    if (ImGui::BeginChild("##info_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        section_title("Produto");
        uih::text_hot("ONZ / CS2 - de primeira.");
        uih::text_dim("versao %s  (build alvo 27459479 / dwBuildNumber 14202)", kVersion);
        if (ctx.core_connected && ui.status.is_object()) {
            const json& st = ui.status;
            uih::text_dim("core versao %s  modo %s  build %d  patch %s", st.value("version", std::string("-")).c_str(),
                          st.value("mode", std::string("-")).c_str(), st.value("build", 0),
                          st.value("patch_version", std::string("-")).c_str());
        } else {
            uih::text_dim("core versao: offline");
            if (!ui.ipc_error.empty()) uih::text_err("pipe: %s", ui.ipc_error.c_str());
        }

        section_title("Sessao");
        uih::text_dim("painel pid %lu  |  pipe %s  |  core %s", GetCurrentProcessId(), ctx.pipe_name.c_str(),
                      ctx.core_connected ? "online" : "offline");
        if (ctx.core_connected && ui.status.is_object()) {
            const json& st = ui.status;
            uih::text_dim("core pid %lu  |  fase %s  |  uptime %.1fs  |  jogo pid %lu  |  foco CS2 %s",
                          st.value("pid", 0UL), st.value("phase", std::string("-")).c_str(),
                          st.value("uptime_s", 0.0), st.value("game_pid", 0UL),
                          st.value("focused", false) ? "sim" : "nao");
        }
        uih::text_dim("anexo local do painel: %s  |  cs2 pid %lu  |  build %d  |  signOnState %d",
                      ctx.game_attached ? "sim" : "nao", ctx.game_pid, ctx.game_build, ctx.sign_on);
        uih::text_dim("overlay: fps %.0f  |  stream-proof %s  |  menu %s", ui.fps, ui.stream_proof ? "ON" : "OFF",
                      ui.menu_open ? "aberto" : "fechado");

        section_title("Caminhos");
        if (ctx.core_connected && ui.status.is_object()) {
            const json& st = ui.status;
            uih::text_dim("offsets root: %s", st.value("offsets_root", std::string("-")).c_str());
            uih::text_dim("config (leitura): %s", st.value("config_path", std::string("-")).c_str());
            uih::text_dim("stats dir: %s", st.value("stats_dir", std::string("-")).c_str());
        } else {
            uih::text_dim("config local: %s", ui.local_cfg_path.empty() ? "-" : ui.local_cfg_path.c_str());
            uih::text_dim("stats dir: %s", ui.stats_dir.empty() ? "-" : ui.stats_dir.c_str());
        }
        uih::text_dim("exe dir: %s", narrow(exe_dir().wstring()).c_str());

        section_title("Atalhos");
        ImGui::BulletText("Insert ou Ctrl+M: abre/fecha este menu (menu aberto captura mouse/teclado; fechado e click-through).");
        ImGui::BulletText("F8: alterna stream-proof/on-air (WDA_EXCLUDEFROMCAPTURE) em runtime.");
        ImGui::BulletText("Ctrl+C no console: encerra o painel. No core: panic configurado desarma tudo e solta botoes.");
        ImGui::BulletText("Config aplicada pelo menu faz hot-swap no core sem reiniciar a sessao.");

        section_title("Ultima sessao em disco (stats/last-session.json)");
        if (ui.have_last_session && ui.last_session.is_object()) {
            const json& s = ui.last_session;
            const json c = s.contains("counters") && s["counters"].is_object() ? s["counters"] : json::object();
            const json safety = c.contains("safety") && c["safety"].is_object() ? c["safety"] : json::object();
            const json rcs = c.contains("rcs") && c["rcs"].is_object() ? c["rcs"] : json::object();
            const json scope = c.contains("scope") && c["scope"].is_object() ? c["scope"] : json::object();
            const json trig = c.contains("triggerbot") && c["triggerbot"].is_object() ? c["triggerbot"] : json::object();
            const json totals = s.contains("totals") && s["totals"].is_object() ? s["totals"] : json::object();
            uih::text_dim("modo %s  |  build %d  |  duracao %.1fs  |  arma final %s",
                          s.value("mode", std::string("-")).c_str(), s.value("build", 0), s.value("duration_s", 0.0),
                          s.value("weapon_final", std::string("-")).c_str());
            uih::text_dim("inicio %s  |  fim %s", s.value("started_at", std::string("-")).c_str(),
                          s.value("ended_at", std::string("-")).c_str());
            uih::text_dim("ticks %llu  sends %llu  falhas %llu  suprimidos %llu  alvos(ticks) %llu",
                          c.value("ticks", 0ULL), c.value("sends", 0ULL), c.value("send_failures", 0ULL),
                          c.value("inputs_suppressed", 0ULL), c.value("target_ticks", 0ULL));
            uih::text_dim("rcs: sends %llu eventos %llu  |  scope: cliques %llu overrides manuais %llu  |  trigger: "
                          "disparos %llu",
                          rcs.value("sends", 0ULL), rcs.value("events", 0ULL), scope.value("clicks", 0ULL),
                          scope.value("manual_overrides", 0ULL), trig.value("fires", 0ULL));
            uih::text_dim("panic %llu  override %llu  key_release %llu  foco %llu  visibilidade quedas %llu",
                          safety.value("panic_events", 0ULL), safety.value("override_pauses", 0ULL),
                          safety.value("key_release_aborts", 0ULL), safety.value("focus_aborts", 0ULL),
                          safety.value("visibility_drops", 0ULL));
            const json reac = totals.contains("reaction_ms") && totals["reaction_ms"].is_object() ? totals["reaction_ms"]
                                                                                                  : json::object();
            const json acq = totals.contains("acquire_ms") && totals["acquire_ms"].is_object() ? totals["acquire_ms"]
                                                                                              : json::object();
            const json ferr = totals.contains("final_error_deg") && totals["final_error_deg"].is_object()
                                  ? totals["final_error_deg"]
                                  : json::object();
            uih::text_dim("engajamentos %d  settled %d  aborted %d  reacao media %.0fms  acquire mediana %.0fms  "
                          "erro final medio %.3f deg",
                          totals.value("engagements", 0), totals.value("settled", 0), totals.value("aborted", 0),
                          reac.value("mean", 0.0), acq.value("median", 0.0), ferr.value("mean", 0.0));
        } else {
            uih::text_dim("nenhuma sessao salva encontrada em %s", ui.stats_dir.empty() ? "stats" : ui.stats_dir.c_str());
        }
    }
    ImGui::EndChild();
}

}  // namespace onz::panel
