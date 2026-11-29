#pragma once
#include "AgentCatalog.hpp"
#include <array>
#include <cstring>
#include <cmath>

namespace cs2 {
struct AgentProfile { bool enabled = false; unsigned definition = 0; };
enum class AgentResult { Disabled, Waiting, Unchanged, Applied, Restored, Pending, Failed };
class AgentChanger {
public:
    using ApplyModel = bool (*)(instrumentation::Address pawn, const char* path, void* context) noexcept;
    AgentChanger(instrumentation::IMemory& memory, ApplyModel apply, void* context) noexcept
        : memory_(memory), apply_(apply), context_(context) {}
    bool HasOverride() const noexcept { return applied_; }
    void Reset() noexcept { pawn_ = 0; handle_ = 0; applied_ = false; appliedPath_ = nullptr; original_.fill(0); nextCheck_ = 0; cachedResult_ = AgentResult::Unchanged; }
    // Caller holds the verified engine phase/local-pawn guard. All offsets below
    // were checked in current14198 schema, including modelState140/modelNameA8.
    AgentResult Update(instrumentation::Address pawn, std::uint32_t handle,
                       const AgentProfile& terrorists, const AgentProfile& counterTerrorists,
                       std::uint64_t now) noexcept {
        if (!pawn || !handle || handle >= 0xFFFFFFFEu) return AgentResult::Waiting;
        std::int32_t health = 0; std::uint8_t team = 0; float spawn = 0;
        if (!Read(pawn + 0x34C, health) || !Read(pawn + 0x3E7, team) || !Read(pawn + 0x14EC, spawn) ||
            health <= 0 || (team != 2 && team != 3) || !std::isfinite(spawn)) return AgentResult::Waiting;
        const bool changedPawn = pawn != pawn_ || handle != handle_ || team != team_ || spawn != spawn_;
        if (changedPawn) {
            const bool sameObjectAndTeam = pawn == pawn_ && handle == handle_ && team == team_;
            if (!sameObjectAndTeam) { applied_ = false; appliedPath_ = nullptr; original_.fill(0); }
            pawn_ = pawn; handle_ = handle; team_ = team; spawn_ = spawn;
            nextCheck_ = 0; cachedResult_ = AgentResult::Unchanged;
        }
        const auto& profile = team == 2 ? terrorists : counterTerrorists;
        const auto* model = profile.enabled ? FindAgent(profile.definition, team) : nullptr;
        if (profile.enabled && !model) return AgentResult::Failed;
        if (!model && !applied_) return AgentResult::Disabled;
        const unsigned desired = model ? model->definition : 0;
        if (now < nextCheck_ && desired == desired_) return cachedResult_;
        nextCheck_ = now + 1000; desired_ = desired;
        std::array<char, 192> actual{};
        if (!CurrentModel(pawn, actual)) return cachedResult_ = AgentResult::Waiting;
        if (applied_ && appliedPath_ && std::strcmp(actual.data(), appliedPath_) != 0) {
            original_ = actual; applied_ = false; appliedPath_ = nullptr;
        }
        if (model && std::strcmp(actual.data(), model->path) == 0) return cachedResult_ = AgentResult::Unchanged;
        if (!model) {
            if (!applied_) return cachedResult_ = AgentResult::Disabled;
            if (!original_[0]) return cachedResult_ = AgentResult::Failed;
            if (!apply_ || !apply_(pawn, original_.data(), context_)) return cachedResult_ = AgentResult::Pending;
            applied_ = false; appliedPath_ = nullptr; original_.fill(0); cachedResult_ = AgentResult::Disabled;
            return AgentResult::Restored;
        }
        if (!applied_) original_ = actual;
        if (!apply_ || !apply_(pawn, model->path, context_)) return cachedResult_ = AgentResult::Pending;
        applied_ = true; appliedPath_ = model->path; cachedResult_ = AgentResult::Unchanged;
        return AgentResult::Applied;
    }
private:
    template<class T> bool Read(instrumentation::Address address, T& value) const noexcept {
        return memory_.Read(address, &value, sizeof(value));
    }
    bool CurrentModel(instrumentation::Address pawn, std::array<char, 192>& path) const noexcept {
        instrumentation::Address node = 0, name = 0;
        if (!Read(pawn + 0x330, node) || !node || !Read(node + 0x140 + 0xA8, name) || !name) return false;
        for (std::size_t i = 0; i < path.size(); ++i) {
            if (!Read(name + i, path[i])) return false;
            if (!path[i]) return i > 0;
            if (static_cast<unsigned char>(path[i]) < 32) return false;
        }
        return false;
    }
    instrumentation::IMemory& memory_;
    ApplyModel apply_ = nullptr; void* context_ = nullptr;
    instrumentation::Address pawn_ = 0;
    std::uint32_t handle_ = 0; unsigned team_ = 0, desired_ = 0;
    float spawn_ = 0; bool applied_ = false;
    const char* appliedPath_ = nullptr;
    AgentResult cachedResult_ = AgentResult::Unchanged;
    std::uint64_t nextCheck_ = 0;
    std::array<char, 192> original_{};
};
} // namespace cs2
