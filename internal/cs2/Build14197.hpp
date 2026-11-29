#pragma once
#include <array>
#include <cstdint>

// Verified against the installed Windows x64 1.41.9.7 binaries, 2026-11-14.
// Updating these values requires rechecking the ABI, not just the build number.
namespace cs2::build14197 {
inline constexpr std::uint32_t Revision = 14197;
inline constexpr std::uint32_t ClientTimestamp = 0x6AF4A59C;
inline constexpr std::uint32_t ClientImageSize = 0x298A000;
inline constexpr std::uint32_t EngineTimestamp = 0x6AF4A60D;
inline constexpr std::uint32_t EngineImageSize = 0xA0A000;
inline constexpr std::uint32_t BuildNumber = 0x6B2D18;
// engine2 CNetworkGameClient; cl_net_printsummary labels +0x29E as engine
// loopback. RTTI's zero-offset complete-object vtable is 0x5D0760. Read only.
inline constexpr std::uint32_t NetworkClient = 0x9AFB30;
inline constexpr std::uint32_t NetworkClientVtable = 0x5D0760;
inline constexpr std::uint32_t SignOnState = 0x230;
inline constexpr std::uint32_t EngineLoopback = 0x29E;
inline constexpr std::uint32_t LoopbackBranch = 0x6D437;
inline constexpr std::array<unsigned char, 20> LoopbackBranchBytes{
    0x38,0x9E,0x9E,0x02,0x00,0x00,0x74,0x17,0xFF,0x15,
    0x4B,0x25,0x4A,0x00,0x84,0xC0,0x0F,0x84,0x4F,0x01};
inline constexpr std::uint32_t ClientVtable = 0x1C5AA90;
inline constexpr std::uint32_t FrameStageNotify = 0xB628B0;
inline constexpr unsigned FrameStageSlot = 36;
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
// Native item initialization imports fallbacks into the attribute list. The
// regeneration callback was traced from the regenerate_weapon_skins command.
inline constexpr std::uint32_t InitializeAttributes = 0x113A920;
// Traced from InitializeAttributes: RCX=item, RDX=attribute name, XMM2=float.
// Explicit zero seed/wear must use this API; InitializeAttributes skips zeros.
inline constexpr std::uint32_t SetAttributeByName = 0x119C340;
inline constexpr std::array<unsigned char, 20> SetAttributePrologue{
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,0x48,
    0x81,0xC1,0x08,0x02,0x00,0x00,0xE8,0x1B,0xFC,0xFF};
inline constexpr std::uint32_t HudModelArms = 0x1DD8;
inline constexpr std::uint32_t SetModel = 0x95F8C0;
inline constexpr std::uint32_t UpdateSubclass = 0x208DE0;
inline constexpr std::uint32_t ResourceSystem = 0x254F4A0;
inline constexpr std::array<unsigned char, 20> SetModelPrologue{
    0x40,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0xD9,0x4C,
    0x8B,0xC2,0x48,0x8B,0x0D,0xCD,0xFB,0xBE,0x01,0x48};
inline constexpr std::array<unsigned char, 20> SubclassPrologue{
    0x4C,0x8B,0xDC,0x53,0x48,0x81,0xEC,0x90,0x01,0x00,
    0x00,0x48,0x8B,0x41,0x10,0x48,0x8B,0xD9,0x8B,0x50};
inline constexpr std::uint32_t RegenerateSkins = 0x825490;
// Current C_CSWeaponBase update callback (Deagle vtable slot 113). Calls the
// base data-change handler, refreshes materials when flags&1, then notifies HUD.
// Upstream slot 110 belongs to a different method in this installed build.
inline constexpr std::uint32_t RefreshWeapon = 0x81B080;
// regenerate_weapon_skins invalidates CBaseModelEntity's material component
// before rebuilding. Limit that operation to the changed local weapon; its
// RefreshWeapon callback also updates the bound first-person model.
inline constexpr std::uint32_t MaterialComponent = 0x610;
inline constexpr std::uint32_t InvalidateMaterials = 0x14E0A90;
inline constexpr std::array<unsigned char, 20> InvalidateMaterialsPrologue{
    0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,
    0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x56,0x41,0x57};
inline constexpr std::array<unsigned char, 20> RefreshWeaponPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x57,0x48,0x83,0xEC,0x20,
    0x8B,0xDA,0x48,0x8B,0xF9,0xE8,0xFC,0x55,0x13,0x00};
// CSkeletonInstance::SetMeshGroupMask(this, uint64): compares modelState+0x208,
// notifies its owner, then updates the renderer. Do not replace with a raw store.
inline constexpr std::uint32_t SetMeshGroupMask = 0xAB8670;
inline constexpr std::array<unsigned char, 20> MeshPrologue{
    0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,
    0x57,0x48,0x83,0xEC,0x20,0x48,0x8D,0x99,0x40,0x01};
inline constexpr std::array<unsigned char, 20> AttributePrologue{
    0x48,0x89,0x5C,0x24,0x10,0x48,0x89,0x6C,0x24,0x18,
    0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xEC,0x30};
inline constexpr std::array<unsigned char, 20> RegeneratePrologue{
    0x48,0x83,0xEC,0x78,0xE8,0xF7,0x9D,0xCA,0x00,0x48,
    0x85,0xC0,0x0F,0x84,0x3A,0x01,0x00,0x00,0x48,0x8B};
} // namespace cs2::build14197
