#pragma once
#include "../instrumentation/EngineBindings.hpp"
#include <atomic>

namespace cs2 {

using UpdateCallback = void (*)(void*) noexcept;
using AppearanceCallback = bool (*)(instrumentation::Address, bool, const instrumentation::ItemProfile&, void*) noexcept;

class CS2Bindings final : public instrumentation::IEngineBindings {
public:
    CS2Bindings(instrumentation::IMemory& memory, instrumentation::Address client,
                instrumentation::Address engine, bool allowRemoteSessions = false) noexcept;
    // Does not execute game code. Refuses unknown image headers/ABI fingerprints.
    bool ValidateImages(bool frameAlreadyHooked = false) const noexcept;
    instrumentation::ItemLayout Layout() const noexcept;
    // Hook-only entry: invoke after the original FrameStageNotify has returned.
    // Thread-local phase authorization expires before this call returns.
    void AfterFrameStage(int stage, UpdateCallback callback, void* context) noexcept;

    void AfterRenderStart(UpdateCallback callback, void* context) noexcept;
    bool TryBeginUpdate() noexcept override;
    // Demo playback: cosmetics follow the demo player with this SteamID64 (0 = demo mode off).
    void SetDemoSubject(std::uint64_t steamId) noexcept { demoSteamId_ = steamId; }
    // [Demo] Knife=0 in the INI leaves the recorded knife untouched.
    void SetDemoKnife(bool enabled) noexcept { demoKnife_ = enabled; }
    // That player's pawn while the local controller is the demo's observer; 0 otherwise.
    instrumentation::Address DemoPawn() const noexcept;
    instrumentation::Address SubjectPawn() noexcept override { return DemoPawn(); }
    // The pawn cosmetics belong to: the demo subject, else the local player pointer.
    instrumentation::Address ActivePawn() const noexcept;
    std::uint64_t CurrentSchemaRevision() noexcept override;
    instrumentation::ResolvedWeapon ResolveWeapon(instrumentation::WeaponHandle handle) noexcept override;
    void EndUpdate() noexcept override;
    bool OnItemPropertiesChanged(instrumentation::Address weapon, bool changed, const instrumentation::ItemProfile& profile) noexcept override;
    void SetAppearanceCallback(AppearanceCallback callback, void* context) noexcept {
        appearanceCallback_ = callback; appearanceContext_ = context;
    }
    std::uint32_t ObservedBuild() const noexcept;
    bool IsLocalSession() const noexcept;
    bool IsSessionAllowed() const noexcept;
    bool AllowsRemoteSessions() const noexcept { return allowRemoteSessions_; }
    bool AcceptsProfile(std::uint16_t, const instrumentation::ItemProfile&) const noexcept override;
    std::uint16_t ProfileKey(std::uint16_t) const noexcept override;
    std::uint64_t PhaseCount() const noexcept { return phaseCount_.load(); }
    // Under the update guard: the local player's kill counters (match total and this
    // round) and the profile key of the weapon in hand (0 if none/unverified).
    // In the engine phase: 0 = entity gone, 1 = weapon owned by the local pawn,
    // 2 = weapon on the ground or with someone else. `weapon` gets its address.
    int WeaponOwnership(instrumentation::WeaponHandle handle, instrumentation::Address& weapon) const noexcept;
    // Local pawn's team (2 = T, 3 = CT), 0 if unknown.
    std::uint8_t LocalTeam() const noexcept;
    bool KillCounters(std::int32_t& matchKills, std::int32_t& roundKills, std::uint16_t& activeKey) const noexcept;
    // World skeleton plus HUD skeletons linked to this exact weapon handle.
    std::size_t AppearanceNodes(instrumentation::Address weapon,
                               std::array<instrumentation::Address, 8>& nodes) const noexcept;
    // The HUD skeleton walk is cached for the current engine phase; call this after anything
    // that may rebuild a weapon's HUD model (a refresh, a knife model swap) before asking again.
    void InvalidateNodeCache() const noexcept { hudSerial_ = ~0ull; }
    // Under the update guard: valid entities of an RTTI class (decorated name), handles in
    // `handles`, addresses in `entities`; returns how many were found (at most `capacity`).
    // Walks every identity chunk, so callers cache the handles and re-scan rarely.
    std::size_t FindEntities(const char* decoratedName, instrumentation::Address* entities,
                             std::uint32_t* handles, std::size_t capacity) const noexcept;
    // Under the update guard: the entity of this handle if it is still that class, else 0.
    instrumentation::Address EntityOf(std::uint32_t handle, const char* decoratedName) const noexcept;
    // Under the update guard: the live entity of this full handle (any class), else 0.
    instrumentation::Address EntityAddress(std::uint32_t handle) const noexcept {
        Entity entity;
        return Resolve(handle, entity) ? entity.address : 0;
    }

private:
    struct Entity { instrumentation::Address address = 0, identity = 0; };
    bool Resolve(instrumentation::WeaponHandle handle, Entity& result) const noexcept;
    bool IsA(instrumentation::Address entity, const char* decoratedName) const noexcept;
    instrumentation::Address DemoPawnUncached() const noexcept;
    void CollectHudNodes() const noexcept;
    struct HudNode { instrumentation::Address node = 0; instrumentation::WeaponHandle linked = 0; };
    mutable std::array<HudNode, 64> hudNodes_{};
    mutable unsigned hudCount_ = 0;
    mutable std::uint64_t hudSerial_ = ~0ull;
    // The pawn's controller is the local controller and its player pawn is this one.
    bool IsOwnPawn(instrumentation::Address pawn) const noexcept;
    bool NetworkSession(bool requireLoopback) const noexcept;
    template<class T> bool Read(instrumentation::Address base, std::size_t offset, T& value) const noexcept;
    instrumentation::IMemory& memory_;
    instrumentation::Address client_, engine_;
    const bool allowRemoteSessions_;
    std::uint64_t demoSteamId_ = 0; // set once before the frame hook is installed
    bool demoKnife_ = true;
    std::atomic<unsigned long> frameThread_{0};
    std::atomic<std::uint64_t> phaseCount_{0};
    AppearanceCallback appearanceCallback_ = nullptr;
    void* appearanceContext_ = nullptr;
    // Only immutable, pinned client.dll RTTI is cached. Entity handles, owners
    // and the current vtable are still revalidated on every scan.
    struct CachedType { instrumentation::Address vtable = 0; const char* name = nullptr; };
    mutable std::array<CachedType, 128> typeCache_{};
    mutable unsigned nextType_ = 0;
    // "Not that class" answers (vtable + the caller's string literal): without them every
    // entity of another class repeated the whole RTTI hierarchy walk on each scan.
    mutable std::array<CachedType, 128> missCache_{};
    mutable unsigned nextMiss_ = 0;
    // DemoPawn walks 64 controllers and is asked ~25 times per scan; the answer cannot change
    // inside one engine phase, so it is kept per phase (phaseSerial_ bumps on every phase).
    mutable std::uint64_t phaseSerial_ = 0, demoSerial_ = ~0ull;
    mutable instrumentation::Address demoPawn_ = 0;
    // TryBeginUpdate: phase and local pawn for which the guard conditions were last verified.
    std::uint64_t validSerial_ = ~0ull;
    instrumentation::Address validPawn_ = 0;
};

} // namespace cs2
