#pragma once

#include "core/entities/entities.hpp"
#include "core/human/human.hpp"
#include "core/math/angles.hpp"
#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"

#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace onz {

// Indices de osso confirmados em runtime na 27459479 (CTransform de 32 bytes).
// kBoneChest corrigido para 23 (skel::kChest); 4 e spine2.
enum BoneIndex : int {
    kBoneSpine2 = 4,
    kBoneNeck = 6,
    kBoneHead = 7,
    kBoneChest = 23,
};

enum class TargetMode {
    Crosshair,  // menor FOV angular
    Distance,   // menor distancia 3D
    LowestHp,   // menor HP (empate por FOV)
};

const char* target_mode_name(TargetMode mode);
bool parse_target_mode(const std::string& s, TargetMode& out);

// Pesos do mix de ossos (head/neck/chest) por arma. O sorteio acontece no
// inicio do engajamento e o osso fica fixo ate o fim dele.
struct BoneWeights {
    float head = 65.0f;
    float neck = 15.0f;
    float chest = 20.0f;
};

class BoneMixer {
public:
    // Pesos base por classe de arma (AK/M4 65/15/20, AWP/SSG 80/10/10,
    // Pistol 35/20/45, Deagle 55/15/30, Other/SMG 30/25/45). Com
    // distance_bias: >=30 m empurra metade do peso do peito para a cabeca;
    // <=12 m empurra metade do peso da cabeca para o peito.
    static BoneWeights weights_for(WeaponClass wc, bool distance_bias, float distance_m) noexcept;
    // Sorteia head/neck/chest por pesos; u1/u2 em [0,1). Trava de repeticao:
    // se o resultado for igual a last_bone, sorteia de novo entre os outros
    // dois ossos (se sobrar peso).
    static int pick(WeaponClass wc, float distance_m, bool distance_bias, float u1, float u2, int last_bone) noexcept;
    // Cadeia de fallback quando o osso escolhido nao esta disponivel.
    static int fallback_chain(int desired_bone, int out[4]) noexcept;
    static int bone_slot(int bone) noexcept;  // 0=head, 1=neck, 2=chest, -1=outro
};

struct TargetConfig {
    float fov_deg = 8.0f;
    int bone = kBoneHead;
    TargetMode mode = TargetMode::Crosshair;
    float hysteresis = 1.35f;             // alvo travado continua valido ate fov * fator
    float hysteresis_margin_deg = 0.75f;  // crosshair: so troca se o novo for melhor por essa margem
    float distance_switch_ratio = 0.85f;  // distance: so troca se o novo for 15% mais perto
    int hp_switch_margin = 15;            // lowest_hp: so troca se o novo tiver 15+ de HP a menos
    bool ignore_teammates = true;         // nunca mirar/grudar em aliado (T/CT derivado do time local)
    bool visible_only = true;             // anti-parede: exige m_bSpottedByMask do jogador local
    float visibility_grace_ms = 100.0f;   // janela para manter alvo travado que saiu de vista
    float max_distance_m = 0.0f;          // 0 = sem limite
    bool bone_mix_enabled = true;         // variacao de ossos por engajamento
    bool bone_mix_distance_bias = false;  // vies opcional por distancia
};

struct TargetCandidate {
    int entity_index = -1;
    uintptr_t pawn = 0;
    std::string name;
    uint8_t team = 0;  // kTeamT (2) ou kTeamCT (3)
    int health = 0;
    Vec3 aim_point{};
    Vec3 velocity{};          // m_vecAbsVelocity (unidades/s) do alvo
    bool has_velocity = false;
    float distance = 0.0f;
    float fov_deg = 0.0f;
    float delta_yaw = 0.0f;    // desired.yaw - current.yaw (menor arco)
    float delta_pitch = 0.0f;  // desired.pitch - current.pitch
    QAngle desired{};
    Vec2 screen{};
    bool on_screen = false;
    bool used_bone = false;
    bool visible = true;
    int bone = kBoneHead;            // osso efetivamente usado
    int requested_bone = kBoneHead;  // osso sorteado/configurado (antes do fallback)
};

struct TargetView {
    bool valid = false;
    TargetCandidate target;
    int considered = 0;      // inimigos vivos
    int in_fov = 0;          // dentro do FOV estrito
    bool stuck = false;      // manteve o alvo anterior pela histerese
    bool grace = false;      // alvo travado mantido pela janela de visibilidade
    bool dropped_unseen = false;  // alvo travado caiu por falta de visibilidade
    int unseen_skipped = 0;  // candidatos descartados por nao vistos
    int far_skipped = 0;     // candidatos descartados por max_distance_m
};

// Projecao mundo -> tela usando dwViewMatrix (4x4 row-major; clip x=m[0..3],
// y=m[4..7], w=m[12..15]).
bool world_to_screen(const std::array<float, 16>& m, int width, int height, const Vec3& world, Vec2& out);

// Le os angulos de visao atuais de dwViewAngles (pitch, yaw, roll) sem escrever.
bool read_view_angles(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base, QAngle& out);

// Lead de movimento do alvo pela velocidade real (C_BaseEntity.m_vecAbsVelocity,
// unidades/s), com suavizacao EMA por entidade. Alvo parado nao desloca.
class TargetLead {
public:
    Vec3 predict_point(int entity_index, const Vec3& aim_point, const Vec3& velocity, bool has_velocity,
                       uint64_t now_ms, float lead_ms);
    void reset() noexcept;

private:
    int entity_index_ = -1;
    bool have_ = false;
    Vec3 vel_{};
    uint64_t last_ms_ = 0;
};

// Selecao de alvo com histerese por entidade, gate de visibilidade com
// janela de graca para o alvo travado e mix de ossos fixo por engajamento.
// O lock vive no objeto.
class TargetSelector {
public:
    explicit TargetSelector(uint64_t seed = 0);

    void set_seed(uint64_t seed) noexcept;
    TargetView select(const EntitySnapshot& snap, const EntityReader& reader, const QAngle& view_angles,
                      const std::array<float, 16>& view_matrix, int width, int height, const TargetConfig& cfg,
                      WeaponClass wc, uint64_t now_ms);

    void reset() noexcept {
        locked_entity_index_ = -1;
        locked_pawn_ = 0;
        have_locked_bone_ = false;
        locked_bone_ = kBoneHead;
        locked_last_visible_ms_ = 0;
        have_locked_visible_ = false;
    }
    bool has_lock() const noexcept { return locked_entity_index_ >= 0; }
    int locked_entity_index() const noexcept { return locked_entity_index_; }
    int locked_bone() const noexcept { return locked_bone_; }

private:
    bool build_candidate(const PawnEntity& p, const PawnEntity& local, const EntityReader& reader,
                         const QAngle& view_angles, const std::array<float, 16>& view_matrix, int width, int height,
                         const TargetConfig& cfg, int bone, TargetCandidate& out) const;
    static bool better(TargetMode mode, const TargetCandidate& a, const TargetCandidate& b, const TargetConfig& cfg);

    int locked_entity_index_ = -1;
    uintptr_t locked_pawn_ = 0;
    int locked_bone_ = kBoneHead;
    bool have_locked_bone_ = false;
    int last_bone_ = -1;
    uint64_t locked_last_visible_ms_ = 0;
    bool have_locked_visible_ = false;
    std::mt19937_64 rng_;
};

}  // namespace onz
