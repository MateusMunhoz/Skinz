#pragma once
#include "../instrumentation/ItemPropertyManager.hpp"

namespace cs2 {
// Engine-thread only. Values/serial form the key, so recycled entities and edits
// cannot inherit another weapon's successful refresh. Failures also consume the
// budget: an unsuccessful native rebuild must never become a per-frame loop.
class AppearanceBudget {
public:
    static constexpr std::uint64_t GlobalSpacingMs = 100;
    struct Key {
        instrumentation::Address weapon = 0;
        std::uint32_t handle = 0;
        std::array<std::uint32_t, 7> values{};
        // A first-person model may be created after its world weapon. It needs
        // its own material rebuild even when paint and mesh already match.
        std::array<instrumentation::Address, 8> nodes{};
        std::array<std::uint32_t, 8> nodeHandles{};
        // Adesivos nao tem campo de fallback: entram na chave para forcar a reconstrucao.
        std::array<std::uint32_t, instrumentation::ItemProfile::StickerSlots> stickers{};
        std::array<instrumentation::StickerPlacement, instrumentation::ItemProfile::StickerSlots> placements{};
        std::array<float, instrumentation::ItemProfile::StickerSlots> stickerWear{};
        std::uint32_t materialRevision = 0; // "Atualizar material": chave nova = reconstrucao nova
        // O chaveiro e uma entidade propria (C_KeychainModule), sem campo de fallback.
        instrumentation::KeychainSettings keychain{};
        bool operator==(const Key& other) const noexcept {
            return weapon == other.weapon && handle == other.handle && values == other.values &&
                nodes == other.nodes && nodeHandles == other.nodeHandles && stickers == other.stickers &&
                placements == other.placements && stickerWear == other.stickerWear &&
                materialRevision == other.materialRevision && keychain == other.keychain;
        }
    };
    enum class Decision { Ready, Deferred, Synchronized };
    bool RecentlyApplied(const Key& key, std::uint64_t now) const noexcept {
        for (const auto& entry : entries_)
            if (entry.key == key && entry.successful && now < entry.verifyAfter) return true;
        return false;
    }
    Decision Request(const Key& key, bool synchronized, std::uint64_t now) noexcept {
        Entry* entry = nullptr;
        for (auto& candidate : entries_)
            if (candidate.key == key) { entry = &candidate; break; }
        if (!entry) {
            entry = &entries_[next_++ % entries_.size()];
            *entry = {};
            entry->key = key;
        }
        if (entry->successful && synchronized) { entry->verifyAfter = now + 1000; return Decision::Synchronized; }
        if (now < nextGlobal_ || now < entry->nextAttempt) return Decision::Deferred;
        entry->successful = false;
        entry->nextAttempt = now + 2000;
        entry->verifyAfter = now + 1000;
        // Spreads rebuilds over scans (one per 100 ms scan) without serializing a
        // respawn: with 1000 ms here, a knife + pistol + rifle took ~2 s to show.
        // Each entry still retries a failure only every 2 s, so no hot loop.
        nextGlobal_ = now + GlobalSpacingMs;
        return Decision::Ready;
    }
    void Complete(const Key& key, bool success) noexcept {
        for (auto& entry : entries_) if (entry.key == key) { entry.successful = success; return; }
    }
private:
    struct Entry { Key key; std::uint64_t nextAttempt = 0, verifyAfter = 0; bool successful = false; };
    std::array<Entry, 64> entries_{};
    unsigned next_ = 0;
    std::uint64_t nextGlobal_ = 0;
};
} // namespace cs2
