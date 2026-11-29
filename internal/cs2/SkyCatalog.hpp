#pragma once
#include <cstdint>
#include <iterator>

namespace cs2 {
// Sky materials shipped in pak01 (materials/skybox/*.vmat_c, CS2 1.42.0.1). Id 0 = the map's
// own sky. Ids are stored in OfflineSkins.ini ([Sky] Id=), so never reuse or renumber them.
struct SkyBox { std::uint16_t id; const wchar_t* name; const char* path; };
inline constexpr SkyBox SkyCatalog[] = {
    {1, L"Dust II", "materials/skybox/sky_de_dust2.vmat"},
    {2, L"Mirage", "materials/skybox/sky_de_mirage.vmat"},
    {3, L"Nuke", "materials/skybox/sky_de_nuke.vmat"},
    {4, L"Overpass", "materials/skybox/sky_de_overpass_01.vmat"},
    {5, L"Train", "materials/skybox/sky_de_train03.vmat"},
    {6, L"Vertigo", "materials/skybox/sky_de_vertigo.vmat"},
    {7, L"Anubis", "materials/skybox/sky_de_annubis.vmat"},
    {8, L"Aztec", "materials/skybox/sky_hr_aztec_02.vmat"},
    {9, L"Inferno", "materials/skybox/test/s2_de_inferno_sky01.vmat"},
    {10, L"Italy", "materials/skybox/cs_italy_s2_skybox_2.vmat"},
    {11, L"Office", "materials/skybox/cs_office_45_0.vmat"},
    {12, L"Cobblestone (pôr do sol)", "materials/skybox/sky_cbble_sunset.vmat"},
    {13, L"Dia claro", "materials/skybox/sky_cs15_daylight01_hdr.vmat"},
    {14, L"Nublado", "materials/skybox/sky_csgo_cloudy01.vmat"},
    // 15 (rush_cloudy_01a) e 19 (convoy_sky) foram retirados: sao recursos de um compilador
    // antigo que o jogo nao carrega ("unrecognized resource type"); renderizar o ceu com eles
    // da FATAL ERROR "error material" e marca os arquivos como corrompidos na Steam.
    // Os ids ficam reservados: um INI com 15/19 volta ao ceu original.
    {16, L"Encoberto", "materials/skybox/sky_overcast_01.vmat"},
    {17, L"Noite chuvosa", "materials/skybox/sky_rain_night_01.vmat"},
    {18, L"Pôr do sol", "materials/skybox/light_test_sky_sunset_light.vmat"},
    {20, L"Baggage", "materials/skybox/sky_ar_baggage_01.vmat"},
    {21, L"Preto", "materials/skybox/sky_black.vmat"},
};
inline const SkyBox* FindSky(unsigned id) noexcept {
    for (const auto& sky : SkyCatalog) if (sky.id == id) return &sky;
    return nullptr;
}
inline constexpr std::size_t SkyCount = std::size(SkyCatalog);
} // namespace cs2
