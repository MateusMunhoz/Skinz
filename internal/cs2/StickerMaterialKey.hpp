#pragma once
#include "../instrumentation/ItemPropertyManager.hpp"
#include <array>
#include <cmath>
#include <cstdint>

namespace cs2 {
// The weapon's finished material (paint + stickers) is cached by the composite manager under
// a key built from the paint descriptor: compmat path, name and variables, with floats
// written as "%.3f" (serializer 0x14E8880). The stickers are not part of that key, so the
// first sticker set generated for a paint/seed/wear stays baked in; later sticker changes
// reuse it (seen in game: swapping Titan for Crown kept Titan, wear 0.151 showed Crown,
// back at 0.150 Titan returned).
// Custom placement (offsets/rotation) is part of the sticker set here, for the same reason.
// Per-sticker wear (scrape) and the menu's "Atualizar material" revision count as part of the
// set too: either one forces a fresh material.
// Each distinct sticker set therefore gets its own wear key: the first one seen for a
// weapon/paint/seed/wear keeps the exact wear, the next ones are offset by whole
// thousandths (+1, -1, +2, -2, ...) so the "%.3f" key differs. The assignment lasts for the
// game session, so every cached material only ever holds its own sticker set.
class StickerWearKeys {
public:
    static constexpr float Step = 0.001f;
    static constexpr std::size_t Capacity = 256;

    float Wear(std::uint16_t definition, const instrumentation::ItemProfile& profile) noexcept {
        if (profile.knifeDefinition || !std::isfinite(profile.wear)) return profile.wear;
        const int base = static_cast<int>(std::lround(profile.wear * 1000.0f));
        int used = 0;
        for (std::size_t i = 0; i < count_; ++i) {
            const auto& entry = entries_[i];
            if (entry.definition != definition || entry.paintKit != profile.paintKit ||
                entry.seed != profile.seed || entry.base != base) continue;
            if (entry.stickers == profile.stickers && entry.placements == profile.placements &&
                entry.stickerWear == profile.stickerWear && entry.revision == profile.materialRevision)
                return profile.wear + entry.offset * Step;
            ++used;
        }
        if (count_ == Capacity) count_ = 0; // a full table starts over (old keys may then repeat)
        int offset = 0;
        for (int n = 0, assigned = 0; ; ++n) {
            const int candidate = n == 0 ? 0 : (n % 2 ? (n + 1) / 2 : -(n / 2));
            const float wear = profile.wear + candidate * Step;
            if (wear < 0.0f || wear > 1.0f) { if (n > 4000) break; continue; }
            if (assigned++ == used) { offset = candidate; break; }
        }
        entries_[count_++] = {definition, profile.paintKit, profile.seed, base, profile.stickers, profile.placements,
                              profile.stickerWear, profile.materialRevision, offset};
        return profile.wear + offset * Step;
    }
    void Clear() noexcept { count_ = 0; }

private:
    struct Entry {
        std::uint16_t definition = 0;
        int paintKit = 0, seed = 0, base = 0;
        std::array<std::uint32_t, instrumentation::ItemProfile::StickerSlots> stickers{};
        std::array<instrumentation::StickerPlacement, instrumentation::ItemProfile::StickerSlots> placements{};
        std::array<float, instrumentation::ItemProfile::StickerSlots> stickerWear{};
        std::uint32_t revision = 0;
        int offset = 0;
    };
    std::array<Entry, Capacity> entries_{};
    std::size_t count_ = 0;
};
} // namespace cs2
