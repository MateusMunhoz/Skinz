#pragma once
#include <cstddef>
#include <cstdint>

// Chams: the game's own spawn-invulnerability model effect (a colored fill over the player model),
// switched on per pawn by wrapping the pawn's scene object updater. See Build14201.hpp for how the
// hook point and the attribute store were found. Only a data pointer in the game's per-entity
// updater record is swapped; the original updater always runs first.
namespace cs2 {

// Whether the current session may show chams and glow at all (a local loopback session). While false the
// hook leaves every pawn untouched.
void ChamsSetAllowed(bool allowed) noexcept;
// Verifies the updater and the attribute store in client.dll against the 1.42.0.1 prologues and
// remembers client's base. False means "not this build": nothing is ever hooked.
bool ChamsPrepare(std::uintptr_t client) noexcept;
// Wraps this pawn's updater record (idempotent). False if the record is not the expected one.
bool ChamsHookPawn(std::uintptr_t pawn) noexcept;
// Puts the original function back if this pawn is wrapped (idempotent).
void ChamsRestorePawn(std::uintptr_t pawn) noexcept;
// The engine pass has saved this pawn's original glow fields (ready) or is about to restore them (not
// ready): only while ready does the per-frame hook rewrite the glow.
void ChamsSetGlowReady(std::uintptr_t pawn, bool ready) noexcept;
// Restores every wrapped pawn that still has our record; call on shutdown.
void ChamsRestoreAll() noexcept;

struct ChamsStatus { unsigned prepared = 0, hooked = 0; unsigned long long applied = 0, faults = 0, glowWrites = 0; };
ChamsStatus GetChamsStatus() noexcept;

} // namespace cs2
