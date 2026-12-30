#pragma once

#include "core/entities/entities.hpp"
#include "core/math/angles.hpp"
#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace onz {

// Indices de osso confirmados em runtime na 27459479 (CTransform de 32 bytes).
enum BoneIndex : int {
    kBoneChest = 4,
    kBoneNeck = 6,
    kBoneHead = 7,
};

enum class TargetMode {
    Crosshair,  // menor FOV angular
    Distance,   // menor distancia 3D
    LowestHp,   // menor HP (empate por FOV)
};

const char* target_mode_name(TargetMode mode);
bool parse_target_mode(const std::string& s, TargetMode& out);

struct TargetConfig {
    float fov_deg = 8.0f;
    int bone = kBoneHead;
    TargetMode mode = TargetMode::Crosshair;
    float hysteresis = 1.35f;             // alvo travado continua valido ate fov * fator
    float hysteresis_margin_deg = 0.75f;  // crosshair: so troca se o novo for melhor por essa margem
    float distance_switch_ratio = 0.85f;  // distance: so troca se o novo for 15% mais perto
    int hp_switch_margin = 15;            // lowest_hp: so troca se o novo tiver 15+ de HP a menos
    bool ignore_teammates = true;         // nunca mirar/grudar em aliado (T/CT derivado do time local)
};

struct TargetCandidate {
    int entity_index = -1;
    uintptr_t pawn = 0;
    std::string name;
    uint8_t team = 0;  // kTeamT (2) ou kTeamCT (3)
    int health = 0;
    Vec3 aim_point{};
    float distance = 0.0f;
    float fov_deg = 0.0f;
    float delta_yaw = 0.0f;    // desired.yaw - current.yaw (menor arco)
    float delta_pitch = 0.0f;  // desired.pitch - current.pitch
    QAngle desired{};
    Vec2 screen{};
    bool on_screen = false;
    bool used_bone = false;
};

struct TargetView {
    bool valid = false;
    TargetCandidate target;
    int considered = 0;  // inimigos vivos
    int in_fov = 0;      // dentro do FOV estrito
    bool stuck = false;  // manteve o alvo anterior pela histerese
};

// Projecao mundo -> tela usando dwViewMatrix (4x4 row-major; clip x=m[0..3],
// y=m[4..7], w=m[12..15]).
bool world_to_screen(const std::array<float, 16>& m, int width, int height, const Vec3& world, Vec2& out);

// Le os angulos de visao atuais de dwViewAngles (pitch, yaw, roll) sem escrever.
bool read_view_angles(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base, QAngle& out);

// Lead de movimento do alvo: estima a velocidade angular (yaw/pitch em
// graus/s) do ponto de mira entre ticks de leitura com suavizacao EMA e
// adianta o ponto por lead_ms. Alvo parado nao desloca (v ~ 0).
class TargetLead {
public:
    QAngle predict(int entity_index, const QAngle& desired, uint64_t now_ms, float lead_ms);
    void reset() noexcept;

private:
    int entity_index_ = -1;
    bool have_ = false;
    QAngle last_{};
    uint64_t last_ms_ = 0;
    float vyaw_ = 0.0f;
    float vpitch_ = 0.0f;
};

// Selecao de alvo com histerese por entidade. O lock vive no objeto.
class TargetSelector {
public:
    TargetView select(const EntitySnapshot& snap, const EntityReader& reader, const QAngle& view_angles,
                      const std::array<float, 16>& view_matrix, int width, int height, const TargetConfig& cfg);

    void reset() noexcept {
        locked_entity_index_ = -1;
        locked_pawn_ = 0;
    }
    bool has_lock() const noexcept { return locked_entity_index_ >= 0; }
    int locked_entity_index() const noexcept { return locked_entity_index_; }

private:
    bool build_candidate(const PawnEntity& p, const PawnEntity& local, const EntityReader& reader,
                         const QAngle& view_angles, const std::array<float, 16>& view_matrix, int width, int height,
                         const TargetConfig& cfg, TargetCandidate& out) const;
    static bool better(TargetMode mode, const TargetCandidate& a, const TargetCandidate& b, const TargetConfig& cfg);

    int locked_entity_index_ = -1;
    uintptr_t locked_pawn_ = 0;
};

}  // namespace onz
