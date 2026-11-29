#include "Chams.hpp"
#include "Build14201.hpp"
#include "WallGlow.hpp"
#include "Visibility.hpp"
#include "../Offsets.hpp"
#include <windows.h>
#include <array>
#include <atomic>
#include <cstring>

namespace cs2 {
namespace {
using Address = std::uintptr_t;
using Updater = std::uint64_t (*)(void* pawn, void* unknown, bool flag);
using SetAttribute = void (*)(void* attributes, std::uint32_t nameHash, const float value[4]);
namespace S = Offsets::Schema::client_dll;

std::atomic<Address> clientBase{0};
std::atomic<bool> wallsAllowed{false}; // only a local loopback session may show anything
std::atomic<Updater> originalUpdater{nullptr};
std::atomic<SetAttribute> setAttribute{nullptr};
std::atomic<unsigned long long> appliedCount{0}, faultCount{0}, glowWrites{0};

bool ReadRaw(Address address, void* out, std::size_t bytes) noexcept {
    if (address < 0x10000 || address > 0x7FFFFFFFFFFFull || bytes == 0 || bytes > 256) return false;
    __try { std::memcpy(out, reinterpret_cast<const void*>(address), bytes); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool WriteRaw(Address address, const void* data, std::size_t bytes) noexcept {
    if (address < 0x10000 || address > 0x7FFFFFFFFFFFull || bytes == 0 || bytes > 64) return false;
    __try { std::memcpy(reinterpret_cast<void*>(address), data, bytes); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template<class T> bool Read(Address address, T& value) noexcept { return ReadRaw(address, &value, sizeof(T)); }

// Writes the two attributes the game's own updater writes, on every scene object of the pawn that is
// neither viewmodel nor first-person culled (the same filter the Osiris model glow uses). Plain
// arguments only: this function owns the structured exception handler.
void ApplyAttributes(Address pawn, const float color[4]) noexcept {
    const auto store = setAttribute.load(std::memory_order_acquire);
    if (!store) return;
    static const float on[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    __try {
        Address component = 0, array = 0;
        std::int32_t count = 0;
        if (!Read(pawn + build14201::PawnRenderComponent, component) || !component ||
            !Read(component + build14201::RenderUpdaterCount, count) || count <= 0 || count > 32 ||
            !Read(component + build14201::RenderUpdaterArray, array) || !array) return;
        for (std::int32_t i = 0; i < count; ++i) {
            Address record = 0, object = 0, attributes = 0;
            std::uint64_t flags = 0;
            if (!Read(array + static_cast<Address>(i) * sizeof(Address), record) || !record ||
                !Read(record + build14201::UpdaterRecordSceneObject, object) || !object ||
                !Read(object + build14201::SceneObjectRenderFlags, flags) ||
                (flags & (build14201::SceneFlagViewmodel | build14201::SceneFlagFirstPersonCulled)) ||
                !Read(object + build14201::SceneObjectAttributes, attributes) || !attributes) continue;
            store(reinterpret_cast<void*>(attributes), build14201::HashSpawnInvulnerability, on);
            store(reinterpret_cast<void*>(attributes), build14201::HashInvulnerabilityColor, color);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { faultCount.fetch_add(1); }
}

struct HookedPawn { Address pawn = 0, record = 0; std::atomic<bool> glowReady{false}; };
std::array<HookedPawn, 96> hooked{};
std::atomic<unsigned> hookedCount{0};
std::atomic<unsigned> prepared{0};

// What this pawn should get right now, from its live fields.
struct Verdict {
    bool chams = false, glow = false;
    float color[4]{};
    GlowTarget target{};
};
Verdict Judge(Address pawn, const WallSettings& s) noexcept {
    Verdict v;
    if (!wallsAllowed.load(std::memory_order_acquire) || (s.chams == WallMode::Off && s.glow == WallMode::Off)) return v;
    const auto client = clientBase.load(std::memory_order_acquire);
    Address localPawn = 0;
    PawnState state;
    std::uint8_t localTeam = 0;
    if (!client || !Read(client + Offsets::Globals::client_dll::dwLocalPlayerPawn, localPawn)) return v;
    if (localPawn) {
        Read(localPawn + S::C_BaseEntity::m_iTeamNum, localTeam);
        if (!IsPlayableTeam(localTeam)) localTeam = 0;
    }
    state.isLocal = pawn == localPawn;
    std::uint32_t localController = 0xFFFFFFFFu;
    if (localPawn) Read(localPawn + build14201::PawnController, localController);
    std::uint32_t mask[2]{};
    const bool seenNow = Read(pawn + S::C_CSPlayerPawn::m_entitySpottedState + S::EntitySpottedState_t::m_bSpottedByMask, mask) &&
                         IsSpottedBy(mask[0], mask[1], localController);
    state.visible = HoldVisible(pawn, seenNow, GetTickCount64());
    if (!Read(pawn + S::C_BaseEntity::m_iTeamNum, state.team) || !Read(pawn + S::C_BaseEntity::m_iHealth, state.health) ||
        !Read(pawn + S::C_BaseEntity::m_lifeState, state.lifeState)) return v;
    if (WantsPlayer(s.chams, localTeam, state)) {
        const Rgb c = PlayerColor(s, localTeam, state);
        v.color[0] = c.r / 255.0f; v.color[1] = c.g / 255.0f; v.color[2] = c.b / 255.0f; v.color[3] = 0.0f;
        v.chams = true;
    }
    if (WantsPlayer(s.glow, localTeam, state)) { v.target = PlayerGlow(s, localTeam, state); v.glow = true; }
    return v;
}

bool GlowReady(Address pawn) noexcept {
    const auto count = hookedCount.load(std::memory_order_acquire);
    for (unsigned i = 0; i < count && i < hooked.size(); ++i)
        if (hooked[i].pawn == pawn) return hooked[i].glowReady.load(std::memory_order_acquire);
    return false;
}

// Rewrites the glow fields from the render-rate hook. The game resets them on every network update,
// so a writer that only runs once per update leaves a short window each tick where the outline is off;
// writing again every frame closes it. Only fields that differ are written; m_bGlowing goes last.
void ApplyGlow(Address pawn, const GlowTarget& wanted) noexcept {
    const Address base = pawn + S::C_BaseModelEntity::m_Glow;
    GlowTarget live{};
    std::uint8_t glowing = 0;
    if (!Read(base + S::CGlowProperty::m_glowColorOverride, live.color) || !Read(base + S::CGlowProperty::m_iGlowType, live.type) ||
        !Read(base + S::CGlowProperty::m_nGlowRange, live.range) || !Read(base + S::CGlowProperty::m_bGlowing, glowing) || glowing > 1) return;
    live.glowing = glowing == 1;
    const auto delta = Difference(live, wanted);
    if (!delta.any()) return;
    const std::uint8_t on = 1;
    if (delta.color) WriteRaw(base + S::CGlowProperty::m_glowColorOverride, &wanted.color, sizeof(wanted.color));
    if (delta.type) WriteRaw(base + S::CGlowProperty::m_iGlowType, &wanted.type, sizeof(wanted.type));
    if (delta.range) WriteRaw(base + S::CGlowProperty::m_nGlowRange, &wanted.range, sizeof(wanted.range));
    if (delta.glowing) WriteRaw(base + S::CGlowProperty::m_bGlowing, &on, sizeof(on));
    glowWrites.fetch_add(1, std::memory_order_relaxed);
}

// Replaces the pawn's updater function: the original runs first, then the effects are applied.
std::uint64_t PawnUpdaterHook(void* pawn, void* unknown, bool flag) {
    const auto original = originalUpdater.load(std::memory_order_acquire);
    if (!original) return 0;
    const auto result = original(pawn, unknown, flag);
    const auto settings = GetWallSettings();
    const auto address = reinterpret_cast<Address>(pawn);
    const Verdict v = Judge(address, *settings);
    if (v.chams) {
        ApplyAttributes(address, v.color);
        appliedCount.fetch_add(1, std::memory_order_relaxed);
    }
    // Glow only after the engine pass saved the pawn's original glow fields (GlowReady), so restoring works.
    if (v.glow && GlowReady(address)) ApplyGlow(address, v.target);
    return result;
}

Address RecordOf(Address pawn) noexcept {
    Address record = 0, parameter = 0;
    return Read(pawn + build14201::PawnUpdaterRecord, record) && record &&
           Read(record + build14201::UpdaterRecordParameter, parameter) && parameter == pawn ? record : 0;
}
} // namespace

void ChamsSetAllowed(bool allowed) noexcept { wallsAllowed.store(allowed, std::memory_order_release); }

bool ChamsPrepare(std::uintptr_t client) noexcept {
    if (prepared.load() == 1 && clientBase.load() == client) return true;
    prepared.store(2); // 2 = not this build
    std::array<unsigned char, 20> updater{}, store{};
    if (!client || !ReadRaw(client + build14201::PawnSceneUpdater, updater.data(), updater.size()) ||
        !ReadRaw(client + build14201::SetSceneObjectAttributeFloat4, store.data(), store.size()) ||
        updater != build14201::PawnSceneUpdaterPrologue || store != build14201::SetSceneAttributePrologue) return false;
    clientBase.store(client);
    originalUpdater.store(reinterpret_cast<Updater>(client + build14201::PawnSceneUpdater));
    setAttribute.store(reinterpret_cast<SetAttribute>(client + build14201::SetSceneObjectAttributeFloat4));
    prepared.store(1);
    return true;
}

// Drops entries whose record is gone or no longer belongs to the pawn (entity deleted).
void Purge() noexcept {
    const auto count = hookedCount.load();
    unsigned kept = 0;
    for (unsigned i = 0; i < count; ++i) {
        Address parameter = 0, function = 0;
        if (Read(hooked[i].record + build14201::UpdaterRecordParameter, parameter) && parameter == hooked[i].pawn &&
            Read(hooked[i].record + build14201::UpdaterRecordFunction, function) && function == reinterpret_cast<Address>(&PawnUpdaterHook)) {
            if (kept != i) { hooked[kept].pawn = hooked[i].pawn; hooked[kept].record = hooked[i].record;
                             hooked[kept].glowReady.store(hooked[i].glowReady.load()); }
            ++kept;
        }
    }
    for (unsigned i = kept; i < count; ++i) { hooked[i].pawn = 0; hooked[i].record = 0; hooked[i].glowReady.store(false); }
    hookedCount.store(kept);
}

bool ChamsHookPawn(std::uintptr_t pawn) noexcept {
    if (prepared.load() != 1) return false;
    if (hookedCount.load() >= hooked.size() - 8) Purge();
    const auto record = RecordOf(pawn);
    Address function = 0;
    if (!record || !Read(record + build14201::UpdaterRecordFunction, function)) return false;
    if (function == reinterpret_cast<Address>(&PawnUpdaterHook)) return true;
    if (function != reinterpret_cast<Address>(originalUpdater.load())) return false; // someone else's, leave it
    const auto count = hookedCount.load();
    if (count >= hooked.size()) return false;
    const Address replacement = reinterpret_cast<Address>(&PawnUpdaterHook);
    if (!WriteRaw(record + build14201::UpdaterRecordFunction, &replacement, sizeof(replacement))) return false;
    hooked[count].pawn = pawn; hooked[count].record = record; hooked[count].glowReady.store(false);
    hookedCount.store(count + 1);
    return true;
}

void ChamsRestorePawn(std::uintptr_t pawn) noexcept {
    const auto original = reinterpret_cast<Address>(originalUpdater.load());
    if (!original) return;
    const auto record = RecordOf(pawn);
    Address function = 0;
    if (record && Read(record + build14201::UpdaterRecordFunction, function) && function == reinterpret_cast<Address>(&PawnUpdaterHook))
        WriteRaw(record + build14201::UpdaterRecordFunction, &original, sizeof(original));
    // Forget it either way: a record that no longer belongs to this pawn needs no restore.
    const auto count = hookedCount.load();
    for (unsigned i = 0; i < count; ++i)
        if (hooked[i].pawn == pawn) {
            hooked[i].pawn = hooked[count - 1].pawn; hooked[i].record = hooked[count - 1].record;
            hooked[i].glowReady.store(hooked[count - 1].glowReady.load());
            hooked[count - 1].pawn = 0; hooked[count - 1].record = 0; hooked[count - 1].glowReady.store(false);
            hookedCount.store(count - 1); break; }
}

void ChamsRestoreAll() noexcept {
    const auto original = reinterpret_cast<Address>(originalUpdater.load());
    if (!original) return;
    const auto count = hookedCount.exchange(0);
    for (unsigned i = 0; i < count; ++i) {
        Address function = 0, parameter = 0;
        // Only restore a record that is still this pawn's and still ours; freed memory is never written.
        if (Read(hooked[i].record + build14201::UpdaterRecordParameter, parameter) && parameter == hooked[i].pawn &&
            Read(hooked[i].record + build14201::UpdaterRecordFunction, function) && function == reinterpret_cast<Address>(&PawnUpdaterHook))
            WriteRaw(hooked[i].record + build14201::UpdaterRecordFunction, &original, sizeof(original));
        hooked[i].pawn = 0; hooked[i].record = 0; hooked[i].glowReady.store(false);
    }
}

void ChamsSetGlowReady(std::uintptr_t pawn, bool ready) noexcept {
    const auto count = hookedCount.load();
    for (unsigned i = 0; i < count && i < hooked.size(); ++i)
        if (hooked[i].pawn == pawn) { hooked[i].glowReady.store(ready, std::memory_order_release); return; }
}

ChamsStatus GetChamsStatus() noexcept {
    return {prepared.load(), hookedCount.load(), appliedCount.load(), faultCount.load(), glowWrites.load()};
}

} // namespace cs2
