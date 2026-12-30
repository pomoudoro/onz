#pragma once

#include "core/math/vec.hpp"
#include "core/mem/mem.hpp"
#include "core/offsets/offsets.hpp"

#include <cstdint>
#include <optional>
#include <string>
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
};

struct ChunkWalkResult {
    int chunks_used = 0;
    int entities = 0;
    std::vector<EntityEntry> entries;
};

struct PawnEntity {
    int entity_index = -1;
    uintptr_t pawn = 0;
    uintptr_t controller = 0;
    uintptr_t scene = 0;
    int health = 0;
    uint8_t team = 0;
    uint8_t life_state = 0;
    bool alive = false;
    bool spotted = false;
    uint64_t spotted_mask = 0;
    Vec3 origin{};
    bool has_origin = false;
    Vec3 view_offset{0.0f, 0.0f, 64.0f};
    Vec3 eye{};
    bool has_eye = false;
    int weapon_def_index = 0;
    bool is_local = false;
    std::string name;
};

struct EntitySnapshot {
    uintptr_t system = 0;
    uintptr_t local_controller = 0;
    uintptr_t local_pawn = 0;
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
};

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

    // Osso do pawn (array em scene + 0x1C0, CTransform de 32 bytes, posicao no
    // inicio). Retorna nullopt se o ponteiro/posicao nao for plausivel.
    std::optional<Vec3> read_bone(uintptr_t pawn, uintptr_t scene, int bone_index) const;
    std::optional<Vec3> read_bone(uintptr_t pawn, int bone_index) const;

    // Ponto dos olhos do pawn: origem + m_vecViewOffset (fallback z=64).
    std::optional<Vec3> read_eye(uintptr_t pawn) const;

    // Item definition index da arma ativa (0 se indisponivel).
    int read_weapon_def_index(uintptr_t pawn) const;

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
