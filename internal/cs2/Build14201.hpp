#pragma once
#include <array>
#include <cstdint>

// Statically checked against installed Windows x64 1.42.0.1 binaries, 2026-11-23.
// Ported from 1.42.0.0: client.dll .text shifted +0x510..+0x5600 by region, .data +0x7000,
// RTTI +0x6000, interface vtable now 212 slots; engine2 network client -0x20, vtable +0x10.
// Internal addresses quoted in comments below (0x7843B0, 0xDA8740, ...) are from 1.42.0.0.
// Ported from 1.41.9.9: client.dll .text shifted by region (+0x10 near 0x94x-0x96x,
// +0x60 near 0x113x-0x14Ex and 0xE7x-0xEAx, +0x70 elsewhere), .data +0x580 near 0x255x and
// +0xF30 near 0x270x; engine2 .text +0x70 near 0x6Dx, .data unchanged; schema unchanged.
// Previously (1.41.9.8 -> 1.41.9.9): client.dll code shifted (+0x50 near 0x113xxxx-0x119xxxx,
// +0x60 near 0x14Exxxx, interface vtable +0x10); .data, RTTI, schema and engine2 unchanged.
// In-game operation of this revision remains unverified.
// Updating these values requires rechecking the ABI, not just the build number.
namespace cs2::build14201 {
inline constexpr std::uint32_t Revision = 14201;
inline constexpr std::uint32_t ClientTimestamp = 0x6B04B843;
inline constexpr std::uint32_t ClientImageSize = 0x2996000;
inline constexpr std::uint32_t EngineTimestamp = 0x6B04A8DD;
inline constexpr std::uint32_t EngineImageSize = 0xA0A000;
// Initialized from steam.inf at runtime; the file image contains -1 here.
inline constexpr std::uint32_t BuildNumber = 0x6B2D1C;
// engine2 CNetworkGameClient; cl_net_printsummary labels +0x29E as engine
// loopback. RTTI's zero-offset complete-object vtable is 0x5D0760. Read only.
inline constexpr std::uint32_t NetworkClient = 0x9AFB70;
inline constexpr std::uint32_t NetworkClientVtable = 0x5D0770;
inline constexpr std::uint32_t SignOnState = 0x230;
inline constexpr std::uint32_t EngineLoopback = 0x29E;
inline constexpr std::uint32_t LoopbackBranch = 0x6D467;
inline constexpr std::array<unsigned char, 20> LoopbackBranchBytes{
    0x38,0x9E,0x9E,0x02,0x00,0x00,0x74,0x17,0xFF,0x15,
    0x1B,0x25,0x4A,0x00,0x84,0xC0,0x0F,0x84,0x4F,0x01};
inline constexpr std::uint32_t ClientVtable = 0x1C62980;
inline constexpr std::uint32_t FrameStageNotify = 0xB67EA0;
inline constexpr unsigned FrameStageSlot = 36;
// Consecutive executable entries ending at the next RTTI locator (static PE).
inline constexpr unsigned ClientVtableSlots = 212;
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
inline constexpr std::uint32_t InitializeAttributes = 0x1141620;
// Traced from InitializeAttributes: RCX=item, RDX=attribute name, XMM2=float.
// Explicit zero seed/wear must use this API; InitializeAttributes skips zeros.
inline constexpr std::uint32_t SetAttributeByName = 0x11A3100;
inline constexpr std::array<unsigned char, 20> SetAttributePrologue{
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,0x48,
    0x81,0xC1,0x08,0x02,0x00,0x00,0xE8,0x1B,0xFC,0xFF};
inline constexpr std::uint32_t HudModelArms = 0x1DD8;
inline constexpr std::uint32_t SetModel = 0x964650;
inline constexpr std::uint32_t UpdateSubclass = 0x2089A0;
inline constexpr std::uint32_t ResourceSystem = 0x255A0B0;
inline constexpr std::array<unsigned char, 20> SetModelPrologue{
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,0x4C,
    0x8B,0xC2,0x48,0x8B,0x0D,0x4D,0x5A,0xBF,0x01,0x48};
inline constexpr std::array<unsigned char, 20> SubclassPrologue{
    0x4C,0x8B,0xDC,0x53,0x48,0x81,0xEC,0x90,0x01,0x00,
    0x00,0x48,0x8B,0x41,0x10,0x48,0x8B,0xD9,0x8B,0x50};
// C_BaseModelEntity::SetBodygroupByName(this, const char*, int): resolves the
// group index on the entity's model and is a no-op if the name is absent.
// Found by the SkinChangerCS2 call pattern E8 ?? ?? ?? ?? EB 0C 48 8B CF (one
// site, 0xC2A01C). Gloves need "first_or_third_person"=1 before reapplying.
inline constexpr std::uint32_t SetBodygroupByName = 0x963570;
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
inline constexpr std::uint32_t FindHudElement = 0xE811A0;
inline constexpr std::array<unsigned char, 20> FindHudElementPrologue{
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0x05,0x1B,
    0xE5,0x74,0x01,0x48,0x8B,0xD9,0x48,0x85,0xC0,0x74};
inline constexpr std::uint32_t ClearHudWeapon = 0xEAC740;
inline constexpr std::array<unsigned char, 20> ClearHudWeaponPrologue{
    0x4C,0x8B,0xDC,0x55,0x57,0x48,0x83,0xEC,0x48,0x48,
    0x63,0x41,0x68,0x48,0x8B,0xF9,0x48,0x63,0xEA,0x49};
inline constexpr std::uint32_t HudSelectionLocator = 0x1F32C50;
inline constexpr std::uint32_t HudElementLocator = 0x1F32D70;
inline constexpr std::uint32_t HudElementOffset = 0x98;
inline constexpr std::uint32_t HudRowCount = 0x50, HudRows = 0x58, HudRowStride = 72, HudRowHandle = 0x38;
// UpdateStatTrakModule(weapon, item): creates the C_StattrakModule entity
// (stattrak_module[_knife].vmdl) when the weapon model supports it and the item
// has StatTrak, or removes it otherwise. The game only calls it while building
// the weapon, so a StatTrak set later needs this call. Traced from the only
// code that references stattrak_module.vmdl; callers pass weapon+0x12E0.
inline constexpr std::uint32_t UpdateStatTrakModule = 0x8016D0;
inline constexpr std::array<unsigned char, 20> StatTrakModulePrologue{
    0x48,0x89,0x5C,0x24,0x10,0x55,0x56,0x57,0x41,0x54,
    0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0x6C,0x24};
// UpdateKeychainModule(weapon, item, false): the keychain counterpart of the StatTrak module,
// called right after it by the weapon init 0x7FE930 (the only weapon caller). Reads the item's
// "keychain slot 0 id/seed", resolves the keychain definition and creates the
// C_KeychainModule entity, placed by "keychain slot 0 offset x/y/z" (0x78CEF0) projected
// onto the model's KeychainMarkup (0x78B990; fallback attachment hash 0x92E9B77B). An
// existing module with the same definition and seed is kept as is (returns at once, even if
// the offsets changed); a different one is destroyed first; id 0/unknown only destroys.
// The third argument is the inspect/preview path (tool preview item), false here.
inline constexpr std::uint32_t UpdateKeychainModule = 0x7FFB70;
inline constexpr std::array<unsigned char, 20> KeychainModulePrologue{
    0x44,0x88,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10,
    0x48,0x89,0x4C,0x24,0x08,0x55,0x53,0x56,0x57,0x41};
// FindKeychainModule(entity, &handle) -> bool: looks the "C_KeychainModule" child up in the
// entity's module table (0x802520, the same lookup UpdateKeychainModule uses); handle =
// 0xFFFFFFFF when none. Read-only; used for --status diagnostics.
inline constexpr std::uint32_t FindKeychainModule = 0x80A140;
inline constexpr std::array<unsigned char, 6> FindKeychainModulePrologue{0x40,0x53,0x48,0x83,0xEC,0x30};
// First-person (HUD) weapon: its per-frame attachment update 0x10D61C0 keeps its own copy of
// the charm, cloned from the world weapon's C_KeychainModule only while its "keychain" slot is
// empty, and never refreshed afterwards (seen in game: moving or removing the keychain left
// the first-person charm in place). The HUD entity links to its weapon by handle at +0x520;
// its attachment table is at +0x1328: FindOrAddAttachment(table, name, MurmurHash2(name), 0)
// returns the slot index, entries are 0x10 bytes (array pointer at +0x1330 when the flag
// word at +0x132C & 0x7FFFFFFF), copy handle at entry+0xC. The game clears a stale slot
// with UTIL_Remove (RemoveEntity) and handle 0xFFFFFFFF; the next frame clones it again.
inline constexpr std::uint32_t FindOrAddAttachment = 0x10C6990;
inline constexpr std::array<unsigned char, 16> FindOrAddAttachmentPrologue{
    0x48,0x89,0x5C,0x24,0x18,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xEC,0x20,0x49,0x8B};
inline constexpr std::uint32_t RemoveEntity = 0xA1B0C0;
inline constexpr std::array<unsigned char, 16> RemoveEntityPrologue{
    0x48,0x83,0xEC,0x28,0x48,0x85,0xC9,0x0F,0x84,0xA7,0x00,0x00,0x00,0x48,0x8B,0x51};
inline constexpr std::uint32_t HudWeaponLink = 0x520, HudAttachments = 0x1328, HudAttachmentFlags = 0x132C,
                               HudAttachmentArray = 0x1330, HudAttachmentStride = 0x10, HudAttachmentHandle = 0xC;
// The two conditions UpdateStatTrakModule checks, read here only for diagnostics:
// ModelKeyLookup(weapon, out, MurmurHash2("stattrak")) -> out[0] != 0 when the
// weapon model supports the module; ItemAttributeLookup(item, &value) is the
// "kill eater" attribute lookup (string at 0x1CEEEE8).
inline constexpr std::uint32_t ModelKeyLookup = 0x952BA0;
inline constexpr std::array<unsigned char, 20> ModelKeyLookupPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20,
    0x48,0x8B,0x89,0x30,0x03,0x00,0x00,0x41,0x8B,0xD8};
inline constexpr std::uint32_t KillEaterLookup = 0x11898E0;
inline constexpr std::array<unsigned char, 20> KillEaterLookupPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,
    0x57,0x48,0x83,0xEC,0x40,0x44,0x8B,0x05,0xE2,0xEC};
inline constexpr std::uint32_t StatTrakModelKey = 0xC8D7255E; // MurmurHash2("stattrak", 0x31415926)
// UpdateKeychainModule's first check: ModelKeyLookup(weapon, out, KeychainModelKey) must be
// non-zero, or it only removes an existing module.
inline constexpr std::uint32_t KeychainModelKey = 0x0AA5272A; // MurmurHash2("keychain", 0x31415926)
inline constexpr std::uint32_t RegenerateSkins = 0x829E50;
// BuildStickers(weapon, item, false, hidePlacement, nullptr): rebuilds the weapon's
// sticker decals from the item's "sticker slot N ..." attributes. With hidePlacement
// = true every sticker sits on its slot's default position from the weapon model.
// It returns at once while weapon+0xAB0 or +0xAC8 > 0 (InvalidateMaterials clears them).
inline constexpr std::uint32_t BuildStickers = 0x7FEF20;
inline constexpr std::uint32_t StickerGateA = 0xAB0, StickerGateB = 0xAC8;
// Diagnostics only (read-only calls the builder itself makes, 1.42.0.1):
// - StickerWeaponCheck(weapon) != 0 is the entry check of BuildStickers and of the
//   sticker list builder 0x7880C0.
// - the item's vtable slot 7 (+0x38) is GetStickerAttributeInt(item, slot, attr, default);
//   attr 0 is "sticker slot N id".
// - ItemSchema() + FindStickerKit(schema, id) is how the list builder resolves a kit.
// RegenerateSkins walks two entity classes with filters bool f(void*, entity). The class of
// EntityFilterA (local weapons match it, seen in game) gets InvalidateMaterials +
// RebuildWeapon(entity, false); the other class gets InvalidateMaterials + BuildStickers.
// RebuildWeapon(weapon, bool) resets the weapon's sticker cache at +0x1AC0 (move-assign from
// an empty one, 0x7FC6E0) and calls BuildStickers(weapon, item, bool, +0x1B60, weapon+0x1AC0).
// +0x1B60 is set from 0xDADAD0(item): 1 when the item is not the local user's, which drops
// custom placement. RefreshWeapon(weapon, flags) calls RebuildWeapon(weapon, 0) on flags & 1.
// C_EnvSky (schema of the installed client.dll; m_hSkyMaterialLightingOnly 0x10A0 and
// m_vTintColor 0x10AC checked in the registration code): m_hSkyMaterial is a
// CStrongHandle<IMaterial2> (resource binding pointer).
inline constexpr std::uint32_t EnvSkyMaterial = 0x1098;
// C_EnvSky::SkyStateChanged, the network change callback the entity system binds by name
// (registration 0x26F3A0 -> thunk 0x27F7E0): loads this+0x338 and, when present, tail-calls
// 0x1DB360, which queues every scene object of the sky for an update.
inline constexpr std::uint32_t SkyStateChanged = 0xAFE7B0;
// materialsystem2.dll "VMaterialSystem2_001" (CreateInterface), vtable slot 14:
// FindOrCreateFromResource(this, binding* out, const char* name): resource name typed 'vmat',
// then the resource system's slot 0x278; *out = the material's strong-handle binding.
// The slot's prologue is checked in memory before every use (materialsystem2 is not part of
// the image validation above).
// (client's ResourceSystem global above is host.dll's CGameModelInfo: models only.)
// resourcesystem.dll CResourceSystem ("ResourceSystem013") slot 41: BlockingLoadResourceByNameIntoJustInTimeManifest
// (this, const CBufferString* name, owner). FindOrCreateFromResource only finds resources
// already loaded (otherwise "requested but is not in the system" and a placeholder that drew
// grey clouds in game); this loads the .vmat first. Prologue checked in memory before use.
inline constexpr unsigned ResourceBlockingLoadSlot = 41;
inline constexpr std::array<unsigned char, 20> ResourceBlockingLoadPrologue{
    0x40,0x53,0x55,0x57,0x48,0x81,0xEC,0x80,0x00,0x00,0x00,0x48,0x8B,0x01,0x49,0x8B,
    0xE8,0x48,0x8B,0xFA};
inline constexpr unsigned MaterialFindOrCreateSlot = 14;
inline constexpr std::array<unsigned char, 20> MaterialFindOrCreatePrologue{
    0x4C,0x8B,0xDC,0x49,0x89,0x5B,0x08,0x49,0x89,0x73,0x10,0x57,0x48,0x81,0xEC,0x00,
    0x01,0x00,0x00,0x33};
// The resource name both calls really take is 0xE0 bytes: CBufferString with 0xC8 inline chars
// (flags 0xC00000C8), the name hash at +0xD0 and the type at +0xD8. materialsystem2 0x840A0
// fills it (this = name, path, type 'vmat' = 0x74616D76); FindOrCreateFromResource uses it.
// Slot 51 GetResourceStatus(this, name): 3 = RESOURCE_STATUS_RESIDENT, the state the engine's
// own blocking load asserts. A sky is only written after this reports 3: a legacy .vmat that
// fails to load would otherwise render as the error material (FATAL, content marked corrupt).
inline constexpr std::uintptr_t MaterialResourceName = 0x840A0;
inline constexpr std::array<unsigned char, 20> MaterialResourceNamePrologue{
    0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,
    0xEC,0x30,0x8B,0x41};
inline constexpr std::uint32_t ResourceTypeMaterial = 0x74616D76; // 'vmat'
inline constexpr unsigned ResourceStatusSlot = 51;
inline constexpr std::array<unsigned char, 17> ResourceStatusPrologue{
    0x48,0x8B,0x01,0x48,0x8B,0x92,0xD0,0x00,0x00,0x00,0x48,0xFF,0xA0,0x90,0x01,0x00,0x00};
inline constexpr int ResourceStatusResident = 3;
inline constexpr std::array<unsigned char, 16> SkyStateChangedPrologue{
    0x48,0x8B,0x89,0x38,0x03,0x00,0x00,0x48,0x85,0xC9,0x0F,0x85,0xA0,0xCB,0x6D,0xFF};
// weapon+0x1B60 (byte): RebuildWeapon passes it to BuildStickers as "hide custom placement"
// (the list builder 0x7880C0 then skips "sticker slot N rotation/offset x/offset y"). The
// weapon's init sets it to 1 when 0xDADAD0(item) says the item is not the local user's,
// which is the case for every weapon here; 0 lets the placement attributes apply.
inline constexpr std::uint32_t StickerPlacementFlag = 0x1B60;
inline constexpr std::uint32_t EntityFilterA = 0x825530;
inline constexpr std::array<unsigned char, 20> EntityFilterAPrologue{
    0x48,0x8B,0x42,0x10,0x48,0x8B,0x0D,0x3D,0xDB,0xC9,
    0x01,0x48,0x8B,0x40,0x08,0x48,0x3B,0xC1,0x75,0x03};
inline constexpr std::uint32_t RebuildWeapon = 0x802230;
inline constexpr std::array<unsigned char, 20> RebuildWeaponPrologue{
    0x40,0x55,0x56,0x41,0x57,0x48,0x8D,0x6C,0x24,0xB9,
    0x48,0x81,0xEC,0xD0,0x00,0x00,0x00,0x48,0x8B,0x05};
// StickerLegacyTest(weapon): true when the weapon's "body" bodygroup choice name contains
// "_legacy". BuildStickers uses it (via 0x78C740) to pick each slot's default position from
// the model's StickerMarkup entries (Index, LegacyModel, Offset, Rotation, Scale). It does
// not look at the mesh group mask.
inline constexpr std::uint32_t StickerLegacyTest = 0x78CE30;
inline constexpr std::array<unsigned char, 20> StickerLegacyTestPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,
    0x57,0x48,0x83,0xEC,0x30,0x48,0x8B,0xD9,0x48,0x85};
inline constexpr std::uint32_t StickerWeaponCheck = 0x21C320;
inline constexpr std::uint32_t ItemSchema = 0x1190890;
inline constexpr std::uint32_t FindStickerKit = 0x1139930;
inline constexpr std::array<unsigned char, 20> BuildStickersPrologue{
    0x48,0x85,0xC9,0x0F,0x84,0x8F,0x08,0x00,0x00,0x55,
    0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x8D,0xAC,0x24};
// Current C_CSWeaponBase update callback (Deagle vtable slot 113). Calls the
// base data-change handler, refreshes materials when flags&1, then notifies HUD.
// Upstream slot 110 belongs to a different method in this installed build.
inline constexpr std::uint32_t RefreshWeapon = 0x81FA40;
// regenerate_weapon_skins invalidates CBaseModelEntity's material component
// before rebuilding. Limit that operation to the changed local weapon; its
// RefreshWeapon callback also updates the bound first-person model.
inline constexpr std::uint32_t MaterialComponent = 0x610;
inline constexpr std::uint32_t InvalidateMaterials = 0x14E8FF0;
inline constexpr std::array<unsigned char, 20> InvalidateMaterialsPrologue{
    0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,
    0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x56,0x41,0x57};
inline constexpr std::array<unsigned char, 20> RefreshWeaponPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20,
    0x8B,0xDA,0x48,0x8B,0xF9,0xE8,0xCC,0x59,0x13,0x00};
// CSkeletonInstance::SetMeshGroupMask(this, uint64): compares modelState+0x208,
// notifies its owner, then updates the renderer. Do not replace with a raw store.
inline constexpr std::uint32_t SetMeshGroupMask = 0xABDBF0;
inline constexpr std::array<unsigned char, 20> MeshPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,
    0x57,0x48,0x83,0xEC,0x20,0x48,0x8D,0x99,0x40,0x01};
inline constexpr std::array<unsigned char, 20> AttributePrologue{
    0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,
    0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xEC,0x30};
inline constexpr std::array<unsigned char, 20> RegeneratePrologue{
    0x48,0x83,0xEC,0x78,0xE8,0x97,0xD9,0xCA,0x00,0x48,
    0x85,0xC0,0x0F,0x84,0x3A,0x01,0x00,0x00,0x48,0x8B};
// ---- Chams: the pawn's scene object updater and the scene object attributes it fills --------------
// Found with the Osiris Windows patterns (research/Osiris/Source/MemoryPatterns), each matching exactly
// once in 1.42.0.1 client.dll / scenesystem.dll, then checked in the live process on 2026-11-28:
// pawn + 0x1E20 points at a {parameter = pawn, function} record whose function is client + 0xC99960,
// the pawn's own per-frame scene object update (it also writes the spawn-invulnerability attributes
// when the game's immunity cvar gate allows, which is why writing m_bGunGameImmunity alone does
// nothing). Chams swap that record's function pointer for one that calls the original, then writes
// the same two attributes ("SpawnInvulnerability" and "InvulnerabilityColor") with our values.
// Only a data pointer in the game's per-entity record is changed; no code is patched.
inline constexpr std::uint32_t PawnSceneUpdater = 0xC99960;
inline constexpr std::array<unsigned char, 20> PawnSceneUpdaterPrologue{
    0x48,0x8B,0xC4,0x55,0x41,0x57,0x48,0x8D,0xA8,0xE8,
    0xFD,0xFF,0xFF,0x48,0x81,0xEC,0x08,0x03,0x00,0x00};
// void(float** attributes, uint32 nameHash, const float value[4]): the attribute store the updater uses.
inline constexpr std::uint32_t SetSceneObjectAttributeFloat4 = 0x16A960;
inline constexpr std::array<unsigned char, 20> SetSceneAttributePrologue{
    0x48,0x89,0x6C,0x24,0x10,0x48,0x89,0x74,0x24,0x18,
    0x57,0x48,0x83,0xEC,0x20,0x66,0x0F,0x6E,0xCA,0x49};
inline constexpr std::uint32_t PawnUpdaterRecord = 0x1E20;      // pawn field: pointer to the record
inline constexpr std::uint32_t UpdaterRecordParameter = 0x0, UpdaterRecordFunction = 0x8, UpdaterRecordSceneObject = 0x20;
inline constexpr std::uint32_t PawnRenderComponent = 0x338;     // pawn field: pointer
inline constexpr std::uint32_t RenderUpdaterCount = 0x38;       // CUtlVector<record*>: int size, then pointer to the array at +0x40
inline constexpr std::uint32_t RenderUpdaterArray = 0x40;
inline constexpr std::uint32_t SceneObjectRenderFlags = 0x80;   // uint64
inline constexpr std::uint32_t SceneObjectAttributes = 0xA8;    // pointer; the store takes this pointer
inline constexpr std::uint64_t SceneFlagViewmodel = 1ull << 8, SceneFlagFirstPersonCulled = 1ull << 50;
inline constexpr std::uint32_t HashSpawnInvulnerability = 0x244EC9B0;  // murmur2 "SpawnInvulnerability", as the updater passes it
inline constexpr std::uint32_t HashInvulnerabilityColor = 0xB2CAF4DF;  // murmur2 "InvulnerabilityColor"
} // namespace cs2::build14201
