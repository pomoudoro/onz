#include "core/input/keys.hpp"

#include "core/common.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>

namespace onz {

namespace {

std::string norm_key(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == ' ' || c == '\t' || c == '-' || c == '_') continue;
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

struct NamedKey {
    const char* name;
    int vk;
};

constexpr NamedKey kNamedKeys[] = {
    {"xbutton1", VK_XBUTTON1}, {"x1", VK_XBUTTON1}, {"mouse4", VK_XBUTTON1},
    {"xbutton2", VK_XBUTTON2}, {"x2", VK_XBUTTON2}, {"mouse5", VK_XBUTTON2},
    {"mbutton", VK_MBUTTON}, {"middle", VK_MBUTTON},
    {"end", VK_END}, {"home", VK_HOME}, {"insert", VK_INSERT}, {"delete", VK_DELETE}, {"del", VK_DELETE},
    {"pgup", VK_PRIOR}, {"pageup", VK_PRIOR}, {"pgdn", VK_NEXT}, {"pagedown", VK_NEXT},
    {"pause", VK_PAUSE}, {"scroll", VK_SCROLL}, {"scrolllock", VK_SCROLL}, {"capslock", VK_CAPITAL},
    {"numlock", VK_NUMLOCK}, {"tab", VK_TAB}, {"space", VK_SPACE}, {"enter", VK_RETURN}, {"return", VK_RETURN},
    {"esc", VK_ESCAPE}, {"escape", VK_ESCAPE}, {"backspace", VK_BACK},
    // norm_key remove '_' e '-'; os nomes aqui já estão normalizados ("up_arrow"
    // digitado vira "uparrow" e casa com a entrada).
    {"up", VK_UP}, {"down", VK_DOWN}, {"uparrow", VK_UP}, {"downarrow", VK_DOWN},
    {"leftarrow", VK_LEFT}, {"rightarrow", VK_RIGHT},
    {"shift", VK_SHIFT}, {"lshift", VK_LSHIFT}, {"rshift", VK_RSHIFT},
    {"ctrl", VK_CONTROL}, {"control", VK_CONTROL}, {"lctrl", VK_LCONTROL}, {"rctrl", VK_RCONTROL},
    {"alt", VK_MENU}, {"lalt", VK_LMENU}, {"ralt", VK_RMENU},
    {"f1", VK_F1}, {"f2", VK_F2}, {"f3", VK_F3}, {"f4", VK_F4}, {"f5", VK_F5}, {"f6", VK_F6},
    {"f7", VK_F7}, {"f8", VK_F8}, {"f9", VK_F9}, {"f10", VK_F10}, {"f11", VK_F11}, {"f12", VK_F12},
    {"f13", VK_F13}, {"f14", VK_F14}, {"f15", VK_F15}, {"f16", VK_F16},
};

bool is_reserved_mouse(const std::string& key, int* vk_out) {
    if (key == "lbutton" || key == "left" || key == "mouse1" || key == "leftbutton") {
        if (vk_out) *vk_out = VK_LBUTTON;
        return true;
    }
    if (key == "rbutton" || key == "right" || key == "mouse2" || key == "rightbutton") {
        if (vk_out) *vk_out = VK_RBUTTON;
        return true;
    }
    return false;
}

}  // namespace

const char* key_mode_name(KeyMode mode) {
    switch (mode) {
        case KeyMode::Hold: return "hold";
        case KeyMode::Toggle: return "toggle";
        case KeyMode::Always: return "always";
    }
    return "hold";
}

bool parse_key_mode(const std::string& s, KeyMode& out) {
    const std::string v = norm_key(s);
    if (v == "hold" || v == "segurar" || v == "segura") {
        out = KeyMode::Hold;
        return true;
    }
    if (v == "toggle" || v == "alternar") {
        out = KeyMode::Toggle;
        return true;
    }
    if (v == "always" || v == "sempre" || v == "on" || v == "sempre_on") {
        out = KeyMode::Always;
        return true;
    }
    return false;
}

bool parse_key_name(const std::string& name, int& vk, bool& always, std::string* err) {
    always = false;
    vk = 0;
    const std::string v = norm_key(name);
    if (v.empty()) {
        if (err) *err = "tecla vazia";
        return false;
    }
    if (v == "always" || v == "sempre" || v == "none" || v == "off") {
        always = true;
        return true;
    }
    int reserved_vk = 0;
    if (is_reserved_mouse(v, &reserved_vk)) {
        if (err) *err = "tecla reservada (botao esquerdo/direito do mouse): " + name;
        return false;
    }
    if (v == "vk_lbutton" || v == "vk_rbutton" || v == "lbutton" || v == "rbutton") {
        if (err) *err = "tecla reservada (botao esquerdo/direito do mouse): " + name;
        return false;
    }
    for (const auto& nk : kNamedKeys) {
        if (v == nk.name) {
            vk = nk.vk;
            return true;
        }
    }
    if (v.size() == 1) {
        const char c = v[0];
        if (c >= 'a' && c <= 'z') {
            vk = std::toupper(static_cast<unsigned char>(c));
            return true;
        }
        if (c >= '0' && c <= '9') {
            vk = std::toupper(static_cast<unsigned char>(c));
            return true;
        }
        if (c == '`') {
            vk = VK_OEM_3;
            return true;
        }
    }
    if (v == "tilde" || v == "grave") {
        vk = VK_OEM_3;
        return true;
    }
    if (err) *err = "tecla desconhecida: " + name;
    return false;
}

std::string vk_key_name(int vk) {
    for (const auto& nk : kNamedKeys) {
        if (nk.vk == vk) return nk.name;
    }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::string(1, static_cast<char>(vk));
    }
    if (vk == VK_OEM_3) return "`";
    return "vk" + std::to_string(vk);
}

std::string KeyBinding::name() const {
    if (always) return "always";
    if (vk <= 0) return "?";
    return vk_key_name(vk);
}

bool parse_key_bindings(const std::string& aim, const std::string& aim_mode,
                        const std::string& triggerbot, const std::string& triggerbot_mode,
                        const std::string& panic, KeyBindings& out, std::string& err) {
    KeyBindings b;
    auto build = [&](const char* label, const std::string& key_name, const std::string& mode_name, bool allow_always,
                     KeyBinding& dst) -> bool {
        int vk = 0;
        bool always = false;
        std::string kerr;
        if (!parse_key_name(key_name, vk, always, &kerr)) {
            err = std::string(label) + ": " + kerr;
            return false;
        }
        KeyMode mode = KeyMode::Hold;
        if (!parse_key_mode(mode_name, mode)) {
            err = std::string(label) + ": modo de tecla desconhecido: " + mode_name;
            return false;
        }
        if (always) {
            if (!allow_always) {
                err = std::string(label) + ": 'always' nao e permitido aqui";
                return false;
            }
            if (mode != KeyMode::Always) {
                err = std::string(label) + ": tecla 'always' exige modo always";
                return false;
            }
            mode = KeyMode::Always;
        } else if (mode == KeyMode::Always) {
            if (!allow_always) {
                err = std::string(label) + ": modo always nao e permitido aqui";
                return false;
            }
            always = true;
        }
        dst.vk = always ? 0 : vk;
        dst.mode = mode;
        dst.always = always;
        return true;
    };
    if (!build("keys.aim", aim, aim_mode, true, b.aim)) return false;
    if (!build("keys.triggerbot", triggerbot, triggerbot_mode, true, b.triggerbot)) return false;
    if (!build("keys.panic", panic, "hold", false, b.panic)) return false;
    out = b;
    return true;
}

bool key_is_down(int vk) noexcept {
    if (vk <= 0) return false;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

void KeyGate::reset() noexcept {
    aim_toggle_ = false;
    trigger_toggle_ = false;
    prev_aim_ = false;
    prev_trigger_ = false;
    prev_panic_ = false;
    panic_ = false;
    last_aim_ = false;
    last_trigger_ = false;
}

void KeyGate::set_panic(bool on) noexcept {
    if (on == panic_) return;
    panic_ = on;
    if (panic_) {
        aim_toggle_ = false;
        trigger_toggle_ = false;
    }
}

KeyFrame KeyGate::update(const KeyBindings& b, bool aim_phys, bool trigger_phys, bool panic_phys) noexcept {
    KeyFrame out;

    // Panic: edge toggle (aperto liga, proximo aperto desliga).
    const bool panic_pressed = b.panic.valid() && panic_phys;
    const bool panic_edge = panic_pressed && !prev_panic_;
    prev_panic_ = panic_pressed;
    if (panic_edge) {
        panic_ = !panic_;
        if (panic_) {
            aim_toggle_ = false;
            trigger_toggle_ = false;
        }
        out.panic_toggled = true;
    }
    out.panic_edge = panic_edge;
    out.panic = panic_;

    // Gate de mira.
    bool aim = false;
    if (b.aim.valid()) {
        if (b.aim.always || b.aim.mode == KeyMode::Always) {
            aim = true;
        } else if (b.aim.mode == KeyMode::Hold) {
            aim = aim_phys;
        } else {
            if (aim_phys && !prev_aim_) aim_toggle_ = !aim_toggle_;
            aim = aim_toggle_;
        }
    }
    prev_aim_ = aim_phys;

    // Gate do triggerbot.
    bool trigger = false;
    if (b.triggerbot.valid()) {
        if (b.triggerbot.always || b.triggerbot.mode == KeyMode::Always) {
            trigger = true;
        } else if (b.triggerbot.mode == KeyMode::Hold) {
            trigger = trigger_phys;
        } else {
            if (trigger_phys && !prev_trigger_) trigger_toggle_ = !trigger_toggle_;
            trigger = trigger_toggle_;
        }
    }
    prev_trigger_ = trigger_phys;

    out.aim = aim && !panic_;
    out.trigger = trigger && !panic_;
    out.aim_edge = out.aim && !last_aim_;
    out.trigger_edge = out.trigger && !last_trigger_;
    last_aim_ = out.aim;
    last_trigger_ = out.trigger;
    return out;
}

KeyFrame poll_keys(const KeyBindings& b, KeyGate& gate) noexcept {
    const bool aim_phys = !b.aim.always && b.aim.mode != KeyMode::Always && b.aim.vk > 0 && key_is_down(b.aim.vk);
    const bool trig_phys = !b.triggerbot.always && b.triggerbot.mode != KeyMode::Always && b.triggerbot.vk > 0 &&
                           key_is_down(b.triggerbot.vk);
    const bool panic_phys = b.panic.vk > 0 && key_is_down(b.panic.vk);
    return gate.update(b, aim_phys, trig_phys, panic_phys);
}

}  // namespace onz
