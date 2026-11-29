#pragma once
#include <array>
#include <cstdint>

// Statically checked against installed Windows x64 1.41.9.9 binaries, 2026-11-19.
// Ported from 1.41.9.8: client.dll code shifted (+0x50 near 0x113xxxx-0x119xxxx,
// +0x60 near 0x14Exxxx, interface vtable +0x10); .data, RTTI, schema and engine2 unchanged.
// In-game operation of this revision remains unverified.
// Updating these values requires rechecking the ABI, not just the build number.
namespace cs2::build14199 {
inline constexpr std::uint32_t Revision = 14199;
inline constexpr std::uint32_t ClientTimestamp = 0x6AFE3E44;
inline constexpr std::uint32_t ClientImageSize = 0x298D000;
inline constexpr std::uint32_t EngineTimestamp = 0x6AFCFEEC;
inline constexpr std::uint32_t EngineImageSize = 0xA0A000;
// Initialized from steam.inf at runtime; the file image contains -1 here.
inline constexpr std::uint32_t BuildNumber = 0x6B2D1C;
// engine2 CNetworkGameClient; cl_net_printsummary labels +0x29E as engine
// loopback. RTTI's zero-offset complete-object vtable is 0x5D0760. Read only.
inline constexpr std::uint32_t NetworkClient = 0x9AFB90;
inline constexpr std::uint32_t NetworkClientVtable = 0x5D0760;
inline constexpr std::uint32_t SignOnState = 0x230;
inline constexpr std::uint32_t EngineLoopback = 0x29E;
inline constexpr std::uint32_t LoopbackBranch = 0x6D437;
inline constexpr std::array<unsigned char, 20> LoopbackBranchBytes{
    0x38,0x9E,0x9E,0x02,0x00,0x00,0x74,0x17,0xFF,0x15,
    0x4B,0x25,0x4A,0x00,0x84,0xC0,0x0F,0x84,0x4F,0x01};
inline constexpr std::uint32_t ClientVtable = 0x1C5C8F0;
inline constexpr std::uint32_t FrameStageNotify = 0xB63350;
inline constexpr unsigned FrameStageSlot = 36;
// Consecutive executable entries ending at the next RTTI locator (static PE).
inline constexpr unsigned ClientVtableSlots = 211;
// In this binary stages 5/6 open network/post-data scopes; stage 7 closes them.
inline constexpr int NetworkUpdateEnd = 7;
inline constexpr std::array<unsigned char, 20> FramePrologue{
    0x48,0x89,0x5C,0x24,0x18,0x48,0x89,0x6C,0x24,0x20,
    0x57,0x48,0x83,0xEC,0x40,0x48,0x8B,0xF9,0x33,0xED};
inline constexpr std::uint32_t IdentityChunks = 0x10;
inline constexpr std::uint32_t IdentityStride = 0x70;
inline constexpr std::uint32_t IdentityHandle = 0x10;
inline constexpr std::uint32_t IdentityFlags = 0x30;
inline constexpr std::uint32_t InstanceIdentity = 0x10;
inline constexpr std::uint32_t OwnerHandle = 0x520;
// dwLocalPlayerPawn can point at the player being spectated after death; then
// that player's weapons, gloves and agent would receive the local profiles.
// A pawn is ours only if its controller is the local one and points back at it.
// Offsets read from the schema metadata in the installed client.dll.
inline constexpr std::uint32_t PawnController = 0x14BC;            // C_BasePlayerPawn::m_hController
inline constexpr std::uint32_t ControllerIsLocal = 0x790;          // CBasePlayerController::m_bIsLocalPlayerController
inline constexpr std::uint32_t ControllerPlayerPawn = 0x92C;       // CCSPlayerController::m_hPlayerPawn
// Kill counting for StatTrak (schema metadata of the installed client.dll):
// CCSPlayerController::m_pActionTrackingServices -> m_matchStats (CSMatchStats_t,
// derived from CSPerRoundStats_t: m_iKills at +0x30) and m_iNumRoundKills.
inline constexpr std::uint32_t ControllerActionTracking = 0x828;
inline constexpr std::uint32_t TrackingMatchKills = 0xA8 + 0x30;
inline constexpr std::uint32_t TrackingRoundKills = 0x128;
inline constexpr std::uint32_t WeaponServicesActiveWeapon = 0x60;  // CPlayer_WeaponServices::m_hActiveWeapon
inline constexpr std::uint32_t PawnTeam = 0x3E7;                    // C_BaseEntity::m_iTeamNum (uint8)
// Profile keys: CT uses the item definition; T adds TeamKeyT (definitions < 0x4000).
inline constexpr std::uint16_t TeamKeyT = 0x4000;
// Native item initialization imports fallbacks into the attribute list. The
// regeneration callback was traced from the regenerate_weapon_skins command.
inline constexpr std::uint32_t InitializeAttributes = 0x113C080;
// Traced from InitializeAttributes: RCX=item, RDX=attribute name, XMM2=float.
// Explicit zero seed/wear must use this API; InitializeAttributes skips zeros.
inline constexpr std::uint32_t SetAttributeByName = 0x119DAA0;
inline constexpr std::array<unsigned char, 20> SetAttributePrologue{
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,0x48,
    0x81,0xC1,0x08,0x02,0x00,0x00,0xE8,0x1B,0xFC,0xFF};
inline constexpr std::uint32_t HudModelArms = 0x1DD8;
inline constexpr std::uint32_t SetModel = 0x960350;
inline constexpr std::uint32_t UpdateSubclass = 0x208490;
inline constexpr std::uint32_t ResourceSystem = 0x2552B30;
inline constexpr std::array<unsigned char, 20> SetModelPrologue{
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,0x4C,
    0x8B,0xC2,0x48,0x8B,0x0D,0xCD,0x27,0xBF,0x01,0x48};
inline constexpr std::array<unsigned char, 20> SubclassPrologue{
    0x4C,0x8B,0xDC,0x53,0x48,0x81,0xEC,0x90,0x01,0x00,
    0x00,0x48,0x8B,0x41,0x10,0x48,0x8B,0xD9,0x8B,0x50};
// C_BaseModelEntity::SetBodygroupByName(this, const char*, int): resolves the
// group index on the entity's model and is a no-op if the name is absent.
// Found by the SkinChangerCS2 call pattern E8 ?? ?? ?? ?? EB 0C 48 8B CF (one
// site, 0xC2531C). Gloves need "first_or_third_person"=1 before reapplying.
inline constexpr std::uint32_t SetBodygroupByName = 0x95F270;
inline constexpr std::array<unsigned char, 20> SetBodygroupPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,
    0x57,0x48,0x83,0xEC,0x20,0x41,0x8B,0xF8,0x48,0x8B};
// HUD weapon list (bottom right). It caches each row's icon/name when the weapon
// appears, before the cosmetic update, so rows are cleared after a refresh and
// the HUD rebuilds them. All traced in the installed client.dll:
// - FindHudElement(const char*): the only user of "[%d] Could not find Hud
//   Element: %s"; hash lookup in the HUD global, returns the CHudElement or 0.
//   (SkinChangerCS2's byte pattern hits an unrelated method in this build.)
// - The element is CCSGO_HudWeaponSelection's secondary base at +0x98 (RTTI
//   COL 0x1F2CD70; primary COL 0x1F2CC50; the constructor builds it there).
// - Rows: count +0x50, array +0x58, stride 72, weapon handle +0x38 (the panel's
//   own pruning loop). ClearHudWeapon(panel, row, 0) is what that loop calls.
inline constexpr std::uint32_t FindHudElement = 0xE7BD90;
inline constexpr std::array<unsigned char, 20> FindHudElementPrologue{
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0x05,0xAB,
    0xC3,0x74,0x01,0x48,0x8B,0xD9,0x48,0x85,0xC0,0x74};
inline constexpr std::uint32_t ClearHudWeapon = 0xEA7200;
inline constexpr std::array<unsigned char, 20> ClearHudWeaponPrologue{
    0x4C,0x8B,0xDC,0x55,0x57,0x48,0x83,0xEC,0x48,0x48,
    0x63,0x41,0x68,0x48,0x8B,0xF9,0x48,0x63,0xEA,0x49};
inline constexpr std::uint32_t HudSelectionLocator = 0x1F2CC50;
inline constexpr std::uint32_t HudElementLocator = 0x1F2CD70;
inline constexpr std::uint32_t HudElementOffset = 0x98;
inline constexpr std::uint32_t HudRowCount = 0x50, HudRows = 0x58, HudRowStride = 72, HudRowHandle = 0x38;
// UpdateStatTrakModule(weapon, item): creates the C_StattrakModule entity
// (stattrak_module[_knife].vmdl) when the weapon model supports it and the item
// has StatTrak, or removes it otherwise. The game only calls it while building
// the weapon, so a StatTrak set later needs this call. Traced from the only
// code that references stattrak_module.vmdl; callers pass weapon+0x12E0.
inline constexpr std::uint32_t UpdateStatTrakModule = 0x7FD7A0;
inline constexpr std::array<unsigned char, 20> StatTrakModulePrologue{
    0x48,0x89,0x5C,0x24,0x10,0x55,0x56,0x57,0x41,0x54,
    0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0x6C,0x24};
// The two conditions UpdateStatTrakModule checks, read here only for diagnostics:
// ModelKeyLookup(weapon, out, MurmurHash2("stattrak")) -> out[0] != 0 when the
// weapon model supports the module; ItemAttributeLookup(item, &value) is the
// "kill eater" attribute lookup (name pointer at 0x2249BF0).
inline constexpr std::uint32_t ModelKeyLookup = 0x94E8A0;
inline constexpr std::array<unsigned char, 20> ModelKeyLookupPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20,
    0x48,0x8B,0x89,0x30,0x03,0x00,0x00,0x41,0x8B,0xD8};
inline constexpr std::uint32_t KillEaterLookup = 0x11842E0;
inline constexpr std::array<unsigned char, 20> KillEaterLookupPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,
    0x57,0x48,0x83,0xEC,0x40,0x44,0x8B,0x05,0xC2,0xC3};
inline constexpr std::uint32_t StatTrakModelKey = 0xC8D7255E; // MurmurHash2("stattrak", 0x31415926)
inline constexpr std::uint32_t RegenerateSkins = 0x825F20;
// Current C_CSWeaponBase update callback (Deagle vtable slot 113). Calls the
// base data-change handler, refreshes materials when flags&1, then notifies HUD.
// Upstream slot 110 belongs to a different method in this installed build.
inline constexpr std::uint32_t RefreshWeapon = 0x81BB10;
// regenerate_weapon_skins invalidates CBaseModelEntity's material component
// before rebuilding. Limit that operation to the changed local weapon; its
// RefreshWeapon callback also updates the bound first-person model.
inline constexpr std::uint32_t MaterialComponent = 0x610;
inline constexpr std::uint32_t InvalidateMaterials = 0x14E3990;
inline constexpr std::array<unsigned char, 20> InvalidateMaterialsPrologue{
    0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,
    0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x56,0x41,0x57};
inline constexpr std::array<unsigned char, 20> RefreshWeaponPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20,
    0x8B,0xDA,0x48,0x8B,0xF9,0xE8,0xFC,0x55,0x13,0x00};
// CSkeletonInstance::SetMeshGroupMask(this, uint64): compares modelState+0x208,
// notifies its owner, then updates the renderer. Do not replace with a raw store.
inline constexpr std::uint32_t SetMeshGroupMask = 0xAB9110;
inline constexpr std::array<unsigned char, 20> MeshPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,
    0x57,0x48,0x83,0xEC,0x20,0x48,0x8D,0x99,0x40,0x01};
inline constexpr std::array<unsigned char, 20> AttributePrologue{
    0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,
    0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xEC,0x30};
inline constexpr std::array<unsigned char, 20> RegeneratePrologue{
    0x48,0x83,0xEC,0x78,0xE8,0x67,0xC2,0xCA,0x00,0x48,
    0x85,0xC0,0x0F,0x84,0x3A,0x01,0x00,0x00,0x48,0x8B};
} // namespace cs2::build14199
