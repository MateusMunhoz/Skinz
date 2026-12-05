#pragma once
#include <cstdint>
namespace cs2 {
struct KnifeModel { unsigned definition; std::uint32_t subclass; const wchar_t* name; const char* path; };
inline constexpr KnifeModel KnifeModels[] = {
    {500, 3933374535u, L"Bayonet", "weapons/models/knife/knife_bayonet/weapon_knife_bayonet.vmdl"},
    {503, 3787235507u, L"Classic Knife", "weapons/models/knife/knife_css/weapon_knife_css.vmdl"},
    {505, 4046390180u, L"Flip Knife", "weapons/models/knife/knife_flip/weapon_knife_flip.vmdl"},
    {506, 2047704618u, L"Gut Knife", "weapons/models/knife/knife_gut/weapon_knife_gut.vmdl"},
    {507, 1731408398u, L"Karambit", "weapons/models/knife/knife_karambit/weapon_knife_karambit.vmdl"},
    {508, 1638561588u, L"M9 Bayonet", "weapons/models/knife/knife_m9/weapon_knife_m9.vmdl"},
    {509, 2282479884u, L"Huntsman Knife", "weapons/models/knife/knife_tactical/weapon_knife_tactical.vmdl"},
    {512, 3412259219u, L"Falchion Knife", "weapons/models/knife/knife_falchion/weapon_knife_falchion.vmdl"},
    {514, 2511498851u, L"Bowie Knife", "weapons/models/knife/knife_bowie/weapon_knife_bowie.vmdl"},
    {515, 1353709123u, L"Butterfly Knife", "weapons/models/knife/knife_butterfly/weapon_knife_butterfly.vmdl"},
    {516, 4269888884u, L"Shadow Daggers", "weapons/models/knife/knife_push/weapon_knife_push.vmdl"},
    {517, 1105782941u, L"Paracord Knife", "weapons/models/knife/knife_cord/weapon_knife_cord.vmdl"},
    {518, 275962944u, L"Survival Knife", "weapons/models/knife/knife_canis/weapon_knife_canis.vmdl"},
    {519, 1338637359u, L"Ursus Knife", "weapons/models/knife/knife_ursus/weapon_knife_ursus.vmdl"},
    {520, 3230445913u, L"Navaja Knife", "weapons/models/knife/knife_navaja/weapon_knife_navaja.vmdl"},
    {521, 3206681373u, L"Nomad Knife", "weapons/models/knife/knife_outdoor/weapon_knife_outdoor.vmdl"},
    {522, 2595277776u, L"Stiletto Knife", "weapons/models/knife/knife_stiletto/weapon_knife_stiletto.vmdl"},
    {523, 4029975521u, L"Talon Knife", "weapons/models/knife/knife_talon/weapon_knife_talon.vmdl"},
    {525, 365028728u, L"Skeleton Knife", "weapons/models/knife/knife_skeleton/weapon_knife_skeleton.vmdl"},
    {526, 3845286452u, L"Kukri Knife", "weapons/models/knife/knife_kukri/weapon_knife_kukri.vmdl"},
};
inline const KnifeModel* FindKnife(unsigned definition) noexcept {
    for (const auto& model : KnifeModels) if (model.definition == definition) return &model;
    return nullptr;
}
inline bool IsKnife(unsigned definition) noexcept { return definition == 42 || definition == 59 || (definition >= 500 && definition <= 526); }
}
