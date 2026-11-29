#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

// Whether a player is visible to the local player, from the game's own spotted state.
// C_CSPlayerPawn::m_entitySpottedState.m_bSpottedByMask (uint32[2]) has one bit per player slot,
// slot = controller entity index - 1, set while that player can see this pawn. Checked in the live
// 1.42.0.1 game on 2026-11-28: with the local controller at index 1, enemies the local player saw had
// mask0 = 0x1 (bit 0) and the local pawn showed bits of the bots that saw it.
namespace cs2 {

// handle: the local player's controller handle (low 15 bits = entity index). False for indices outside 1..64.
constexpr bool IsSpottedBy(std::uint32_t mask0, std::uint32_t mask1, std::uint32_t controllerHandle) noexcept {
    const std::uint32_t index = controllerHandle & 0x7FFFu;
    if (controllerHandle == 0xFFFFFFFFu || index < 1 || index > 64) return false;
    const std::uint32_t slot = index - 1;
    return ((slot < 32 ? mask0 : mask1) >> (slot & 31) & 1u) != 0;
}

// The spotted bits come and go with the server's visibility updates, so a plain read would make
// colors blink. A pawn counts as visible for HoldMs after it was last seen.
inline constexpr std::uint64_t VisibleHoldMs = 250;
struct VisibilitySlot { std::atomic<std::uintptr_t> pawn{0}; std::atomic<std::uint64_t> lastSeen{0}; };
inline std::array<VisibilitySlot, 128> visibilitySlots{};

// Thread-safe enough for display purposes: a lost race only costs one frame of a stale color.
inline bool HoldVisible(std::uintptr_t pawn, bool visibleNow, std::uint64_t nowMs) noexcept {
    if (!pawn) return false;
    const std::size_t home = static_cast<std::size_t>(pawn >> 6) % visibilitySlots.size();
    VisibilitySlot* slot = nullptr;
    for (std::size_t probe = 0; probe < 4 && !slot; ++probe) {
        auto& candidate = visibilitySlots[(home + probe) % visibilitySlots.size()];
        const auto owner = candidate.pawn.load(std::memory_order_relaxed);
        if (owner == pawn || owner == 0) slot = &candidate;
    }
    if (!slot) slot = &visibilitySlots[home]; // all four taken: evict the home slot
    if (slot->pawn.load(std::memory_order_relaxed) != pawn) {
        slot->lastSeen.store(0, std::memory_order_relaxed);
        slot->pawn.store(pawn, std::memory_order_relaxed);
    }
    if (visibleNow) slot->lastSeen.store(nowMs, std::memory_order_relaxed);
    const auto seen = slot->lastSeen.load(std::memory_order_relaxed);
    return seen != 0 && nowMs >= seen && nowMs - seen <= VisibleHoldMs;
}

} // namespace cs2
