#pragma once

#include <cstdint>
#include <string>

namespace onz {

// Modo de uma tecla de gate:
//   Hold   - ativa enquanto a tecla fisica esta pressionada
//   Toggle - alterna a cada aperto (rising edge)
//   Always - sempre ativa (binding "always")
enum class KeyMode : int {
    Hold = 0,
    Toggle = 1,
    Always = 2,
};

const char* key_mode_name(KeyMode mode);
bool parse_key_mode(const std::string& s, KeyMode& out);

// Nomes canonicos aceitos: xbutton1/xbutton2 (ou x1/x2/mouse4/mouse5),
// mbutton, end/home/insert/delete/pgup/pgdn, f1..f24, esc/tab/space/enter/
// backspace, shift/ctrl/alt (+l/r), capslock, setas (up/down/left_arrow/
// right_arrow), letras a-z, digitos 0-9. "always" desliga o gate (sempre ativo).
// Botoes esquerdo/direito do mouse (VK_LBUTTON/VK_RBUTTON) sao reservados para
// tiro/mira e rejeitados.
bool parse_key_name(const std::string& name, int& vk, bool& always, std::string* err = nullptr);
std::string vk_key_name(int vk);

struct KeyBinding {
    int vk = 0;
    KeyMode mode = KeyMode::Hold;
    bool always = false;

    bool valid() const noexcept { return always || vk > 0; }
    std::string name() const;
};

struct KeyBindings {
    KeyBinding aim;
    KeyBinding triggerbot;
    KeyBinding panic;
};

// Monta os bindings a partir dos campos do config. aim/triggerbot aceitam
// "always" (modo Always forcado). panic precisa de tecla real. Rejeita
// VK_LBUTTON/VK_RBUTTON e nomes desconhecidos.
bool parse_key_bindings(const std::string& aim, const std::string& aim_mode,
                        const std::string& triggerbot, const std::string& triggerbot_mode,
                        const std::string& panic, KeyBindings& out, std::string& err);

// Sonda fisica (GetAsyncKeyState). Separada para permitir testes puros do gate.
bool key_is_down(int vk) noexcept;

struct KeyFrame {
    bool aim = false;            // gate de mira aberto (sem panic/foco)
    bool trigger = false;        // gate do triggerbot aberto
    bool aim_edge = false;       // subiu neste tick (informativo)
    bool trigger_edge = false;   // subiu neste tick (informativo)
    bool panic = false;          // estado de panic ativo (travado ate desligar)
    bool panic_edge = false;     // tecla de panic pressionada neste tick
    bool panic_toggled = false;  // panic mudou de estado neste tick
};

// Logica pura das teclas (hold/toggle/always) + panic por rising edge.
// O panic fecha os gates de mira/trigger e zera os toggles: depois de
// desligar o panic o usuario precisa pressionar de novo.
class KeyGate {
public:
    KeyFrame update(const KeyBindings& bindings, bool aim_phys, bool trigger_phys, bool panic_phys) noexcept;
    void reset() noexcept;
    bool panic_active() const noexcept { return panic_; }
    void set_panic(bool on) noexcept;
    bool aim_toggle() const noexcept { return aim_toggle_; }
    bool trigger_toggle() const noexcept { return trigger_toggle_; }

private:
    bool aim_toggle_ = false;
    bool trigger_toggle_ = false;
    bool prev_aim_ = false;
    bool prev_trigger_ = false;
    bool prev_panic_ = false;
    bool panic_ = false;
    bool last_aim_ = false;
    bool last_trigger_ = false;
};

// Le as teclas fisicas configuradas e alimenta o gate.
KeyFrame poll_keys(const KeyBindings& bindings, KeyGate& gate) noexcept;

}  // namespace onz
