#include "GloveChanger.hpp"
#include "AppearanceAttributes.hpp"
#include "Build14201.hpp"
#include <cmath>
#include <limits>

namespace cs2 {
namespace {
using instrumentation::Address;
template<class T> bool Read(const instrumentation::IMemory& memory, Address address, T& value) noexcept {
    return memory.Read(address, &value, sizeof(value));
}
template<class T> bool Write(instrumentation::IMemory& memory, Address address, const T& value) noexcept {
    return memory.Write(address, &value, sizeof(value));
}
bool SameProfile(const GloveProfile& left, const GloveProfile& right) noexcept {
    return left.definition == right.definition && left.paint == right.paint && left.wear == right.wear && left.seed == right.seed;
}
}

bool GloveChanger::ValidateBuild() noexcept {
    checked_ = true;
    std::array<unsigned char, 20> test{}, item{}, clear{};
    compatible_ = client_ &&
        Read(memory_, client_ + glove14201::ConsumerTest, test) && test == glove14201::ConsumerTestBytes &&
        Read(memory_, client_ + glove14201::ConsumerItem, item) && item == glove14201::ConsumerItemBytes &&
        Read(memory_, client_ + glove14201::ConsumerClear, clear) && clear == glove14201::ConsumerClearBytes;
    return compatible_;
}

void GloveChanger::Reset() noexcept {
    hasKey_ = false;
    attempted_ = false;
    forceRefresh_ = false;
    lifeApplied_ = false;
    detailedAt_ = attemptedAt_ = settleAt_ = 0;
}

GloveResult GloveChanger::Update(Address pawn, const GloveProfile& selected, std::uint64_t now) noexcept {
    if (!selected.enabled) { Reset(); return GloveResult::Disabled; }
    auto profile = selected;
    if (!NormalizeGloveProfile(profile)) return GloveResult::InvalidProfile;
    if ((!checked_ && !ValidateBuild()) || !compatible_) return GloveResult::IncompatibleBuild;
    if (!pawn || pawn > std::numeric_limits<Address>::max() - glove14201::EconGloves - 0x5B0)
        return GloveResult::WaitingForPawn;
    Address identity = 0, vtable = 0;
    std::uint32_t handle = 0, flags = 0;
    std::int32_t health = 0;
    std::uint8_t team = 0, initialized = 0;
    float spawn = 0;
    const auto item = pawn + glove14201::EconGloves;
    if (!Read(memory_, pawn + build14201::InstanceIdentity, identity) || !identity ||
        identity > std::numeric_limits<Address>::max() - 0x34 ||
        !Read(memory_, identity + build14201::IdentityHandle, handle) || !handle || handle >= 0xFFFFFFFEu ||
        !Read(memory_, identity + build14201::IdentityFlags, flags) || (flags & 0x737u) ||
        !Read(memory_, pawn + glove14201::Health, health) || health <= 0 || health > 1000 ||
        !Read(memory_, pawn + glove14201::Team, team) || (team != 2 && team != 3) ||
        !Read(memory_, pawn + glove14201::SpawnTime, spawn) || !std::isfinite(spawn) || spawn < 0 ||
        !Read(memory_, item, vtable) || vtable != client_ + glove14201::ItemVtable ||
        !Read(memory_, item + 0x1E8, initialized) || initialized > 1) {
        Reset(); return GloveResult::WaitingForPawn;
    }
    std::uint16_t definition = 0;
    if (!Read(memory_, item + 0x1BA, definition)) return GloveResult::WaitingForPawn;
    // First-person arms (C_CS2HudModelArms handle); 0 while they do not exist yet.
    std::uint32_t arms = 0;
    if (!Read(memory_, pawn + build14201::HudModelArms, arms)) arms = 0;
    const bool samePawn = hasKey_ && last_.pawn == pawn && last_.handle == handle && last_.spawn == spawn &&
        last_.team == team && last_.arms == arms;
    const bool sameKey = samePawn && SameProfile(last_.profile, profile);
    if (!samePawn) { attempted_ = false; lifeApplied_ = false; settleAt_ = 0; }
    const bool settleDue = samePawn && settleAt_ && now >= settleAt_;
    const bool force = forceRefresh_ || settleDue;
    if (!force && sameKey && initialized && definition == profile.definition && now < detailedAt_) {
        ++metrics_.cached; return GloveResult::Unchanged;
    }
    const instrumentation::ItemProfile attributes{true, profile.paint, profile.wear, profile.seed, -1, false, 0};
    // Matching item fields only prove the gloves are shown within the same life:
    // after a respawn the item keeps our values while the model was rebuilt.
    if (!force && samePawn && lifeApplied_ && initialized && definition == profile.definition &&
        CosmeticAttributesMatch(memory_, item, attributes)) {
        last_.profile = profile; detailedAt_ = now + 1000;
        return GloveResult::Unchanged;
    }
    // Failed native calls are also throttled. A fresh pawn/spawn can apply
    // immediately; a persistent reset/profile change is bounded to one per 500ms.
    if (attempted_ && now >= attemptedAt_ && now - attemptedAt_ < 500) return GloveResult::Deferred;
    attempted_ = true; attemptedAt_ = now;
    last_ = {pawn, handle, spawn, team, arms, profile}; hasKey_ = true;
    constexpr std::int32_t quality = 3;
    constexpr std::uint8_t yes = 1;
    if (!apply_ || !memory_.Writable(item + 0x1BA, sizeof(std::uint16_t)) ||
        !memory_.Writable(item + 0x1BC, sizeof(quality)) || !memory_.Writable(item + 0x1E8, sizeof(yes)) ||
        !memory_.Writable(pawn + glove14201::Reapply, sizeof(yes))) return GloveResult::Failed;
    ++metrics_.attempts;
    if (!apply_(item, profile, context_) ||
        !Write(memory_, item + 0x1BA, profile.definition) || !Write(memory_, item + 0x1BC, quality) ||
        !Write(memory_, item + 0x1E8, yes) || !Write(memory_, pawn + glove14201::Reapply, yes)) {
        ++metrics_.failures; return GloveResult::Failed;
    }
    // The item fields already match here, so a failed body group would otherwise
    // be read as "Unchanged" on the next scan and never retried.
    if ((finish_ && !finish_(pawn, context_)) || !CosmeticAttributesMatch(memory_, item, attributes)) {
        forceRefresh_ = true; ++metrics_.failures; return GloveResult::Failed;
    }
    detailedAt_ = now + 1000;
    forceRefresh_ = false;
    // First apply of a life schedules one settle reapply; the settle apply ends it.
    if (!lifeApplied_) { lifeApplied_ = true; settleAt_ = now + SettleDelayMs; }
    else if (settleDue) settleAt_ = 0;
    ++metrics_.applied;
    return GloveResult::Applied;
}
} // namespace cs2
