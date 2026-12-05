#pragma once

#include "ItemPropertyManager.hpp"

namespace instrumentation {

struct ResolvedWeapon {
    Address address = 0;
    WeaponHandle handle = 0xFFFFFFFFu;
    Address owner = 0;
    bool isWeapon = false;
};

// Implement using the engine API for the loaded build, not guessed memory layouts.
// The binding must outlive its configured session and all calls in progress.
class IEngineBindings {
public:
    virtual ~IEngineBindings() = default;
    // Called from the engine's update phase. Return false elsewhere. On success,
    // keep entities, ownership, layout and fallback fields stable until EndUpdate.
    // A private library mutex or a render callback does not establish that phase.
    virtual bool TryBeginUpdate() noexcept = 0;
    // Read the running engine's revision under the guard; zero means unavailable.
    // Do not echo the requested layout revision.
    virtual std::uint64_t CurrentSchemaRevision() noexcept = 0;
    // Resolve the full handle, returning its current serial, owner and class.
    virtual ResolvedWeapon ResolveWeapon(WeaponHandle handle) noexcept = 0;
    // Non-zero only when the cosmetics subject is not the local player pointer (demo playback).
    virtual Address SubjectPawn() noexcept { return 0; }
    virtual bool AcceptsProfile(std::uint16_t, const ItemProfile&) const noexcept { return true; }
    virtual std::uint16_t ProfileKey(std::uint16_t definition) const noexcept { return definition; }
    virtual bool OnItemPropertiesChanged(Address, bool, const ItemProfile&) noexcept { return true; }
    virtual void EndUpdate() noexcept = 0;
};

} // namespace instrumentation
