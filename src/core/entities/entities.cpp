#include "core/entities/entities.hpp"

#include "core/common.hpp"

#include <algorithm>
#include <cmath>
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
constexpr const char* kFieldArmor = "C_CSPlayerPawn.m_ArmorValue";
constexpr const char* kFieldDormant = "CGameSceneNode.m_bDormant";
constexpr const char* kFieldOwnerHandle = "C_BaseEntity.m_hOwnerEntity";
constexpr const char* kFieldDesignerName = "CEntityIdentity.m_designerName";
constexpr const char* kFieldCurtime = "GlobalVars.curtime";

// WORLD (S2.2) — todos de schema client.dll build 27459479 (ver offsets.json).
constexpr const char* kFieldC4Ticking = "C_PlantedC4.m_bBombTicking";
constexpr const char* kFieldC4Site = "C_PlantedC4.m_nBombSite";
constexpr const char* kFieldC4Blow = "C_PlantedC4.m_flC4Blow";
constexpr const char* kFieldC4TimerLength = "C_PlantedC4.m_flTimerLength";
constexpr const char* kFieldC4BeingDefused = "C_PlantedC4.m_bBeingDefused";
constexpr const char* kFieldC4DefuseLength = "C_PlantedC4.m_flDefuseLength";
constexpr const char* kFieldC4DefuseCountDown = "C_PlantedC4.m_flDefuseCountDown";
constexpr const char* kFieldC4Defused = "C_PlantedC4.m_bBombDefused";
constexpr const char* kFieldC4Defuser = "C_PlantedC4.m_hBombDefuser";
constexpr const char* kFieldC4CannotDefuse = "C_PlantedC4.m_bCannotBeDefused";
constexpr const char* kFieldC4Exploded = "C_PlantedC4.m_bHasExploded";
constexpr const char* kFieldC4Activated = "C_PlantedC4.m_bC4Activated";
constexpr const char* kFieldC4TenSec = "C_PlantedC4.m_bTenSecWarning";
constexpr const char* kFieldGrenadeIsLive = "C_BaseGrenade.m_bIsLive";
constexpr const char* kFieldGrenadeDetonate = "C_BaseGrenade.m_flDetonateTime";
constexpr const char* kFieldGrenadeThrower = "C_BaseGrenade.m_hThrower";
constexpr const char* kFieldProjectileSpawn = "C_BaseCSGrenadeProjectile.m_flSpawnTime";
constexpr const char* kFieldProjectileBounces = "C_BaseCSGrenadeProjectile.m_nBounces";
constexpr const char* kFieldSmokeEffect = "C_SmokeGrenadeProjectile.m_bDidSmokeEffect";
constexpr const char* kFieldRulesFreeze = "C_CSGameRules.m_bFreezePeriod";
constexpr const char* kFieldRulesRoundTime = "C_CSGameRules.m_iRoundTime";
constexpr const char* kFieldRulesGamePhase = "C_CSGameRules.m_gamePhase";
constexpr const char* kFieldRulesMapBomb = "C_CSGameRules.m_bMapHasBombTarget";
constexpr const char* kFieldRulesBombPlanted = "C_CSGameRules.m_bBombPlanted";
constexpr const char* kFieldRulesBombDropped = "C_CSGameRules.m_bBombDropped";
constexpr const char* kFieldRulesRoundWin = "C_CSGameRules.m_iRoundWinStatus";

bool is_player_team(uint8_t team) noexcept { return team == 2 || team == 3; }

std::string lower_ascii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        out.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    }
    return out;
}

struct WorldEntityCommon {
    uintptr_t scene = 0;
    Vec3 origin{};
    bool has_origin = false;
    Vec3 velocity{};
    bool has_velocity = false;
    bool dormant = false;
    bool has_dormant = false;
};

bool plausible_vec(const Vec3& v) noexcept {
    return v.finite() && std::fabs(v.x) <= 100000.0f && std::fabs(v.y) <= 100000.0f &&
           std::fabs(v.z) <= 100000.0f;
}

nlohmann::json vec3_json(const Vec3& v) { return nlohmann::json::array({v.x, v.y, v.z}); }

}  // namespace

// ---------------------------------------------------------------- WORLD ----

const char* grenade_kind_name(GrenadeKind kind) noexcept {
    switch (kind) {
        case GrenadeKind::HE: return "HE";
        case GrenadeKind::Flashbang: return "Flash";
        case GrenadeKind::Smoke: return "Smoke";
        case GrenadeKind::Molotov: return "Molotov";
        case GrenadeKind::Decoy: return "Decoy";
        default: return "?";
    }
}

GrenadeKind grenade_kind_from_name(std::string_view designer_name) noexcept {
    const std::string s = lower_ascii(designer_name);
    if (s.find("hegrenade") != std::string::npos || s.find("he_grenade") != std::string::npos) return GrenadeKind::HE;
    if (s.find("flashbang") != std::string::npos || s.find("flash") != std::string::npos) return GrenadeKind::Flashbang;
    if (s.find("smoke") != std::string::npos) return GrenadeKind::Smoke;
    if (s.find("molotov") != std::string::npos || s.find("incendiary") != std::string::npos ||
        s.find("incgrenade") != std::string::npos) {
        return GrenadeKind::Molotov;
    }
    if (s.find("decoy") != std::string::npos) return GrenadeKind::Decoy;
    return GrenadeKind::Unknown;
}

namespace {

bool starts_with(std::string_view s, std::string_view prefix) noexcept {
    return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}

bool contains(std::string_view s, std::string_view needle) noexcept {
    return s.find(needle) != std::string_view::npos;
}

}  // namespace

bool is_grenade_item_name(std::string_view designer_name) noexcept {
    const std::string s = lower_ascii(designer_name);
    return starts_with(s, "weapon_") && grenade_kind_from_name(s) != GrenadeKind::Unknown;
}

bool is_grenade_projectile_name(std::string_view designer_name) noexcept {
    const std::string s = lower_ascii(designer_name);
    return contains(s, "projectile") && grenade_kind_from_name(s) != GrenadeKind::Unknown;
}

bool is_ground_weapon_designer_name(std::string_view designer_name) noexcept {
    const std::string s = lower_ascii(designer_name);
    if (!starts_with(s, "weapon_")) return false;
    if (s == "weapon_c4") return false;
    if (is_grenade_item_name(s)) return false;
    return true;
}

std::string weapon_label_from_designer_name(std::string_view designer_name) {
    const std::string s = lower_ascii(designer_name);
    const std::string key = starts_with(s, "weapon_") ? s.substr(7) : s;
    static const std::pair<const char*, const char*> kLabels[] = {
        {"ak47", "AK-47"},       {"m4a1_silencer", "M4A1-S"}, {"m4a1", "M4A4"},       {"awp", "AWP"},
        {"ssg08", "SSG 08"},     {"deagle", "Deagle"},        {"glock", "Glock-18"},  {"usp_silencer", "USP-S"},
        {"hkp2000", "P2000"},    {"p2000", "P2000"},          {"mp9", "MP9"},         {"mp7", "MP7"},
        {"mp5sd", "MP5-SD"},     {"ump45", "UMP-45"},         {"p90", "P90"},         {"bizon", "PP-Bizon"},
        {"mac10", "MAC-10"},     {"galilar", "Galil AR"},     {"famas", "FAMAS"},     {"aug", "AUG"},
        {"sg556", "SG 553"},     {"m249", "M249"},            {"negev", "Negev"},     {"nova", "Nova"},
        {"xm1014", "XM1014"},    {"mag7", "MAG-7"},           {"sawedoff", "Sawed-Off"}, {"g3sg1", "G3SG1"},
        {"scar20", "SCAR-20"},   {"knife", "Knife"},          {"knife_t", "Knife"},   {"bayonet", "Bayonet"},
        {"taser", "Zeus x27"},   {"c4", "C4"},
    };
    for (const auto& [k, label] : kLabels) {
        if (key == k) return label;
    }
    return std::string(designer_name);
}

float WorldC4::time_left(float curtime) const noexcept {
    if (!has_blow_time) return 0.0f;
    return blow_time - curtime;
}

float WorldC4::defuse_left(float curtime) const noexcept {
    if (!has_defuse_countdown) return 0.0f;
    return defuse_countdown - curtime;
}

const char* WorldC4::site_label() const noexcept {
    switch (site) {
        case 0: return "A";
        case 1: return "B";
        default: return "?";
    }
}

const char* WorldC4::state_name() const noexcept {
    if (!present) return "none";
    if (defused) return "defused";
    if (exploded) return "exploded";
    if (ticking) return being_defused ? "defusing" : "planted";
    return "inactive";
}

float WorldGrenade::detonate_left(float curtime) const noexcept {
    if (!has_detonate_time) return 0.0f;
    return detonate_time - curtime;
}

nlohmann::json world_to_json(const WorldSnapshot& w) {
    using nlohmann::json;
    json out = json::object();
    out["have_curtime"] = w.have_curtime;
    out["curtime"] = w.have_curtime ? json(w.curtime) : json(nullptr);
    out["entities_scanned"] = w.entities_scanned;
    if (w.rules.valid) {
        out["rules"] = json{{"valid", true},
                            {"freeze_period", w.rules.freeze_period},
                            {"round_time", w.rules.round_time},
                            {"game_phase", w.rules.game_phase},
                            {"map_has_bomb_target", w.rules.map_has_bomb_target},
                            {"bomb_planted", w.rules.bomb_planted},
                            {"bomb_dropped", w.rules.bomb_dropped},
                            {"round_win_status", w.rules.round_win_status}};
    } else {
        out["rules"] = nullptr;
    }
    if (w.c4.present) {
        json c4 = json{{"present", true},
                       {"ticking", w.c4.ticking},
                       {"defused", w.c4.defused},
                       {"exploded", w.c4.exploded},
                       {"cannot_be_defused", w.c4.cannot_be_defused},
                       {"c4_activated", w.c4.c4_activated},
                       {"ten_sec_warning", w.c4.ten_sec_warning},
                       {"being_defused", w.c4.being_defused},
                       {"site", w.c4.site},
                       {"site_label", w.c4.site_label()},
                       {"state", w.c4.state_name()},
                       {"detonating", w.c4.detonating()},
                       {"dormant", w.c4.dormant},
                       {"has_dormant", w.c4.has_dormant},
                       {"origin", w.c4.has_origin ? vec3_json(w.c4.origin) : json(nullptr)},
                       {"has_origin", w.c4.has_origin},
                       {"defuser_handle", w.c4.defuser_handle},
                       {"defuser_entity_index", w.c4.defuser_entity_index},
                       {"defuser_name", w.c4.defuser_name}};
        c4["blow_time"] = w.c4.has_blow_time ? json(w.c4.blow_time) : json(nullptr);
        c4["timer_length"] = w.c4.has_timer_length ? json(w.c4.timer_length) : json(nullptr);
        c4["defuse_length"] = w.c4.has_defuse_length ? json(w.c4.defuse_length) : json(nullptr);
        c4["defuse_countdown"] = w.c4.has_defuse_countdown ? json(w.c4.defuse_countdown) : json(nullptr);
        c4["time_left"] = (w.c4.has_blow_time && w.have_curtime) ? json(w.c4.time_left(w.curtime)) : json(nullptr);
        c4["defuse_left"] =
            (w.c4.has_defuse_countdown && w.have_curtime) ? json(w.c4.defuse_left(w.curtime)) : json(nullptr);
        out["c4"] = std::move(c4);
    } else {
        out["c4"] = nullptr;
    }
    json grenades = json::array();
    for (const auto& g : w.grenades) {
        json jg = json{{"entity_index", g.entity_index},
                       {"designer_name", g.designer_name},
                       {"kind", grenade_kind_name(g.kind)},
                       {"projectile", g.projectile},
                       {"origin", g.has_origin ? vec3_json(g.origin) : json(nullptr)},
                       {"has_origin", g.has_origin},
                       {"velocity", g.has_velocity ? vec3_json(g.velocity) : json(nullptr)},
                       {"has_velocity", g.has_velocity},
                       {"dormant", g.dormant},
                       {"has_dormant", g.has_dormant},
                       {"live", g.live},
                       {"has_live", g.has_live},
                       {"spawn_time", g.has_spawn_time ? json(g.spawn_time) : json(nullptr)},
                       {"bounces", g.has_bounces ? json(g.bounces) : json(nullptr)},
                       {"smoke_effect", g.has_smoke_effect ? json(g.smoke_effect) : json(nullptr)},
                       {"thrower_handle", g.thrower_handle},
                       {"thrower_entity_index", g.thrower_entity_index},
                       {"thrower_name", g.thrower_name},
                       {"def_index", g.def_index}};
        jg["detonate_time"] = g.has_detonate_time ? json(g.detonate_time) : json(nullptr);
        jg["detonate_left"] =
            (g.has_detonate_time && w.have_curtime) ? json(g.detonate_left(w.curtime)) : json(nullptr);
        grenades.push_back(std::move(jg));
    }
    out["grenades"] = std::move(grenades);
    json weapons = json::array();
    for (const auto& wp : w.ground_weapons) {
        weapons.push_back(json{{"entity_index", wp.entity_index},
                               {"designer_name", wp.designer_name},
                               {"label", wp.label},
                               {"def_index", wp.def_index},
                               {"origin", wp.has_origin ? vec3_json(wp.origin) : json(nullptr)},
                               {"has_origin", wp.has_origin},
                               {"dormant", wp.dormant},
                               {"has_dormant", wp.has_dormant},
                               {"owner_handle", wp.owner_handle}});
    }
    out["ground_weapons"] = std::move(weapons);
    out["counts"] = json{{"grenades", w.grenades.size()}, {"ground_weapons", w.ground_weapons.size()}};
    return out;
}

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

bool EntityReader::world_offsets_ok(std::string* err) const {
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
    if (!need_global("dwEntityList") || !need_global("dwGlobalVars") || !need_global("dwGameRules") ||
        !need_global("dwPlantedC4")) {
        return false;
    }
    for (const char* f : {kFieldScene, kFieldOrigin, kFieldDormant, kFieldOwnerHandle, kFieldDesignerName,
                          kFieldCurtime, kFieldC4Ticking, kFieldC4Site, kFieldC4Blow, kFieldC4TimerLength,
                          kFieldC4BeingDefused, kFieldC4DefuseLength, kFieldC4DefuseCountDown, kFieldC4Defused,
                          kFieldC4Defuser}) {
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
    const uint32_t name_off = offsets_.field_offset(kFieldDesignerName);

    auto read_name = [&](uintptr_t identity) -> std::string {
        if (name_off == kMissing || !plausible(identity)) return {};
        const auto np = reader_.read_pointer(identity + name_off);
        if (!np || !plausible(*np)) return {};
        return trim(reader_.read_cstring(*np, 96));
    };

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
                const uintptr_t identity = *chunk + static_cast<uintptr_t>(slot) * kIdentityStride;
                EntityEntry entry;
                entry.index = ci * kSlotsPerChunk + slot;
                entry.identity = identity;
                entry.entity = entity;
                entry.designer_name = read_name(identity);
                out.entries.push_back(std::move(entry));
            }
        }
        if (!bulk_ok) {
            for (uint32_t slot = 0; slot < kSlotsPerChunk; ++slot) {
                const uintptr_t identity = *chunk + static_cast<uintptr_t>(slot) * kIdentityStride;
                const auto entity = reader_.read_pointer(identity);
                if (!entity || !plausible(*entity)) continue;
                EntityEntry entry;
                entry.index = ci * kSlotsPerChunk + slot;
                entry.identity = identity;
                entry.entity = *entity;
                entry.designer_name = read_name(identity);
                out.entries.push_back(std::move(entry));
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
            const uint32_t dormant_off = offsets_.field_offset(kFieldDormant);
            if (dormant_off != kMissing) {
                if (const auto d = reader_.read<uint8_t>(*scene + dormant_off)) {
                    out.dormant = (*d != 0);
                    out.has_dormant = true;
                }
            }
        }
    }

    const uint32_t armor_off = offsets_.field_offset(kFieldArmor);
    if (armor_off != kMissing) {
        if (const auto armor = reader_.read<int32_t>(pawn + armor_off); armor && *armor >= 0 && *armor <= 100) {
            out.armor = *armor;
            out.has_armor = true;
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

std::optional<float> EntityReader::read_curtime() const {
    const uint32_t gv_off = offsets_.global_offset("dwGlobalVars");
    const uint32_t ct_off = offsets_.field_offset(kFieldCurtime);
    if (gv_off == kMissing || ct_off == kMissing) return std::nullopt;
    const auto gv = reader_.read_pointer(client_base_ + gv_off);
    if (!gv || !plausible(*gv)) return std::nullopt;
    const auto t = reader_.read<float>(*gv + ct_off);
    if (!t || !std::isfinite(*t) || *t < 0.0f || *t > 1.0e9f) return std::nullopt;
    return *t;
}

std::optional<std::string> EntityReader::read_designer_name(uintptr_t identity) const {
    const uint32_t off = offsets_.field_offset(kFieldDesignerName);
    if (off == kMissing || !plausible(identity)) return std::nullopt;
    const auto p = reader_.read_pointer(identity + off);
    if (!p || !plausible(*p)) return std::nullopt;
    std::string s = trim(reader_.read_cstring(*p, 96));
    if (s.empty()) return std::nullopt;
    return s;
}

std::optional<WorldC4> EntityReader::read_c4() const {
    const uint32_t planted_off = offsets_.global_offset("dwPlantedC4");
    const uint32_t scene_off = offsets_.field_offset(kFieldScene);
    const uint32_t origin_off = offsets_.field_offset(kFieldOrigin);
    const uint32_t dormant_off = offsets_.field_offset(kFieldDormant);
    if (planted_off == kMissing || scene_off == kMissing || origin_off == kMissing) return std::nullopt;
    const auto ptr = reader_.read_pointer(client_base_ + planted_off);
    if (!ptr || !plausible(*ptr)) return std::nullopt;
    const uintptr_t ent = *ptr;

    WorldC4 out;
    out.present = true;
    out.entity = ent;

    auto read_flag = [&](const char* field, bool& dst) {
        const uint32_t off = offsets_.field_offset(field);
        if (off == kMissing) return;
        if (const auto v = reader_.read<uint8_t>(ent + off)) dst = (*v != 0);
    };
    auto read_float_field = [&](const char* field, float& dst, bool& has) {
        const uint32_t off = offsets_.field_offset(field);
        if (off == kMissing) return;
        if (const auto v = reader_.read<float>(ent + off); v && std::isfinite(*v)) {
            dst = *v;
            has = true;
        }
    };

    read_flag(kFieldC4Ticking, out.ticking);
    read_flag(kFieldC4Defused, out.defused);
    read_flag(kFieldC4Exploded, out.exploded);
    read_flag(kFieldC4CannotDefuse, out.cannot_be_defused);
    read_flag(kFieldC4Activated, out.c4_activated);
    read_flag(kFieldC4TenSec, out.ten_sec_warning);
    read_flag(kFieldC4BeingDefused, out.being_defused);
    if (const uint32_t site_off = offsets_.field_offset(kFieldC4Site); site_off != kMissing) {
        if (const auto site = reader_.read<int32_t>(ent + site_off); site && *site >= -1 && *site <= 1) {
            out.site = *site;
        }
    }
    read_float_field(kFieldC4Blow, out.blow_time, out.has_blow_time);
    read_float_field(kFieldC4TimerLength, out.timer_length, out.has_timer_length);
    read_float_field(kFieldC4DefuseLength, out.defuse_length, out.has_defuse_length);
    read_float_field(kFieldC4DefuseCountDown, out.defuse_countdown, out.has_defuse_countdown);
    if (const uint32_t defuser_off = offsets_.field_offset(kFieldC4Defuser); defuser_off != kMissing) {
        if (const auto raw = reader_.read<uint32_t>(ent + defuser_off)) {
            out.defuser_handle = *raw;
            const EntityHandle h{*raw};
            if (h.valid()) out.defuser_entity_index = static_cast<int>(h.index());
        }
    }

    if (const auto scene = reader_.read_pointer(ent + scene_off); scene && plausible(*scene)) {
        out.scene = *scene;
        if (const auto origin = reader_.read<Vec3>(*scene + origin_off); origin && plausible_vec(*origin)) {
            out.origin = *origin;
            out.has_origin = true;
        }
        if (dormant_off != kMissing) {
            if (const auto d = reader_.read<uint8_t>(*scene + dormant_off)) {
                out.dormant = (*d != 0);
                out.has_dormant = true;
            }
        }
    }
    return out;
}

std::optional<WorldRules> EntityReader::read_game_rules() const {
    const uint32_t gr_off = offsets_.global_offset("dwGameRules");
    if (gr_off == kMissing) return std::nullopt;
    const auto ptr = reader_.read_pointer(client_base_ + gr_off);
    if (!ptr || !plausible(*ptr)) return std::nullopt;
    const uintptr_t gr = *ptr;

    WorldRules out;
    out.valid = true;
    auto read_flag = [&](const char* field, bool& dst) {
        const uint32_t off = offsets_.field_offset(field);
        if (off == kMissing) return;
        if (const auto v = reader_.read<uint8_t>(gr + off)) dst = (*v != 0);
    };
    auto read_int = [&](const char* field, int& dst) {
        const uint32_t off = offsets_.field_offset(field);
        if (off == kMissing) return;
        if (const auto v = reader_.read<int32_t>(gr + off)) dst = *v;
    };
    read_flag(kFieldRulesFreeze, out.freeze_period);
    read_int(kFieldRulesRoundTime, out.round_time);
    read_int(kFieldRulesGamePhase, out.game_phase);
    read_flag(kFieldRulesMapBomb, out.map_has_bomb_target);
    read_flag(kFieldRulesBombPlanted, out.bomb_planted);
    read_flag(kFieldRulesBombDropped, out.bomb_dropped);
    read_int(kFieldRulesRoundWin, out.round_win_status);
    return out;
}

bool EntityReader::scan_world(WorldSnapshot& out, const EntitySnapshot* players) const {
    out = WorldSnapshot{};
    if (const auto t = read_curtime()) {
        out.have_curtime = true;
        out.curtime = *t;
    }
    if (const auto rules = read_game_rules()) out.rules = *rules;
    if (const auto c4 = read_c4()) out.c4 = *c4;

    const uint32_t scene_off = offsets_.field_offset(kFieldScene);
    const uint32_t origin_off = offsets_.field_offset(kFieldOrigin);
    const uint32_t dormant_off = offsets_.field_offset(kFieldDormant);
    const uint32_t owner_off = offsets_.field_offset(kFieldOwnerHandle);
    const uint32_t velocity_off = offsets_.field_offset(kFieldVelocity);
    const uint32_t name_off = offsets_.field_offset(kFieldDesignerName);
    const uint32_t is_live_off = offsets_.field_offset(kFieldGrenadeIsLive);
    const uint32_t detonate_off = offsets_.field_offset(kFieldGrenadeDetonate);
    const uint32_t thrower_off = offsets_.field_offset(kFieldGrenadeThrower);
    const uint32_t spawn_off = offsets_.field_offset(kFieldProjectileSpawn);
    const uint32_t bounces_off = offsets_.field_offset(kFieldProjectileBounces);
    const uint32_t smoke_off = offsets_.field_offset(kFieldSmokeEffect);
    const uint32_t attr_off = offsets_.field_offset(kFieldAttrManager);
    const uint32_t item_off = offsets_.field_offset(kFieldAttrItem);
    const uint32_t def_off = offsets_.field_offset(kFieldItemDefIndex);

    if (name_off == kMissing || scene_off == kMissing || origin_off == kMissing) return false;
    if (offsets_.global_offset("dwEntityList") == kMissing) return false;
    if (!plausible(system())) return false;

    const ChunkWalkResult walk = walk_all();
    out.entities_scanned = walk.entities;

    auto read_common = [&](uintptr_t entity, WorldEntityCommon& common) {
        if (const auto scene = reader_.read_pointer(entity + scene_off); scene && plausible(*scene)) {
            common.scene = *scene;
            if (const auto origin = reader_.read<Vec3>(*scene + origin_off); origin && plausible_vec(*origin)) {
                common.origin = *origin;
                common.has_origin = true;
            }
            if (dormant_off != kMissing) {
                if (const auto d = reader_.read<uint8_t>(*scene + dormant_off)) {
                    common.dormant = (*d != 0);
                    common.has_dormant = true;
                }
            }
        }
        if (velocity_off != kMissing) {
            if (const auto vel = reader_.read<Vec3>(entity + velocity_off); vel && plausible_vec(*vel) &&
                std::fabs(vel->x) <= 5000.0f && std::fabs(vel->y) <= 5000.0f && std::fabs(vel->z) <= 5000.0f) {
                common.velocity = *vel;
                common.has_velocity = true;
            }
        }
    };

    auto resolve_player_name = [&](uint32_t handle_raw) -> std::string {
        if (!players) return {};
        const EntityHandle h{handle_raw};
        if (!h.valid()) return {};
        for (const auto& p : players->players) {
            if (p.entity_index == static_cast<int>(h.index())) return p.name;
        }
        return {};
    };

    for (const auto& entry : walk.entries) {
        if (entry.designer_name.empty()) continue;
        const bool grenade_projectile = is_grenade_projectile_name(entry.designer_name);
        const bool grenade_item = is_grenade_item_name(entry.designer_name);
        const bool ground_weapon = is_ground_weapon_designer_name(entry.designer_name);
        if (!grenade_projectile && !grenade_item && !ground_weapon) continue;

        // Itens/granadas/armas carregados por um jogador nao sao entidades WORLD.
        uint32_t owner_raw = EntityHandle::kInvalid;
        bool owner_read = false;
        if (owner_off != kMissing) {
            if (const auto raw = reader_.read<uint32_t>(entry.entity + owner_off)) {
                owner_raw = *raw;
                owner_read = true;
            }
        }
        const bool owner_valid = owner_read && EntityHandle{owner_raw}.valid();
        if (!grenade_projectile && owner_valid) continue;

        WorldEntityCommon common;
        read_common(entry.entity, common);

        if (grenade_projectile || grenade_item) {
            WorldGrenade g;
            g.entity_index = static_cast<int>(entry.index);
            g.entity = entry.entity;
            g.scene = common.scene;
            g.designer_name = entry.designer_name;
            g.kind = grenade_kind_from_name(entry.designer_name);
            g.projectile = grenade_projectile;
            g.origin = common.origin;
            g.has_origin = common.has_origin;
            g.velocity = common.velocity;
            g.has_velocity = common.has_velocity;
            g.dormant = common.dormant;
            g.has_dormant = common.has_dormant;
            if (grenade_projectile) {
                if (is_live_off != kMissing) {
                    if (const auto v = reader_.read<uint8_t>(entry.entity + is_live_off)) {
                        g.live = (*v != 0);
                        g.has_live = true;
                    }
                }
                if (detonate_off != kMissing) {
                    if (const auto v = reader_.read<float>(entry.entity + detonate_off); v && std::isfinite(*v)) {
                        g.detonate_time = *v;
                        g.has_detonate_time = true;
                    }
                }
                if (thrower_off != kMissing) {
                    if (const auto raw = reader_.read<uint32_t>(entry.entity + thrower_off)) {
                        g.thrower_handle = *raw;
                        const EntityHandle h{*raw};
                        if (h.valid()) {
                            g.thrower_entity_index = static_cast<int>(h.index());
                            g.thrower_name = resolve_player_name(*raw);
                        }
                    }
                }
                if (spawn_off != kMissing) {
                    if (const auto v = reader_.read<float>(entry.entity + spawn_off); v && std::isfinite(*v)) {
                        g.spawn_time = *v;
                        g.has_spawn_time = true;
                    }
                }
                if (bounces_off != kMissing) {
                    if (const auto v = reader_.read<int32_t>(entry.entity + bounces_off); v && *v >= 0 && *v < 100000) {
                        g.bounces = *v;
                        g.has_bounces = true;
                    }
                }
                if (g.kind == GrenadeKind::Smoke && smoke_off != kMissing) {
                    if (const auto v = reader_.read<uint8_t>(entry.entity + smoke_off)) {
                        g.smoke_effect = (*v != 0);
                        g.has_smoke_effect = true;
                    }
                }
            }
            out.grenades.push_back(std::move(g));
            continue;
        }

        if (ground_weapon) {
            WorldWeapon wp;
            wp.entity_index = static_cast<int>(entry.index);
            wp.entity = entry.entity;
            wp.scene = common.scene;
            wp.designer_name = entry.designer_name;
            wp.label = weapon_label_from_designer_name(entry.designer_name);
            wp.origin = common.origin;
            wp.has_origin = common.has_origin;
            wp.dormant = common.dormant;
            wp.has_dormant = common.has_dormant;
            wp.owner_handle = owner_read ? owner_raw : EntityHandle::kInvalid;
            if (attr_off != kMissing && item_off != kMissing && def_off != kMissing) {
                if (const auto def = reader_.read<uint16_t>(entry.entity + attr_off + item_off + def_off);
                    def && *def > 0 && *def <= 16384) {
                    wp.def_index = static_cast<int>(*def);
                }
            }
            out.ground_weapons.push_back(std::move(wp));
        }
    }

    if (out.c4.present && out.c4.defuser_entity_index > 0) {
        out.c4.defuser_name = resolve_player_name(out.c4.defuser_handle);
    }
    return true;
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
