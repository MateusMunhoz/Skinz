#pragma once
#include "../cs2/GloveCatalog.hpp"
#include "../cs2/AgentCatalog.hpp"
#include "../cs2/StatTrakAvailability.hpp"
#include "../cs2/KeychainCatalog.hpp"
#include "../cs2/WeaponPlacement.hpp"

namespace ui {
inline constexpr unsigned GloveSlot = 60000;
inline bool IsWearableSlot(unsigned slot) noexcept {
    return slot == GloveSlot || slot == cs2::AgentTSlot || slot == cs2::AgentCTSlot;
}
inline bool IsAgentSlot(unsigned slot) noexcept { return slot == cs2::AgentTSlot || slot == cs2::AgentCTSlot; }
inline instrumentation::ItemProfile DefaultEquipmentProfile(unsigned slot) noexcept {
    instrumentation::ItemProfile profile{false};
    if (slot == 42) { profile.knifeDefinition = 507; profile.legacyModel = false; }
    if (slot == GloveSlot) { profile.knifeDefinition = 5030; profile.paintKit = 10038; profile.wear = 0.06f; profile.legacyModel = false; }
    if (IsAgentSlot(slot)) { profile.wear = 0; profile.legacyModel = false; }
    return profile;
}
inline const cs2::CatalogSkin* FindEquipmentSkin(unsigned definition, int paint) noexcept {
    if (definition >= 60001) return cs2::FindAgentSkin(definition, paint);
    if (cs2::FindGloveModel(definition)) return cs2::FindGloveSkin(definition, paint);
    return cs2::FindSkin(definition, paint);
}
// Posicao livre de adesivos e chaveiro: toda arma de fogo cujo modelo tem a marcacao
// (WeaponMarkup.hpp). Facas, luvas e agentes nao tem.
inline bool SupportsStickerPlacement(unsigned slot) noexcept {
    return !cs2::IsKnife(slot) && !IsWearableSlot(slot) && cs2::FindWeaponMarkup(slot);
}
inline bool SupportsKeychain(unsigned slot) noexcept {
    return !cs2::IsKnife(slot) && !IsWearableSlot(slot) && cs2::SupportsKeychain(cs2::FindMarkup(slot, false));
}
inline bool NormalizeEquipment(unsigned slot, instrumentation::ItemProfile& profile) noexcept {
    if (!SupportsStickerPlacement(slot)) profile.placements = {};
    for (std::size_t sticker = 0; sticker < profile.stickers.size(); ++sticker)
        if (!profile.stickers[sticker]) profile.placements[sticker] = {};
    for (std::size_t sticker = 0; sticker < profile.stickerWear.size(); ++sticker) {
        auto& scrape = profile.stickerWear[sticker];
        scrape = profile.stickers[sticker] && std::isfinite(scrape) ? std::clamp(scrape, 0.0f, 1.0f) : 0.0f;
    }    if (!SupportsKeychain(slot) || (profile.keychain.id && !cs2::FindKeychain(profile.keychain.id))) profile.keychain = {};
    if (!profile.keychain.id) profile.keychain = {};
    if (slot == GloveSlot) {
        const auto* skin = cs2::FindGloveSkin(profile.knifeDefinition, profile.paintKit);
        if (!skin || !profile.Valid()) return false;
        profile.wear = std::clamp(profile.wear, skin->minWear, skin->maxWear);
        profile.legacyModel = false;
        profile.statTrak = -1; profile.stickers = {};
        return true;
    }
    if (IsAgentSlot(slot)) {
        if (!cs2::FindAgentSkin(slot, profile.paintKit)) return false;
        profile.wear = 0; profile.seed = 0; profile.statTrak = -1;
        profile.knifeDefinition = 0; profile.legacyModel = false; profile.stickers = {};
        return true;
    }
    if (cs2::IsKnife(slot)) profile.stickers = {}; // facas nao tem slots de adesivo
    if (!cs2::NormalizeSkin(slot, profile)) return false;
    // Limites do modelo escolhido pela skin (novo/antigo): perfis antigos do INI tambem.
    if (const auto* markup = cs2::FindMarkup(slot, profile.legacyModel)) {
        for (std::size_t sticker = 0; sticker < profile.placements.size(); ++sticker)
            profile.placements[sticker] = cs2::ClampStickerPlacement(markup, sticker, profile.placements[sticker]);
        if (profile.keychain.id) profile.keychain = cs2::ClampKeychain(markup, profile.keychain);
    }
    // StatTrak so em skins que existem como StatTrak (perfis antigos do INI incluidos).
    const auto weapon = cs2::IsKnife(slot) ? profile.knifeDefinition : slot;
    if (!cs2::HasStatTrakVersion(weapon, profile.paintKit)) profile.statTrak = -1;
    return true;
}
template<class F> inline void ForEachEquipmentSkin(F callback) {
    for (const auto& skin : cs2::SkinCatalog) callback(skin);
    for (const auto& skin : cs2::GloveCatalog) callback(skin);
    for (const auto& skin : cs2::AgentCatalog) callback(skin);
}
} // namespace ui
