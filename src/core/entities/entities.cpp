#include "core/entities/entities.hpp"

#include "core/common.hpp"

#include <algorithm>
#include <cstring>

namespace onz {

namespace {

constexpr uint32_t kMissing = Offsets::kMissing;

constexpr const char* kFieldScene = "C_BaseEntity.m_pGameSceneNode";
constexpr const char* kFieldHealth = "C_BaseEntity.m_iHealth";
constexpr const char* kFieldLifeState = "C_BaseEntity.m_lifeState";
constexpr const char* kFieldTeam = "C_BaseEntity.m_iTeamNum";
constexpr const char* kFieldOrigin = "CGameSceneNode.m_vecAbsOrigin";
constexpr const char* kFieldSpottedState = "C_CSPlayerPawn.m_entitySpottedState";
constexpr const char* kFieldSpotted = "EntitySpottedState_t.m_bSpotted";
constexpr const char* kFieldSpottedMask = "EntitySpottedState_t.m_bSpottedByMask";
constexpr const char* kFieldControllerPawn = "CCSPlayerController.m_hPlayerPawn";
constexpr const char* kFieldPlayerName = "CBasePlayerController.m_iszPlayerName";
constexpr const char* kFieldBoneArray = "CSkeletonInstance.m_boneArray";
constexpr const char* kFieldViewOffset = "C_BaseModelEntity.m_vecViewOffset";
constexpr const char* kFieldWeaponServices = "C_BasePlayerPawn.m_pWeaponServices";
constexpr const char* kFieldActiveWeapon = "CPlayer_WeaponServices.m_hActiveWeapon";
constexpr const char* kFieldAttrManager = "C_EconEntity.m_AttributeManager";
constexpr const char* kFieldAttrItem = "C_AttributeContainer.m_Item";
constexpr const char* kFieldItemDefIndex = "C_EconItemView.m_iItemDefinitionIndex";
constexpr const char* kFieldIsScoped = "C_CSPlayerPawn.m_bIsScoped";
constexpr const char* kFieldShotsFired = "C_CSPlayerPawn.m_iShotsFired";
constexpr const char* kFieldIdEntIndex = "C_CSPlayerPawn.m_iIDEntIndex";
constexpr const char* kFieldCameraServices = "C_BasePlayerPawn.m_pCameraServices";
constexpr const char* kFieldViewPunch = "CPlayer_CameraServices.m_vecCsViewPunchAngle";
constexpr const char* kFieldWeaponMode = "C_CSWeaponBase.m_weaponMode";
constexpr const char* kFieldAccuracyPenalty = "C_CSWeaponBase.m_fAccuracyPenalty";
constexpr const char* kFieldRecoilIndex = "C_CSWeaponBase.m_iRecoilIndex";
constexpr const char* kFieldRecoilIndexFloat = "C_CSWeaponBase.m_flRecoilIndex";
constexpr const char* kFieldZoomLevel = "C_CSWeaponBaseGun.m_zoomLevel";
constexpr const char* kFieldMyWeapons = "CPlayer_WeaponServices.m_hMyWeapons";
constexpr const char* kFieldVelocity = "C_BaseEntity.m_vecAbsVelocity";

bool is_player_team(uint8_t team) noexcept { return team == 2 || team == 3; }

}  // namespace

const std::vector<BoneLink>& skeleton_links() {
    static const std::vector<BoneLink> links = {
        {skel::kHead, skel::kNeck},
        {skel::kNeck, skel::kChest},
        {skel::kChest, skel::kSpine2},
        {skel::kSpine2, skel::kSpine1},
        {skel::kSpine1, skel::kSpine0},
        {skel::kSpine0, skel::kPelvis},
        {skel::kNeck, skel::kShoulderL},
        {skel::kShoulderL, skel::kElbowL},
        {skel::kElbowL, skel::kHandL},
        {skel::kNeck, skel::kShoulderR},
        {skel::kShoulderR, skel::kElbowR},
        {skel::kElbowR, skel::kHandR},
        {skel::kPelvis, skel::kHipL},
        {skel::kHipL, skel::kKneeL},
        {skel::kKneeL, skel::kFootHeelL},
        {skel::kPelvis, skel::kHipR},
        {skel::kHipR, skel::kKneeR},
        {skel::kKneeR, skel::kFootHeelR},
    };
    return links;
}

const char* skeleton_bone_name(int bone) {
    switch (bone) {
        case skel::kOrigin: return "origin";
        case skel::kPelvis: return "pelvis";
        case skel::kSpine0: return "spine0";
        case skel::kSpine1: return "spine1";
        case skel::kSpine2: return "spine2";
        case skel::kNeck: return "neck";
        case skel::kHead: return "head";
        case skel::kClavicleL: return "clavicle_l";
        case skel::kShoulderL: return "shoulder_l";
        case skel::kElbowL: return "elbow_l";
        case skel::kHandL: return "hand_l";
        case skel::kClavicleR: return "clavicle_r";
        case skel::kShoulderR: return "shoulder_r";
        case skel::kElbowR: return "elbow_r";
        case skel::kHandR: return "hand_r";
        case skel::kHipL: return "hip_l";
        case skel::kKneeL: return "knee_l";
        case skel::kFootHeelL: return "foot_l";
        case skel::kHipR: return "hip_r";
        case skel::kKneeR: return "knee_r";
        case skel::kFootHeelR: return "foot_r";
        case skel::kChest: return "chest";
        case skel::kGun: return "gun";
        case skel::kEyeL: return "eye_l";
        case skel::kEyeR: return "eye_r";
        default: return "?";
    }
}

EntityReader::EntityReader(const IMemoryReader& reader, const Offsets& offsets, uintptr_t client_base)
    : reader_(reader), offsets_(offsets), client_base_(client_base) {}

bool EntityReader::plausible(uintptr_t address) const noexcept {
    return address >= UsermodeReader::kMinAddress && address <= UsermodeReader::kMaxAddress;
}

bool EntityReader::offsets_ok(std::string* err) const {
    auto need_global = [&](const char* name) {
        if (offsets_.global_offset(name) == kMissing) {
            if (err) *err = fmt("global ausente: %s", name);
            return false;
        }
        return true;
    };
    auto need_field = [&](const char* name) {
        if (offsets_.field_offset(name) == kMissing) {
            if (err) *err = fmt("campo ausente: %s", name);
            return false;
        }
        return true;
    };
    if (!need_global("dwEntityList") || !need_global("dwLocalPlayerController") ||
        !need_global("dwLocalPlayerPawn")) {
        return false;
    }
    for (const char* f : {kFieldScene, kFieldHealth, kFieldLifeState, kFieldTeam, kFieldOrigin,
                          kFieldSpottedState, kFieldSpotted, kFieldSpottedMask, kFieldControllerPawn,
                          kFieldPlayerName, kFieldBoneArray, kFieldViewOffset}) {
        if (!need_field(f)) return false;
    }
    return true;
}

uintptr_t EntityReader::system() const {
    const uint32_t off = offsets_.global_offset("dwEntityList");
    if (off == kMissing) return 0;
    const auto ptr = reader_.read_pointer(client_base_ + off);
    if (!ptr || !plausible(*ptr)) return 0;
    return *ptr;
}

std::optional<uintptr_t> EntityReader::resolve_in_chunk(uintptr_t chunk, uint32_t index) const {
    const uint32_t slot = index & (kSlotsPerChunk - 1);
    const auto entity = reader_.read_pointer(chunk + static_cast<uintptr_t>(slot) * kIdentityStride);
    if (!entity || !plausible(*entity)) return std::nullopt;
    return *entity;
}

std::optional<uintptr_t> EntityReader::resolve_index(uint32_t index) const {
    if (index >= kMaxEntityIndex) return std::nullopt;
    const uintptr_t sys = system();
    if (!plausible(sys)) return std::nullopt;
    const uint32_t chunk_index = index >> 9;
    const auto chunk = reader_.read_pointer(sys + kChunkArrayOffset + static_cast<uintptr_t>(chunk_index) * sizeof(uintptr_t));
    if (!chunk || !plausible(*chunk)) return std::nullopt;
    return resolve_in_chunk(*chunk, index);
}

std::optional<uintptr_t> EntityReader::resolve_handle(EntityHandle handle) const {
    if (!handle.valid()) return std::nullopt;
    return resolve_index(handle.index());
}

ChunkWalkResult EntityReader::walk_all() const {
    ChunkWalkResult out;
    const uintptr_t sys = system();
    if (!plausible(sys)) return out;

    constexpr size_t kBlockSize = static_cast<size_t>(kSlotsPerChunk) * kIdentityStride;
    std::vector<uint8_t> block;
    block.reserve(kBlockSize);

    for (uint32_t ci = 0; ci < kChunkCount; ++ci) {
        const auto chunk =
            reader_.read_pointer(sys + kChunkArrayOffset + static_cast<uintptr_t>(ci) * sizeof(uintptr_t));
        if (!chunk || !plausible(*chunk)) continue;
        ++out.chunks_used;

        bool bulk_ok = false;
        if (block.size() != kBlockSize) block.resize(kBlockSize);
        if (reader_.read_bytes(*chunk, block.data(), block.size())) {
            bulk_ok = true;
            for (uint32_t slot = 0; slot < kSlotsPerChunk; ++slot) {
                uint64_t raw_entity = 0;
                std::memcpy(&raw_entity, block.data() + static_cast<size_t>(slot) * kIdentityStride, sizeof(raw_entity));
                const uintptr_t entity = static_cast<uintptr_t>(raw_entity);
                if (!plausible(entity)) continue;
                out.entries.push_back({ci * kSlotsPerChunk + slot,
                                       *chunk + static_cast<uintptr_t>(slot) * kIdentityStride, entity});
            }
        }
        if (!bulk_ok) {
            for (uint32_t slot = 0; slot < kSlotsPerChunk; ++slot) {
                const uintptr_t identity = *chunk + static_cast<uintptr_t>(slot) * kIdentityStride;
                const auto entity = reader_.read_pointer(identity);
                if (!entity || !plausible(*entity)) continue;
                out.entries.push_back({ci * kSlotsPerChunk + slot, identity, *entity});
            }
        }
    }
    out.entities = static_cast<int>(out.entries.size());
    return out;
}

std::optional<PawnEntity> EntityReader::read_pawn(uintptr_t pawn, uintptr_t controller, int entity_index,
                                                  uintptr_t local_pawn, uintptr_t local_controller) const {
    if (!plausible(pawn)) return std::nullopt;

    const uint32_t team_off = offsets_.field_offset(kFieldTeam);
    const uint32_t hp_off = offsets_.field_offset(kFieldHealth);
    if (team_off == kMissing || hp_off == kMissing) return std::nullopt;

    const auto team = reader_.read<uint8_t>(pawn + team_off);
    if (!team || !is_player_team(*team)) return std::nullopt;
    const auto hp = reader_.read<int32_t>(pawn + hp_off);
    if (!hp) return std::nullopt;

    PawnEntity out;
    out.entity_index = entity_index;
    out.pawn = pawn;
    out.controller = controller;
    out.health = *hp;
    out.team = *team;
    out.is_local = (local_pawn != 0 && pawn == local_pawn) || (local_controller != 0 && controller == local_controller);

    const uint32_t life_off = offsets_.field_offset(kFieldLifeState);
    if (life_off != kMissing) {
        if (const auto life = reader_.read<uint8_t>(pawn + life_off)) out.life_state = *life;
    }
    out.alive = out.health > 0 && out.life_state == 0;

    const uint32_t scene_off = offsets_.field_offset(kFieldScene);
    const uint32_t origin_off = offsets_.field_offset(kFieldOrigin);
    if (scene_off != kMissing) {
        if (const auto scene = reader_.read_pointer(pawn + scene_off); scene && plausible(*scene)) {
            out.scene = *scene;
            if (origin_off != kMissing) {
                if (const auto origin = reader_.read<Vec3>(*scene + origin_off); origin && origin->finite()) {
                    out.origin = *origin;
                    out.has_origin = true;
                }
            }
        }
    }

    const uint32_t velocity_off = offsets_.field_offset(kFieldVelocity);
    if (velocity_off != kMissing) {
        if (const auto vel = reader_.read<Vec3>(pawn + velocity_off); vel && vel->finite() &&
            std::fabs(vel->x) <= 4000.0f && std::fabs(vel->y) <= 4000.0f && std::fabs(vel->z) <= 4000.0f) {
            out.velocity = *vel;
            out.has_velocity = true;
        }
    }

    const uint32_t view_offset_off = offsets_.field_offset(kFieldViewOffset);
    if (view_offset_off != kMissing) {
        if (const auto vo = reader_.read<Vec3>(pawn + view_offset_off); vo && vo->finite() &&
            vo->z > -16.0f && vo->z < 160.0f) {
            out.view_offset = *vo;
        }
    }
    if (out.has_origin) {
        out.eye = out.origin + out.view_offset;
        out.has_eye = true;
    }

    const uint32_t spotted_state_off = offsets_.field_offset(kFieldSpottedState);
    const uint32_t spotted_off = offsets_.field_offset(kFieldSpotted);
    const uint32_t mask_off = offsets_.field_offset(kFieldSpottedMask);
    if (spotted_state_off != kMissing && spotted_off != kMissing && mask_off != kMissing) {
        const uintptr_t base = pawn + spotted_state_off;
        if (const auto sp = reader_.read<uint8_t>(base + spotted_off)) out.spotted = (*sp != 0);
        const auto m0 = reader_.read<uint32_t>(base + mask_off);
        const auto m1 = reader_.read<uint32_t>(base + mask_off + 4);
        if (m0 && m1) {
            out.spotted_mask = (static_cast<uint64_t>(*m1) << 32) | static_cast<uint64_t>(*m0);
        }
    }

    if (const uint32_t scoped_off = offsets_.field_offset(kFieldIsScoped); scoped_off != kMissing) {
        if (const auto v = reader_.read<uint8_t>(pawn + scoped_off)) out.is_scoped = (*v != 0);
    }
    if (const uint32_t shots_off = offsets_.field_offset(kFieldShotsFired); shots_off != kMissing) {
        if (const auto v = reader_.read<int32_t>(pawn + shots_off)) out.shots_fired = *v;
    }
    if (const uint32_t ident_off = offsets_.field_offset(kFieldIdEntIndex); ident_off != kMissing) {
        if (const auto v = reader_.read<int32_t>(pawn + ident_off)) out.ident_index = *v;
    }

    const uint32_t name_off = offsets_.field_offset(kFieldPlayerName);
    if (controller != 0 && name_off != kMissing) {
        out.name = trim(reader_.read_cstring(controller + name_off, 64));
    }
    return out;
}

bool EntityReader::scan_players(EntitySnapshot& out) const {
    out = EntitySnapshot{};
    const uint32_t list_off = offsets_.global_offset("dwEntityList");
    const uint32_t local_ctrl_off = offsets_.global_offset("dwLocalPlayerController");
    const uint32_t local_pawn_off = offsets_.global_offset("dwLocalPlayerPawn");
    const uint32_t controller_pawn_off = offsets_.field_offset(kFieldControllerPawn);
    if (list_off == kMissing || local_ctrl_off == kMissing || local_pawn_off == kMissing ||
        controller_pawn_off == kMissing) {
        return false;
    }
    const uintptr_t sys = system();
    if (!plausible(sys)) return false;
    out.system = sys;

    if (const auto lc = reader_.read_pointer(client_base_ + local_ctrl_off); lc && plausible(*lc)) {
        out.local_controller = *lc;
    }
    if (const auto lp = reader_.read_pointer(client_base_ + local_pawn_off); lp && plausible(*lp)) {
        out.local_pawn = *lp;
    }

    // Controllers 1..64 moram no chunk 0 (indices < 512); le o ponteiro do
    // chunk 0 uma vez por snapshot.
    const auto chunk0 = reader_.read_pointer(sys + kChunkArrayOffset);
    const bool chunk0_ok = chunk0 && plausible(*chunk0);

    for (uint32_t index = 1; index <= 64; ++index) {
        std::optional<uintptr_t> controller;
        if (chunk0_ok) {
            controller = resolve_in_chunk(*chunk0, index);
        } else {
            controller = resolve_index(index);
        }
        if (!controller) continue;
        if (out.local_controller != 0 && *controller == out.local_controller) {
            out.local_controller_index = static_cast<int>(index);
        }

        const auto raw_handle = reader_.read<uint32_t>(*controller + controller_pawn_off);
        if (!raw_handle) continue;
        const EntityHandle handle{*raw_handle};
        if (!handle.valid()) continue;

        std::optional<uintptr_t> pawn;
        if (chunk0_ok && handle.index() < kSlotsPerChunk) {
            pawn = resolve_in_chunk(*chunk0, handle.index());
        } else {
            pawn = resolve_handle(handle);
        }
        if (!pawn) continue;

        auto pe = read_pawn(*pawn, *controller, static_cast<int>(handle.index()), out.local_pawn, out.local_controller);
        if (!pe) continue;
        pe->controller_index = static_cast<int>(index);
        out.players.push_back(std::move(*pe));
    }

    // Visibilidade aproximada (S2): m_bSpottedByMask bit (indice do controller
    // local - 1). Confirmado em runtime na 27459479 com o controller local no
    // indice 1 (bit 0): inimigo na mira/exposto = bit 1; atras de parede/fora
    // do PVS local = bit 0. Raycast real de oclusao fica para o S3.
    const int local_slot = out.local_controller_index > 0 ? out.local_controller_index - 1 : -1;
    for (auto& p : out.players) {
        if (local_slot >= 0 && local_slot < 64) {
            p.spotted_by_local = ((p.spotted_mask >> local_slot) & 1ULL) != 0;
        } else {
            // Sem o indice do controller local nao da para atribuir o mask ao
            // jogador local; m_bSpotted e global (qualquer jogador), entao o
            // fallback seguro e tratar como nao visto.
            p.spotted_by_local = false;
        }
    }
    return true;
}

std::optional<Vec3> EntityReader::read_bone(uintptr_t pawn, uintptr_t scene, int bone_index) const {
    if (bone_index < 0 || bone_index > kMaxBoneIndex) return std::nullopt;
    const uint32_t bone_array_off = offsets_.field_offset(kFieldBoneArray);
    const uint32_t scene_off = offsets_.field_offset(kFieldScene);
    if (bone_array_off == kMissing || scene_off == kMissing) return std::nullopt;

    uintptr_t scene_ptr = scene;
    if (!plausible(scene_ptr)) {
        const auto s = reader_.read_pointer(pawn + scene_off);
        if (!s || !plausible(*s)) return std::nullopt;
        scene_ptr = *s;
    }
    const auto bones = reader_.read_pointer(scene_ptr + bone_array_off);
    if (!bones || !plausible(*bones)) return std::nullopt;
    const auto pos = reader_.read<Vec3>(*bones + static_cast<uintptr_t>(bone_index) * kBoneStride);
    if (!pos || !pos->finite()) return std::nullopt;
    if (std::abs(pos->x) > 100000.0f || std::abs(pos->y) > 100000.0f || std::abs(pos->z) > 100000.0f) {
        return std::nullopt;
    }
    return *pos;
}

std::optional<Vec3> EntityReader::read_bone(uintptr_t pawn, int bone_index) const {
    return read_bone(pawn, 0, bone_index);
}

std::optional<Skeleton> EntityReader::read_skeleton(uintptr_t pawn, uintptr_t scene) const {
    const uint32_t bone_array_off = offsets_.field_offset(kFieldBoneArray);
    const uint32_t scene_off = offsets_.field_offset(kFieldScene);
    if (bone_array_off == kMissing || scene_off == kMissing) return std::nullopt;

    uintptr_t scene_ptr = scene;
    if (!plausible(scene_ptr)) {
        if (!plausible(pawn)) return std::nullopt;
        const auto s = reader_.read_pointer(pawn + scene_off);
        if (!s || !plausible(*s)) return std::nullopt;
        scene_ptr = *s;
    }
    const auto bones = reader_.read_pointer(scene_ptr + bone_array_off);
    if (!bones || !plausible(*bones)) return std::nullopt;

    struct RawBone {
        float x, y, z, scale;
        float qx, qy, qz, qw;
    };
    static_assert(sizeof(RawBone) == kBoneStride, "CTransform deve ter 32 bytes");
    RawBone raw[skel::kCount]{};
    if (!reader_.read_bytes(*bones, raw, sizeof(raw))) return std::nullopt;

    Skeleton out;
    for (int i = 0; i < skel::kCount; ++i) {
        Vec3 p{raw[i].x, raw[i].y, raw[i].z};
        if (!p.finite()) continue;
        if (std::abs(p.x) > 100000.0f || std::abs(p.y) > 100000.0f || std::abs(p.z) > 100000.0f) continue;
        out.bones[i] = p;
        out.present_mask |= (1u << i);
    }
    if (out.present_mask == 0) return std::nullopt;
    return out;
}

std::optional<Skeleton> EntityReader::read_skeleton(uintptr_t pawn) const {
    return read_skeleton(pawn, 0);
}

WeaponState EntityReader::read_weapon_state(uintptr_t pawn) const {
    WeaponState out;
    if (!plausible(pawn)) return out;
    const uint32_t ws_off = offsets_.field_offset(kFieldWeaponServices);
    const uint32_t active_off = offsets_.field_offset(kFieldActiveWeapon);
    const uint32_t attr_off = offsets_.field_offset(kFieldAttrManager);
    const uint32_t item_off = offsets_.field_offset(kFieldAttrItem);
    const uint32_t def_off = offsets_.field_offset(kFieldItemDefIndex);
    if (ws_off == kMissing || active_off == kMissing || attr_off == kMissing || item_off == kMissing ||
        def_off == kMissing) {
        return out;
    }

    if (const uint32_t off = offsets_.field_offset(kFieldIsScoped); off != kMissing) {
        if (const auto v = reader_.read<uint8_t>(pawn + off)) out.is_scoped = (*v != 0);
    }
    if (const uint32_t off = offsets_.field_offset(kFieldShotsFired); off != kMissing) {
        if (const auto v = reader_.read<int32_t>(pawn + off)) out.shots_fired = *v;
    }

    const auto ws = reader_.read_pointer(pawn + ws_off);
    if (!ws || !plausible(*ws)) return out;
    const auto raw_handle = reader_.read<uint32_t>(*ws + active_off);
    if (!raw_handle) return out;
    const EntityHandle handle{*raw_handle};
    if (!handle.valid()) return out;
    const auto weapon = resolve_handle(handle);
    if (!weapon) return out;
    const auto def = reader_.read<uint16_t>(*weapon + attr_off + item_off + def_off);
    if (!def || *def == 0 || *def > 16384) return out;

    out.valid = true;
    out.weapon = *weapon;
    out.def_index = static_cast<int>(*def);
    if (const uint32_t off = offsets_.field_offset(kFieldWeaponMode); off != kMissing) {
        if (const auto v = reader_.read<int32_t>(*weapon + off)) out.weapon_mode = *v;
    }
    if (const uint32_t off = offsets_.field_offset(kFieldZoomLevel); off != kMissing) {
        if (const auto v = reader_.read<int32_t>(*weapon + off)) out.zoom_level = *v;
    }
    if (const uint32_t off = offsets_.field_offset(kFieldRecoilIndex); off != kMissing) {
        if (const auto v = reader_.read<int32_t>(*weapon + off)) out.recoil_index = *v;
    }
    if (const uint32_t off = offsets_.field_offset(kFieldRecoilIndexFloat); off != kMissing) {
        if (const auto v = reader_.read<float>(*weapon + off); v && std::isfinite(*v)) out.recoil_index_float = *v;
    }
    if (const uint32_t off = offsets_.field_offset(kFieldAccuracyPenalty); off != kMissing) {
        if (const auto v = reader_.read<float>(*weapon + off); v && std::isfinite(*v)) out.accuracy_penalty = *v;
    }
    return out;
}

std::optional<QAngle> EntityReader::read_view_punch(uintptr_t pawn) const {
    if (!plausible(pawn)) return std::nullopt;
    const uint32_t cam_off = offsets_.field_offset(kFieldCameraServices);
    const uint32_t punch_off = offsets_.field_offset(kFieldViewPunch);
    if (cam_off == kMissing || punch_off == kMissing) return std::nullopt;
    const auto cam = reader_.read_pointer(pawn + cam_off);
    if (!cam || !plausible(*cam)) return std::nullopt;
    const auto punch = reader_.read<QAngle>(*cam + punch_off);
    if (!punch) return std::nullopt;
    if (!std::isfinite(punch->pitch) || !std::isfinite(punch->yaw) || !std::isfinite(punch->roll)) return std::nullopt;
    if (std::fabs(punch->pitch) > 90.0f || std::fabs(punch->yaw) > 180.0f) return std::nullopt;
    return *punch;
}

std::optional<uintptr_t> EntityReader::resolve_entity_handle_value(int raw) const {
    if (raw <= 0) return std::nullopt;
    const uint32_t idx = static_cast<uint32_t>(raw) & 0x7FFFu;
    if (idx == 0) return std::nullopt;
    return resolve_index(idx);
}

std::optional<Vec3> EntityReader::read_eye(uintptr_t pawn) const {
    if (!plausible(pawn)) return std::nullopt;
    const uint32_t scene_off = offsets_.field_offset(kFieldScene);
    const uint32_t origin_off = offsets_.field_offset(kFieldOrigin);
    if (scene_off == kMissing || origin_off == kMissing) return std::nullopt;
    const auto scene = reader_.read_pointer(pawn + scene_off);
    if (!scene || !plausible(*scene)) return std::nullopt;
    const auto origin = reader_.read<Vec3>(*scene + origin_off);
    if (!origin || !origin->finite()) return std::nullopt;
    Vec3 vo{0.0f, 0.0f, 64.0f};
    const uint32_t view_offset_off = offsets_.field_offset(kFieldViewOffset);
    if (view_offset_off != kMissing) {
        if (const auto v = reader_.read<Vec3>(pawn + view_offset_off); v && v->finite() && v->z > -16.0f &&
                                                                              v->z < 160.0f) {
            vo = *v;
        }
    }
    return *origin + vo;
}

int EntityReader::read_weapon_def_index(uintptr_t pawn) const {
    if (!plausible(pawn)) return 0;
    const uint32_t ws_off = offsets_.field_offset(kFieldWeaponServices);
    const uint32_t active_off = offsets_.field_offset(kFieldActiveWeapon);
    const uint32_t attr_off = offsets_.field_offset(kFieldAttrManager);
    const uint32_t item_off = offsets_.field_offset(kFieldAttrItem);
    const uint32_t def_off = offsets_.field_offset(kFieldItemDefIndex);
    if (ws_off == kMissing || active_off == kMissing || attr_off == kMissing || item_off == kMissing ||
        def_off == kMissing) {
        return 0;
    }
    const auto ws = reader_.read_pointer(pawn + ws_off);
    if (!ws || !plausible(*ws)) return 0;
    const auto raw_handle = reader_.read<uint32_t>(*ws + active_off);
    if (!raw_handle) return 0;
    const EntityHandle handle{*raw_handle};
    if (!handle.valid()) return 0;
    const auto weapon = resolve_handle(handle);
    if (!weapon) return 0;
    const auto def = reader_.read<uint16_t>(*weapon + attr_off + item_off + def_off);
    if (!def) return 0;
    if (*def == 0 || *def > 16384) return 0;
    return static_cast<int>(*def);
}

}  // namespace onz
