#pragma once
#include "../instrumentation/ItemPropertyManager.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace cs2 {
// The item's attribute array (count at +0x210, pointer at +0x218, 0x48 bytes per attribute,
// definition at +0x30, value at +0x34) read with ONE memory read instead of two per
// attribute: each read is a page-validation syscall, and this array is walked three times
// per weapon on every verification. Same bounds and failure rules as the per-field walk.
constexpr int MaxAttributes = 128;
constexpr std::size_t AttributeStride = 0x48;
using AttributeBytes = std::array<unsigned char, MaxAttributes * AttributeStride>;
inline bool ReadAttributeArray(const instrumentation::IMemory& memory, instrumentation::Address item,
    int minCount, AttributeBytes& buffer, std::int32_t& count) noexcept {
    using instrumentation::Address;
    if (!item || item > std::numeric_limits<Address>::max() - 0x220) return false;
    Address attributes = 0;
    count = 0;
    if (!memory.Read(item + 0x210, &count, sizeof(count)) || count < minCount || count > MaxAttributes ||
        !memory.Read(item + 0x218, &attributes, sizeof(attributes))) return false;
    if (!count) return true;
    if (!attributes || attributes > std::numeric_limits<Address>::max() - count * AttributeStride) return false;
    return memory.Read(attributes, buffer.data(), count * AttributeStride);
}
inline std::uint16_t AttributeDefinition(const AttributeBytes& buffer, int index) noexcept {
    std::uint16_t definition = 0;
    std::memcpy(&definition, buffer.data() + index * AttributeStride + 0x30, sizeof(definition));
    return definition;
}
inline std::uint32_t AttributeRaw(const AttributeBytes& buffer, int index) noexcept {
    std::uint32_t raw = 0;
    std::memcpy(&raw, buffer.data() + index * AttributeStride + 0x34, sizeof(raw));
    return raw;
}

// Cosmetic attribute selection follows SkinChangerCS2 (Lucas Zhang, MIT).
// See THIRD_PARTY_NOTICES.md. Storage is owned/updated by the native engine API.
inline bool CosmeticAttributesMatch(const instrumentation::IMemory& memory,
    instrumentation::Address item, const instrumentation::ItemProfile& profile) noexcept {
    AttributeBytes buffer;
    std::int32_t count = 0;
    if (!ReadAttributeArray(memory, item, 3, buffer, count)) return false;
    const std::array<float, 3> expected{static_cast<float>(profile.paintKit),
        static_cast<float>(profile.seed), profile.wear};
    unsigned found = 0;
    for (int i = 0; i < count; ++i) {
        const auto definition = AttributeDefinition(buffer, i);
        if (definition < 6 || definition > 8) continue;
        const auto index = definition - 6;
        const auto raw = AttributeRaw(buffer, i);
        float value = 0;
        std::memcpy(&value, &raw, sizeof(value));
        if ((found & (1u << index)) || !std::isfinite(value) || value != expected[index]) return false;
        found |= 1u << index;
    }
    return found == 7;
}

// Sticker ids on a weapon item match the profile ("sticker slot N id", definition
// 113 + 4N, integer bits; a missing attribute counts as 0). Without this, returning to
// an earlier sticker setup was treated as already applied and never rebuilt (seen in
// game: removing a sticker was ignored).
// anchors (opcional): "sticker slot N schema" esperado de cada slot com adesivo (Index de
// StickerMarkup; ver WeaponPlacement.hpp). Ausente no item conta como o proprio slot.
using StickerAnchors = std::array<std::int32_t, instrumentation::ItemProfile::StickerSlots>;
inline bool StickerAttributesMatch(const instrumentation::IMemory& memory,
    instrumentation::Address item, const instrumentation::ItemProfile& profile,
    const StickerAnchors* anchors = nullptr) noexcept {
    AttributeBytes buffer;
    std::int32_t count = 0;
    if (!ReadAttributeArray(memory, item, 0, buffer, count)) return false;
    constexpr std::size_t slots = instrumentation::ItemProfile::StickerSlots;
    std::array<std::uint32_t, slots> ids{};
    std::array<instrumentation::StickerPlacement, slots> placements{};
    StickerAnchors schemas{};
    std::array<float, slots> scrapes{};
    for (std::size_t slot = 0; slot < slots; ++slot) schemas[slot] = static_cast<std::int32_t>(slot);
    for (int i = 0; i < count; ++i) {
        const auto definition = AttributeDefinition(buffer, i);
        const auto raw = AttributeRaw(buffer, i);
        float value = 0.0f;
        std::memcpy(&value, &raw, sizeof(value));
        // "sticker slot N id" 113+4N, "rotation" 116+4N, "offset x" 278+2N, "offset y" 279+2N.
        if (definition >= 113 && definition < 113 + 4 * slots && (definition - 113) % 4 == 0)
            ids[(definition - 113) / 4] = raw;
        else if (definition >= 114 && definition < 114 + 4 * slots && (definition - 114) % 4 == 0)
            scrapes[(definition - 114) / 4] = value; // "sticker slot N wear"
        else if (definition >= 116 && definition < 116 + 4 * slots && (definition - 116) % 4 == 0)
            placements[(definition - 116) / 4].rotation = value;
        else if (definition >= 278 && definition < 278 + 2 * slots)
            (((definition - 278) % 2) ? placements[(definition - 278) / 2].y : placements[(definition - 278) / 2].x) = value;
        else if (definition >= 290 && definition < 290 + slots) // "sticker slot N schema" (bits inteiros)
            schemas[definition - 290] = static_cast<std::int32_t>(raw);
    }
    if (ids != profile.stickers) return false;
    for (std::size_t slot = 0; slot < slots; ++slot) {
        if (!profile.stickers[slot]) continue;
        if (placements[slot] != profile.placements[slot]) return false;
        if (std::fabs(scrapes[slot] - profile.stickerWear[slot]) > 0.0005f) return false;
        if (anchors && schemas[slot] != (*anchors)[slot]) return false;
    }
    return true;
}

// Chaveiro no item: "keychain slot 0 id" 299 e "seed" 306 (bits inteiros), "offset x/y/z"
// 300-302 (float). Ausente conta como 0, como o jogo le (0x78CEF0).
inline bool KeychainAttributesMatch(const instrumentation::IMemory& memory,
    instrumentation::Address item, const instrumentation::KeychainSettings& keychain) noexcept {
    AttributeBytes buffer;
    std::int32_t count = 0;
    if (!ReadAttributeArray(memory, item, 0, buffer, count)) return false;
    instrumentation::KeychainSettings found;
    for (int i = 0; i < count; ++i) {
        const auto definition = AttributeDefinition(buffer, i);
        const auto raw = AttributeRaw(buffer, i);
        float value = 0.0f;
        std::memcpy(&value, &raw, sizeof(value));
        switch (definition) {
        case 299: found.id = raw; break;
        case 300: found.x = value; break;
        case 301: found.y = value; break;
        case 302: found.z = value; break;
        case 306: found.seed = static_cast<std::int32_t>(raw); break;
        default: break;
        }
    }
    if (!keychain.id) return found.id == 0; // sem chaveiro: o resto nao importa
    return found == keychain;
}
} // namespace cs2
