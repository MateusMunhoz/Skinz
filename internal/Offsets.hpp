#pragma once

#include <cstddef>
#include <cstdint>

// C++17 | CS2 / Source 2 | client.dll
// Fonte: offsets.hpp e schemas.hpp em C:/Users/mateu/Downloads/offsets/cpp.
// Campos do dump 14197 reconferidos nos metadados de schema das builds 14198 e 14199.
// Globais reconferidas estaticamente em client.dll em 2026-11-18; em 14199 (2026-11-19)
// a secao .data nao mudou (dwEntityList com 475 referencias no mesmo RVA).
// Em 14200 (2026-11-20) a .data deslocou: +0x580 perto de 0x255x (construtor estatico em
// 0xD966C) e +0xF30 perto de 0x270x (475 referencias e o padrao de escrita de dwEntityList).
// Em 14201 (2026-11-23) a .data deslocou +0x7000 por igual (ResourceSystem, HUD, TLS, construtor
// estatico 0xD966C e dwEntityList com as mesmas 475 referencias).
// Uma nova build exige conferir novamente os offsets.
namespace Offsets {

// Enderecos absolutos em tempo de execucao; offsets abaixo sao deslocamentos.
using Address = std::uintptr_t;

namespace Globals {
namespace client_dll {

// Relativos ao endereco base de client.dll (RVA), nao enderecos absolutos.
inline constexpr std::ptrdiff_t dwLocalPlayerPawn = 0x255EAB8;
inline constexpr std::ptrdiff_t dwEntityList = 0x27145B0;
// Combined view-projection, row-major 4x4 floats (see EspMath.hpp). Not in the 14197 dump's shifted
// image: found in the live 14201 process on 2026-11-28 (dump value 0x2559640 + 0xAD90, the
// .data shift of the neighbouring globals), checked by w = 0 at the camera position and by
// projecting live bots onto their on-screen positions.
inline constexpr std::ptrdiff_t dwViewMatrix = 0x25643D0;

} // namespace client_dll
} // namespace Globals

namespace Schema {
namespace client_dll {

// Cada campo e relativo ao inicio de uma instancia da classe indicada.
namespace C_BasePlayerPawn {
inline constexpr std::ptrdiff_t m_pWeaponServices = 0x12F0; // CPlayer_WeaponServices*
} // namespace C_BasePlayerPawn

namespace CPlayer_WeaponServices {
inline constexpr std::ptrdiff_t m_hMyWeapons = 0x48; // C_NetworkUtlVectorBase<CHandle<C_BasePlayerWeapon>>
inline constexpr std::ptrdiff_t m_hActiveWeapon = 0x60; // CHandle<C_BasePlayerWeapon>, nao ponteiro
} // namespace CPlayer_WeaponServices

// Glow and player-state fields below: read on 2026-11-28 from the schema field table of the
// installed client.dll (timestamp 0x6B04B843, build 14201), not from the older dump. File layout
// of an entry: name pointer, type pointer, int32 offset. Class-relative, not RVAs.
namespace C_BaseEntity {
inline constexpr std::ptrdiff_t m_pGameSceneNode = 0x330; // CGameSceneNode* (a CSkeletonInstance for players)
inline constexpr std::ptrdiff_t m_iHealth = 0x34C;   // int32
inline constexpr std::ptrdiff_t m_lifeState = 0x354; // uint8; 0 = alive (Source convention, unverified here)
inline constexpr std::ptrdiff_t m_iTeamNum = 0x3E7;  // uint8; 2 = T, 3 = CT
} // namespace C_BaseEntity

namespace C_BaseModelEntity {
inline constexpr std::ptrdiff_t m_Glow = 0xDE8;             // CGlowProperty embedded
inline constexpr std::ptrdiff_t m_flGlowBackfaceMult = 0xE40; // float32
} // namespace C_BaseModelEntity

namespace CGlowProperty {
inline constexpr std::ptrdiff_t m_fGlowColor = 0x8;     // Vector
inline constexpr std::ptrdiff_t m_iGlowType = 0x30;     // int32
inline constexpr std::ptrdiff_t m_iGlowTeam = 0x34;     // int32
inline constexpr std::ptrdiff_t m_nGlowRange = 0x38;    // int32
inline constexpr std::ptrdiff_t m_nGlowRangeMin = 0x3C; // int32
inline constexpr std::ptrdiff_t m_glowColorOverride = 0x40; // Color (4 bytes)
inline constexpr std::ptrdiff_t m_bGlowing = 0x51;      // bool
} // namespace CGlowProperty

namespace C_BasePlayerPawnEsp {
inline constexpr std::ptrdiff_t m_pItemServices = 0x12F8; // CPlayer_ItemServices* (CCSPlayer_ItemServices)
} // namespace C_BasePlayerPawnEsp

namespace C_CSPlayerPawn {
inline constexpr std::ptrdiff_t m_bIsScoped = 0x1ED0;     // bool
inline constexpr std::ptrdiff_t m_bIsDefusing = 0x1ED2;   // bool
inline constexpr std::ptrdiff_t m_ArmorValue = 0x1F00;    // int32
inline constexpr std::ptrdiff_t m_angEyeAngles = 0x3630;  // QAngle: pitch, yaw, roll (degrees)
inline constexpr std::ptrdiff_t m_entitySpottedState = 0x1EB8; // EntitySpottedState_t embedded (schema, 1.42.0.1)
} // namespace C_CSPlayerPawn

namespace EntitySpottedState_t {
inline constexpr std::ptrdiff_t m_bSpotted = 0x8;         // bool
inline constexpr std::ptrdiff_t m_bSpottedByMask = 0xC;  // uint32[2], one bit per player slot (Visibility.hpp)
} // namespace EntitySpottedState_t

namespace CCSPlayer_ItemServices {
inline constexpr std::ptrdiff_t m_bHasHelmet = 0x49; // bool
} // namespace CCSPlayer_ItemServices

namespace CBasePlayerController {
inline constexpr std::ptrdiff_t m_iszPlayerName = 0x6FC; // char[128]
} // namespace CBasePlayerController

namespace C_BasePlayerWeapon {
inline constexpr std::ptrdiff_t m_iClip1 = 0x1928; // int32
} // namespace C_BasePlayerWeapon

namespace CGameSceneNode {
inline constexpr std::ptrdiff_t m_vecAbsOrigin = 0xC8; // Vector, world
} // namespace CGameSceneNode

namespace CSkeletonInstance {
inline constexpr std::ptrdiff_t m_modelState = 0x140;
// Not a schema field: the bone array pointer inside CModelState, found in the live 14201 process
// on 2026-11-28 (modelState + 0x80, i.e. scene node + 0x1C0), 32-byte entries (EspMath.hpp).
inline constexpr std::ptrdiff_t boneArrayInModelState = 0x80;
inline constexpr std::ptrdiff_t boneEntryStride = 32;
} // namespace CSkeletonInstance

namespace C_EconEntity {
inline constexpr std::ptrdiff_t m_AttributeManager = 0x1290; // C_AttributeContainer embutido
inline constexpr std::ptrdiff_t m_nFallbackPaintKit = 0x18A8; // int32
inline constexpr std::ptrdiff_t m_nFallbackSeed = 0x18AC; // int32
inline constexpr std::ptrdiff_t m_flFallbackWear = 0x18B0; // float32
inline constexpr std::ptrdiff_t m_nFallbackStatTrak = 0x18B4; // int32
} // namespace C_EconEntity

namespace C_AttributeContainer {
inline constexpr std::ptrdiff_t m_Item = 0x50; // C_EconItemView embutido
} // namespace C_AttributeContainer

namespace C_EconItemView {
inline constexpr std::ptrdiff_t m_iItemDefinitionIndex = 0x1BA; // uint16
inline constexpr std::ptrdiff_t m_iItemIDHigh = 0x1D0; // uint32
} // namespace C_EconItemView

} // namespace client_dll
} // namespace Schema
} // namespace Offsets
