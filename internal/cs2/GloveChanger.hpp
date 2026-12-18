#pragma once
#include "GloveCatalog.hpp"
#include "../instrumentation/ItemPropertyManager.hpp"
#include <array>

namespace cs2 {
// 2026-12-17: consumer sites +0x20 (client.dll .text near 0xC60).
namespace glove14201 {
inline constexpr std::size_t EconGloves = 0x17A0;
inline constexpr std::size_t Reapply = 0x179D;
inline constexpr std::size_t SpawnTime = 0x14EC;
inline constexpr std::size_t Health = 0x34C;
inline constexpr std::size_t Team = 0x3E7;
inline constexpr std::uint32_t ItemVtable = 0x1C899D0; // 0x1C899C0 until 1.42.0.2 (NetworkVar_m_EconGloves vtable, read live)
inline constexpr std::uint32_t ConsumerTest = 0xC609A7;
inline constexpr std::uint32_t ConsumerItem = 0xC60A7A;
inline constexpr std::uint32_t ConsumerClear = 0xC60A59;
inline constexpr std::array<unsigned char, 20> ConsumerTestBytes{
    0x41,0x38,0x9E,0x9D,0x17,0x00,0x00,0x75,0x15,0x49,
    0x8B,0xCF,0xE8,0x58,0x57,0xD6,0xFF,0x48,0x8B,0xC8};
inline constexpr std::array<unsigned char, 20> ConsumerItemBytes{
    0x49,0x8D,0xBE,0xA0,0x17,0x00,0x00,0x48,0x8B,0x08,
    0x49,0x89,0x8F,0xA8,0x00,0x00,0x00,0x48,0x89,0x9D};
inline constexpr std::array<unsigned char, 20> ConsumerClearBytes{
    0x41,0xC6,0x86,0x9D,0x17,0x00,0x00,0x00,0x33,0xDB,
    0x48,0x8D,0x95,0x20,0x03,0x00,0x00,0x48,0x89,0xBC};
} // namespace glove14201

enum class GloveResult { Disabled, InvalidProfile, IncompatibleBuild, WaitingForPawn, Deferred, Unchanged, Applied, Failed };
struct GloveMetrics { std::uint64_t attempts = 0, applied = 0, failures = 0, cached = 0; };
using ApplyGloveAttributes = bool (*)(instrumentation::Address item, const GloveProfile&, void*) noexcept;
// Runs after the glove item and reapply flag are written (native body group).
using FinishGloveApply = bool (*)(instrumentation::Address pawn, void*) noexcept;

// Call only while the binding holds the verified local player's update phase.
// Native attribute storage stays engine-owned; this helper never allocates or
// frees attribute arrays, changes code, or operates on non-local pawns.
class GloveChanger {
public:
    GloveChanger(instrumentation::IMemory& memory, instrumentation::Address client,
                 ApplyGloveAttributes apply, void* context = nullptr, FinishGloveApply finish = nullptr) noexcept
        : memory_(memory), client_(client), apply_(apply), finish_(finish), context_(context) {}
    bool ValidateBuild() noexcept;
    GloveResult Update(instrumentation::Address verifiedLocalPawn, const GloveProfile&, std::uint64_t now) noexcept;
    void RequestRefresh() noexcept { forceRefresh_ = true; }
    // Forget session-specific keys on disconnect. Disabling stops overrides;
    // existing appearance is replaced on the engine's next loadout/respawn reset.
    void Reset() noexcept;
    GloveMetrics Metrics() const noexcept { return metrics_; }
private:
    // One "life" of the local player: a new pawn/serial, spawn, team or first-person
    // arms entity starts a new one. The glove item can still hold our values from the
    // previous life while the respawned model shows the default gloves, so every new
    // life gets a real reapply, plus one settle reapply after the game finishes
    // rebuilding the model (it can consume the reapply flag before the arms exist).
    struct Key {
        instrumentation::Address pawn = 0;
        std::uint32_t handle = 0;
        float spawn = 0;
        std::uint8_t team = 0;
        std::uint32_t arms = 0;
        GloveProfile profile{};
    };
    static constexpr std::uint64_t SettleDelayMs = 1000;
    instrumentation::IMemory& memory_;
    instrumentation::Address client_ = 0;
    ApplyGloveAttributes apply_ = nullptr;
    FinishGloveApply finish_ = nullptr;
    void* context_ = nullptr;
    bool checked_ = false, compatible_ = false, hasKey_ = false, attempted_ = false, forceRefresh_ = false;
    bool lifeApplied_ = false; // this life already got its first successful apply
    Key last_{};
    std::uint64_t detailedAt_ = 0, attemptedAt_ = 0, settleAt_ = 0;
    GloveMetrics metrics_{};
};
} // namespace cs2
