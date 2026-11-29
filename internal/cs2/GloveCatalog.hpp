#pragma once
#include "SkinCatalog.hpp"
#include <cmath>
namespace cs2 {
struct GloveModel { unsigned definition; const wchar_t* name; const char* path; };
inline constexpr GloveModel GloveModels[] = {
    {4725, L"Broken Fang Gloves", "agents/models/shared/arms/glove_brokenfang/glove_brokenfang.vmdl"},
    {5027, L"Bloodhound Gloves", "agents/models/shared/arms/glove_bloodhound/glove_bloodhound.vmdl"},
    {5030, L"Sport Gloves", "agents/models/shared/arms/glove_sporty/glove_sporty.vmdl"},
    {5031, L"Driver Gloves", "agents/models/shared/arms/glove_slick/glove_slick.vmdl"},
    {5032, L"Hand Wraps", "agents/models/shared/arms/glove_handwrap/glove_handwrap.vmdl"},
    {5033, L"Moto Gloves", "agents/models/shared/arms/glove_motorcycle/glove_motorcycle.vmdl"},
    {5034, L"Specialist Gloves", "agents/models/shared/arms/glove_specialist/glove_specialist.vmdl"},
    {5035, L"Hydra Gloves", "agents/models/shared/arms/glove_hydra/glove_hydra.vmdl"},
};
inline constexpr CatalogSkin GloveCatalog[] = {
    {4725, 10085, L"Broken Fang Gloves | Jade", false, 0.06f, 0.8f},
    {4725, 10086, L"Broken Fang Gloves | Yellow-banded", false, 0.06f, 0.8f},
    {4725, 10087, L"Broken Fang Gloves | Needle Point", false, 0.06f, 0.8f},
    {4725, 10088, L"Broken Fang Gloves | Unhinged", false, 0.06f, 0.8f},
    {5027, 10006, L"Bloodhound Gloves | Charred", false, 0.06f, 0.8f},
    {5027, 10007, L"Bloodhound Gloves | Snakebite", false, 0.06f, 0.8f},
    {5027, 10008, L"Bloodhound Gloves | Bronzed", false, 0.06f, 0.8f},
    {5027, 10039, L"Bloodhound Gloves | Guerrilla", false, 0.06f, 0.8f},
    {5030, 1405, L"Sport Gloves | Violet Beadwork", false, 0.06f, 0.8f},
    {5030, 1406, L"Sport Gloves | Frosty", false, 0.06f, 0.8f},
    {5030, 1407, L"Sport Gloves | Blaze", false, 0.06f, 0.8f},
    {5030, 1408, L"Sport Gloves | Creme Pinstripe", false, 0.06f, 0.8f},
    {5030, 1409, L"Sport Gloves | Red Racer", false, 0.06f, 0.8f},
    {5030, 1410, L"Sport Gloves | Ultra Violent", false, 0.06f, 0.8f},
    {5030, 1417, L"Sport Gloves | Occult", false, 0.06f, 0.8f},
    {5030, 10018, L"Sport Gloves | Superconductor", false, 0.06f, 0.8f},
    {5030, 10019, L"Sport Gloves | Arid", false, 0.06f, 0.8f},
    {5030, 10037, L"Sport Gloves | Pandora's Box", false, 0.06f, 0.8f},
    {5030, 10038, L"Sport Gloves | Hedge Maze", false, 0.06f, 0.8f},
    {5030, 10045, L"Sport Gloves | Amphibious", false, 0.06f, 0.8f},
    {5030, 10046, L"Sport Gloves | Bronze Morph", false, 0.06f, 0.8f},
    {5030, 10047, L"Sport Gloves | Omega", false, 0.06f, 0.8f},
    {5030, 10048, L"Sport Gloves | Vice", false, 0.06f, 0.8f},
    {5030, 10073, L"Sport Gloves | Slingshot", false, 0.06f, 0.8f},
    {5030, 10074, L"Sport Gloves | Big Game", false, 0.06f, 0.8f},
    {5030, 10075, L"Sport Gloves | Scarlet Shamagh", false, 0.06f, 0.8f},
    {5030, 10076, L"Sport Gloves | Nocts", false, 0.06f, 0.8f},
    {5031, 1398, L"Driver Gloves | Wave Chaser", false, 0.06f, 0.8f},
    {5031, 1399, L"Driver Gloves | Brocade Crane", false, 0.06f, 0.8f},
    {5031, 1400, L"Driver Gloves | Brocade Flowers", false, 0.06f, 0.8f},
    {5031, 1401, L"Driver Gloves | Dragon Fists", false, 0.06f, 0.8f},
    {5031, 1402, L"Driver Gloves | Garden", false, 0.06f, 0.8f},
    {5031, 1404, L"Driver Gloves | Seigaiha", false, 0.06f, 0.8f},
    {5031, 1412, L"Driver Gloves | Plum Quill", false, 0.06f, 0.8f},
    {5031, 1439, L"Driver Gloves | Hand Sweaters", false, 0.06f, 0.8f},
    {5031, 10013, L"Driver Gloves | Lunar Weave", false, 0.06f, 0.8f},
    {5031, 10015, L"Driver Gloves | Convoy", false, 0.06f, 0.8f},
    {5031, 10016, L"Driver Gloves | Crimson Weave", false, 0.06f, 0.8f},
    {5031, 10040, L"Driver Gloves | Diamondback", false, 0.06f, 0.8f},
    {5031, 10041, L"Driver Gloves | King Snake", false, 0.06f, 0.8f},
    {5031, 10042, L"Driver Gloves | Imperial Plaid", false, 0.06f, 0.8f},
    {5031, 10043, L"Driver Gloves | Overtake", false, 0.06f, 0.8f},
    {5031, 10044, L"Driver Gloves | Racing Green", false, 0.06f, 0.8f},
    {5031, 10069, L"Driver Gloves | Rezan the Red", false, 0.06f, 0.8f},
    {5031, 10070, L"Driver Gloves | Snow Leopard", false, 0.06f, 0.8f},
    {5031, 10071, L"Driver Gloves | Queen Jaguar", false, 0.06f, 0.8f},
    {5031, 10072, L"Driver Gloves | Black Tie", false, 0.06f, 0.8f},
    {5032, 10009, L"Hand Wraps | Leather", false, 0.06f, 0.8f},
    {5032, 10010, L"Hand Wraps | Spruce DDPAT", false, 0.06f, 0.8f},
    {5032, 10021, L"Hand Wraps | Slaughter", false, 0.06f, 0.8f},
    {5032, 10036, L"Hand Wraps | Badlands", false, 0.06f, 0.8f},
    {5032, 10053, L"Hand Wraps | Cobalt Skulls", false, 0.06f, 0.8f},
    {5032, 10054, L"Hand Wraps | Overprint", false, 0.06f, 0.8f},
    {5032, 10055, L"Hand Wraps | Duct Tape", false, 0.06f, 0.8f},
    {5032, 10056, L"Hand Wraps | Arboreal", false, 0.06f, 0.8f},
    {5032, 10081, L"Hand Wraps | Desert Shamagh", false, 0.06f, 0.8f},
    {5032, 10082, L"Hand Wraps | Giraffe", false, 0.06f, 0.8f},
    {5032, 10083, L"Hand Wraps | Constrictor", false, 0.06f, 0.8f},
    {5032, 10084, L"Hand Wraps | CAUTION!", false, 0.06f, 0.8f},
    {5033, 10024, L"Moto Gloves | Eclipse", false, 0.06f, 0.8f},
    {5033, 10026, L"Moto Gloves | Spearmint", false, 0.06f, 0.8f},
    {5033, 10027, L"Moto Gloves | Boom!", false, 0.06f, 0.8f},
    {5033, 10028, L"Moto Gloves | Cool Mint", false, 0.06f, 0.8f},
    {5033, 10049, L"Moto Gloves | POW!", false, 0.06f, 0.8f},
    {5033, 10050, L"Moto Gloves | Turtle", false, 0.06f, 0.8f},
    {5033, 10051, L"Moto Gloves | Transport", false, 0.06f, 0.8f},
    {5033, 10052, L"Moto Gloves | Polygon", false, 0.06f, 0.8f},
    {5033, 10077, L"Moto Gloves | Finish Line", false, 0.06f, 0.8f},
    {5033, 10078, L"Moto Gloves | Smoke Out", false, 0.06f, 0.8f},
    {5033, 10079, L"Moto Gloves | Blood Pressure", false, 0.06f, 0.8f},
    {5033, 10080, L"Moto Gloves | 3rd Commando Company", false, 0.06f, 0.8f},
    {5034, 1413, L"Specialist Gloves | Lime Polycam", false, 0.06f, 0.8f},
    {5034, 1414, L"Specialist Gloves | Blackbook", false, 0.06f, 0.8f},
    {5034, 1415, L"Specialist Gloves | Chocolate Chesterfield", false, 0.06f, 0.8f},
    {5034, 1416, L"Specialist Gloves | Sunburst", false, 0.06f, 0.8f},
    {5034, 1437, L"Specialist Gloves | Big Swell", false, 0.06f, 0.8f},
    {5034, 1438, L"Specialist Gloves | Pillow Punchers", false, 0.06f, 0.8f},
    {5034, 1440, L"Specialist Gloves | Cloud Chaser", false, 0.06f, 0.8f},
    {5034, 10030, L"Specialist Gloves | Forest DDPAT", false, 0.06f, 0.8f},
    {5034, 10033, L"Specialist Gloves | Crimson Kimono", false, 0.06f, 0.8f},
    {5034, 10034, L"Specialist Gloves | Emerald Web", false, 0.06f, 0.8f},
    {5034, 10035, L"Specialist Gloves | Foundation", false, 0.06f, 0.8f},
    {5034, 10061, L"Specialist Gloves | Crimson Web", false, 0.06f, 0.8f},
    {5034, 10062, L"Specialist Gloves | Buckshot", false, 0.06f, 0.8f},
    {5034, 10063, L"Specialist Gloves | Fade", false, 0.06f, 0.8f},
    {5034, 10064, L"Specialist Gloves | Mogul", false, 0.06f, 0.8f},
    {5034, 10065, L"Specialist Gloves | Marble Fade", false, 0.06f, 0.8f},
    {5034, 10066, L"Specialist Gloves | Lt. Commander", false, 0.06f, 0.8f},
    {5034, 10067, L"Specialist Gloves | Tiger Strike", false, 0.06f, 0.8f},
    {5034, 10068, L"Specialist Gloves | Field Agent", false, 0.06f, 0.8f},
    {5035, 10057, L"Hydra Gloves | Emerald", false, 0.06f, 0.8f},
    {5035, 10058, L"Hydra Gloves | Mangrove", false, 0.06f, 0.8f},
    {5035, 10059, L"Hydra Gloves | Rattler", false, 0.06f, 0.8f},
    {5035, 10060, L"Hydra Gloves | Case Hardened", false, 0.06f, 0.8f},
};
inline const GloveModel* FindGloveModel(unsigned definition) noexcept {
    for (const auto& model : GloveModels) if (model.definition == definition) return &model;
    return nullptr;
}
inline const CatalogSkin* FindGloveSkin(unsigned definition, int paint) noexcept {
    const auto key = std::pair<unsigned, int>{definition, paint};
    const auto* first = std::begin(GloveCatalog); const auto* last = std::end(GloveCatalog);
    const auto* found = std::lower_bound(first, last, key, [](const CatalogSkin& skin, const auto& value) {
        return std::pair<unsigned, int>{skin.weapon, skin.paint} < value;
    });
    return found != last && found->weapon == definition && found->paint == paint ? found : nullptr;
}
struct GloveProfile {
    bool enabled = false;
    std::uint16_t definition = 5030;
    std::int32_t paint = 10038;
    float wear = 0.01f;
    std::int32_t seed = 0;
};
inline bool NormalizeGloveProfile(GloveProfile& profile) noexcept {
    const auto* skin = FindGloveSkin(profile.definition, profile.paint);
    if (!skin || !std::isfinite(profile.wear) || profile.seed < 0 || profile.seed > 1000) return false;
    profile.wear = std::clamp(profile.wear, skin->minWear, skin->maxWear);
    return true;
}
} // namespace cs2
