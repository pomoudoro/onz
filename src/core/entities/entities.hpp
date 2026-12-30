#pragma once

#include "core/math/angles.hpp"
#include "core/math/vec.hpp"
#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace onz {

// Time ids do CS2 em m_iTeamNum: 0 = sem time, 1 = espectador, 2 = T, 3 = CT.
enum TeamId : uint8_t {
    kTeamNone = 0,
    kTeamSpectator = 1,
    kTeamT = 2,
    kTeamCT = 3,
};

inline bool is_playing_team(int team) noexcept { return team == kTeamT || team == kTeamCT; }

inline const char* team_side_name(int team) noexcept {
    switch (team) {
        case kTeamNone: return "NONE";
        case kTeamSpectator: return "SPEC";
        case kTeamT: return "T";
        case kTeamCT: return "CT";
        default: return "?";
    }
}

// CHandle<T> do Source 2: low 15 bits = entity index, bits acima = serial.
struct EntityHandle {
    uint32_t raw = kInvalid;
    static constexpr uint32_t kInvalid = 0xFFFFFFFFu;

    bool valid() const noexcept { return raw != kInvalid && raw != 0 && (raw & 0x7FFFu) != 0; }
    uint32_t index() const noexcept { return raw & 0x7FFFu; }
};

struct EntityEntry {
    uint32_t index = 0;
    uintptr_t identity = 0;
    uintptr_t entity = 0;
    std::string designer_name;
};

struct ChunkWalkResult {
    int chunks_used = 0;
    int entities = 0;
    std::vector<EntityEntry> entries;
};

// Ossos do rig do CS2 (confirmados em runtime na 27459479; CTransform 32 bytes).
namespace skel {
enum Bone : int {
    kOrigin = 0,
    kPelvis = 1,
    kSpine0 = 2,
    kSpine1 = 3,
    kSpine2 = 4,
    kNeck = 6,
    kHead = 7,
    kClavicleL = 8,
    kShoulderL = 9,
    kElbowL = 10,
    kHandL = 11,
    kClavicleR = 12,
    kShoulderR = 13,
    kElbowR = 14,
    kHandR = 15,
    kHipL = 17,
    kKneeL = 18,
    kFootHeelL = 19,
    kHipR = 20,
    kKneeR = 21,
    kFootHeelR = 22,
    kChest = 23,
    kGun = 24,
    kEyeL = 25,
    kEyeR = 26,
    kCount = 29,  // ossos 0..28
};
}  // namespace skel

struct Skeleton {
    Vec3 bones[skel::kCount]{};
    uint32_t present_mask = 0;

    bool has(int bone) const noexcept {
        return bone >= 0 && bone < skel::kCount && (present_mask & (1u << bone)) != 0;
    }
    const Vec3& get(int bone) const noexcept { return bones[bone]; }
};

struct BoneLink {
    int a = 0;
    int b = 0;
};

const std::vector<BoneLink>& skeleton_links();
const char* skeleton_bone_name(int bone);

struct WeaponState {
    bool valid = false;
    uintptr_t weapon = 0;
    int def_index = 0;
    int weapon_mode = 0;
    int zoom_level = 0;
    int shots_fired = 0;
    bool is_scoped = false;
    int recoil_index = 0;
    float recoil_index_float = 0.0f;
    float accuracy_penalty = 0.0f;
};

struct PawnEntity {
    int entity_index = -1;
    int controller_index = 0;  // indice do controller no loop 1..64 (para spotted mask)
    uintptr_t pawn = 0;
    uintptr_t controller = 0;
    uintptr_t scene = 0;
    int health = 0;
    uint8_t team = 0;
    uint8_t life_state = 0;
    bool alive = false;
    bool spotted = false;
    bool spotted_by_local = false;  // m_bSpottedByMask com o bit do slot local (aprox. de visibilidade)
    uint64_t spotted_mask = 0;
    bool is_scoped = false;
    int shots_fired = 0;
    int ident_index = -1;  // m_iIDEntIndex (handle/indice sob a mira do pawn)
    Vec3 origin{};
    bool has_origin = false;
    Vec3 velocity{};  // C_BaseEntity.m_vecAbsVelocity (unidades/s)
    bool has_velocity = false;
    Vec3 view_offset{0.0f, 0.0f, 64.0f};
    Vec3 eye{};
    bool has_eye = false;
    int weapon_def_index = 0;
    bool is_local = false;
    int armor = 0;
    bool has_armor = false;
    bool dormant = false;
    bool has_dormant = false;
    std::string name;
};

struct EntitySnapshot {
    uintptr_t system = 0;
    uintptr_t local_controller = 0;
    uintptr_t local_pawn = 0;
    int local_controller_index = 0;  // 1..64 (0 se nao resolvido)
    std::vector<PawnEntity> players;  // controllers 1..64 resolvidos via m_hPlayerPawn

    const PawnEntity* local() const noexcept {
        for (const auto& p : players) {
            if (p.is_local) return &p;
        }
        return nullptr;
    }

    int local_team() const noexcept {
        const auto* l = local();
        return l ? static_cast<int>(l->team) : 0;
    }

    int count_enemies() const noexcept {
        const auto* l = local();
        if (!l) return 0;
        int n = 0;
        for (const auto& p : players) {
            if (p.alive && !p.is_local && p.team != l->team) ++n;
        }
        return n;
    }

    int count_spotted_enemies() const noexcept {
        const auto* l = local();
        if (!l) return 0;
        int n = 0;
        for (const auto& p : players) {
            if (p.alive && !p.is_local && p.team != l->team && p.spotted) ++n;
        }
        return n;
    }

    int count_visible_enemies() const noexcept {
        const auto* l = local();
        if (!l) return 0;
        int n = 0;
        for (const auto& p : players) {
            if (p.alive && !p.is_local && p.team != l->team && p.spotted_by_local) ++n;
        }
        return n;
    }
};

// ---- WORLD (S2.2) ----

enum class GrenadeKind : uint8_t {
    Unknown = 0,
    HE,
    Flashbang,
    Smoke,
    Molotov,
    Decoy,
};

const char* grenade_kind_name(GrenadeKind kind) noexcept;
GrenadeKind grenade_kind_from_name(std::string_view designer_name) noexcept;
bool is_grenade_item_name(std::string_view designer_name) noexcept;
bool is_grenade_projectile_name(std::string_view designer_name) noexcept;
bool is_ground_weapon_designer_name(std::string_view designer_name) noexcept;
std::string weapon_label_from_designer_name(std::string_view designer_name);

struct WorldRules {
    bool valid = false;
    bool freeze_period = false;
    int round_time = 0;
    int game_phase = 0;
    bool map_has_bomb_target = false;
    bool bomb_planted = false;
    bool bomb_dropped = false;
    int round_win_status = 0;
};

struct WorldC4 {
    bool present = false;
    uintptr_t entity = 0;
    uintptr_t scene = 0;
    bool ticking = false;
    bool defused = false;
    bool exploded = false;
    bool cannot_be_defused = false;
    bool c4_activated = false;
    bool ten_sec_warning = false;
    bool being_defused = false;
    int site = -1;
    Vec3 origin{};
    bool has_origin = false;
    bool dormant = false;
    bool has_dormant = false;
    float blow_time = 0.0f;
    bool has_blow_time = false;
    float timer_length = 0.0f;
    bool has_timer_length = false;
    float defuse_length = 0.0f;
    bool has_defuse_length = false;
    float defuse_countdown = 0.0f;
    bool has_defuse_countdown = false;
    uint32_t defuser_handle = EntityHandle::kInvalid;
    int defuser_entity_index = -1;
    std::string defuser_name;

    float time_left(float curtime) const noexcept;
    float defuse_left(float curtime) const noexcept;
    bool detonating() const noexcept { return present && ticking && !defused && !exploded; }
    const char* site_label() const noexcept;
    const char* state_name() const noexcept;
};

struct WorldGrenade {
    int entity_index = -1;
    uintptr_t entity = 0;
    uintptr_t scene = 0;
    std::string designer_name;
    GrenadeKind kind = GrenadeKind::Unknown;
    bool projectile = false;  // true = projetil lancado; false = item no chao
    Vec3 origin{};
    bool has_origin = false;
    Vec3 velocity{};
    bool has_velocity = false;
    bool dormant = false;
    bool has_dormant = false;
    bool live = false;
    bool has_live = false;
    float detonate_time = 0.0f;
    bool has_detonate_time = false;
    float spawn_time = 0.0f;
    bool has_spawn_time = false;
    int bounces = 0;
    bool has_bounces = false;
    bool smoke_effect = false;
    bool has_smoke_effect = false;
    uint32_t thrower_handle = EntityHandle::kInvalid;
    int thrower_entity_index = -1;
    std::string thrower_name;
    int def_index = 0;

    float detonate_left(float curtime) const noexcept;
};

struct WorldWeapon {
    int entity_index = -1;
    uintptr_t entity = 0;
    uintptr_t scene = 0;
    std::string designer_name;
    std::string label;
    int def_index = 0;
    Vec3 origin{};
    bool has_origin = false;
    bool dormant = false;
    bool has_dormant = false;
    uint32_t owner_handle = EntityHandle::kInvalid;
};

struct WorldSnapshot {
    bool have_curtime = false;
    float curtime = 0.0f;
    WorldRules rules;
    WorldC4 c4;
    std::vector<WorldGrenade> grenades;
    std::vector<WorldWeapon> ground_weapons;
    int entities_scanned = 0;
};

nlohmann::json world_to_json(const WorldSnapshot& world);

// Entity list da build atual (confirmado em runtime em 27459479):
//   dwEntityList -> CGameEntitySystem*
//   CGameEntitySystem + 0x10 -> array de 64 ponteiros de chunk
//   chunk = 512 CEntityIdentity de 0x70 bytes
//   CEntityIdentity + 0x0 = CEntityInstance* (entity)
//   indice global = chunk_index * 512 + slot
class EntityReader {
public:
    EntityReader(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base);

    // true se todos os offsets necessarios existem no offsets.json.
    bool offsets_ok(std::string* err = nullptr) const;

    // true se todos os globais/campos do bloco WORLD existem no offsets.json.
    bool world_offsets_ok(std::string* err = nullptr) const;

    // CGameEntitySystem* (0 se nulo/ilegivel).
    uintptr_t system() const;

    // Resolve indice global via tabela de chunks (64 x 512).
    std::optional<uintptr_t> resolve_index(uint32_t index) const;
    std::optional<uintptr_t> resolve_handle(EntityHandle handle) const;

    // Walker completo: 64 chunks x 512 descritores, leitura em bloco por chunk
    // (fallback slot a slot se o bloco falhar). Cai em todos os slots, sem usar
    // highestEntityIndex como bound.
    ChunkWalkResult walk_all() const;

    // Le campos de um pawn a partir do CEntityInstance*. Retorna nullopt se
    // team nao for 2/3 ou se o ponteiro/pawn for invalido.
    std::optional<PawnEntity> read_pawn(uintptr_t pawn, uintptr_t controller, int entity_index, uintptr_t local_pawn,
                                        uintptr_t local_controller) const;

    // Snapshot dos jogadores: controllers 1..64 -> m_hPlayerPawn (handle) -> pawn.
    bool scan_players(EntitySnapshot& out) const;

    // ---- WORLD (S2.2), tudo somente leitura via RPM ----
    // curtime (dwGlobalVars+0x30): base dos GameTime_t de C4/granadas.
    std::optional<float> read_curtime() const;
    // CEntityIdentity.m_designerName (CUtlSymbolLarge -> C string).
    std::optional<std::string> read_designer_name(uintptr_t identity) const;
    // dwPlantedC4 -> C_PlantedC4*; nullopt se ausente/nulo.
    std::optional<WorldC4> read_c4() const;
    // dwGameRules -> C_CSGameRules* (layout client.dll).
    std::optional<WorldRules> read_game_rules() const;
    // Snapshot WORLD: C4 plantada, granadas (itens no chao/projeteis), armas no
    // chao (designerName weapon_* com m_hOwnerEntity invalido) e regras da rodada.
    // players e opcional; se informado resolve nome do defuser/lancador.
    bool scan_world(WorldSnapshot& out, const EntitySnapshot* players = nullptr) const;

    // Osso do pawn (array em scene + 0x1C0, CTransform de 32 bytes, posicao no
    // inicio). Retorna nullopt se o ponteiro/posicao nao for plausivel.
    std::optional<Vec3> read_bone(uintptr_t pawn, uintptr_t scene, int bone_index) const;
    std::optional<Vec3> read_bone(uintptr_t pawn, int bone_index) const;

    // Esqueleto em lote: le os ossos 0..28 em uma unica leitura de RPM (29*32
    // bytes) e devolve os presentes no mask. nullopt se o ponteiro for invalido.
    std::optional<Skeleton> read_skeleton(uintptr_t pawn, uintptr_t scene) const;
    std::optional<Skeleton> read_skeleton(uintptr_t pawn) const;

    // Ponto dos olhos do pawn: origem + m_vecViewOffset (fallback z=64).
    std::optional<Vec3> read_eye(uintptr_t pawn) const;

    // Item definition index da arma ativa (0 se indisponivel).
    int read_weapon_def_index(uintptr_t pawn) const;

    // Estado da arma ativa (def, modo, zoom, recoil, accuracy) e flags do pawn
    // (scoped, shots_fired) lidos juntos.
    WeaponState read_weapon_state(uintptr_t pawn) const;

    // View punch atual em m_pCameraServices->m_vecCsViewPunchAngle (QAngle).
    std::optional<QAngle> read_view_punch(uintptr_t pawn) const;

    // Resolve o CEntityInstance* de um pawn a partir de um indice/CHandle solto
    // (ex.: m_iIDEntIndex).
    std::optional<uintptr_t> resolve_entity_handle_value(int raw) const;

    static constexpr uint32_t kBoneStride = 32;
    static constexpr int kMaxBoneIndex = 255;

    static constexpr uint32_t kChunkCount = 64;
    static constexpr uint32_t kSlotsPerChunk = 512;
    static constexpr uint32_t kIdentityStride = 0x70;
    static constexpr uint32_t kChunkArrayOffset = 0x10;
    static constexpr uint32_t kMaxEntityIndex = kChunkCount * kSlotsPerChunk;

private:
    bool plausible(uintptr_t address) const noexcept;
    std::optional<uintptr_t> resolve_in_chunk(uintptr_t chunk, uint32_t index) const;

    const IMemoryReader& reader_;
    const Offsets& offsets_;
    uintptr_t client_base_ = 0;
};

}  // namespace onz
