#pragma once

#include <cstddef>
#include <cstdint>

// C++17 | CS2 / Source 2 | client.dll
// Fonte: offsets.hpp e schemas.hpp no dump de offsets usado como base (pasta local, nao publicada).
// Campos do dump 14197 reconferidos nos metadados de schema das builds 14198 e 14199.
// Globais reconferidas estaticamente em client.dll em 2026-11-18; em 14199 (2026-11-19)
// a secao .data nao mudou (dwEntityList com 475 referencias no mesmo RVA).
// Em 14200 (2026-11-20) a .data deslocou: +0x580 perto de 0x255x (construtor estatico em
// 0xD966C) e +0xF30 perto de 0x270x (475 referencias e o padrao de escrita de dwEntityList).
// Em 14201 (2026-11-23) a .data deslocou +0x7000 por igual (ResourceSystem, HUD, TLS, construtor
// estatico 0xD966C e dwEntityList com as mesmas 475 referencias).
// Em 1.42.0.2 (2026-12-17) dwLocalPlayerPawn ficou igual (lido no jogo: C_CSPlayerPawn) e dwEntityList foi -0x20.
// Uma nova build exige conferir novamente os offsets.
namespace Offsets {

// Enderecos absolutos em tempo de execucao; offsets abaixo sao deslocamentos.
using Address = std::uintptr_t;

namespace Globals {
namespace client_dll {

// Relativos ao endereco base de client.dll (RVA), nao enderecos absolutos.
inline constexpr std::ptrdiff_t dwLocalPlayerPawn = 0x255EAB8;
inline constexpr std::ptrdiff_t dwEntityList = 0x2714590; // 0x27145B0 until 1.42.0.2 (2026-12-17); checked live: CCSPlayerController at index 1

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
