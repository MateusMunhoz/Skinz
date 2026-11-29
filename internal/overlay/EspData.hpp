#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

// What the engine-thread scan hands to the ESP overlay thread: which entities exist, never any
// of their fields. The overlay re-validates every handle against the entity list and reads the
// fields itself each frame, so a stale roster can only make it skip an entity.
namespace cs2 {

struct EspRoster {
    static constexpr std::size_t MaxPawns = 64, MaxItems = 128;
    std::uint64_t publishedAt = 0; // GetTickCount64 at publish; the overlay ignores a roster older than 1.5 s
    std::array<std::uint32_t, MaxPawns> pawns{};
    std::size_t pawnCount = 0;
    struct Item { std::uint32_t handle = 0; bool bomb = false; };
    std::array<Item, MaxItems> items{};
    std::size_t itemCount = 0;
};

inline std::shared_ptr<const EspRoster> espRoster = std::make_shared<const EspRoster>();
inline std::shared_ptr<const EspRoster> GetEspRoster() noexcept {
    return std::atomic_load_explicit(&espRoster, std::memory_order_acquire);
}
inline void PublishEspRoster(const EspRoster& roster) {
    std::atomic_store_explicit(&espRoster, std::make_shared<const EspRoster>(roster), std::memory_order_release);
}

} // namespace cs2
