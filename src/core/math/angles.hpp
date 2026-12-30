#pragma once

#include "core/math/vec.hpp"

#include <algorithm>
#include <cmath>

namespace onz {

struct QAngle {
    float pitch = 0.0f;
    float yaw = 0.0f;
    float roll = 0.0f;
};

inline constexpr float kPi = 3.14159265358979323846f;

inline float deg2rad(float deg) noexcept { return deg * (kPi / 180.0f); }
inline float rad2deg(float rad) noexcept { return rad * (180.0f / kPi); }

inline float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

// Normaliza yaw para [-180, 180).
inline float normalize_yaw(float yaw) noexcept {
    yaw = std::fmod(yaw + 180.0f, 360.0f);
    if (yaw < 0.0f) yaw += 360.0f;
    return yaw - 180.0f;
}

// Diferenca assinada (target - current) no menor arco.
inline float angle_delta(float target, float current) noexcept { return normalize_yaw(target - current); }

// Convencao Source: forward = (cos p cos y, cos p sin y, -sin p).
inline Vec3 forward_from_angles(const QAngle& a) noexcept {
    const float p = deg2rad(a.pitch);
    const float y = deg2rad(a.yaw);
    const float cp = std::cos(p);
    return {cp * std::cos(y), cp * std::sin(y), -std::sin(p)};
}

inline QAngle angles_from_direction(const Vec3& dir) noexcept {
    const Vec3 d = normalized(dir);
    QAngle a;
    a.pitch = rad2deg(-std::asin(clampf(d.z, -1.0f, 1.0f)));
    a.yaw = rad2deg(std::atan2(d.y, d.x));
    a.roll = 0.0f;
    return a;
}

inline QAngle angles_to_point(const Vec3& eye, const Vec3& point) noexcept {
    return angles_from_direction(point - eye);
}

// Distancia angular (grao) entre duas orientacoes, via produto escalar dos forwards.
inline float angular_distance_deg(const QAngle& a, const QAngle& b) noexcept {
    const Vec3 fa = forward_from_angles(a);
    const Vec3 fb = forward_from_angles(b);
    const float d = clampf(dot(fa, fb), -1.0f, 1.0f);
    return rad2deg(std::acos(d));
}

inline float angle_error_deg(const QAngle& current, const QAngle& desired) noexcept {
    const float dy = angle_delta(desired.yaw, current.yaw);
    const float dp = desired.pitch - current.pitch;
    return std::sqrt(dy * dy + dp * dp);
}

}  // namespace onz
