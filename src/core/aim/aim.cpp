#include "core/aim/aim.hpp"

#include "core/common.hpp"
#include "core/target/target.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

namespace onz {

namespace {

QAngle read_angles_or_zero(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base) {
    QAngle a{};
    read_view_angles(reader, offsets, client_base, a);
    return a;
}

bool wait_angles_stable(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base, DWORD pid,
                        QAngle& out, int timeout_ms = 350) {
    if (!is_pid_foreground(pid)) return false;
    const ULONGLONG start = GetTickCount64();
    QAngle prev{};
    if (!read_view_angles(reader, offsets, client_base, prev)) return false;
    int stable = 0;
    while (GetTickCount64() - start < static_cast<ULONGLONG>(timeout_ms)) {
        if (!is_pid_foreground(pid)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        QAngle cur{};
        if (!read_view_angles(reader, offsets, client_base, cur)) return false;
        const float dy = std::fabs(angle_delta(cur.yaw, prev.yaw));
        const float dp = std::fabs(cur.pitch - prev.pitch);
        if (dy < 0.002f && dp < 0.002f) {
            if (++stable >= 3) {
                out = cur;
                return true;
            }
        } else {
            stable = 0;
        }
        prev = cur;
    }
    out = prev;
    return true;
}

float median(std::vector<float> vals) {
    if (vals.empty()) return 0.0f;
    std::sort(vals.begin(), vals.end());
    const size_t n = vals.size();
    if (n % 2 == 1) return vals[n / 2];
    return 0.5f * (vals[n / 2 - 1] + vals[n / 2]);
}

bool probe_axis(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base, DWORD pid,
                IMouseSink& mouse, bool vertical, int probe_counts, CalibrationSample& out) {
    if (!is_pid_foreground(pid)) return false;
    QAngle before{};
    if (!read_view_angles(reader, offsets, client_base, before)) return false;
    QAngle after{};
    if (!wait_angles_stable(reader, offsets, client_base, pid, before)) return false;
    const int dx = vertical ? 0 : probe_counts;
    const int dy = vertical ? probe_counts : 0;
    if (!mouse.move_relative(dx, dy)) return false;
    if (!wait_angles_stable(reader, offsets, client_base, pid, after)) return false;
    const float delta = vertical ? (after.pitch - before.pitch) : angle_delta(after.yaw, before.yaw);
    // Restaura a posicao original.
    mouse.move_relative(-dx, -dy);
    QAngle restored{};
    wait_angles_stable(reader, offsets, client_base, pid, restored);

    out.counts = static_cast<float>(probe_counts);
    out.delta_deg = delta;
    if (std::fabs(delta) < 0.3f) return false;
    out.counts_per_degree = out.counts / delta;
    return true;
}

}  // namespace

MouseSensitivity MouseSensitivity::from_cs(float sensitivity, float m_yaw, float m_pitch) {
    MouseSensitivity s;
    if (sensitivity <= 0.0f) sensitivity = 1.0f;
    if (m_yaw <= 0.0f) m_yaw = 0.022f;
    if (m_pitch <= 0.0f) m_pitch = 0.022f;
    s.counts_per_degree_x = -1.0f / (m_yaw * sensitivity);
    s.counts_per_degree_y = 1.0f / (m_pitch * sensitivity);
    return s;
}

void MouseAccumulator::to_counts(float dyaw, float dpitch, const MouseSensitivity& s, int& dx, int& dy) noexcept {
    const float fx = dyaw * s.counts_per_degree_x + res_x;
    const float fy = dpitch * s.counts_per_degree_y + res_y;
    dx = static_cast<int>(std::lround(fx));
    dy = static_cast<int>(std::lround(fy));
    res_x = fx - static_cast<float>(dx);
    res_y = fy - static_cast<float>(dy);
}

MouseSensitivity scale_sensitivity(const MouseSensitivity& s, float factor) {
    MouseSensitivity out = s;
    if (std::isfinite(factor) && factor > 0.0f) {
        out.counts_per_degree_x = s.counts_per_degree_x * factor;
        out.counts_per_degree_y = s.counts_per_degree_y * factor;
    }
    return out;
}

SendInputMouse::~SendInputMouse() { (void)release_all(); }

bool SendInputMouse::move_relative(int dx, int dy) {
    if (dx == 0 && dy == 0) return true;
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = dx;
    input.mi.dy = dy;
    input.mi.mouseData = 0;
    input.mi.dwFlags = MOUSEEVENTF_MOVE;
    input.mi.time = 0;
    input.mi.dwExtraInfo = 0;
    const UINT sent = SendInput(1, &input, sizeof(INPUT));
    return sent == 1;
}

bool SendInputMouse::button(MouseButton which, bool down) {
    const bool left = which == MouseButton::Left;
    bool& state = left ? left_down_ : right_down_;
    if (state == down) return true;
    INPUT input{};
    input.type = INPUT_MOUSE;
    if (left) {
        input.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    } else {
        input.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
    }
    const UINT sent = SendInput(1, &input, sizeof(INPUT));
    if (sent != 1) return false;
    state = down;
    return true;
}

bool SendInputMouse::is_down(MouseButton which) const noexcept {
    return which == MouseButton::Left ? left_down_ : right_down_;
}

bool SendInputMouse::release_all() {
    // Solta os dois botoes de forma incondicional (UP em botao ja solto e
    // inofensivo): garante release mesmo se o estado local tiver divergido.
    bool ok = true;
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = MOUSEEVENTF_LEFTUP;
    if (SendInput(1, &input, sizeof(INPUT)) != 1) ok = false;
    input.mi.dwFlags = MOUSEEVENTF_RIGHTUP;
    if (SendInput(1, &input, sizeof(INPUT)) != 1) ok = false;
    left_down_ = false;
    right_down_ = false;
    return ok;
}

bool is_pid_foreground(DWORD pid) {
    const HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD fg_pid = 0;
    GetWindowThreadProcessId(fg, &fg_pid);
    return fg_pid == pid;
}

CalibrationResult calibrate_mouse(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base,
                                  DWORD pid, IMouseSink& mouse) {
    CalibrationResult res;
    if (!is_pid_foreground(pid)) {
        res.detail = "janela do CS2 precisa estar em foco para calibrar";
        return res;
    }
    if (!offsets.global("dwViewAngles")) {
        res.detail = "global dwViewAngles ausente no offsets.json";
        return res;
    }
    QAngle check{};
    if (!read_view_angles(reader, offsets, client_base, check)) {
        res.detail = "dwViewAngles ilegivel (entre em partida antes de calibrar)";
        return res;
    }

    constexpr int kProbeCounts = 320;  // ~14 graus em sens 2.0
    for (int i = 0; i < 3; ++i) {
        CalibrationSample s;
        if (!probe_axis(reader, offsets, client_base, pid, mouse, false, kProbeCounts, s)) {
            res.detail = "falha no probe de yaw (janela perdeu foco, input nao chegou ou sem partida)";
            return res;
        }
        res.yaw_samples.push_back(s);
    }
    for (int i = 0; i < 3; ++i) {
        CalibrationSample s;
        if (!probe_axis(reader, offsets, client_base, pid, mouse, true, kProbeCounts, s)) {
            res.detail = "falha no probe de pitch (janela perdeu foco, input nao chegou ou sem partida)";
            return res;
        }
        res.pitch_samples.push_back(s);
    }

    std::vector<float> cpd_xs;
    for (const auto& s : res.yaw_samples) cpd_xs.push_back(s.counts_per_degree);
    std::vector<float> cpd_ys;
    for (const auto& s : res.pitch_samples) cpd_ys.push_back(s.counts_per_degree);
    res.cpd_x = median(cpd_xs);
    res.cpd_y = median(cpd_ys);
    res.yaw_mag_per_deg = std::fabs(res.cpd_x);
    res.pitch_mag_per_deg = std::fabs(res.cpd_y);

    if (!std::isfinite(res.cpd_x) || !std::isfinite(res.cpd_y) || std::fabs(res.cpd_x) < 0.5f ||
        std::fabs(res.cpd_y) < 0.5f) {
        res.detail = "valores de calibracao fora do plausivel";
        return res;
    }
    if (res.cpd_x > 0.0f) {
        // Esperado no CS: dx>0 diminui o yaw. Mantemos o sinal medido, so avisamos no detalhe.
    }

    // Teste de aceite: prever 10 graus (yaw) com o cpd medido e conferir.
    QAngle before{};
    if (!wait_angles_stable(reader, offsets, client_base, pid, before)) {
        res.detail = "falha antes do teste de 10 graus";
        return res;
    }
    const float expected_delta = -10.0f;  // 10 graus para a direita (yaw diminui)
    const int test_dx = static_cast<int>(std::lround(expected_delta * res.cpd_x));
    if (!mouse.move_relative(test_dx, 0)) {
        res.detail = "SendInput falhou no teste de 10 graus";
        return res;
    }
    QAngle after{};
    if (!wait_angles_stable(reader, offsets, client_base, pid, after)) {
        res.detail = "falha ao ler angulo depois do teste de 10 graus";
        return res;
    }
    mouse.move_relative(-test_dx, 0);
    QAngle restored{};
    wait_angles_stable(reader, offsets, client_base, pid, restored);

    res.test_expected_deg = expected_delta;
    res.test_actual_deg = angle_delta(after.yaw, before.yaw);
    res.test_error_deg = std::fabs(res.test_actual_deg - res.test_expected_deg);
    res.ok = res.test_error_deg <= 0.75f;  // tolerancia de 0.75 grau em 10
    res.detail = fmt("cpd_x=%.3f cpd_y=%.3f; giro previsto 10.0deg = %d counts -> medido %.2fdeg (erro %.2fdeg)",
                     res.cpd_x, res.cpd_y, test_dx, res.test_actual_deg, res.test_error_deg);
    return res;
}

}  // namespace onz
