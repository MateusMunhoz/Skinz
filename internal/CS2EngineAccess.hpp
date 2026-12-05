#pragma once

#include "instrumentation/EngineBindings.hpp"
#include <thread>

// No entity-list dereferences or build-specific handle/stride assumptions here.
// A real engine binding is required; without one the session cannot be configured.
class CS2EngineAccess final : public instrumentation::IEntityAccess {
public:
    CS2EngineAccess(instrumentation::IMemory& memory,
                    instrumentation::IEngineBindings& engine,
                    instrumentation::Address pawnSlot, std::size_t pawnSize)
        : memory_(memory), engine_(engine), pawnSlot_(pawnSlot), pawnSize_(pawnSize) {}

    bool BeginUpdate(std::uint64_t schemaRevision) noexcept override {
        if (updating_ || !schemaRevision || !pawnSize_ || !engine_.TryBeginUpdate())
            return false;

        instrumentation::Address pawn = engine_.SubjectPawn();
        if (engine_.CurrentSchemaRevision() != schemaRevision ||
            (!pawn && !memory_.Read(pawnSlot_, &pawn, sizeof(pawn))) || !pawn ||
            !memory_.Readable(pawn, pawnSize_)) {
            engine_.EndUpdate();
            return false;
        }

        pawn_ = pawn;
        updateThread_ = std::this_thread::get_id();
        updating_ = true;
        return true;
    }

    void EndUpdate() noexcept override {
        if (!updating_ || updateThread_ != std::this_thread::get_id()) return;
        updating_ = false;
        pawn_ = 0;
        updateThread_ = {};
        engine_.EndUpdate();
    }

    instrumentation::Address ResolveOwnedWeapon(instrumentation::WeaponHandle handle,
                                               instrumentation::Address pawn) noexcept override {
        if (!updating_ || updateThread_ != std::this_thread::get_id() ||
            !pawn || pawn != pawn_ || !handle || handle == 0xFFFFFFFFu)
            return 0;
        const auto weapon = engine_.ResolveWeapon(handle);
        if (!weapon.address || weapon.handle != handle || weapon.owner != pawn ||
            !weapon.isWeapon || !memory_.Readable(weapon.address, 1))
            return 0;
        return weapon.address;
    }

    instrumentation::Address SubjectPawn() noexcept override { return updating_ ? engine_.SubjectPawn() : 0; }

private:
    std::uint16_t ProfileKey(std::uint16_t definition) const noexcept override { return engine_.ProfileKey(definition); }
    bool AcceptsProfile(std::uint16_t definition, const instrumentation::ItemProfile& profile) const noexcept override {
        return updating_ && updateThread_ == std::this_thread::get_id() && engine_.AcceptsProfile(definition, profile);
    }
    bool OnItemPropertiesChanged(instrumentation::Address weapon, bool changed, const instrumentation::ItemProfile& profile) noexcept override {
        return updating_ && updateThread_ == std::this_thread::get_id() &&
            memory_.Readable(weapon, 1) && engine_.OnItemPropertiesChanged(weapon, changed, profile);
    }

    instrumentation::IMemory& memory_;
    instrumentation::IEngineBindings& engine_;
    instrumentation::Address pawnSlot_ = 0;
    std::size_t pawnSize_ = 0;
    instrumentation::Address pawn_ = 0;
    std::thread::id updateThread_;
    bool updating_ = false;
};
