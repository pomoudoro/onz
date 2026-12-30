#pragma once

#include "core/math/angles.hpp"
#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace onz {

enum class MouseButton { Left, Right };

// Sink de mouse. A implementacao real usa SendInput com MOUSEEVENTF_MOVE
// (relativo) e botoes esquerdo/direito; nada de escrita de memoria/angulos.
class IMouseSink {
public:
    virtual ~IMouseSink() = default;
    virtual bool move_relative(int dx, int dy) = 0;
    virtual bool button(MouseButton which, bool down) = 0;
    virtual bool release_all() = 0;
};

class SendInputMouse final : public IMouseSink {
public:
    ~SendInputMouse() override;
    bool move_relative(int dx, int dy) override;
    bool button(MouseButton which, bool down) override;
    bool release_all() override;
    bool is_down(MouseButton which) const noexcept;
    bool any_down() const noexcept { return left_down_ || right_down_; }

private:
    bool left_down_ = false;
    bool right_down_ = false;
};

// counts = delta_angulo * counts_per_degree. Os sinais sao os medidos na
// calibracao: no CS, mover o mouse para a direita (dx>0) diminui o yaw
// (cpd_x negativo) e mover para baixo (dy>0) aumenta o pitch (cpd_y positivo).
struct MouseSensitivity {
    float counts_per_degree_x = 0.0f;  // assinado (dx = dyaw * cpd_x)
    float counts_per_degree_y = 0.0f;  // assinado (dy = dpitch * cpd_y)

    // Fallback teorico do CS: 1/(m_yaw*sens) counts por grau.
    static MouseSensitivity from_cs(float sensitivity, float m_yaw = 0.022f, float m_pitch = 0.022f);
    bool valid() const noexcept {
        return counts_per_degree_x != 0.0f && counts_per_degree_y != 0.0f && std::isfinite(counts_per_degree_x) &&
               std::isfinite(counts_per_degree_y);
    }
};

// Converte passos em graus para counts inteiros, guardando o residuo
// fracionario entre ticks (sem acumular deriva).
struct MouseAccumulator {
    float res_x = 0.0f;
    float res_y = 0.0f;

    void reset() noexcept {
        res_x = 0.0f;
        res_y = 0.0f;
    }
    void to_counts(float dyaw, float dpitch, const MouseSensitivity& s, int& dx, int& dy) noexcept;
};

// Escala counts/grau (ex.: fator de zoom medido sob luneta). Fator invalido ou
// <= 0 mantem a sensibilidade original.
MouseSensitivity scale_sensitivity(const MouseSensitivity& s, float factor);

// True se a janela em primeiro plano pertence ao PID (so envia input com o jogo
// focado).
bool is_pid_foreground(DWORD pid);

struct CalibrationSample {
    float counts = 0.0f;
    float delta_deg = 0.0f;
    float counts_per_degree = 0.0f;
};

struct CalibrationResult {
    bool ok = false;
    std::string detail;
    float cpd_x = 0.0f;  // assinado
    float cpd_y = 0.0f;  // assinado
    float yaw_mag_per_deg = 0.0f;
    float pitch_mag_per_deg = 0.0f;
    float test_expected_deg = 10.0f;
    float test_actual_deg = 0.0f;
    float test_error_deg = 0.0f;
    std::vector<CalibrationSample> yaw_samples;
    std::vector<CalibrationSample> pitch_samples;
};

// Mede counts/grau enviando pulsos conhecidos de mouse no jogo em foco:
// 3 amostras de yaw, 3 de pitch, mediana; depois testa um giro previsto de 10
// graus e volta a posicao original. Exige partida em andamento (dwViewAngles).
CalibrationResult calibrate_mouse(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base,
                                  DWORD pid, IMouseSink& mouse);

}  // namespace onz
