#include "core/stats/stats.hpp"

#include "core/common.hpp"
#include "core/config/config.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <system_error>

namespace onz {

using nlohmann::json;

namespace {

float percentile(std::vector<float> vals, float p) {
    if (vals.empty()) return 0.0f;
    std::sort(vals.begin(), vals.end());
    const float idx = clampf(p, 0.0f, 1.0f) * static_cast<float>(vals.size() - 1);
    const size_t i0 = static_cast<size_t>(std::floor(idx));
    const size_t i1 = std::min(vals.size() - 1, i0 + 1);
    const float frac = idx - static_cast<float>(i0);
    return vals[i0] * (1.0f - frac) + vals[i1] * frac;
}

float mean_of(const std::vector<float>& v) {
    if (v.empty()) return 0.0f;
    double s = 0.0;
    for (float x : v) s += x;
    return static_cast<float>(s / static_cast<double>(v.size()));
}

float min_of(const std::vector<float>& v) {
    if (v.empty()) return 0.0f;
    return *std::min_element(v.begin(), v.end());
}

float max_of(const std::vector<float>& v) {
    if (v.empty()) return 0.0f;
    return *std::max_element(v.begin(), v.end());
}

std::string stats_timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_s(&tm, &t);
    char buf[32]{};
    std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", &tm);
    return buf;
}

}  // namespace

json engagement_to_json(const EngagementRecord& r) {
    json j;
    j["entity_index"] = r.entity_index;
    j["weapon"] = (r.weapon_class >= 0 && r.weapon_class <= static_cast<int>(WeaponClass::Other))
                      ? weapon_class_name(static_cast<WeaponClass>(r.weapon_class))
                      : "other";
    j["bone"] = bone_name(r.bone);
    j["miss"] = r.miss;
    j["settled"] = r.settled;
    j["locked"] = r.locked;
    j["aborted"] = r.aborted;
    j["abort_reason"] = abort_reason_name(static_cast<AbortReason>(r.abort_reason));
    j["paused_by_override"] = r.paused_by_override;
    j["override_pauses"] = r.override_pauses;
    j["visibility_drops"] = r.visibility_drops;
    j["reaction_ms"] = r.reaction_ms;
    j["reaction_sampled_ms"] = r.reaction_sampled_ms;
    j["move_ms"] = r.move_ms;
    j["move_time_planned_ms"] = r.move_time_planned_ms;
    j["acquire_ms"] = r.acquire_ms;
    j["initial_error_deg"] = r.initial_error_deg;
    j["final_error_deg"] = r.final_error_deg;
    j["final_goal_error_deg"] = r.final_goal_error_deg;
    j["path_deg"] = r.path_deg;
    j["overshoot_deg"] = r.overshoot_deg;
    j["overshoot_pct"] = r.overshoot_pct;
    j["stop_radius_deg"] = r.stop_radius_deg;
    j["jitter_deg"] = r.jitter_deg;
    j["fov_at_acquire_deg"] = r.fov_at_acquire_deg;
    j["start_ms"] = r.start_ms;
    j["settle_ms"] = r.settle_ms;
    j["end_ms"] = r.end_ms;
    return j;
}

json counters_to_json(const SessionCounters& c) {
    return {{"ticks", c.ticks},
            {"target_ticks", c.target_ticks},
            {"target_switches", c.target_switches},
            {"sends", c.sends},
            {"send_failures", c.send_failures},
            {"inputs_suppressed", c.inputs_suppressed},
            {"weapon_ticks",
             {{"ak", c.weapon_ticks[0]},
              {"m4", c.weapon_ticks[1]},
              {"awp", c.weapon_ticks[2]},
              {"ssg", c.weapon_ticks[3]},
              {"pistol", c.weapon_ticks[4]},
              {"deagle", c.weapon_ticks[5]},
              {"other", c.weapon_ticks[6]}}},
            {"bone_ticks", {{"head", c.bone_ticks[0]}, {"neck", c.bone_ticks[1]}, {"chest", c.bone_ticks[2]}}},
            {"safety",
             {{"key_release_aborts", c.key_release_aborts},
              {"focus_aborts", c.focus_aborts},
              {"panic_events", c.panic_events},
              {"override_pauses", c.override_pauses},
              {"visibility_denials", c.visibility_denials},
              {"visibility_grace_ticks", c.visibility_grace_ticks},
              {"visibility_drops", c.visibility_drops}}},
            {"rcs", {{"ticks", c.rcs_ticks}, {"events", c.rcs_events}, {"sends", c.rcs_sends}, {"deg", c.rcs_deg_sum}}},
            {"scope",
             {{"ticks", c.scope_ticks},
              {"clicks", c.scope_clicks},
              {"releases", c.scope_releases},
              {"manual_overrides", c.scope_manual_overrides}}},
            {"triggerbot",
             {{"ticks", c.trigger_ticks},
              {"on_target_ticks", c.trigger_on_target_ticks},
              {"fires", c.trigger_fires},
              {"releases", c.trigger_releases},
              {"denied_distance", c.trigger_denied_distance},
              {"denied_hitchance", c.trigger_denied_hitchance},
              {"denied_scope", c.trigger_denied_scope},
              {"denied_cooldown", c.trigger_denied_cooldown},
              {"denied_weapon", c.trigger_denied_weapon},
              {"denied_user", c.trigger_denied_user}}}};
}

json session_to_json(const SessionReport& report) {
    json j;
    j["schema"] = 3;
    j["mode"] = report.mode;
    j["build"] = report.build;
    j["pid"] = report.pid;
    j["started_at"] = report.started_at;
    j["ended_at"] = report.ended_at;
    j["duration_s"] = report.duration_s;
    j["seed"] = report.seed;
    j["weapon_final"] = report.weapon_final;
    j["bone"] = bone_name(report.bone);
    j["target_mode"] = report.target_mode;
    j["fov_limit_deg"] = report.fov_limit_deg;
    j["mouse"] = {{"calibrated", report.calibrated},
                  {"counts_per_degree_x", report.counts_per_degree_x},
                  {"counts_per_degree_y", report.counts_per_degree_y}};

    const auto& c = report.counters;
    j["counters"] = counters_to_json(c);
    j["gates"] = {{"keys",
                   {{"aim", report.key_aim},
                    {"aim_mode", report.key_aim_mode},
                    {"triggerbot", report.key_triggerbot},
                    {"triggerbot_mode", report.key_triggerbot_mode},
                    {"panic", report.key_panic}}},
                  {"visible_only", report.visible_only},
                  {"bone_mix", report.bone_mix},
                  {"lock_stop_only", report.lock_stop_only},
                  {"override_enabled", report.override_enabled},
                  {"respect_manual", report.respect_manual}};
    j["assist"] = {
        {"rcs",
         {{"enabled", report.rcs_enabled},
          {"strength", report.rcs_strength},
          {"active_ticks", c.rcs_ticks},
          {"events", c.rcs_events},
          {"sends", c.rcs_sends},
          {"compensated_deg", c.rcs_deg_sum}}},
        {"scope",
         {{"mode", report.scope_mode},
          {"respect_manual", report.respect_manual},
          {"armed_ticks", c.scope_ticks},
          {"clicks", c.scope_clicks},
          {"releases", c.scope_releases},
          {"manual_overrides", c.scope_manual_overrides}}},
        {"triggerbot",
         {{"enabled", report.triggerbot_enabled},
          {"armed_ticks", c.trigger_ticks},
          {"on_target_ticks", c.trigger_on_target_ticks},
          {"fires", c.trigger_fires},
          {"releases", c.trigger_releases},
          {"denied_distance", c.trigger_denied_distance},
          {"denied_hitchance", c.trigger_denied_hitchance},
          {"denied_scope", c.trigger_denied_scope},
          {"denied_cooldown", c.trigger_denied_cooldown},
          {"denied_weapon", c.trigger_denied_weapon},
          {"denied_user", c.trigger_denied_user}}}};
    if (c.have_fov) {
        j["fov"] = {{"min", c.fov_min},
                    {"mean", c.target_ticks ? c.fov_sum / static_cast<double>(c.target_ticks) : 0.0},
                    {"max", c.fov_max}};
    } else {
        j["fov"] = nullptr;
    }

    std::vector<float> reactions, acquires, final_errors, paths, overshoots, move_times;
    int settled = 0, misses = 0, misses_settled = 0, aborted = 0, settled_hits = 0;
    constexpr size_t kMaxSerializedEngagements = 1000;
    json recs = json::array();
    for (const auto& r : report.engagements) {
        if (recs.size() < kMaxSerializedEngagements) recs.push_back(engagement_to_json(r));
        if (r.reaction_ms > 0.0f) reactions.push_back(r.reaction_ms);
        if (r.settled) {
            ++settled;
            if (!r.miss) ++settled_hits;
            if (r.miss) ++misses_settled;
            acquires.push_back(r.acquire_ms);
            final_errors.push_back(r.final_error_deg);
            paths.push_back(r.path_deg);
            overshoots.push_back(r.overshoot_deg);
            move_times.push_back(r.move_ms);
        }
        if (r.miss) ++misses;
        if (r.aborted) ++aborted;
    }
    const int engagements = static_cast<int>(report.engagements.size());
    const int truncated = static_cast<int>(report.engagements.size() > recs.size()
                                               ? report.engagements.size() - recs.size()
                                               : 0);
    json totals;
    totals["engagements"] = engagements;
    totals["settled"] = settled;
    totals["misses"] = misses;
    totals["misses_settled"] = misses_settled;
    totals["engagements_truncated"] = truncated;
    totals["engagements_limit"] = kMaxSerializedEngagements;
    totals["aborted"] = aborted;
    totals["settled_rate"] = engagements > 0 ? static_cast<double>(settled) / engagements : 0.0;
    totals["on_target_rate"] = settled > 0 ? static_cast<double>(settled_hits) / settled : 0.0;
    totals["miss_rate"] = settled > 0 ? static_cast<double>(misses_settled) / settled : 0.0;
    totals["reaction_ms"] = {{"mean", mean_of(reactions)}, {"min", min_of(reactions)}, {"max", max_of(reactions)}};
    totals["acquire_ms"] = {{"mean", mean_of(acquires)},
                            {"median", percentile(acquires, 0.5f)},
                            {"p95", percentile(acquires, 0.95f)},
                            {"min", min_of(acquires)},
                            {"max", max_of(acquires)}};
    totals["move_ms"] = {{"mean", mean_of(move_times)}, {"max", max_of(move_times)}};
    totals["final_error_deg"] = {{"mean", mean_of(final_errors)},
                                 {"median", percentile(final_errors, 0.5f)},
                                 {"max", max_of(final_errors)}};
    totals["path_deg"] = {{"mean", mean_of(paths)}, {"median", percentile(paths, 0.5f)}};
    totals["overshoot_deg"] = {{"mean", mean_of(overshoots)}};
    totals["aborts_by_reason"] = {{"key_release", c.key_release_aborts},
                                   {"focus_lost", c.focus_aborts},
                                   {"panic", c.panic_events},
                                   {"override", c.override_pauses},
                                   {"visibility", c.visibility_drops}};
    totals["override_pauses"] = c.override_pauses;
    totals["visibility_grace_ticks"] = c.visibility_grace_ticks;
    j["totals"] = totals;
    j["engagements"] = recs;
    return j;
}

std::filesystem::path write_session_stats(const std::filesystem::path& dir, const SessionReport& report,
                                          std::string& err) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        err = fmt("nao consegui criar %s: %s", narrow(dir.wstring()).c_str(), ec.message().c_str());
        return {};
    }
    const json j = session_to_json(report);
    const auto last = dir / "last-session.json";
    const auto stamped = dir / ("session-" + stats_timestamp() + ".json");
    auto write_one = [&](const std::filesystem::path& p, std::string& werr) -> bool {
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        if (!out) {
            werr = "nao consegui escrever " + narrow(p.wstring());
            return false;
        }
        out << j.dump(2) << "\n";
        out.flush();
        if (!out.good()) {
            werr = "falha ao gravar " + narrow(p.wstring());
            return false;
        }
        return true;
    };
    std::string last_err;
    if (!write_one(last, last_err)) {
        err = last_err;
        return {};
    }
    std::string stamped_err;
    if (!write_one(stamped, stamped_err)) {
        // O arquivo carimbado e best-effort: last-session.json ja foi gravado.
        log_warn("stats ........ aviso: copia carimbada nao gravada (" + stamped_err + ")");
    }
    return last;
}

bool load_json_file(const std::filesystem::path& path, json& out, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = "arquivo nao encontrado: " + narrow(path.wstring());
        return false;
    }
    try {
        in >> out;
    } catch (const std::exception& e) {
        err = fmt("JSON invalido em %s: %s", narrow(path.wstring()).c_str(), e.what());
        return false;
    }
    return true;
}

namespace {

json object_or_empty(const json& j, const char* key) {
    if (!j.is_object()) return json::object();
    const auto it = j.find(key);
    if (it == j.end() || !it->is_object()) return json::object();
    return *it;
}

json field_or_null(const json& j, const char* key) {
    if (!j.is_object()) return nullptr;
    const auto it = j.find(key);
    if (it == j.end()) return nullptr;
    return *it;
}

}  // namespace

void print_stats_json(const json& raw) {
    const json j = raw.is_object() ? raw : json::object();
    const std::string mode = j.value("mode", std::string("?"));
    const std::string started = j.value("started_at", std::string("?"));
    const double dur = j.value("duration_s", 0.0);
    log_info(fmt("sessao ....... modo=%s build=%d pid=%llu inicio=%s duracao=%.1fs seed=%llu", mode.c_str(),
                 j.value("build", 0), static_cast<unsigned long long>(j.value("pid", 0ULL)), started.c_str(), dur,
                 static_cast<unsigned long long>(j.value("seed", 0ULL))));
    const json counters = object_or_empty(j, "counters");
    const json weapon_ticks = object_or_empty(counters, "weapon_ticks");
    log_info(fmt("leitura ...... ticks=%llu com_alvo=%llu trocas_alvo=%llu weapon_ticks=%s", 
                 static_cast<unsigned long long>(counters.value("ticks", 0ULL)),
                 static_cast<unsigned long long>(counters.value("target_ticks", 0ULL)),
                 static_cast<unsigned long long>(counters.value("target_switches", 0ULL)),
                 weapon_ticks.dump().c_str()));
    const json fov = field_or_null(j, "fov");
    if (fov.is_object()) {
        log_info(fmt("fov .......... min=%.2f medio=%.2f max=%.2f graus (limite=%.2f)", fov.value("min", 0.0f),
                     fov.value("mean", 0.0f), fov.value("max", 0.0f), j.value("fov_limit_deg", 0.0f)));
    } else {
        log_info("fov .......... sem amostras de alvo");
    }
    const json mouse = object_or_empty(j, "mouse");
    log_info(fmt("mouse ........ calibrated=%s cpd=(%.3f, %.3f) sends=%llu falhas=%llu suprimidos=%llu",
                 mouse.value("calibrated", false) ? "sim" : "nao",
                 mouse.value("counts_per_degree_x", 0.0f),
                 mouse.value("counts_per_degree_y", 0.0f),
                 static_cast<unsigned long long>(counters.value("sends", 0ULL)),
                 static_cast<unsigned long long>(counters.value("send_failures", 0ULL)),
                 static_cast<unsigned long long>(counters.value("inputs_suppressed", 0ULL))));
    if (j.contains("assist") && j["assist"].is_object()) {
        const json as = j["assist"];
        const json r = object_or_empty(as, "rcs");
        const json s = object_or_empty(as, "scope");
        const json tb = object_or_empty(as, "triggerbot");
        log_info(fmt("assist ....... rcs=%s k=%.2f ticks=%llu eventos=%llu sends=%llu comp=%.2fdeg",
                     r.value("enabled", false) ? "sim" : "nao", r.value("strength", 0.0f),
                     static_cast<unsigned long long>(r.value("active_ticks", 0ULL)),
                     static_cast<unsigned long long>(r.value("events", 0ULL)),
                     static_cast<unsigned long long>(r.value("sends", 0ULL)),
                     r.value("compensated_deg", 0.0)));
        log_info(fmt("scope ........ modo=%s ticks=%llu cliques=%llu releases=%llu manuais=%llu",
                     s.value("mode", std::string("?")).c_str(),
                     static_cast<unsigned long long>(s.value("armed_ticks", 0ULL)),
                     static_cast<unsigned long long>(s.value("clicks", 0ULL)),
                     static_cast<unsigned long long>(s.value("releases", 0ULL)),
                     static_cast<unsigned long long>(s.value("manual_overrides", 0ULL))));
        log_info(fmt("triggerbot ... %s ticks=%llu no_alvo=%llu disparos=%llu releases=%llu negados(dist=%llu hitchance=%llu scope=%llu cooldown=%llu arma=%llu usuario=%llu)",
                     tb.value("enabled", false) ? "sim" : "nao",
                     static_cast<unsigned long long>(tb.value("armed_ticks", 0ULL)),
                     static_cast<unsigned long long>(tb.value("on_target_ticks", 0ULL)),
                     static_cast<unsigned long long>(tb.value("fires", 0ULL)),
                     static_cast<unsigned long long>(tb.value("releases", 0ULL)),
                     static_cast<unsigned long long>(tb.value("denied_distance", 0ULL)),
                     static_cast<unsigned long long>(tb.value("denied_hitchance", 0ULL)),
                     static_cast<unsigned long long>(tb.value("denied_scope", 0ULL)),
                     static_cast<unsigned long long>(tb.value("denied_cooldown", 0ULL)),
                     static_cast<unsigned long long>(tb.value("denied_weapon", 0ULL)),
                     static_cast<unsigned long long>(tb.value("denied_user", 0ULL))));
    }
    if (counters.contains("safety") && counters["safety"].is_object()) {
        const auto& sf = counters["safety"];
        log_info(fmt("seguranca .... key_release=%llu foco=%llu panic=%llu override=%llu visibilidade(negados=%llu graca=%llu quedas=%llu)",
                     static_cast<unsigned long long>(sf.value("key_release_aborts", 0ULL)),
                     static_cast<unsigned long long>(sf.value("focus_aborts", 0ULL)),
                     static_cast<unsigned long long>(sf.value("panic_events", 0ULL)),
                     static_cast<unsigned long long>(sf.value("override_pauses", 0ULL)),
                     static_cast<unsigned long long>(sf.value("visibility_denials", 0ULL)),
                     static_cast<unsigned long long>(sf.value("visibility_grace_ticks", 0ULL)),
                     static_cast<unsigned long long>(sf.value("visibility_drops", 0ULL))));
    }
    if (counters.contains("bone_ticks") && counters["bone_ticks"].is_object()) {
        const auto& bt = counters["bone_ticks"];
        log_info(fmt("ossos ........ cabeca=%llu pescoco=%llu peito=%llu",
                     static_cast<unsigned long long>(bt.value("head", 0ULL)),
                     static_cast<unsigned long long>(bt.value("neck", 0ULL)),
                     static_cast<unsigned long long>(bt.value("chest", 0ULL))));
    }
    const json t = object_or_empty(j, "totals");
    log_info(fmt("engajamentos . total=%d travados=%d abortados=%d misses=%d settled_rate=%.2f on_target=%.2f miss_rate=%.2f",
                 t.value("engagements", 0), t.value("settled", 0), t.value("aborted", 0), t.value("misses", 0),
                 t.value("settled_rate", 0.0), t.value("on_target_rate", 0.0), t.value("miss_rate", 0.0)));
    const int truncated = t.value("engagements_truncated", 0);
    if (truncated > 0) {
        log_info(fmt("engajamentos . %d registros omitidos no JSON (limite=%d); totais incluem todos", truncated,
                     t.value("engagements_limit", 1000)));
    }
    const json reac = object_or_empty(t, "reaction_ms");
    const json acq = object_or_empty(t, "acquire_ms");
    const json err = object_or_empty(t, "final_error_deg");
    const json path = object_or_empty(t, "path_deg");
    const json over = object_or_empty(t, "overshoot_deg");
    log_info(fmt("reacao ....... medio=%.1f ms min=%.1f max=%.1f", reac.value("mean", 0.0f), reac.value("min", 0.0f),
                 reac.value("max", 0.0f)));
    log_info(fmt("aquisicao .... medio=%.1f ms mediana=%.1f p95=%.1f min=%.1f max=%.1f", acq.value("mean", 0.0f),
                 acq.value("median", 0.0f), acq.value("p95", 0.0f), acq.value("min", 0.0f), acq.value("max", 0.0f)));
    log_info(fmt("erro_final ... medio=%.3f graus mediana=%.3f max=%.3f", err.value("mean", 0.0f),
                 err.value("median", 0.0f), err.value("max", 0.0f)));
    log_info(fmt("trajetoria ... medio=%.2f graus overshoot_medio=%.3f graus", path.value("mean", 0.0f),
                 over.value("mean", 0.0f)));
    const json engs_raw = field_or_null(j, "engagements");
    const json engs = engs_raw.is_array() ? engs_raw : json::array();
    int shown = 0;
    for (const auto& e : engs) {
        if (shown >= 8) {
            log_info(fmt("  ... +%zu engajamentos no JSON", engs.size() - static_cast<size_t>(shown)));
            break;
        }
        const std::string weapon = e.value("weapon", std::string("?"));
        const std::string bone = e.value("bone", std::string("?"));
        const std::string why = e.value("abort_reason", std::string("none"));
        log_info(fmt("  eng #%d alvo=%d arma=%s osso=%s miss=%s travado=%s aborto=%s reacao=%.0fms aquisicao=%.0fms erro=%.2fdeg inicial=%.2fdeg passos=%.1fdeg",
                     shown + 1, e.value("entity_index", -1), weapon.c_str(), bone.c_str(),
                     e.value("miss", false) ? "sim" : "nao", e.value("settled", false) ? "sim" : "nao", why.c_str(),
                     e.value("reaction_ms", 0.0f), e.value("acquire_ms", 0.0f), e.value("final_error_deg", 0.0f),
                     e.value("initial_error_deg", 0.0f), e.value("path_deg", 0.0f)));
        ++shown;
    }
}

std::string format_stats_line(const SessionReport& r) {
    const json j = session_to_json(r);
    const json t = object_or_empty(j, "totals");
    const json reac = object_or_empty(t, "reaction_ms");
    const json acq = object_or_empty(t, "acquire_ms");
    const json err = object_or_empty(t, "final_error_deg");
    const auto& c = r.counters;
    return fmt("resumo: engajamentos=%d travados=%d misses=%d on_target=%.0f%% reacao_media=%.0fms aquisicao_media=%.0fms erro_medio=%.2fdeg rcs_eventos=%llu scope_cliques=%llu trigger_disparos=%llu",
               t.value("engagements", 0), t.value("settled", 0), t.value("misses", 0),
               100.0 * t.value("on_target_rate", 0.0), reac.value("mean", 0.0f),
               acq.value("mean", 0.0f), err.value("mean", 0.0f),
               static_cast<unsigned long long>(c.rcs_events),
               static_cast<unsigned long long>(c.scope_clicks),
               static_cast<unsigned long long>(c.trigger_fires));
}

}  // namespace onz
