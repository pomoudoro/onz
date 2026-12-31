// Testes do core ONZ (v5): keybinds/panic, humanizer/override, BoneMixer,
// visibilidade com graca, lead real, config v5/migracao/presets, scope manual.
#include "core/aim/aim.hpp"
#include "core/assist/assist.hpp"
#include "core/config/config.hpp"
#include "core/entities/entities.hpp"
#include "core/human/human.hpp"
#include "core/input/keys.hpp"
#include "core/ipc/ipc.hpp"
#include "core/offsets/offsets.hpp"
#include "core/stats/stats.hpp"
#include "core/target/target.hpp"

#include <windows.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <vector>

using namespace onz;

namespace {

int g_failures = 0;

void check(bool cond, const std::string& what) {
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL: " << what << "\n";
    }
}

bool approx(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

class FakeReader final : public IMemoryReader {
public:
    std::map<uintptr_t, std::vector<uint8_t>> mem;

    template <typename T>
    void put(uintptr_t addr, const T& v) {
        auto& buf = mem[addr];
        buf.resize(sizeof(T));
        std::memcpy(buf.data(), &v, sizeof(T));
    }
    void put_bytes(uintptr_t addr, const void* data, size_t n) {
        auto& buf = mem[addr];
        buf.resize(n);
        std::memcpy(buf.data(), data, n);
    }

    bool read_bytes(uintptr_t address, void* out, size_t size) const override {
        for (const auto& kv : mem) {
            const uintptr_t base = kv.first;
            const auto& buf = kv.second;
            if (address >= base && address + size <= base + buf.size()) {
                std::memcpy(out, buf.data() + (address - base), size);
                return true;
            }
        }
        return false;
    }
};

class FakeMouse final : public IMouseSink {
public:
    int clicks = 0;
    bool left = false;
    bool right = false;
    bool move_relative(int, int) override { return true; }
    bool button(MouseButton which, bool down) override {
        bool& st = which == MouseButton::Left ? left : right;
        if (st == down) return true;
        st = down;
        if (down) ++clicks;
        return true;
    }
    bool release_all() override {
        left = false;
        right = false;
        return true;
    }
};

// ------------------------------------------------------------------ keys ---

void test_keys() {
    int vk = 0;
    bool always = false;
    std::string err;
    check(parse_key_name("xbutton2", vk, always, &err) && vk == VK_XBUTTON2 && !always, "xbutton2 parse");
    check(parse_key_name("end", vk, always, &err) && vk == VK_END, "end parse");
    check(parse_key_name("f8", vk, always, &err) && vk == VK_F8, "f8 parse");
    check(parse_key_name("up_arrow", vk, always, &err) && vk == VK_UP, "up_arrow parse");
    check(parse_key_name("down_arrow", vk, always, &err) && vk == VK_DOWN, "down_arrow parse");
    check(parse_key_name("left_arrow", vk, always, &err) && vk == VK_LEFT, "left_arrow parse");
    check(parse_key_name("right_arrow", vk, always, &err) && vk == VK_RIGHT, "right_arrow parse");
    check(parse_key_name("a", vk, always, &err) && vk == 'A' && !always, "a parse");
    check(parse_key_name("always", vk, always, &err) && always, "always parse");
    check(!parse_key_name("lbutton", vk, always, &err), "rejeita lbutton");
    check(!parse_key_name("rbutton", vk, always, &err), "rejeita rbutton");
    check(!parse_key_name("mouse1", vk, always, &err), "rejeita mouse1");
    check(!parse_key_name("banana", vk, always, &err), "rejeita tecla desconhecida");
    check(!parse_key_name("", vk, always, &err), "rejeita vazio");

    KeyMode mode = KeyMode::Hold;
    check(parse_key_mode("hold", mode) && mode == KeyMode::Hold, "modo hold");
    check(parse_key_mode("toggle", mode) && mode == KeyMode::Toggle, "modo toggle");
    check(parse_key_mode("always", mode) && mode == KeyMode::Always, "modo always");
    check(!parse_key_mode("xpto", mode), "modo invalido");

    KeyBindings b;
    check(parse_key_bindings("xbutton2", "hold", "xbutton1", "hold", "end", b, err), "bindings defaults");
    check(b.aim.vk == VK_XBUTTON2 && b.triggerbot.vk == VK_XBUTTON1 && b.panic.vk == VK_END, "bindings vk");
    check(!parse_key_bindings("lbutton", "hold", "xbutton1", "hold", "end", b, err), "bindings rejeita lbutton");
    check(!parse_key_bindings("xbutton2", "hold", "xbutton1", "hold", "always", b, err), "panic nao aceita always");
    check(!parse_key_bindings("xbutton2", "hold", "always", "hold", "end", b, err), "modo hold com tecla always");
    check(parse_key_bindings("always", "always", "always", "always", "end", b, err), "bindings always");
    check(b.aim.always && b.triggerbot.always, "bindings always flag");
    check(!parse_key_bindings("xbutton2", "xpto", "xbutton1", "hold", "end", b, err), "bindings modo invalido");

    KeyBindings gb;
    gb.aim = {0x58, KeyMode::Hold, false};      // X
    gb.triggerbot = {0x59, KeyMode::Toggle, false};  // Y
    gb.panic = {0x5A, KeyMode::Hold, false};    // Z
    KeyGate gate;
    KeyFrame f = gate.update(gb, true, false, false);
    check(f.aim && !f.trigger, "hold aim aberto");
    f = gate.update(gb, false, false, false);
    check(!f.aim, "hold aim fechado ao soltar");
    f = gate.update(gb, false, true, false);
    check(f.trigger && f.trigger_edge, "toggle trigger liga");
    f = gate.update(gb, false, false, false);
    check(f.trigger && !f.trigger_edge, "toggle trigger persiste");
    f = gate.update(gb, false, true, false);
    check(!f.trigger, "toggle trigger desliga no 2o aperto");
    f = gate.update(gb, true, false, false);
    f = gate.update(gb, true, true, false);
    check(f.aim && f.trigger, "gates abertos antes do panic");
    f = gate.update(gb, true, true, true);
    check(f.panic && f.panic_edge && f.panic_toggled && !f.aim && !f.trigger, "panic fecha gates");
    f = gate.update(gb, true, true, true);
    check(f.panic && !f.panic_edge && !f.aim, "panic segura fechado");
    f = gate.update(gb, true, true, false);
    check(f.panic && !f.aim && !f.trigger, "panic travado apos soltar tecla");
    f = gate.update(gb, true, true, true);
    check(!f.panic && f.aim, "panic desliga no edge seguinte (toggle desarmado)");
    check(!f.trigger, "toggle do trigger continua zerado apos panic");
}

// ------------------------------------------------------------------ config -

void test_config(const std::filesystem::path& src) {
    Config d = make_default_config();
    check(d.version == 5, "default v5");
    check(approx(d.humanizer.override_residual_deg, 2.5f), "default override residual acumulado 2.5");
    check(d.aim.target.visible_only && d.aim.target.bone_mix_enabled, "default visivel/mix");
    check(d.humanizer.override_enabled && d.humanizer.lock_stop_only, "default override/lock_stop_only");
    check(d.scope.respect_manual && d.scope.manual_override_ms == 1500.0f, "default scope manual");
    check(d.triggerbot.defer_when_user_firing && !d.triggerbot.enabled, "default triggerbot");
    check(d.keys.aim == "xbutton2" && d.keys.triggerbot == "xbutton1" && d.keys.panic == "end", "default keys");

    const auto tmp = std::filesystem::temp_directory_path() / "onz-core-tests";
    std::error_code ec;
    std::filesystem::create_directories(tmp, ec);
    const auto cfg_path = tmp / "roundtrip.json";
    std::string err;
    check(save_config(cfg_path, d, err), "save_config roundtrip: " + err);
    Config r;
    check(load_config(cfg_path, r, err), "load_config roundtrip: " + err);
    check(r.version == 5 && approx(r.aim.target.visibility_grace_ms, 100.0f) &&
              approx(r.humanizer.correction_tau_ms, 35.0f) &&
              approx(r.humanizer.override_residual_deg, 2.5f),
          "roundtrip campos v5");
    check(r.keys.aim == "xbutton2" && r.keys.panic == "end", "roundtrip keys");
    check(r.scope.respect_manual && r.triggerbot.defer_when_user_firing, "roundtrip flags");

    // JSON canonico (usado pelo IPC do painel): config_to_json <-> config_from_json.
    {
        Config tuned = make_default_config();
        tuned.aim.target.fov_deg = 3.5f;
        tuned.aim.target.bone = kBoneChest;
        tuned.aim.target.mode = TargetMode::Distance;
        tuned.humanizer.correction_tau_ms = 42.0f;
        tuned.humanizer.arc_pct = 18.0f;
        tuned.humanizer.seed = 123456789ULL;
        tuned.rcs.per_weapon[static_cast<size_t>(WeaponClass::Deagle)] = true;
        tuned.scope.mode = ScopeMode::Scope;
        tuned.scope.zoom = 2;
        tuned.triggerbot.enabled = true;
        tuned.keys.aim = "xbutton2";
        tuned.keys.aim_mode = "toggle";
        tuned.keys.triggerbot = "always";
        tuned.keys.triggerbot_mode = "always";
        tuned.stats.dir = "stats-alt";
        const nlohmann::json j = config_to_json(tuned);
        check(j.value("version", 0) == 5, "config_to_json version");
        check(j.contains("humanizer") && j["humanizer"].contains("weapons") && j["humanizer"]["weapons"].contains("ak"),
              "config_to_json weapons");
        check(j["keys"].value("aim_mode", std::string()) == "toggle", "config_to_json keys");
        Config back;
        std::string jerr;
        check(config_from_json(j, back, jerr), "config_from_json roundtrip: " + jerr);
        const nlohmann::json j2 = config_to_json(back);
        check(j2 == j, "config_to_json(config_from_json(j)) == j");
        check(approx(back.aim.target.fov_deg, 3.5f) && back.aim.target.bone == kBoneChest &&
                  back.aim.target.mode == TargetMode::Distance,
              "json roundtrip aim");
        check(approx(back.humanizer.correction_tau_ms, 42.0f) && approx(back.humanizer.arc_pct, 18.0f) &&
                  back.humanizer.seed == 123456789ULL,
              "json roundtrip humanizer");
        check(back.rcs.per_weapon[static_cast<size_t>(WeaponClass::Deagle)] &&
                  !back.rcs.per_weapon[static_cast<size_t>(WeaponClass::AWP)],
              "json roundtrip rcs weapons");
        check(back.scope.mode == ScopeMode::Scope && back.scope.zoom == 2, "json roundtrip scope");
        check(back.triggerbot.enabled && back.keys.aim_mode == "toggle" && back.keys.triggerbot == "always" &&
                  back.stats.dir == "stats-alt",
              "json roundtrip keys/trigger/stats");
        // Clamps e defaults continuam valendo no parser do IPC.
        nlohmann::json clamped = j;
        clamped["humanizer"]["override_residual_deg"] = 999.0;
        clamped["humanizer"]["correction_tau_ms"] = 0.1;
        clamped["triggerbot"]["delay_ms"] = -10.0;
        Config cback;
        check(config_from_json(clamped, cback, jerr), "config_from_json clamps: " + jerr);
        check(approx(cback.humanizer.override_residual_deg, 15.0f) && approx(cback.humanizer.correction_tau_ms, 1.0f) &&
                  approx(cback.triggerbot.delay_ms, 0.0f),
              "config_from_json aplica clamps");

        // Clamps de aim/mouse/humanizer base/weapons (regressao S2.1.1).
        nlohmann::json wild = j;
        wild["aim"]["hysteresis"] = 99.0;
        wild["aim"]["hysteresis_margin_deg"] = -5.0;
        wild["aim"]["distance_switch_ratio"] = 0.01;
        wild["aim"]["hp_switch_margin"] = 999;
        wild["mouse"]["sensitivity"] = 100.0;
        wild["mouse"]["m_yaw"] = 0.0;
        wild["mouse"]["m_pitch"] = 0.5;
        wild["mouse"]["counts_per_degree_x"] = -4.0;
        wild["mouse"]["counts_per_degree_y"] = 20.0;
        wild["mouse"]["calibrated"] = true;
        wild["humanizer"]["lost_grace_ms"] = 5000.0;
        wild["humanizer"]["correction_gain"] = 2.0;
        wild["humanizer"]["base"]["reaction_ms"] = 9999.0;
        wild["humanizer"]["base"]["reaction_min_ms"] = 500.0;
        wild["humanizer"]["base"]["reaction_max_ms"] = 100.0;
        wild["humanizer"]["base"]["ease"] = 0.0;
        wild["humanizer"]["base"]["jitter_deg"] = 99.0;
        wild["humanizer"]["base"]["overshoot_pct"] = -1.0;
        wild["humanizer"]["base"]["stop_radius_deg"] = 0.0;
        wild["humanizer"]["base"]["miss_pct"] = 500.0;
        wild["humanizer"]["base"]["move_time_base_ms"] = 9999.0;
        wild["humanizer"]["base"]["move_time_per_deg_ms"] = 999.0;
        wild["humanizer"]["base"]["move_time_min_ms"] = 9999.0;
        wild["humanizer"]["base"]["move_time_max_ms"] = 1.0;
        wild["humanizer"]["weapons"]["ak"]["ease"] = 99.0;
        wild["humanizer"]["weapons"]["awp"]["miss_pct"] = -10.0;
        Config wc;
        check(config_from_json(wild, wc, jerr), "config_from_json clamps amplos: " + jerr);
        check(approx(wc.aim.target.hysteresis, 3.0f) && approx(wc.aim.target.hysteresis_margin_deg, 0.0f) &&
                  approx(wc.aim.target.distance_switch_ratio, 0.1f) && wc.aim.target.hp_switch_margin == 100,
              "clamps aim target");
        check(approx(wc.mouse.sensitivity, 10.0f) && approx(wc.mouse.m_yaw, 0.005f) &&
                  approx(wc.mouse.m_pitch, 0.1f),
              "clamps mouse eixos");
        check(approx(wc.mouse.counts_per_degree_x, -4.0f) && approx(wc.mouse.counts_per_degree_y, 20.0f) &&
                  wc.mouse.calibrated,
              "mouse calibrado com cpd assinado preserva sinal e calibrated");
        check(approx(wc.humanizer.lost_grace_ms, 2000.0f) && approx(wc.humanizer.correction_gain, 0.9f),
              "clamps humanizer globais");
        const auto& wb = wc.humanizer.base;
        check(approx(wb.reaction_ms, 1000.0f) && approx(wb.reaction_min_ms, 100.0f) &&
                  approx(wb.reaction_max_ms, 500.0f),
              "clamps reacao base + swap min/max");
        check(approx(wb.ease, 1.0f) && approx(wb.jitter_deg, 5.0f) && approx(wb.overshoot_pct, 0.0f),
              "clamps ease/jitter/overshoot base");
        check(approx(wb.stop_radius_deg, 0.03f) && approx(wb.miss_pct, 100.0f),
              "clamps stop/miss base");
        check(approx(wb.move_time_base_ms, 500.0f) && approx(wb.move_time_per_deg_ms, 100.0f) &&
                  approx(wb.move_time_min_ms, 1.0f) && approx(wb.move_time_max_ms, 1000.0f),
              "clamps move_time base + swap min/max");
        check(approx(wc.humanizer.per_weapon[static_cast<size_t>(WeaponClass::AK)].ease, 10.0f) &&
                  approx(wc.humanizer.per_weapon[static_cast<size_t>(WeaponClass::AWP)].miss_pct, 0.0f),
              "clamps humanizer por arma");
        // Calibracao valida com cpd assinado (x negativo no CS) permanece calibrada.
        nlohmann::json cal = j;
        cal["mouse"]["counts_per_degree_x"] = -40.0;
        cal["mouse"]["counts_per_degree_y"] = 42.0;
        cal["mouse"]["calibrated"] = true;
        Config cc;
        check(config_from_json(cal, cc, jerr) && cc.mouse.calibrated &&
                  approx(cc.mouse.counts_per_degree_x, -40.0f) && approx(cc.mouse.counts_per_degree_y, 42.0f),
              "mouse calibrado assinado permanece");
        nlohmann::json zero_cpd = cal;
        zero_cpd["mouse"]["counts_per_degree_x"] = 0.0;
        Config zc;
        check(config_from_json(zero_cpd, zc, jerr) && !zc.mouse.calibrated,
              "mouse calibrado com cpd_x=0 desliga calibrated");
        nlohmann::json big_cpd = cal;
        big_cpd["mouse"]["counts_per_degree_x"] = -999999.0;
        big_cpd["mouse"]["counts_per_degree_y"] = 999999.0;
        Config bc;
        check(config_from_json(big_cpd, bc, jerr) && approx(bc.mouse.counts_per_degree_x, -100000.0f) &&
                  approx(bc.mouse.counts_per_degree_y, 100000.0f) && bc.mouse.calibrated,
              "cpd assinado faz clamp em [-100000,100000]");
        nlohmann::json partial = nlohmann::json::object();
        partial["aim"] = {{"fov_deg", 6.0}};
        Config pback;
        check(config_from_json(partial, pback, jerr) && approx(pback.aim.target.fov_deg, 6.0f) &&
                  pback.version == 5 && pback.keys.aim == "xbutton2",
              "config_from_json parcial mantem defaults");
        nlohmann::json not_obj = nlohmann::json::array();
        Config nback;
        check(!config_from_json(not_obj, nback, jerr) && !jerr.empty(), "config_from_json rejeita nao-objeto");
        // Keys invalidas via parse_key_bindings (mesma checagem do set_config).
        KeyBindings kb;
        std::string kerr;
        check(!parse_key_bindings("lbutton", "hold", "xbutton1", "hold", "end", kb, kerr),
              "set_config rejeita botao esquerdo");
        check(!parse_key_bindings("always", "toggle", "xbutton1", "hold", "end", kb, kerr),
              "set_config rejeita always fora do modo always");
    }

    // Migracao v3 -> v4: preserva valores existentes e adiciona defaults novos.
    const auto v3_path = tmp / "v3.json";
    {
        std::ofstream out(v3_path, std::ios::binary | std::ios::trunc);
        out << R"({"version":3,"aim":{"enabled":true,"fov_deg":6.5,"lead_ms":25.0,"bone":"neck"},
                    "triggerbot":{"enabled":true,"delay_ms":40.0},"scope":{"mode":"scope","zoom":2}})";
    }
    Config v3;
    check(load_config(v3_path, v3, err), "load_config v3: " + err);
    check(v3.version == 5, "migracao v3->v5 versao");
    check(approx(v3.aim.target.fov_deg, 6.5f) && v3.aim.target.bone == kBoneNeck, "migracao preserva aim");
    check(v3.triggerbot.enabled && approx(v3.triggerbot.delay_ms, 40.0f), "migracao preserva triggerbot");
    check(v3.scope.mode == ScopeMode::Scope && v3.scope.zoom == 2, "migracao preserva scope");
    check(v3.keys.aim == "xbutton2" && v3.keys.triggerbot == "xbutton1", "migracao adiciona keys default");
    check(v3.aim.target.visible_only && v3.humanizer.lock_stop_only, "migracao adiciona campos v4 default");
    check(approx(v3.humanizer.override_residual_deg, 2.5f), "migracao v3 garante override residual v5");

    // Migracao v4 -> v5: residual antigo por tick (0.25) vira acumulado 2.5;
    // valor antigo mais alto (3.0) e preservado.
    const auto v4_path = tmp / "v4.json";
    {
        std::ofstream out(v4_path, std::ios::binary | std::ios::trunc);
        out << R"({"version":4,"humanizer":{"override_residual_deg":0.25,"override_window_ms":80,"override_pause_ms":300}})";
    }
    Config v4;
    check(load_config(v4_path, v4, err), "load_config v4: " + err);
    check(v4.version == 5 && approx(v4.humanizer.override_residual_deg, 2.5f),
          "migracao v4->v5 eleva residual 0.25 para 2.5");
    {
        std::ofstream out(v4_path, std::ios::binary | std::ios::trunc);
        out << R"({"version":4,"humanizer":{"override_residual_deg":3.0}})";
    }
    Config v4hi;
    check(load_config(v4_path, v4hi, err), "load_config v4 hi: " + err);
    check(approx(v4hi.humanizer.override_residual_deg, 3.0f), "migracao v4->v5 preserva residual maior");

    // Keys invalidas no config: volta aos defaults em vez de quebrar.
    const auto bad_path = tmp / "badkeys.json";
    {
        std::ofstream out(bad_path, std::ios::binary | std::ios::trunc);
        out << R"({"version":4,"keys":{"aim":"lbutton","triggerbot":"xbutton1","panic":"end"}})";
    }
    Config bad;
    check(load_config(bad_path, bad, err), "load_config keys invalidas ainda carrega");
    check(bad.keys.aim == "xbutton2", "keys invalidas voltam ao default");

    // Presets versionados: todos carregam como v5 com os gates esperados.
    for (const char* name : {"casual", "pro", "streamer", "rage"}) {
        const auto p = resolve_preset_path(src, src, name);
        check(!p.empty(), std::string("preset existe: ") + name);
        Config pc;
        std::string perr;
        const bool ok = !p.empty() && load_config(p, pc, perr);
        check(ok, std::string("preset carrega: ") + name + " " + perr);
        if (!ok) continue;
        check(pc.version == 5, std::string("preset v5: ") + name);
        if (std::string(name) == "casual") {
            check(!pc.triggerbot.enabled && pc.aim.target.visible_only, "casual seguro");
        } else if (std::string(name) == "pro") {
            check(pc.triggerbot.enabled && pc.aim.target.visible_only && pc.triggerbot.defer_when_user_firing,
                  "pro triggerbot ligado e seguro");
        } else if (std::string(name) == "streamer") {
            check(!pc.triggerbot.enabled && pc.humanizer.duration_jitter_pct > d.humanizer.duration_jitter_pct &&
                      pc.humanizer.override_residual_deg > d.humanizer.override_residual_deg,
                  "streamer mais natural e triggerbot off");
        } else if (std::string(name) == "rage") {
            check(pc.keys.aim == "always" && pc.keys.triggerbot == "always", "rage keys always");
            check(pc.triggerbot.enabled && !pc.triggerbot.defer_when_user_firing, "rage triggerbot maximo");
            check(!pc.aim.target.visible_only && approx(pc.rcs.strength, 2.0f) && pc.scope.zoom == 2,
                  "rage tudo no maximo");
            KeyBindings kb;
            std::string kerr;
            check(parse_key_bindings(pc.keys.aim, pc.keys.aim_mode, pc.keys.triggerbot, pc.keys.triggerbot_mode,
                                     pc.keys.panic, kb, kerr),
                  "rage keybinds validas: " + kerr);
        }
    }
}

// ---------------------------------------------------------------- humanizer -

void test_humanizer() {
    Config d = make_default_config();
    HumanizerConfig cfg = d.humanizer;
    Humanizer h(cfg, 42);
    h.set_weapon(WeaponClass::AK);
    h.set_bone(kBoneHead);
    QAngle cur{};
    const QAngle desired{0.0f, 5.0f, 0.0f};
    HumanStep step = h.tick(1000.0, 2, cur, desired, desired, true, 5.0f);
    check(step.just_acquired && step.reacting, "humanizer engaja");
    bool settled = false;
    double t = 1000.0;
    double first_move_step = -1.0;
    double max_move_step = 0.0;
    int move_idx = 0;
    int first_move_idx = -1;
    int peak_idx = -1;
    for (int i = 0; i < 400 && !settled; ++i) {
        t += 4.0;
        if (step.move) {
            cur.yaw = normalize_yaw(cur.yaw + step.dyaw);
            cur.pitch = clampf(cur.pitch + step.dpitch, -89.0f, 89.0f);
        }
        step = h.tick(t, 2, cur, desired, desired, true, 5.0f);
        if (step.move && step.phase == HumanPhase::Moving) {
            const double mag = std::sqrt(static_cast<double>(step.dyaw) * step.dyaw +
                                         static_cast<double>(step.dpitch) * step.dpitch);
            if (first_move_step < 0.0) {
                first_move_step = mag;
                first_move_idx = move_idx;
            }
            if (mag > max_move_step) {
                max_move_step = mag;
                peak_idx = move_idx;
            }
            ++move_idx;
        }
        if (step.just_settled) settled = true;
    }
    check(settled, "humanizer converge e trava");
    const auto& rec = h.current();
    check(rec.reaction_ms >= 150.0f && rec.reaction_ms <= 305.0f, "reacao dentro de [min,max]");
    check(rec.settled && rec.final_error_deg <= 0.35f, "erro final dentro do stop");
    check(std::fabs(angle_delta(cur.yaw, desired.yaw)) <= 0.11f, "yaw dentro do stop 0.10deg");
    // Perfil em sino: aceleracao suave (primeiro passo pequeno), pico no
    // meio do movimento e desaceleracao ate o alvo (sem soco inicial).
    check(first_move_step >= 0.0 && first_move_step < 0.05 * 5.0, "primeiro passo pequeno (aceleracao)");
    check(max_move_step > 0.05 && max_move_step > first_move_step * 2.0, "perfil em sino acelera ate o pico");
    check(first_move_idx >= 0 && peak_idx > first_move_idx + 1, "pico de velocidade depois do inicio");
    // Locked stop-only: dentro do stop nao envia nada.
    step = h.tick(t + 8, 2, cur, desired, desired, true, 5.0f);
    check(!step.move && step.locked, "Locked stop-only sem micro-tracking");
    // Abort por override registra motivo e contagem.
    check(h.abort(t + 16, AbortReason::Override), "abort override retorna true");
    auto fin = h.take_finished();
    check(fin.size() == 1, "um engajamento finalizado");
    if (!fin.empty()) {
        check(!fin[0].aborted && fin[0].settled &&
                  fin[0].abort_reason == static_cast<uint8_t>(AbortReason::Override),
              "abort_reason override apos travado (sem contar como abortado)");
        check(fin[0].paused_by_override && fin[0].override_pauses == 1, "override contabilizado");
        check(fin[0].bone == kBoneHead, "osso no registro");
    }
    check(h.idle(), "humanizer idle apos abort");

    Humanizer h2(cfg, 99);
    h2.set_weapon(WeaponClass::AWP);
    (void)h2.tick(2000, 3, cur, desired, desired, true, 5.0f);
    check(h2.abort(2080.0, AbortReason::KeyRelease), "abort key release");
    fin = h2.take_finished();
    check(fin.size() == 1 && fin[0].aborted &&
              fin[0].abort_reason == static_cast<uint8_t>(AbortReason::KeyRelease),
          "abort_reason key_release");
    check(!h2.abort(2100.0, AbortReason::KeyRelease), "abort sem engajamento retorna false");

    // Alvo em movimento 40 deg/s: o feedforward acompanha sem congelar o
    // endpoint e o humanizer trava dentro do stop.
    Humanizer hm(cfg, 77);
    hm.set_weapon(WeaponClass::Deagle);
    QAngle mcur{};
    double tm = 5000.0;
    const double t0 = tm;
    QAngle mtarget{0.0f, 5.0f, 0.0f};
    HumanStep ms = hm.tick(tm, 9, mcur, mtarget, mtarget, true, 20.0f);
    bool msettled = false;
    for (int i = 0; i < 250 && !msettled; ++i) {
        tm += 8.0;
        if (ms.move) {
            mcur.yaw = normalize_yaw(mcur.yaw + ms.dyaw);
            mcur.pitch = clampf(mcur.pitch + ms.dpitch, -89.0f, 89.0f);
        }
        mtarget.yaw = normalize_yaw(5.0f + 40.0f * static_cast<float>((tm - t0) / 1000.0));
        ms = hm.tick(tm, 9, mcur, mtarget, mtarget, true, 99.0f);
        if (ms.just_settled) msettled = true;
    }
    check(msettled, "alvo em movimento 40deg/s: trava acompanhando");
    check(angle_error_deg(mcur, mtarget) <= 0.2f, "erro pequeno no alvo em movimento");
}

void test_override_detector() {
    Config d = make_default_config();
    HumanOverrideDetector det;
    det.configure(d.humanizer);
    QAngle view{};
    check(!det.update(1000.0, view, 0.0f, 0.0f, true), "detector inicializa sem disparar");
    // Enviamos 0.5 grau de yaw; o jogo ainda nao aplicou neste tick.
    check(!det.update(1016.0, view, 0.5f, 0.0f, true), "envio pendente nao dispara");
    // Jogo aplicou nossos 0.5 grau: bate com a fila pendente, sem falso positivo.
    view.yaw = 0.5f;
    check(!det.update(1032.0, view, 0.0f, 0.0f, true), "movimento proprio nao dispara override");
    // Micro-ajustes manuais de 0.2 grau por tick (2.5 graus/s) nao disparam.
    view.yaw = 0.7f;
    check(!det.update(1040.0, view, 0.0f, 0.0f, true), "micro-ajuste 1 nao dispara");
    view.yaw = 0.9f;
    check(!det.update(1056.0, view, 0.0f, 0.0f, true), "micro-ajuste 2 nao dispara");
    view.yaw = 1.1f;
    check(!det.update(1072.0, view, 0.0f, 0.0f, true), "micro-ajuste 3 nao dispara");
    // Depois de passar a janela sem movimento, o acumulado zera.
    check(!det.update(1160.0, view, 0.0f, 0.0f, true), "acumulado expira com a janela");
    // Movimento humano sustentado: 0.4 + 3.0 graus dentro da janela > 2.5.
    view.yaw = 1.5f;
    check(!det.update(1176.0, view, 0.0f, 0.0f, true), "inicio do takeover ainda abaixo do limiar");
    view.yaw = 4.5f;
    check(det.update(1192.0, view, 0.0f, 0.0f, true), "takeover humano acumulado detectado");
    check(det.active(1192.0) && det.pauses() == 1, "pausa ativa e contada");
    check(!det.update(1208.0, view, 0.0f, 0.0f, true), "durante pausa nao dispara de novo");
    check(det.active(1491.0), "pausa ainda ativa em 299ms");
    check(!det.active(1492.0), "pausa expira em 300ms");
    check(!det.update(1492.0, view, 0.0f, 0.0f, true), "resync apos pausa nao dispara");
    // Movimento durante a reacao (assist_active=false) nao acumula nem dispara.
    view.yaw = 12.0f;
    check(!det.update(1508.0, view, 0.0f, 0.0f, false), "movimento na reacao (assist off) nao dispara");
    check(!det.update(1524.0, view, 0.0f, 0.0f, true), "re-sync apos assist off");
    view.yaw = 12.4f;
    check(!det.update(1540.0, view, 0.0f, 0.0f, true), "residuo anterior nao vaza para o novo engajamento");
}

// -------------------------------------------------------- bones / mixer ----

void test_bones_and_mixer() {
    check(kBoneChest == 23 && skel::kChest == 23, "kBoneChest corrigido para 23");
    check(kBoneSpine2 == 4 && skel::kSpine2 == 4, "kBoneSpine2 = 4");
    check(kBoneHead == 7 && kBoneNeck == 6, "head/neck");
    BoneWeights w = BoneMixer::weights_for(WeaponClass::AK, false, 0.0f);
    check(approx(w.head, 65.0f) && approx(w.neck, 15.0f) && approx(w.chest, 20.0f), "pesos AK");
    w = BoneMixer::weights_for(WeaponClass::M4, false, 0.0f);
    check(approx(w.head, 65.0f) && approx(w.neck, 15.0f) && approx(w.chest, 20.0f), "pesos M4");
    w = BoneMixer::weights_for(WeaponClass::AWP, false, 0.0f);
    check(approx(w.head, 80.0f) && approx(w.neck, 10.0f) && approx(w.chest, 10.0f), "pesos AWP");
    w = BoneMixer::weights_for(WeaponClass::SSG, false, 0.0f);
    check(approx(w.head, 80.0f) && approx(w.neck, 10.0f) && approx(w.chest, 10.0f), "pesos SSG");
    w = BoneMixer::weights_for(WeaponClass::Pistol, false, 0.0f);
    check(approx(w.head, 35.0f) && approx(w.neck, 20.0f) && approx(w.chest, 45.0f), "pesos Pistol");
    w = BoneMixer::weights_for(WeaponClass::Deagle, false, 0.0f);
    check(approx(w.head, 55.0f) && approx(w.neck, 15.0f) && approx(w.chest, 30.0f), "pesos Deagle");
    w = BoneMixer::weights_for(WeaponClass::Other, false, 0.0f);
    check(approx(w.head, 30.0f) && approx(w.neck, 25.0f) && approx(w.chest, 45.0f), "pesos Other/SMG");
    w = BoneMixer::weights_for(WeaponClass::AK, true, 40.0f);
    check(approx(w.head, 75.0f) && approx(w.neck, 15.0f) && approx(w.chest, 10.0f), "vies longe");
    w = BoneMixer::weights_for(WeaponClass::AK, true, 10.0f);
    check(approx(w.head, 32.5f) && approx(w.neck, 15.0f) && approx(w.chest, 52.5f), "vies perto");

    check(BoneMixer::pick(WeaponClass::AK, 0.0f, false, 0.0f, 0.5f, -1) == kBoneHead, "pick head");
    check(BoneMixer::pick(WeaponClass::AK, 0.0f, false, 0.70f, 0.5f, -1) == kBoneNeck, "pick neck");
    check(BoneMixer::pick(WeaponClass::AK, 0.0f, false, 0.90f, 0.5f, -1) == kBoneChest, "pick chest");
    // Trava de repeticao: se cair no mesmo osso do engajamento anterior, sorteia entre os outros.
    check(BoneMixer::pick(WeaponClass::AK, 0.0f, false, 0.0f, 0.0f, kBoneHead) == kBoneNeck,
          "pick evita repetir head");
    int chain[4]{};
    BoneMixer::fallback_chain(kBoneChest, chain);
    const bool has_spine = chain[0] == kBoneChest && (chain[1] == kBoneSpine2 || chain[2] == kBoneSpine2);
    check(has_spine, "fallback chest inclui spine2");
    BoneMixer::fallback_chain(kBoneHead, chain);
    check(chain[0] == kBoneHead && chain[1] == kBoneNeck && chain[2] == kBoneChest, "fallback head");
    check(BoneMixer::bone_slot(kBoneHead) == 0 && BoneMixer::bone_slot(kBoneNeck) == 1 &&
              BoneMixer::bone_slot(kBoneChest) == 2 && BoneMixer::bone_slot(kBoneSpine2) == -1,
          "bone_slot");

    check(weapon_def_is_firearm(7) && weapon_def_is_firearm(9) && weapon_def_is_firearm(40) &&
              weapon_def_is_firearm(1) && weapon_def_is_firearm(16),
          "firearm verdadeiro");
    check(!weapon_def_is_firearm(42) && !weapon_def_is_firearm(43) && !weapon_def_is_firearm(31) &&
              !weapon_def_is_firearm(0) && !weapon_def_is_firearm(500),
          "faca/granada/taser/c4 nao sao firearm");
    check(approx(zoom_sensitivity_factor(WeaponClass::AWP, 1), 2.25f) &&
              approx(zoom_sensitivity_factor(WeaponClass::AWP, 2), 9.0f) &&
              approx(zoom_sensitivity_factor(WeaponClass::SSG, 2), 6.0f) &&
              approx(zoom_sensitivity_factor(WeaponClass::AK, 2), 1.0f),
          "fator de zoom");
}

// ------------------------------------------------- target / lead / selector -

void test_target_selector(const std::filesystem::path& src) {
    Offsets off;
    std::string err;
    const auto build_dir = src / "offsets" / "builds" / "27459479";
    check(load_offsets(build_dir, 27459479, off, err), "carrega offsets: " + err);
    check(off.has_field("C_BaseEntity.m_vecAbsVelocity"), "offsets tem m_vecAbsVelocity");

    const uintptr_t kLocalPawn = 0x100000;
    const uintptr_t kEnemyPawn = 0x200000;
    const uintptr_t kEnemyScene = 0x300000;
    const uintptr_t kBones = 0x400000;

    FakeReader reader;
    // Esqueleto do inimigo: 29 ossos de 32 bytes (x,y,z no inicio).
    std::vector<uint8_t> bone_data(29 * 32, 0);
    auto set_bone = [&](int idx, Vec3 p) {
        std::memcpy(&bone_data[static_cast<size_t>(idx) * 32], &p, sizeof(Vec3));
    };
    set_bone(skel::kHead, {500, 0, 64});
    set_bone(skel::kNeck, {500, 0, 56});
    set_bone(skel::kChest, {500, 0, 45});
    set_bone(skel::kSpine2, {500, 0, 35});
    reader.put_bytes(kBones, bone_data.data(), bone_data.size());
    reader.put<uintptr_t>(kEnemyScene + off.field_offset("CSkeletonInstance.m_boneArray"), kBones);

    PawnEntity local;
    local.entity_index = 1;
    local.pawn = kLocalPawn;
    local.is_local = true;
    local.alive = true;
    local.health = 100;
    local.team = kTeamT;
    local.origin = {0, 0, 0};
    local.has_origin = true;
    local.eye = {0, 0, 64};
    local.has_eye = true;

    PawnEntity enemy;
    enemy.entity_index = 2;
    enemy.pawn = kEnemyPawn;
    enemy.scene = kEnemyScene;
    enemy.alive = true;
    enemy.health = 100;
    enemy.team = kTeamCT;
    enemy.origin = {500, 0, 0};
    enemy.has_origin = true;
    enemy.eye = {500, 0, 64};
    enemy.has_eye = true;
    enemy.name = "bot";
    enemy.spotted_by_local = false;

    EntitySnapshot snap;
    snap.local_controller = 0x500000;
    snap.local_pawn = kLocalPawn;
    snap.local_controller_index = 1;
    snap.players = {local, enemy};

    EntityReader entities(reader, off, 0x600000);
    TargetSelector selector(1234);
    const QAngle look = angles_to_point(local.eye, Vec3{500, 0, 64});
    const std::array<float, 16> matrix{};
    TargetConfig cfg;
    cfg.fov_deg = 10.0f;
    cfg.bone = kBoneHead;
    cfg.bone_mix_enabled = false;
    cfg.visible_only = true;
    cfg.visibility_grace_ms = 100.0f;

    // Nao visto pelo jogador local: negado.
    TargetView v = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1000);
    check(!v.valid && v.unseen_skipped == 1, "anti-parede nega alvo nao visto");

    // Visto: valido, cabeca real.
    snap.players[1].spotted_by_local = true;
    v = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1000);
    check(v.valid && v.target.entity_index == 2 && v.target.bone == kBoneHead && v.target.used_bone,
          "alvo visto selecionado na cabeca");
    check(approx(v.target.aim_point.z, 64.0f, 0.5f), "aim point na cabeca (64)");

    // Sai de vista dentro da janela de graca: mantem travado.
    snap.players[1].spotted_by_local = false;
    v = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1050);
    check(v.valid && v.grace && !v.target.visible, "graca mantem alvo travado");
    // Passou a graca: cai e sinaliza dropped_unseen.
    v = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1150);
    check(!v.valid && v.dropped_unseen, "queda apos graca");
    check(!selector.has_lock(), "lock limpo apos queda");

    // Volta a ser visto: re-engaja.
    snap.players[1].spotted_by_local = true;
    v = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1200);
    check(v.valid && v.target.entity_index == 2, "re-engaja quando volta a vista");

    // Osso peito usa kBoneChest=23 (nao spine2=4).
    cfg.bone = kBoneChest;
    selector.reset();
    v = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1300);
    check(v.valid && v.target.bone == kBoneChest && approx(v.target.aim_point.z, 45.0f, 0.5f),
          "peito = osso 23 (z=45)");
    cfg.bone = kBoneHead;

    // Distancia maxima.
    selector.reset();
    cfg.max_distance_m = 5.0f;
    v = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1400);
    check(!v.valid && v.far_skipped == 1, "max_distance_m filtra");
    cfg.max_distance_m = 0.0f;

    // Mix de ossos: escolhe no inicio e mantem o mesmo osso no engajamento.
    selector.reset();
    cfg.bone_mix_enabled = true;
    v = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1500);
    check(v.valid, "mix seleciona alvo");
    const int picked = v.target.bone;
    check(picked == kBoneHead || picked == kBoneNeck || picked == kBoneChest, "mix sorteia osso valido");
    TargetView v2 = selector.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1516);
    check(v2.valid && v2.target.bone == picked, "osso fixo durante o engajamento");
    TargetSelector selector2(99);
    bool saw_other = false;
    for (double t = 1000.0; t < 4000.0 && !saw_other; t += 16.0) {
        selector2.reset();
        TargetView x = selector2.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, t);
        if (x.valid && x.target.bone != picked) saw_other = true;
    }
    check(saw_other, "mix varia ossos entre engajamentos");

    // Rebuild pos-bone-mix revalida FOV/distancia: com FOV minimo (0.5deg) e
    // hysteresis=1, qualquer osso sorteado fora da cabeca falha a validacao e
    // o seletor mantem o alvo/osso original sem mentir o osso pedido.
    cfg.fov_deg = 0.5f;
    cfg.hysteresis = 1.0f;
    for (uint64_t s = 1; s <= 24; ++s) {
        TargetSelector strict(s);
        TargetView sv = strict.select(snap, entities, look, matrix, 1920, 1080, cfg, WeaponClass::AK, 1600.0);
        check(sv.valid && sv.target.bone == kBoneHead && sv.target.requested_bone == kBoneHead &&
                  sv.target.used_bone && approx(sv.target.aim_point.z, 64.0f, 0.5f),
              "rebuild pos-mix invalido mantem cabeca original");
    }
    // Com hysteresis maior, o extended_fov aceita ossos proximos (pescoco) mas
    // ainda rejeita o peito (2.17deg > 0.5*1.5=0.75deg) quando o alvo veio de locked.
    cfg.fov_deg = 10.0f;
    cfg.hysteresis = 1.35f;

    // Lead real por velocidade: 100 u/s * 20ms = 2 unidades.
    TargetLead lead;
    const Vec3 aim{0, 0, 0};
    Vec3 p = lead.predict_point(2, aim, Vec3{100, 0, 0}, true, 2000, 20.0f);
    check(approx(p.x, 2.0f, 1e-3f), "lead 100u/s * 20ms = 2u");
    TargetLead lead_off;
    p = lead_off.predict_point(2, aim, Vec3{100, 0, 0}, true, 2000, 0.0f);
    check(approx(p.x, 0.0f, 1e-4f), "lead 0 nao desloca");
    TargetLead lead_still;
    p = lead_still.predict_point(2, aim, Vec3{500, 0, 0}, false, 2000, 20.0f);
    check(approx(p.x, 0.0f, 1e-4f), "sem velocidade nao desloca");
    TargetLead lead_clamp;
    p = lead_clamp.predict_point(2, aim, Vec3{5000, 0, 0}, true, 2000, 100.0f);
    check(approx(p.x, 120.0f, 1e-2f), "lead clampa velocidade em 1200u/s");
}

// ---------------------------------------------------------------- world ----

void test_world(const std::filesystem::path& src) {
    Offsets off;
    std::string err;
    const auto build_dir = src / "offsets" / "builds" / "27459479";
    check(load_offsets(build_dir, 27459479, off, err), "world carrega offsets: " + err);
    check(off.has_field("GlobalVars.curtime") && off.has_field("CEntityIdentity.m_designerName"),
          "offsets tem campos WORLD");
    auto fo = [&](const char* n) { return off.field_offset(n); };
    auto go = [&](const char* n) { return off.global_offset(n); };

    // Classificacao por designer name (strings reais do CS2 + variacoes).
    check(std::string(grenade_kind_name(GrenadeKind::HE)) == "HE" &&
              std::string(grenade_kind_name(GrenadeKind::Molotov)) == "Molotov" &&
              std::string(grenade_kind_name(GrenadeKind::Unknown)) == "?",
          "grenade_kind_name");
    check(grenade_kind_from_name("weapon_hegrenade") == GrenadeKind::HE, "kind weapon_hegrenade");
    check(grenade_kind_from_name("hegrenade_projectile") == GrenadeKind::HE, "kind hegrenade_projectile");
    check(grenade_kind_from_name("flashbang_projectile") == GrenadeKind::Flashbang, "kind flashbang_projectile");
    check(grenade_kind_from_name("weapon_flashbang") == GrenadeKind::Flashbang, "kind weapon_flashbang");
    check(grenade_kind_from_name("smokegrenade_projectile") == GrenadeKind::Smoke, "kind smokegrenade_projectile");
    check(grenade_kind_from_name("weapon_molotov") == GrenadeKind::Molotov, "kind weapon_molotov");
    check(grenade_kind_from_name("weapon_incgrenade") == GrenadeKind::Molotov, "kind weapon_incgrenade");
    check(grenade_kind_from_name("decoy_projectile") == GrenadeKind::Decoy, "kind decoy_projectile");
    check(grenade_kind_from_name("func_bomb_target") == GrenadeKind::Unknown, "kind entidade de mapa");
    check(is_grenade_item_name("weapon_hegrenade") && !is_grenade_item_name("hegrenade_projectile") &&
              !is_grenade_item_name("weapon_ak47"),
          "is_grenade_item_name");
    check(is_grenade_projectile_name("hegrenade_projectile") && !is_grenade_projectile_name("weapon_hegrenade") &&
              !is_grenade_projectile_name("func_bomb_target"),
          "is_grenade_projectile_name");
    check(is_ground_weapon_designer_name("weapon_ak47") && is_ground_weapon_designer_name("weapon_knife") &&
              !is_ground_weapon_designer_name("weapon_c4") &&
              !is_ground_weapon_designer_name("weapon_smokegrenade") &&
              !is_ground_weapon_designer_name("func_bomb_target") &&
              !is_ground_weapon_designer_name("hegrenade_projectile"),
          "is_ground_weapon_designer_name");
    check(weapon_label_from_designer_name("weapon_ak47") == "AK-47" &&
              weapon_label_from_designer_name("weapon_awp") == "AWP" &&
              weapon_label_from_designer_name("weapon_unknown_xyz") == "weapon_unknown_xyz",
          "weapon_label_from_designer_name");

    const uint32_t scene_off = fo("C_BaseEntity.m_pGameSceneNode");
    const uint32_t origin_off = fo("CGameSceneNode.m_vecAbsOrigin");
    const uint32_t dormant_off = fo("CGameSceneNode.m_bDormant");
    const uint32_t owner_off = fo("C_BaseEntity.m_hOwnerEntity");
    const uint32_t name_off = fo("CEntityIdentity.m_designerName");
    const uint32_t velocity_off = fo("C_BaseEntity.m_vecAbsVelocity");
    const uint32_t armor_off = fo("C_CSPlayerPawn.m_ArmorValue");
    check(scene_off != Offsets::kMissing && origin_off != Offsets::kMissing && dormant_off != Offsets::kMissing &&
              owner_off != Offsets::kMissing && name_off != Offsets::kMissing && velocity_off != Offsets::kMissing &&
              armor_off != Offsets::kMissing,
          "campos WORLD presentes");

    const uintptr_t client = 0x600000;
    const uintptr_t sys = 0x700000;
    const uintptr_t chunk0 = 0x1000000;
    const uintptr_t chunk1 = 0x1100000;
    const uintptr_t gv = 0x5000000;
    const uintptr_t gr = 0x5100000;
    const uintptr_t c4_ent = 0x5200000;
    const uintptr_t c4_scene = 0x5300000;
    const uint32_t g_entity_list = go("dwEntityList");
    const uint32_t g_global_vars = go("dwGlobalVars");
    const uint32_t g_game_rules = go("dwGameRules");
    const uint32_t g_planted_c4 = go("dwPlantedC4");
    check(g_entity_list != Offsets::kMissing && g_global_vars != Offsets::kMissing &&
              g_game_rules != Offsets::kMissing && g_planted_c4 != Offsets::kMissing,
          "globais WORLD presentes");

    FakeReader reader;
    reader.put<uintptr_t>(client + g_entity_list, sys);
    std::vector<uint8_t> chunk0_buf(static_cast<size_t>(EntityReader::kSlotsPerChunk) * EntityReader::kIdentityStride, 0);
    std::vector<uint8_t> chunk1_buf(static_cast<size_t>(EntityReader::kSlotsPerChunk) * EntityReader::kIdentityStride, 0);
    auto set_identity = [&](std::vector<uint8_t>& buf, uint32_t slot, uintptr_t entity, uintptr_t name_ptr) {
        auto* base = buf.data() + static_cast<size_t>(slot) * EntityReader::kIdentityStride;
        std::memcpy(base, &entity, sizeof(entity));
        const uint64_t np = name_ptr;
        std::memcpy(base + name_off, &np, sizeof(np));
    };
    auto put_name = [&](uintptr_t addr, const char* s) {
        char buf[64] = {};
        const size_t n = std::strlen(s);
        std::memcpy(buf, s, n < sizeof(buf) - 1 ? n : sizeof(buf) - 1);
        reader.put_bytes(addr, buf, sizeof(buf));
    };
    const uint32_t handle_owner = (1u << 15) | 100u;  // indice 100 (Jogador "Fulano")
    auto put_scene = [&](uintptr_t ent, uintptr_t scene, Vec3 origin, bool dormant) {
        reader.put<uintptr_t>(ent + scene_off, scene);
        reader.put<Vec3>(scene + origin_off, origin);
        reader.put<uint8_t>(scene + dormant_off, dormant ? uint8_t{1} : uint8_t{0});
    };

    // 0x2000000..: projeteis/granadas/armas (slots 10..15 do chunk0) + deagle no chunk1 (idx 517).
    // slot 10: projetil HE
    const uintptr_t he_ent = 0x2000000;
    set_identity(chunk0_buf, 10, he_ent, 0x4000000);
    put_name(0x4000000, "hegrenade_projectile");
    put_scene(he_ent, 0x3000000, {10, 0, 5}, false);
    reader.put<uint8_t>(he_ent + fo("C_BaseGrenade.m_bIsLive"), 1);
    reader.put<float>(he_ent + fo("C_BaseGrenade.m_flDetonateTime"), 1005.0f);
    reader.put<uint32_t>(he_ent + fo("C_BaseGrenade.m_hThrower"), handle_owner);
    reader.put<float>(he_ent + fo("C_BaseCSGrenadeProjectile.m_flSpawnTime"), 999.5f);
    reader.put<int32_t>(he_ent + fo("C_BaseCSGrenadeProjectile.m_nBounces"), 2);
    reader.put<Vec3>(he_ent + velocity_off, Vec3{100, 0, -20});

    // slot 11: flashbang item no chao (owner invalido)
    const uintptr_t flash_ent = 0x2020000;
    set_identity(chunk0_buf, 11, flash_ent, 0x4000100);
    put_name(0x4000100, "weapon_flashbang");
    put_scene(flash_ent, 0x3010000, {-20, 15, 0}, false);
    reader.put<uint32_t>(flash_ent + owner_off, EntityHandle::kInvalid);

    // slot 12: AK-47 no chao (owner invalido) com def_index 7
    const uintptr_t ak_ent = 0x2040000;
    set_identity(chunk0_buf, 12, ak_ent, 0x4000200);
    put_name(0x4000200, "weapon_ak47");
    put_scene(ak_ent, 0x3020000, {50, -30, 0}, false);
    reader.put<uint32_t>(ak_ent + owner_off, EntityHandle::kInvalid);
    reader.put<uint16_t>(ak_ent + fo("C_EconEntity.m_AttributeManager") + fo("C_AttributeContainer.m_Item") +
                             fo("C_EconItemView.m_iItemDefinitionIndex"),
                         7);

    // slot 13: M4A1-S carregado (owner valido) -> nao e arma no chao
    const uintptr_t carried_ent = 0x2060000;
    set_identity(chunk0_buf, 13, carried_ent, 0x4000300);
    put_name(0x4000300, "weapon_m4a1_silencer");
    put_scene(carried_ent, 0x3030000, {0, 0, 0}, false);
    reader.put<uint32_t>(carried_ent + owner_off, handle_owner);

    // slot 14: AWP no chao, dormant
    const uintptr_t awp_ent = 0x2080000;
    set_identity(chunk0_buf, 14, awp_ent, 0x4000400);
    put_name(0x4000400, "weapon_awp");
    put_scene(awp_ent, 0x3040000, {70, 10, 0}, true);
    reader.put<uint32_t>(awp_ent + owner_off, EntityHandle::kInvalid);

    // slot 15: entidade de mapa nao entra no WORLD
    const uintptr_t map_ent = 0x20A0000;
    set_identity(chunk0_buf, 15, map_ent, 0x4000500);
    put_name(0x4000500, "func_bomb_target");
    put_scene(map_ent, 0x3050000, {0, 0, 0}, false);

    // chunk1 slot 5 (indice 517): Deagle no chao
    const uintptr_t deagle_ent = 0x20C0000;
    set_identity(chunk1_buf, 5, deagle_ent, 0x4000600);
    put_name(0x4000600, "weapon_deagle");
    put_scene(deagle_ent, 0x3060000, {90, 0, 0}, false);
    reader.put<uint32_t>(deagle_ent + owner_off, EntityHandle::kInvalid);

    reader.put_bytes(chunk0, chunk0_buf.data(), chunk0_buf.size());
    reader.put_bytes(chunk1, chunk1_buf.data(), chunk1_buf.size());
    reader.put<uintptr_t>(sys + EntityReader::kChunkArrayOffset, chunk0);
    reader.put<uintptr_t>(sys + EntityReader::kChunkArrayOffset + sizeof(uintptr_t), chunk1);

    // curtime = 1000.0 em dwGlobalVars+0x30
    reader.put<uintptr_t>(client + g_global_vars, gv);
    reader.put<float>(gv + fo("GlobalVars.curtime"), 1000.0f);

    // C_CSGameRules no ponteiro de dwGameRules
    reader.put<uintptr_t>(client + g_game_rules, gr);
    reader.put<uint8_t>(gr + fo("C_CSGameRules.m_bFreezePeriod"), 1);
    reader.put<int32_t>(gr + fo("C_CSGameRules.m_iRoundTime"), 115);
    reader.put<int32_t>(gr + fo("C_CSGameRules.m_gamePhase"), 2);
    reader.put<uint8_t>(gr + fo("C_CSGameRules.m_bMapHasBombTarget"), 1);
    reader.put<uint8_t>(gr + fo("C_CSGameRules.m_bBombPlanted"), 1);
    reader.put<uint8_t>(gr + fo("C_CSGameRules.m_bBombDropped"), 1);
    reader.put<int32_t>(gr + fo("C_CSGameRules.m_iRoundWinStatus"), 4);

    // C_PlantedC4 em dwPlantedC4
    reader.put<uintptr_t>(client + g_planted_c4, c4_ent);
    reader.put<uint8_t>(c4_ent + fo("C_PlantedC4.m_bBombTicking"), 1);
    reader.put<int32_t>(c4_ent + fo("C_PlantedC4.m_nBombSite"), 0);
    reader.put<float>(c4_ent + fo("C_PlantedC4.m_flC4Blow"), 1100.0f);
    reader.put<float>(c4_ent + fo("C_PlantedC4.m_flTimerLength"), 40.0f);
    reader.put<uint8_t>(c4_ent + fo("C_PlantedC4.m_bBeingDefused"), 1);
    reader.put<float>(c4_ent + fo("C_PlantedC4.m_flDefuseLength"), 10.0f);
    reader.put<float>(c4_ent + fo("C_PlantedC4.m_flDefuseCountDown"), 1105.0f);
    reader.put<uint8_t>(c4_ent + fo("C_PlantedC4.m_bBombDefused"), 0);
    reader.put<uint8_t>(c4_ent + fo("C_PlantedC4.m_bCannotBeDefused"), 0);
    reader.put<uint8_t>(c4_ent + fo("C_PlantedC4.m_bHasExploded"), 0);
    reader.put<uint8_t>(c4_ent + fo("C_PlantedC4.m_bC4Activated"), 1);
    reader.put<uint8_t>(c4_ent + fo("C_PlantedC4.m_bTenSecWarning"), 0);
    reader.put<uint32_t>(c4_ent + fo("C_PlantedC4.m_hBombDefuser"), handle_owner);
    reader.put<uintptr_t>(c4_ent + scene_off, c4_scene);
    reader.put<Vec3>(c4_scene + origin_off, Vec3{128, -64, 16});

    EntityReader entities(reader, off, client);
    check(entities.world_offsets_ok(&err), "world_offsets_ok: " + err);
    check(entities.offsets_ok(&err), "offsets_ok legado continua valido: " + err);

    const auto ct = entities.read_curtime();
    check(ct && approx(*ct, 1000.0f), "curtime dwGlobalVars+0x30");
    const auto rules = entities.read_game_rules();
    check(rules && rules->valid && rules->freeze_period && rules->round_time == 115 && rules->game_phase == 2 &&
              rules->map_has_bomb_target && rules->bomb_planted && rules->bomb_dropped && rules->round_win_status == 4,
          "read_game_rules");
    const auto c4 = entities.read_c4();
    check(c4 && c4->present && c4->ticking && c4->being_defused && !c4->defused && !c4->exploded &&
              !c4->cannot_be_defused && c4->c4_activated && !c4->ten_sec_warning && c4->site == 0 &&
              std::string(c4->site_label()) == "A" && std::string(c4->state_name()) == "defusing" &&
              c4->detonating(),
          "read_c4 flags/site/estado");
    check(c4 && c4->has_blow_time && approx(c4->blow_time, 1100.0f) && approx(c4->time_left(1000.0f), 100.0f) &&
              c4->has_timer_length && approx(c4->timer_length, 40.0f) && c4->has_defuse_length &&
              approx(c4->defuse_length, 10.0f) && c4->has_defuse_countdown &&
              approx(c4->defuse_left(1000.0f), 105.0f),
          "read_c4 timers");
    check(c4 && c4->has_origin && approx(c4->origin.x, 128.0f) && approx(c4->origin.y, -64.0f) &&
              approx(c4->origin.z, 16.0f) && c4->defuser_entity_index == 100,
          "read_c4 origem/defuser");

    EntitySnapshot players;
    PawnEntity defuser;
    defuser.entity_index = 100;
    defuser.name = "Fulano";
    players.players.push_back(defuser);

    WorldSnapshot ws;
    check(entities.scan_world(ws, &players), "scan_world ok");
    check(ws.have_curtime && approx(ws.curtime, 1000.0f), "scan_world curtime");
    check(ws.rules.valid && ws.rules.round_time == 115 && ws.rules.bomb_planted, "scan_world rules");
    check(ws.c4.present && ws.c4.being_defused && approx(ws.c4.time_left(ws.curtime), 100.0f) &&
              approx(ws.c4.defuse_left(ws.curtime), 105.0f) && ws.c4.defuser_name == "Fulano",
          "scan_world C4");
    check(ws.entities_scanned == 7, "scan_world entities_scanned=7");
    check(ws.grenades.size() == 2, "scan_world granadas=2");
    if (ws.grenades.size() == 2) {
        const auto& g0 = ws.grenades[0];
        check(g0.entity_index == 10 && g0.projectile && g0.kind == GrenadeKind::HE && g0.live && g0.has_live &&
                  g0.has_detonate_time && approx(g0.detonate_time, 1005.0f) &&
                  approx(g0.detonate_left(1000.0f), 5.0f) && g0.thrower_entity_index == 100 &&
                  g0.thrower_name == "Fulano" && g0.has_spawn_time && approx(g0.spawn_time, 999.5f) &&
                  g0.has_bounces && g0.bounces == 2 && g0.has_origin && approx(g0.origin.x, 10.0f) &&
                  g0.has_velocity && approx(g0.velocity.x, 100.0f),
              "granada projetil HE campos");
        const auto& g1 = ws.grenades[1];
        check(g1.entity_index == 11 && !g1.projectile && g1.kind == GrenadeKind::Flashbang &&
                  g1.designer_name == "weapon_flashbang" && g1.has_origin && approx(g1.origin.x, -20.0f),
              "granada item flash no chao");
    }
    check(ws.ground_weapons.size() == 3, "scan_world armas no chao=3");
    if (ws.ground_weapons.size() == 3) {
        const auto& w0 = ws.ground_weapons[0];
        check(w0.entity_index == 12 && w0.designer_name == "weapon_ak47" && w0.label == "AK-47" &&
                  w0.def_index == 7 && w0.has_origin && approx(w0.origin.y, -30.0f) && !w0.dormant &&
                  w0.has_dormant && w0.owner_handle == EntityHandle::kInvalid,
              "arma AK no chao + def_index");
        const auto& w1 = ws.ground_weapons[1];
        check(w1.entity_index == 14 && w1.designer_name == "weapon_awp" && w1.label == "AWP" && w1.dormant &&
                  w1.has_dormant,
              "arma AWP dormant");
        const auto& w2 = ws.ground_weapons[2];
        check(w2.entity_index == 517 && w2.designer_name == "weapon_deagle" && w2.label == "Deagle",
              "arma deagle chunk1");
    }

    const nlohmann::json j = world_to_json(ws);
    check(j["have_curtime"].get<bool>() && approx(j["curtime"].get<float>(), 1000.0f), "json curtime");
    check(j["c4"]["site_label"] == "A" && j["c4"]["state"] == "defusing" && j["c4"]["ticking"].get<bool>() &&
              approx(j["c4"]["time_left"].get<float>(), 100.0f) &&
              approx(j["c4"]["defuse_left"].get<float>(), 105.0f) && j["c4"]["defuser_name"] == "Fulano",
          "json c4");
    check(j["counts"]["grenades"] == 2 && j["counts"]["ground_weapons"] == 3, "json counts");
    check(j["grenades"][0]["kind"] == "HE" && approx(j["grenades"][0]["detonate_left"].get<float>(), 5.0f),
          "json granada");
    check(j["ground_weapons"][0]["label"] == "AK-47" && j["ground_weapons"][0]["def_index"] == 7,
          "json arma");
    check(j["rules"]["round_time"] == 115 && j["rules"]["bomb_planted"].get<bool>(), "json rules");

    // JSON com timers mas sem curtime: campos derivados viram null.
    WorldSnapshot nocur;
    nocur.c4.present = true;
    nocur.c4.ticking = true;
    nocur.c4.has_blow_time = true;
    nocur.c4.blow_time = 1050.0f;
    const nlohmann::json jn = world_to_json(nocur);
    check(jn["curtime"].is_null() && jn["c4"]["time_left"].is_null() && jn["c4"]["blow_time"].is_number(),
          "json sem curtime usa null");

    // Armor/dormant em read_pawn.
    const uintptr_t pawn = 0x2400000;
    const uintptr_t pawn_scene = 0x3400000;
    reader.put<uint8_t>(pawn + fo("C_BaseEntity.m_iTeamNum"), kTeamT);
    reader.put<int32_t>(pawn + fo("C_BaseEntity.m_iHealth"), 83);
    reader.put<uint8_t>(pawn + fo("C_BaseEntity.m_lifeState"), 0);
    reader.put<uintptr_t>(pawn + scene_off, pawn_scene);
    reader.put<uint8_t>(pawn_scene + dormant_off, 1);
    reader.put<int32_t>(pawn + armor_off, 87);
    const auto pe = entities.read_pawn(pawn, 0, 55, 0, 0);
    check(pe && pe->health == 83 && pe->alive && pe->has_armor && pe->armor == 87 && pe->has_dormant &&
              pe->dormant,
          "read_pawn armor/dormant");
    reader.put<int32_t>(pawn + armor_off, 250);
    const auto pe2 = entities.read_pawn(pawn, 0, 55, 0, 0);
    check(pe2 && !pe2->has_armor, "read_pawn armor fora do range nao confia");

    // Degradacao: dwPlantedC4/dwGlobalVars nulos nao derrubam o scan.
    reader.put<uintptr_t>(client + g_planted_c4, uintptr_t{0});
    check(!entities.read_c4().has_value(), "dwPlantedC4 nulo -> sem C4");
    reader.put<uintptr_t>(client + g_global_vars, uintptr_t{0});
    check(!entities.read_curtime().has_value(), "dwGlobalVars nulo -> sem curtime");
    WorldSnapshot ws2;
    check(entities.scan_world(ws2, nullptr), "scan_world sem C4/curtime");
    check(!ws2.c4.present && !ws2.have_curtime && ws2.grenades.size() == 2 &&
              ws2.ground_weapons.size() == 3 && ws2.c4.defuser_name.empty(),
          "scan_world degrada sem C4/curtime");
    const nlohmann::json j2 = world_to_json(ws2);
    check(j2["c4"].is_null() && j2["curtime"].is_null(), "json c4/curtime null");

    // Offsets WORLD ausentes: offsets_ok legado segue valido, world_offsets_ok/scan_world nao.
    Offsets legacy = off;
    legacy.globals.erase("dwPlantedC4");
    legacy.fields.erase("CEntityIdentity.m_designerName");
    EntityReader legacy_reader(reader, legacy, client);
    std::string werr;
    check(legacy_reader.offsets_ok(&err), "offsets_ok legado sobrevive sem campos WORLD");
    check(!legacy_reader.world_offsets_ok(&werr) && werr.find("dwPlantedC4") != std::string::npos,
          "world_offsets_ok reporta global ausente");
    WorldSnapshot ws3;
    check(!legacy_reader.scan_world(ws3, nullptr), "scan_world falha sem offsets WORLD");
    Offsets legacy2 = off;
    legacy2.fields.erase("CEntityIdentity.m_designerName");
    EntityReader legacy_reader2(reader, legacy2, client);
    check(!legacy_reader2.world_offsets_ok(&werr) && werr.find("m_designerName") != std::string::npos,
          "world_offsets_ok reporta campo ausente");
    WorldSnapshot ws4;
    check(!legacy_reader2.scan_world(ws4, nullptr), "scan_world falha sem designerName");
}

// ----------------------------------------------------------- scope / rcs ----

void test_scope_and_rcs() {
    ScopeSettings sc;
    sc.mode = ScopeMode::Auto;
    sc.zoom = 1;
    sc.toggle_cooldown_ms = 300.0f;
    sc.hold_ms = 50.0f;
    sc.release_ms = 250.0f;
    sc.respect_manual = true;
    sc.manual_override_ms = 1500.0f;

    WeaponState ws;
    ws.valid = true;
    ws.def_index = 9;
    ws.is_scoped = false;
    ws.zoom_level = 0;

    FakeMouse mouse;
    ScopeController scope;

    // Sem assistencia armada (tecla fechada): nao clica.
    ScopeStep s = scope.tick(1000, WeaponClass::AWP, ws, true, sc, mouse, true, false);
    check(s.armed && !s.clicked && mouse.clicks == 0, "scope sem gate nao clica");

    // Armado: clica para abrir luneta zoom 1.
    s = scope.tick(1016, WeaponClass::AWP, ws, true, sc, mouse, true, true);
    check(s.clicked && s.desired_zoom == 1 && mouse.right, "scope clica para zoom 1");
    // Hold de 50ms: solta o botao direito.
    s = scope.tick(1070, WeaponClass::AWP, ws, true, sc, mouse, true, true);
    check(s.released && !mouse.right, "scope solta botao apos hold");
    // Jogo aplica zoom 1 no release: pendente confirmado.
    ws.is_scoped = true;
    ws.zoom_level = 1;
    s = scope.tick(1320, WeaponClass::AWP, ws, true, sc, mouse, true, true);
    check(s.allowed && !s.clicked, "scope confirmado zoom 1 allowed");

    // Usuario muda zoom manualmente (1 -> 0): respeita por manual_override_ms.
    ws.is_scoped = false;
    ws.zoom_level = 0;
    s = scope.tick(1400, WeaponClass::AWP, ws, true, sc, mouse, true, true);
    check(s.manual_override_started && s.manual_override && s.allowed, "override manual detectado");
    check(!s.clicked && s.desired_zoom == 0, "nao briga com zoom manual");
    s = scope.tick(1800, WeaponClass::AWP, ws, true, sc, mouse, true, true);
    check(s.manual_override && !s.clicked, "segura override manual");

    // Depois do manual_override_ms volta a autoscope quando ha alvo armado.
    s = scope.tick(2950, WeaponClass::AWP, ws, true, sc, mouse, true, true);
    check(s.clicked && s.desired_zoom == 1, "retoma autoscope apos override manual");

    // Modo Scope nunca clica e so libera com luneta aberta.
    sc.mode = ScopeMode::Scope;
    scope.reset();
    FakeMouse mouse2;
    ws.is_scoped = false;
    ws.zoom_level = 0;
    s = scope.tick(3000, WeaponClass::AWP, ws, true, sc, mouse2, true, true);
    check(!s.clicked && mouse2.clicks == 0 && !s.allowed, "modo scope nao clica e nao libera fechado");
    ws.is_scoped = true;
    ws.zoom_level = 1;
    s = scope.tick(3016, WeaponClass::AWP, ws, true, sc, mouse2, true, true);
    check(!s.clicked && s.allowed, "modo scope libera com luneta aberta");

    // RCS: ancoragem, compensacao de delta de punch e cauda.
    RcsSettings rc;
    rc.enabled = true;
    rc.strength = 1.0f;
    rc.max_step_deg = 15.0f;
    rc.tail_ms = 400.0f;
    RcsController rcs;
    const std::optional<QAngle> p0 = QAngle{0.0f, 0.0f, 0.0f};
    RcsStep r = rcs.update(1000, WeaponClass::AK, 0, p0, true, rc);
    check(!r.active && !r.compensating, "rcs ancora punch inicial sem compensar");
    const std::optional<QAngle> p1 = QAngle{1.0f, 0.0f, 0.0f};
    r = rcs.update(1016, WeaponClass::AK, 1, p1, true, rc);
    check(r.active && r.compensating && approx(r.dpitch, -1.0f, 1e-4f) && approx(r.dyaw, 0.0f, 1e-4f),
          "rcs compensa delta de punch");
    // Sem tiro novo apos tail_ms: encerra.
    r = rcs.update(1500, WeaponClass::AK, 0, p1, true, rc);
    check(!r.active && r.just_ended, "rcs encerra apos tail");
}

// ----------------------------------------------------------------- stats ---

void test_stats() {
    auto mk = [](bool settled, bool miss, bool aborted) {
        EngagementRecord r;
        r.entity_index = 2;
        r.weapon_class = static_cast<int>(WeaponClass::AK);
        r.bone = kBoneHead;
        r.settled = settled;
        r.miss = miss;
        r.aborted = aborted;
        r.reaction_ms = 180.0f;
        r.acquire_ms = 200.0f;
        r.final_error_deg = 0.05f;
        r.path_deg = 1.0f;
        r.overshoot_deg = 0.1f;
        r.move_ms = 50.0f;
        return r;
    };
    SessionReport rep;
    rep.mode = "live";
    rep.duration_s = 2.5;
    rep.engagements = {mk(true, false, false), mk(true, true, false), mk(false, true, true)};
    const nlohmann::json j = session_to_json(rep);
    const auto& t = j.at("totals");
    check(t.at("engagements").get<int>() == 3, "stats: engagements total");
    check(t.at("settled").get<int>() == 2, "stats: settled total");
    check(t.at("misses").get<int>() == 2, "stats: misses conta todos os engajamentos");
    check(t.at("misses_settled").get<int>() == 1, "stats: misses_settled conta so travados");
    check(std::fabs(t.at("miss_rate").get<double>() - 0.5) < 1e-9, "stats: miss_rate = misses_settled/settled");
    check(std::fabs(t.at("on_target_rate").get<double>() - 0.5) < 1e-9, "stats: on_target_rate");
    check(t.at("engagements_truncated").get<int>() == 0, "stats: sem truncamento");

    // Cap de registros detalhados no JSON; totais contam tudo.
    SessionReport big;
    big.mode = "live";
    big.engagements.assign(1005, mk(true, false, false));
    const nlohmann::json jb = session_to_json(big);
    check(jb.at("engagements").size() == 1000, "stats: cap de 1000 registros no JSON");
    check(jb.at("totals").at("engagements").get<int>() == 1005, "stats: total inclui todos");
    check(jb.at("totals").at("engagements_truncated").get<int>() == 5, "stats: engagements_truncated=5");
    const std::string line = format_stats_line(big);
    check(line.find("engajamentos=1005") != std::string::npos, "stats: format_stats_line usa total completo");

    // JSON antigo/parcial: print_stats_json nao lanca excecao.
    bool threw = false;
    try {
        print_stats_json(nlohmann::json::object());
        print_stats_json(nlohmann::json{{"schema", 1}, {"mode", "live"}});
        print_stats_json(nlohmann::json{{"counters", nlohmann::json::object()}, {"totals", nlohmann::json::object()}});
        print_stats_json(nlohmann::json{{"counters", nlohmann::json{{"ticks", 5}}},
                                        {"totals", nlohmann::json{{"engagements", 0}}},
                                        {"engagements", nlohmann::json::array()}});
    } catch (...) {
        threw = true;
    }
    check(!threw, "stats: print_stats_json tolerante a JSON parcial/antigo");

    // write_session_stats grava last-session.json valido.
    const auto tmp = std::filesystem::temp_directory_path() / "onz-core-tests" / "stats";
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    std::string werr;
    const auto p = write_session_stats(tmp, rep, werr);
    check(!p.empty() && werr.empty() && std::filesystem::is_regular_file(p),
          "stats: write_session_stats grava last-session: " + werr);
    nlohmann::json loaded;
    std::string lerr;
    check(load_json_file(p, loaded, lerr) && loaded.contains("totals"), "stats: last-session.json recarrega: " + lerr);
}

// ------------------------------------------------------------------- ipc ---

void test_ipc() {
    const std::string pipe_name =
        "\\\\.\\pipe\\onz-core-test-" + std::to_string(static_cast<unsigned long>(GetCurrentProcessId()));
    const std::wstring wname = normalize_pipe_name(pipe_name);
    check(normalize_pipe_name("onz-core") == L"\\\\.\\pipe\\onz-core", "normalize_pipe_name prefixo");
    check(normalize_pipe_name("\\\\.\\pipe\\onz-core") == L"\\\\.\\pipe\\onz-core", "normalize_pipe_name preserva");

    CoreIpcServer server;
    std::atomic<int> handled{0};
    std::string serr;
    const bool started = server.start(wname,
                                      [&](const nlohmann::json& req) -> nlohmann::json {
                                          ++handled;
                                          const std::string cmd = req.value("cmd", std::string());
                                          if (cmd == "ping") {
                                              return {{"ok", true},
                                                      {"pong", true},
                                                      {"echo", req.value("msg", std::string())}};
                                          }
                                          if (cmd == "fail") return {{"ok", false}, {"error", "teste"}};
                                          return {{"ok", false}, {"error", "desconhecido"}};
                                      },
                                      &serr);
    check(started, "ipc server start: " + serr);
    if (!started) return;

    IpcClient client;
    std::string err;
    bool connected = false;
    for (int i = 0; i < 40 && !connected; ++i) {
        connected = client.connect(wname, &err);
        if (!connected) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    check(connected, "ipc client connect: " + err);
    if (connected) {
        nlohmann::json resp;
        std::string rerr;
        check(client.request({{"cmd", "ping"}, {"msg", "onz"}}, resp, &rerr, 1000), "ipc ping request: " + rerr);
        check(resp.value("ok", false) && resp.value("pong", false) && resp.value("echo", std::string()) == "onz",
              "ipc ping resposta");
        check(client.request({{"cmd", "fail"}}, resp, &rerr, 1000), "ipc fail request");
        check(resp.is_object() && !resp.value("ok", true) && resp.value("error", std::string()) == "teste",
              "ipc fail resposta");
        client.disconnect();
        check(!client.connected(), "ipc cliente desconectado");

        // Servidor aceita reconexao: segundo cliente na mesma sessao do server.
        IpcClient c2;
        bool ok2 = false;
        for (int i = 0; i < 40 && !ok2; ++i) {
            ok2 = c2.connect(wname, &err);
            if (!ok2) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        check(ok2, "ipc segunda conexao: " + err);
        if (ok2) {
            nlohmann::json r2;
            std::string e2;
            check(c2.request({{"cmd", "ping"}, {"msg", "2"}}, r2, &e2, 1000) &&
                      r2.value("echo", std::string()) == "2",
                  "ipc ping na segunda conexao: " + e2);
            c2.disconnect();
        }
        // Cliente offline falha de forma limpa (sem travar).
        IpcClient dead;
        check(!dead.connect(L"\\\\.\\pipe\\onz-core-inexistente-teste", &err), "ipc connect pipe inexistente falha");
    } else {
        client.disconnect();
    }
    server.stop();
    check(handled.load() >= 2, "ipc handler chamado");
    check(!server.running(), "ipc server parado");
}

}  // namespace

int main(int argc, char** argv) {
    const std::filesystem::path src = ONZ_SOURCE_DIR;
    const char* only = argc > 1 ? argv[1] : nullptr;
    auto run = [&](const char* name, auto&& fn) {
        if (only && std::string(only) != name) return;
        std::cerr << "[run] " << name << "\n";
        fn();
    };
    run("keys", test_keys);
    run("config", [&] { test_config(src); });
    run("humanizer", test_humanizer);
    run("override", test_override_detector);
    run("bones", test_bones_and_mixer);
    run("target", [&] { test_target_selector(src); });
    run("world", [&] { test_world(src); });
    run("scope", test_scope_and_rcs);
    run("ipc", test_ipc);
    run("stats", test_stats);
    if (g_failures == 0) {
        std::cout << "ONZ core tests: PASS\n";
        return 0;
    }
    std::cerr << "ONZ core tests: " << g_failures << " falha(s)\n";
    return 1;
}
