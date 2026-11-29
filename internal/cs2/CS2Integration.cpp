#include "../overlay/overlay.h"
#include "CS2Bindings.hpp"
#include "Build14201.hpp"

#include "AppearanceBudget.hpp"
#include "AppearanceAttributes.hpp"
#include "StickerMaterialKey.hpp"
#include "WeaponPlacement.hpp"
#include "SkyCatalog.hpp"
#include "KnifeModels.hpp"
#include "CS2Input.hpp"
#include "InstanceCallbackTable.hpp"
#include "GloveChanger.hpp"
#include "WearableSettings.hpp"
#if CS2_WALLS
#include "WallGlow.hpp"
#include "Chams.hpp"
#include "Visibility.hpp"
#include "../overlay/EspData.hpp"
#include "../overlay/EspOverlay.hpp"
#endif
#include <chrono>
#include "../instrumentation/WindowsProcessMemory.hpp"
#include <memory>
#include <mutex>
#include <cwchar>
#include <cstring>
#include <array>
#include "../Offsets.hpp"

extern "C" DWORD WINAPI ConfigureInternalInstrumentation(const instrumentation::ItemLayout*, instrumentation::IEngineBindings*);
extern "C" DWORD WINAPI StartInternalMenu(HWND);
extern "C" void WINAPI StopInternalSkinChanger();
extern "C" BOOL WINAPI UpdateInternalInstrumentation(instrumentation::ScanReport*);
extern "C" int WINAPI GetInternalMenuState();
extern "C" void WINAPI CreditStatTrakKills(unsigned slot, int kills);

namespace {
using FrameFn = void (*)(void*, int);
std::atomic<FrameFn> originalFrame{nullptr};
std::atomic<cs2::CS2Bindings*> activeBinding{nullptr};
std::atomic<void*> clientInstance{nullptr};
std::atomic<DWORD> integrationState{0}, integrationError{0};
std::mutex startupMutex;
instrumentation::WindowsProcessMemory memory;
// Once published to a detour, these resources deliberately live until process exit.
std::unique_ptr<cs2::CS2Bindings> binding;
std::atomic<std::uint64_t> cosmeticRefreshes{0};
cs2::InstanceCallbackTable<cs2::build14201::ClientVtableSlots> frameCallbacks;

cs2::AppearanceBudget appearanceBudget;
std::atomic<std::uint64_t> refreshAttempts{0}, refreshFailures{0}, scans{0}, lastScanUs{0}, maxScanUs{0};
std::atomic<std::uint64_t> lastRefreshUs{0}, maxRefreshUs{0}, cachedScans{0};
std::atomic<std::uint64_t> lastPageQueries{0};
struct WarmModel { unsigned definition = 0; instrumentation::Address resource = 0; };
std::array<WarmModel, 19> warmModels{};
std::array<WarmModel, 64> warmAgents{};
std::unique_ptr<cs2::GloveChanger> gloveChanger;
std::unique_ptr<cs2::AgentChanger> agentChanger;
std::atomic<std::uint64_t> gloveUpdates{0}, gloveFailures{0}, agentUpdates{0}, agentFailures{0};
std::atomic<DWORD> gloveState{0}, agentState{0};
std::atomic<std::uint64_t> hudRefreshes{0}, hudMisses{0};

// The HUD weapon-selection panel, verified by both RTTI locators; 0 if absent.
instrumentation::Address HudWeaponPanel(instrumentation::Address client) noexcept {
    using instrumentation::Address;
    using Find = Address (*)(const char*);
    Address element = 0;
    __try {
        element = reinterpret_cast<Find>(client + cs2::build14201::FindHudElement)("HudWeaponSelection");
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (element < cs2::build14201::HudElementOffset) return 0;
    const auto panel = element - cs2::build14201::HudElementOffset;
    const auto locatorOf = [](Address object) noexcept {
        Address vtable = 0, locator = 0;
        return memory.Read(object, &vtable, sizeof(vtable)) && vtable > sizeof(Address) &&
            memory.Read(vtable - sizeof(Address), &locator, sizeof(locator)) ? locator : 0;
    };
    if (locatorOf(panel) != client + cs2::build14201::HudSelectionLocator ||
        locatorOf(element) != client + cs2::build14201::HudElementLocator) return 0;
    return panel;
}

// Clears the HUD row showing this weapon so it is rebuilt with the new skin.
// Engine thread only (stage-7 callback, same thread as the HUD).
void RefreshHudWeapon(instrumentation::Address client, std::uint32_t weaponHandle) noexcept {
    using instrumentation::Address;
    using namespace cs2::build14201;
    // A missing element makes the game print a dev warning per lookup: back off.
    static std::uint64_t retryAt = 0;
    const auto now = GetTickCount64();
    if (now < retryAt) return;
    const auto panel = HudWeaponPanel(client);
    std::int32_t count = 0;
    Address rows = 0;
    if (!panel || !memory.Read(panel + HudRowCount, &count, sizeof(count)) || count <= 0 || count > 64 ||
        !memory.Read(panel + HudRows, &rows, sizeof(rows)) || !memory.Readable(rows, static_cast<std::size_t>(count) * HudRowStride)) {
        retryAt = now + 10000;
        hudMisses.fetch_add(1);
        return;
    }
    for (std::int32_t row = count - 1; row >= 0; --row) {
        std::uint32_t handle = 0;
        if (!memory.Read(rows + static_cast<Address>(row) * HudRowStride + HudRowHandle, &handle, sizeof(handle)) || handle != weaponHandle)
            continue;
        using Clear = std::int64_t (*)(Address, std::int32_t, std::int64_t);
        __try {
            reinterpret_cast<Clear>(client + ClearHudWeapon)(panel, row, 0);
            hudRefreshes.fetch_add(1);
        } __except (EXCEPTION_EXECUTE_HANDLER) { hudMisses.fetch_add(1); }
        return;
    }
    // No row yet: the HUD builds it later, from the already updated item.
}

bool ApplyGlove(instrumentation::Address item, const cs2::GloveProfile& profile, void* context) noexcept {
    using SetAttribute = void (*)(void*, const char*, float);
    const auto client = reinterpret_cast<instrumentation::Address>(context);
    __try {
        const auto setter = reinterpret_cast<SetAttribute>(client + cs2::build14201::SetAttributeByName);
        setter(reinterpret_cast<void*>(item), "set item texture prefab", static_cast<float>(profile.paint));
        setter(reinterpret_cast<void*>(item), "set item texture seed", static_cast<float>(profile.seed));
        setter(reinterpret_cast<void*>(item), "set item texture wear", profile.wear);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

// Without this the hand model keeps the default glove mesh even though the
// glove item, attributes and reapply flag are correct (gloves "applied" but
// invisible). Mirrors SkinChangerCS2's set_body_group after writing gloves.
bool FinishGlove(instrumentation::Address pawn, void* context) noexcept {
    using SetBodygroup = void (*)(void*, const char*, unsigned);
    const auto client = reinterpret_cast<instrumentation::Address>(context);
    __try {
        reinterpret_cast<SetBodygroup>(client + cs2::build14201::SetBodygroupByName)(
            reinterpret_cast<void*>(pawn), "first_or_third_person", 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool ApplyAgent(instrumentation::Address pawn, const char* path, void* context) noexcept {
    using instrumentation::Address;
    const auto client = reinterpret_cast<Address>(context);
    const cs2::AgentModel* selected = nullptr;
    for (const auto& model : cs2::AgentModels) if (std::strcmp(path, model.path) == 0) { selected = &model; break; }
    if (selected) {
        bool ready = false;
        for (const auto& warm : warmAgents) if (warm.definition == selected->definition && warm.resource) ready = true;
        if (!ready) {
            for (auto& warm : warmAgents) if (!warm.definition) {
                Address system = 0, vtable = 0, request = 0;
                if (!memory.Read(client + cs2::build14201::ResourceSystem, &system, sizeof(system)) ||
                    !memory.Read(system, &vtable, sizeof(vtable)) || !memory.Read(vtable + 0x60, &request, sizeof(request)) ||
                    !memory.Readable(request, 16)) return false;
                using Request = void (*)(void*, Address*, const char*);
                __try {
                    reinterpret_cast<Request>(request)(reinterpret_cast<void*>(system), &warm.resource, path);
                    if (warm.resource) warm.definition = selected->definition;
                } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
                break;
            }
            return false; // Allow a later engine update to consume the resource.
        }
    }
    using SetModel = void (*)(void*, const char*);
    __try {
        reinterpret_cast<SetModel>(client + cs2::build14201::SetModel)(reinterpret_cast<void*>(pawn), path);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void UpdateWearables(std::uint64_t now) noexcept {
    const auto settings = cs2::GetWearableSettings();
    auto* current = activeBinding.load(std::memory_order_acquire);
    if (!current || !gloveChanger || !agentChanger) return;
    if (!settings->gloves.enabled && !settings->glovesT.enabled && !settings->terrorists.enabled && !settings->counterTerrorists.enabled &&
        !agentChanger->HasOverride()) { gloveState.store(0); agentState.store(0); return; }
    if (!current->TryBeginUpdate()) { gloveState.store(3); agentState.store(1); return; }
    struct End { cs2::CS2Bindings* value; ~End() { value->EndUpdate(); } } end{current};
    instrumentation::Address pawn = 0, identity = 0;
    std::uint32_t handle = 0;
    const auto client = reinterpret_cast<instrumentation::Address>(GetModuleHandleW(L"client.dll"));
    if (!memory.Read(client + Offsets::Globals::client_dll::dwLocalPlayerPawn, &pawn, sizeof(pawn)) ||
        !memory.Read(pawn + cs2::build14201::InstanceIdentity, &identity, sizeof(identity)) ||
        !memory.Read(identity + cs2::build14201::IdentityHandle, &handle, sizeof(handle))) return;
    const auto agent = agentChanger->Update(pawn, handle, settings->terrorists, settings->counterTerrorists, now);
    agentState.store(static_cast<DWORD>(agent));
    if (agent == cs2::AgentResult::Applied || agent == cs2::AgentResult::Restored) {
        agentUpdates.fetch_add(1);
        gloveChanger->RequestRefresh();
    } else if (agent == cs2::AgentResult::Failed) agentFailures.fetch_add(1);
    const auto glove = gloveChanger->Update(pawn, current->LocalTeam() == 2 ? settings->glovesT : settings->gloves, now);
    gloveState.store(static_cast<DWORD>(glove));
    const auto metrics = gloveChanger->Metrics();
    gloveUpdates.store(metrics.applied); gloveFailures.store(metrics.failures);
}

// A material binding (strong handle) for a .vmat path through materialsystem2's
// FindOrCreateFromResource; 0 if the interface or its verified prologue is missing.
instrumentation::Address RequestMaterial(const char* path) noexcept {
    using instrumentation::Address;
    static Address system = 0;
    if (!system) {
        const auto module = GetModuleHandleW(L"materialsystem2.dll");
        using CreateInterface = void* (*)(const char*, int*);
        const auto create = module ? reinterpret_cast<CreateInterface>(GetProcAddress(module, "CreateInterface")) : nullptr;
        if (!create) return 0;
        __try { system = reinterpret_cast<Address>(create("VMaterialSystem2_001", nullptr)); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
        if (!system) return 0;
    }
    Address vtable = 0, method = 0;
    std::array<unsigned char, 20> bytes{};
    if (!memory.Read(system, &vtable, sizeof(vtable)) ||
        !memory.Read(vtable + cs2::build14201::MaterialFindOrCreateSlot * sizeof(Address), &method, sizeof(method)) ||
        !memory.Read(method, bytes.data(), bytes.size()) || bytes != cs2::build14201::MaterialFindOrCreatePrologue) return 0;
    Address binding = 0;
    using Find = Address* (*)(void*, Address*, const char*);
    __try { reinterpret_cast<Find>(method)(reinterpret_cast<void*>(system), &binding, path); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return binding;
}

// FindOrCreateFromResource only finds resources already loaded; a sky from another map is
// not ("requested but is not in the system", then a placeholder that drew grey clouds in
// game). Load it first with the resource system's blocking just-in-time load (slot 41),
// once per sky id per game session. Its name argument is a CBufferString: length, then
// flags with bit 30 = text stored inline at +8 (bit 31 = not owned by the callee).
// The full resource name (see build14201::MaterialResourceName): CBufferString with 0xC8 inline
// chars, then the name hash and the type. Filled by the game's own helper, never by hand.
struct ResourceName {
    std::int32_t length = 0;
    std::uint32_t flags = 0xC00000C8u;
    char text[0xC8]{};
    std::uint64_t hash = 0, type = 0;
};
static_assert(sizeof(ResourceName) == 0xE0 && offsetof(ResourceName, hash) == 0xD0);
// 0 = loaded and resident, 4 = not resident after the load (the sky is never written),
// 8 = resource system / helper / slot prologue not as expected, 9 = a call faulted.
// The real CResourceSystem ("ResourceSystem013"). client.dll's build14201::ResourceSystem
// global is host.dll's CGameModelInfo (models only), so it cannot load materials.
instrumentation::Address ResourceSystemInterface() noexcept {
    static instrumentation::Address system = 0;
    if (system) return system;
    const auto module = GetModuleHandleW(L"resourcesystem.dll");
    using CreateInterface = void* (*)(const char*, int*);
    const auto create = module ? reinterpret_cast<CreateInterface>(GetProcAddress(module, "CreateInterface")) : nullptr;
    if (!create) return 0;
    __try { system = reinterpret_cast<instrumentation::Address>(create("ResourceSystem013", nullptr)); }
    __except (EXCEPTION_EXECUTE_HANDLER) { system = 0; }
    return system;
}
template <std::size_t N>
instrumentation::Address VerifiedSlot(instrumentation::Address object, unsigned slot, const std::array<unsigned char, N>& prologue) noexcept {
    using instrumentation::Address;
    Address vtable = 0, method = 0;
    std::array<unsigned char, N> bytes{};
    if (!object || !memory.Read(object, &vtable, sizeof(vtable)) ||
        !memory.Read(vtable + slot * sizeof(Address), &method, sizeof(method)) ||
        !memory.Read(method, bytes.data(), bytes.size()) || bytes != prologue) return 0;
    return method;
}
// Builds the name with materialsystem2's helper (text, hash, type 'vmat'). false if the helper
// is not the verified one or rejects the path.
bool MaterialResourceNameFor(const char* path, ResourceName& name) noexcept {
    using instrumentation::Address;
    const auto module = reinterpret_cast<Address>(GetModuleHandleW(L"materialsystem2.dll"));
    if (!module || std::strlen(path) >= 0xC0) return false;
    const Address helper = module + cs2::build14201::MaterialResourceName;
    std::array<unsigned char, 20> bytes{};
    if (!memory.Read(helper, bytes.data(), bytes.size()) || bytes != cs2::build14201::MaterialResourceNamePrologue) return false;
    using Fill = std::uint64_t (*)(ResourceName*, const char*, std::uint64_t);
    __try { return (reinterpret_cast<Fill>(helper)(&name, path, cs2::build14201::ResourceTypeMaterial) & 0xFF) != 0 && name.hash; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
DWORD BlockingLoadResource(instrumentation::Address, const char* path) noexcept {
    using instrumentation::Address;
    const Address system = ResourceSystemInterface();
    const Address load = VerifiedSlot(system, cs2::build14201::ResourceBlockingLoadSlot, cs2::build14201::ResourceBlockingLoadPrologue);
    const Address status = VerifiedSlot(system, cs2::build14201::ResourceStatusSlot, cs2::build14201::ResourceStatusPrologue);
    ResourceName name;
    if (!load || !status || !MaterialResourceNameFor(path, name)) return 8;
    using Load = void* (*)(void*, ResourceName*, void*);
    using Status = int (*)(void*, ResourceName*);
    __try {
        if (reinterpret_cast<Status>(status)(reinterpret_cast<void*>(system), &name) == cs2::build14201::ResourceStatusResident) return 0;
        reinterpret_cast<Load>(load)(reinterpret_cast<void*>(system), &name, nullptr);
        return reinterpret_cast<Status>(status)(reinterpret_cast<void*>(system), &name) == cs2::build14201::ResourceStatusResident ? 0 : 4;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 9; }
}

// Sky override: every C_EnvSky of the map gets the chosen sky material (m_hSkyMaterial), then
// the entity's own SkyStateChanged callback, as after a network update. The lighting-only
// material stays the map's, so lighting/ambient are unchanged. Id 0 writes the original back.
// Each assignment takes its own resource reference (released by the entity when the map ends);
// the original's reference stays with the entity and is handed back on restore.
struct SkyTarget {
    std::uint32_t handle = 0;
    instrumentation::Address original = 0, applied = 0;
    std::uint16_t appliedId = 0;
};
std::array<SkyTarget, 8> skyTargets{};
std::size_t skyTargetCount = 0;
ULONGLONG nextSkyScan = 0;
std::array<DWORD, 64> skyFailures{}; // per sky id, for the current map: load result != 0
// 0 = off, 1 = looking for the sky entity, 2 = applied, 3 = restored,
// 4 = material not loaded, 5 = field write failed, 6 = SkyStateChanged faulted
std::atomic<DWORD> skyState{0}, skyEntities{0};
std::atomic<std::uint64_t> skyUpdates{0};
constexpr const char* EnvSkyClass = ".?AVC_EnvSky@@";
bool NotifySkyChanged(instrumentation::Address client, instrumentation::Address entity) noexcept {
    __try {
        reinterpret_cast<void (*)(void*)>(client + cs2::build14201::SkyStateChanged)(reinterpret_cast<void*>(entity));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void UpdateSky(std::uint64_t now) noexcept {
    using instrumentation::Address;
    const auto settings = cs2::GetWearableSettings();
    const auto* sky = cs2::FindSky(settings->sky);
    bool touched = false;
    for (std::size_t i = 0; i < skyTargetCount; ++i) touched = touched || skyTargets[i].applied;
    if (!sky && !touched) { skyState.store(0); return; }
    auto* current = activeBinding.load(std::memory_order_acquire);
    if (!current || !current->TryBeginUpdate()) return;
    struct End { cs2::CS2Bindings* value; ~End() { value->EndUpdate(); } } end{current};
    const auto client = reinterpret_cast<Address>(GetModuleHandleW(L"client.dll"));
    // Entities from the last scan must still be C_EnvSky with the same handle (map change).
    for (std::size_t i = 0; i < skyTargetCount; ++i)
        if (!current->EntityOf(skyTargets[i].handle, EnvSkyClass)) { skyTargetCount = 0; break; }
    if (!skyTargetCount) {
        if (!sky || now < nextSkyScan) { skyState.store(sky ? 1 : 0); return; }
        nextSkyScan = now + 3000;
        skyFailures = {}; // new map: its own manifest, so every sky is checked again
        std::array<Address, 8> entities{};
        std::array<std::uint32_t, 8> handles{};
        skyTargetCount = current->FindEntities(EnvSkyClass, entities.data(), handles.data(), entities.size());
        skyEntities.store(static_cast<DWORD>(skyTargetCount));
        for (std::size_t i = 0; i < skyTargetCount; ++i) {
            skyTargets[i] = {handles[i]};
            memory.Read(entities[i] + cs2::build14201::EnvSkyMaterial, &skyTargets[i].original, sizeof(Address));
        }
        if (!skyTargetCount) { skyState.store(1); return; }
    }
    DWORD state = sky ? 2 : 3;
    // Which entities still need a write (their material is not what we last wrote for this id).
    std::array<Address, 8> pending{}; // = skyTargets size
    bool anyPending = false;
    for (std::size_t i = 0; i < skyTargetCount; ++i) {
        auto& target = skyTargets[i];
        const auto entity = current->EntityOf(target.handle, EnvSkyClass);
        Address material = 0;
        if (!entity || !memory.Read(entity + cs2::build14201::EnvSkyMaterial, &material, sizeof(material))) continue;
        // Not what we wrote: the map (re)set this entity, so its current material is the
        // original now. Never hand back an original from an earlier map (unloaded with it).
        if (target.applied && material != target.applied) { target.original = material; target.applied = 0; target.appliedId = 0; }
        if (sky && target.applied && material == target.applied && target.appliedId == sky->id) continue;
        if (!sky && !target.applied) continue;
        pending[i] = entity;
        anyPending = true;
    }
    if (!anyPending) { skyState.store(state); return; }
    if (sky) {
        // Checked right before every write: a map change (also a remote server's changelevel)
        // unloads the just-in-time manifest, so "resident" from an earlier map means nothing.
        // A failed sky id is not retried until the next map (skyFailures is reset on rescan).
        auto& failure = skyFailures[sky->id % skyFailures.size()];
        if (failure) { skyState.store(failure); return; }
        if (const auto result = BlockingLoadResource(client, sky->path)) { failure = result; skyState.store(result); return; }
    }
    for (std::size_t i = 0; i < skyTargetCount; ++i) {
        auto& target = skyTargets[i];
        const auto entity = pending[i];
        if (!entity) continue;
        Address next = target.original;
        if (sky) {
            // Its own reference per assignment (the entity releases it with the map).
            next = RequestMaterial(sky->path);
            if (!next) { state = 4; continue; }
        }
        if (!memory.Write(entity + cs2::build14201::EnvSkyMaterial, &next, sizeof(next))) { state = 5; continue; }
        if (!NotifySkyChanged(client, entity)) state = 6;
        target.applied = sky ? next : 0;
        target.appliedId = sky ? sky->id : 0;
        skyUpdates.fetch_add(1);
    }
    skyState.store(state);
}

#if CS2_WALLS
// Walls: the game's own outline glow (CGlowProperty on C_BaseModelEntity) switched on for player
// pawns, dropped weapons and the planted bomb, which it draws through geometry. Runs under the
// update guard, so only in a verified session of the allowed kind (loopback unless the remote
// build was configured otherwise). Each entity's glow fields are saved before the first write and
// written back when it stops qualifying or the option goes off. Fields are only written when they
// differ. The same pass publishes the entity roster the ESP overlay thread reads (EspData.hpp).
enum class WallKind : std::uint8_t { Player, Weapon, Bomb };
struct WallSlot {
    std::uint32_t handle = 0;
    WallKind kind = WallKind::Player;
    cs2::GlowTarget original{};
    bool touched = false;
};
constexpr std::size_t WallSlotCapacity = cs2::EspRoster::MaxPawns + cs2::EspRoster::MaxItems + 4;
std::array<WallSlot, WallSlotCapacity> wallSlots{};
std::size_t wallSlotCount = 0;
ULONGLONG nextWallScan = 0;
// 0 = off, 1 = on but no entity qualifies yet, 2 = glowing at least one entity,
// 3 = a field read or write failed on the last pass
std::atomic<DWORD> wallState{0}, wallTargets{0}, wallRoster{0};
std::atomic<std::uint64_t> wallWrites{0}, wallFailures{0};
constexpr const char* PlayerPawnClass = ".?AVC_CSPlayerPawn@@";
constexpr const char* WeaponBaseClass = ".?AVC_CSWeaponBase@@";
constexpr const char* PlantedBombClass = ".?AVC_PlantedC4@@";

bool ReadGlow(instrumentation::Address pawn, cs2::GlowTarget& glow) noexcept {
    namespace S = Offsets::Schema::client_dll;
    const auto base = pawn + S::C_BaseModelEntity::m_Glow;
    std::uint8_t glowing = 0;
    if (!memory.Read(base + S::CGlowProperty::m_glowColorOverride, &glow.color, sizeof(glow.color)) ||
        !memory.Read(base + S::CGlowProperty::m_iGlowType, &glow.type, sizeof(glow.type)) ||
        !memory.Read(base + S::CGlowProperty::m_nGlowRange, &glow.range, sizeof(glow.range)) ||
        !memory.Read(base + S::CGlowProperty::m_bGlowing, &glowing, sizeof(glowing)) || glowing > 1) return false;
    glow.glowing = glowing == 1;
    return true;
}
// m_bGlowing goes last when switching on and first when switching off, so the renderer never
// sees the flag with half-written parameters.
bool WriteGlow(instrumentation::Address pawn, const cs2::GlowTarget& wanted, const cs2::GlowDelta& delta) noexcept {
    namespace S = Offsets::Schema::client_dll;
    const auto base = pawn + S::C_BaseModelEntity::m_Glow;
    const std::uint8_t flag = wanted.glowing ? 1 : 0;
    if (!wanted.glowing && delta.glowing && !memory.Write(base + S::CGlowProperty::m_bGlowing, &flag, sizeof(flag))) return false;
    if (delta.color && !memory.Write(base + S::CGlowProperty::m_glowColorOverride, &wanted.color, sizeof(wanted.color))) return false;
    if (delta.type && !memory.Write(base + S::CGlowProperty::m_iGlowType, &wanted.type, sizeof(wanted.type))) return false;
    if (delta.range && !memory.Write(base + S::CGlowProperty::m_nGlowRange, &wanted.range, sizeof(wanted.range))) return false;
    if (wanted.glowing && delta.glowing && !memory.Write(base + S::CGlowProperty::m_bGlowing, &flag, sizeof(flag))) return false;
    return true;
}
bool ReadPawnState(instrumentation::Address pawn, instrumentation::Address localPawn, std::uint32_t localController,
                   std::uint64_t now, cs2::PawnState& state) noexcept {
    namespace S = Offsets::Schema::client_dll;
    state.isLocal = pawn == localPawn;
    if (!(memory.Read(pawn + S::C_BaseEntity::m_iTeamNum, &state.team, sizeof(state.team)) &&
          memory.Read(pawn + S::C_BaseEntity::m_iHealth, &state.health, sizeof(state.health)) &&
          memory.Read(pawn + S::C_BaseEntity::m_lifeState, &state.lifeState, sizeof(state.lifeState)))) return false;
    // Visible to the local player: the pawn's spotted-by mask has the local player's slot bit set.
    std::uint32_t mask[2]{};
    const auto spotted = pawn + S::C_CSPlayerPawn::m_entitySpottedState + S::EntitySpottedState_t::m_bSpottedByMask;
    const bool seenNow = memory.Read(spotted, mask, sizeof(mask)) && cs2::IsSpottedBy(mask[0], mask[1], localController);
    state.visible = cs2::HoldVisible(pawn, seenNow, now);
    return true;
}
// A weapon lying on the ground has no owner.
bool IsDroppedWeapon(instrumentation::Address weapon) noexcept {
    std::uint32_t owner = 0;
    return memory.Read(weapon + cs2::build14201::OwnerHandle, &owner, sizeof(owner)) && owner == 0xFFFFFFFFu;
}

void UpdateWalls(std::uint64_t now) noexcept {
    using instrumentation::Address;
    // Walls (glow, chams, ESP) only ever run in a local loopback session, also in the build that allows
    // remote cosmetics: outside one the settings read as all-off, which also puts everything back.
    auto* current = activeBinding.load(std::memory_order_acquire);
    const bool localSession = current && current->IsLocalSession();
    cs2::ChamsSetAllowed(localSession);
    static const auto offSettings = std::make_shared<const cs2::WallSettings>();
    const auto settings = localSession ? cs2::GetWallSettings() : offSettings;
    const bool glowPlayers = settings->glow != cs2::WallMode::Off;
    const bool chamsOn = settings->chams != cs2::WallMode::Off;
    const bool wantPlayers = glowPlayers || chamsOn || settings->esp != cs2::WallMode::Off;
    const bool wantWeapons = settings->glowWeapons || settings->espWeapons;
    const bool wantBomb = settings->glowBomb || settings->espBomb;
    bool touched = false;
    for (std::size_t i = 0; i < wallSlotCount; ++i) touched = touched || wallSlots[i].touched;
    touched = touched || cs2::GetChamsStatus().hooked > 0; // wrapped updaters still to put back
    if (!wantPlayers && !wantWeapons && !wantBomb && !touched) {
        wallState.store(0); wallTargets.store(0);
        if (wallRoster.exchange(0)) cs2::PublishEspRoster(cs2::EspRoster{});
        return;
    }
    if (!current || !current->TryBeginUpdate()) return;
    struct End { cs2::CS2Bindings* value; ~End() { value->EndUpdate(); } } end{current};
    const auto client = reinterpret_cast<Address>(GetModuleHandleW(L"client.dll"));
    Address localPawn = 0;
    if (!client || !memory.Read(client + Offsets::Globals::client_dll::dwLocalPlayerPawn, &localPawn, sizeof(localPawn)) || !localPawn) return;
    const auto localTeam = current->LocalTeam();
    std::uint32_t localController = 0xFFFFFFFFu;
    memory.Read(localPawn + cs2::build14201::PawnController, &localController, sizeof(localController));
    const bool hookOn = chamsOn || glowPlayers; // the per-frame updater hook serves both
    if (hookOn) cs2::ChamsPrepare(client);
    // The handle lists are refreshed twice a second; every pass re-validates each handle below.
    if (now >= nextWallScan) {
        nextWallScan = now + 500;
        std::array<WallSlot, WallSlotCapacity> next{};
        std::size_t count = 0;
        const auto adopt = [&](std::uint32_t handle, WallKind kind) {
            if (count >= next.size()) return;
            next[count] = {handle, kind, {}, false};
            for (std::size_t j = 0; j < wallSlotCount; ++j)
                if (wallSlots[j].handle == handle && wallSlots[j].kind == kind) { next[count] = wallSlots[j]; break; }
            ++count;
        };
        std::array<Address, cs2::EspRoster::MaxPawns> pawns{};
        std::array<std::uint32_t, cs2::EspRoster::MaxPawns> pawnHandles{};
        if (wantPlayers) {
            const auto found = current->FindEntities(PlayerPawnClass, pawns.data(), pawnHandles.data(), pawns.size());
            for (std::size_t i = 0; i < found; ++i) adopt(pawnHandles[i], WallKind::Player);
        }
        std::array<Address, 256> weapons{};
        std::array<std::uint32_t, 256> weaponHandles{};
        if (wantWeapons) {
            const auto found = current->FindEntities(WeaponBaseClass, weapons.data(), weaponHandles.data(), weapons.size());
            std::size_t kept = 0;
            for (std::size_t i = 0; i < found && kept < cs2::EspRoster::MaxItems - 4; ++i)
                if (IsDroppedWeapon(weapons[i])) { adopt(weaponHandles[i], WallKind::Weapon); ++kept; }
        }
        if (wantBomb) {
            std::array<Address, 4> bombs{};
            std::array<std::uint32_t, 4> bombHandles{};
            const auto found = current->FindEntities(PlantedBombClass, bombs.data(), bombHandles.data(), bombs.size());
            for (std::size_t i = 0; i < found; ++i) adopt(bombHandles[i], WallKind::Bomb);
        }
        // An entity that vanished took its glow state with it; nothing to restore.
        wallSlots = next;
        wallSlotCount = count;
    }
    bool failed = false;
    DWORD glowing = 0;
    cs2::EspRoster roster;
    roster.publishedAt = now;
    for (std::size_t i = 0; i < wallSlotCount; ++i) {
        auto& slot = wallSlots[i];
        const char* cls = slot.kind == WallKind::Player ? PlayerPawnClass : slot.kind == WallKind::Weapon ? WeaponBaseClass : PlantedBombClass;
        const auto entity = current->EntityOf(slot.handle, cls);
        if (!entity) { slot.touched = false; continue; }
        bool want = false;
        cs2::GlowTarget wanted{};
        if (slot.kind == WallKind::Player) {
            if (roster.pawnCount < roster.pawns.size()) roster.pawns[roster.pawnCount++] = slot.handle;
            if (hookOn) cs2::ChamsHookPawn(entity);
            else if (cs2::GetChamsStatus().hooked > 0) cs2::ChamsRestorePawn(entity);
            cs2::PawnState state;
            if (!ReadPawnState(entity, localPawn, localController, now, state)) { failed = true; continue; }
            want = glowPlayers && cs2::WantsPlayer(settings->glow, localTeam, state);
            if (want) wanted = cs2::PlayerGlow(*settings, localTeam, state);
        } else if (slot.kind == WallKind::Weapon) {
            const bool dropped = IsDroppedWeapon(entity);
            if (dropped && settings->espWeapons && roster.itemCount < roster.items.size()) roster.items[roster.itemCount++] = {slot.handle, false};
            want = dropped && settings->glowWeapons;
            if (want) wanted = cs2::ItemGlow(*settings, false);
        } else {
            if (settings->espBomb && roster.itemCount < roster.items.size()) roster.items[roster.itemCount++] = {slot.handle, true};
            want = settings->glowBomb;
            if (want) wanted = cs2::ItemGlow(*settings, true);
        }
        cs2::GlowTarget live{};
        if (!ReadGlow(entity, live)) { failed = true; continue; }
        if (want) {
            if (!slot.touched) {
                slot.original = live; slot.touched = true;
                if (slot.kind == WallKind::Player) cs2::ChamsSetGlowReady(entity, true); // from now the frame hook may rewrite it
            }
            const auto delta = cs2::Difference(live, wanted);
            if (delta.any()) {
                if (!WriteGlow(entity, wanted, delta)) { failed = true; wallFailures.fetch_add(1); continue; }
                wallWrites.fetch_add(1);
            }
            ++glowing;
        } else if (slot.touched) {
            if (slot.kind == WallKind::Player) cs2::ChamsSetGlowReady(entity, false);
            const auto delta = cs2::Difference(live, slot.original);
            if (delta.any()) {
                if (!WriteGlow(entity, slot.original, delta)) { failed = true; wallFailures.fetch_add(1); continue; }
                wallWrites.fetch_add(1);
            }
            slot.touched = false;
        }
    }
    cs2::PublishEspRoster(roster);
    wallRoster.store(1);
    wallTargets.store(glowing);
    wallState.store(failed ? 3 : (!glowPlayers && !settings->glowWeapons && !settings->glowBomb) ? 0 : glowing ? 2 : 1);
}

#endif // CS2_WALLS

bool RequestModel(instrumentation::Address client, WarmModel& warm, const cs2::KnifeModel& model) noexcept {
    using instrumentation::Address;
    Address system = 0, vtable = 0, request = 0;
    if (!memory.Read(client + cs2::build14201::ResourceSystem, &system, sizeof(system)) ||
        !memory.Read(system, &vtable, sizeof(vtable)) || !memory.Read(vtable + 0x60, &request, sizeof(request)) ||
        !memory.Readable(request, 16)) return false;
    using Request = void (*)(void*, Address*, const char*);
    __try {
        reinterpret_cast<Request>(request)(reinterpret_cast<void*>(system), &warm.resource, model.path);
        if (warm.resource) warm.definition = model.definition;
        return warm.resource != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool KnifeModelReady(instrumentation::Address client, unsigned definition) noexcept {
    if (!definition) return true;
    const auto* model = cs2::FindKnife(definition);
    if (!model) return false;
    for (const auto& warm : warmModels) if (warm.definition == definition && warm.resource) return true;
    for (auto& warm : warmModels) if (!warm.definition) { RequestModel(client, warm, *model); break; }
    // Yield at least one engine update after requesting a resource. No wait loop
    // or fence for GPU work. Painting/model replacement happens on a later phase.
    return false;
}

bool ApplyKnifeModel(instrumentation::Address client, instrumentation::Address weapon,
                     const instrumentation::Address* nodes, std::size_t count,
                     const cs2::KnifeModel& model) noexcept {
    using instrumentation::Address;
    constexpr int quality = 3;
    const auto definition = static_cast<std::uint16_t>(model.definition);
    const auto item = weapon + 0x12E0;
    if (!memory.Write(item + 0x1BA, &definition, sizeof(definition)) ||
        !memory.Write(item + 0x1BC, &quality, sizeof(quality)) ||
        !memory.Write(weapon + 0x380, &model.subclass, sizeof(model.subclass))) return false;
    using SetModel = void (*)(void*, const char*);
    using Subclass = void (*)(void*);
    __try {
        const auto setModel = reinterpret_cast<SetModel>(client + cs2::build14201::SetModel);
        setModel(reinterpret_cast<void*>(weapon), model.path);
        for (std::size_t i = 1; i < count; ++i) {
            Address owner = 0;
            if (!memory.Read(nodes[i] + 0x30, &owner, sizeof(owner))) return false;
            setModel(reinterpret_cast<void*>(owner), model.path);
        }
        reinterpret_cast<Subclass>(client + cs2::build14201::UpdateSubclass)(reinterpret_cast<void*>(weapon));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

std::atomic<std::uint64_t> stickerBuilds{0};
// Gates RefreshWeapon left set just before the last sticker rebuild (bit 0 = +0xAB0 > 0,
// bit 1 = +0xAC8 > 0); the rebuild invalidates them first, so both values run it.
std::atomic<DWORD> stickerGate{0};
std::atomic<DWORD> stickerRead{0}, stickerWant{0}, stickerKit{0}, stickerWeapon{0}, stickerClass{0};
std::atomic<DWORD> stickerLegacy{0};
// The weapon's CCompositeMaterialOwner (+0x610) counts: +0xAC8 = composite requests the
// manager accepted (paint, stickers; a duplicate request for the same owner returns 0 and
// is not counted), +0xAB0 = finished materials it holds. "After" is read right after our
// rebuild, "live" on later scans of a weapon whose profile has stickers.
std::atomic<DWORD> stickerCompositesAfter{0}, stickerMaterialsAfter{0};
std::atomic<DWORD> stickerCompositesLive{0}, stickerMaterialsLive{0};
cs2::StickerWearKeys stickerWearKeys;        // game thread only (frame callback)
std::atomic<LONG> stickerWearOffset{0};      // last applied wear key offset, in thousandths
// What the game's own sticker builder will see for this weapon/item. Read-only calls.
void ProbeStickers(instrumentation::Address client, instrumentation::Address weapon, void* item,
                   const instrumentation::ItemProfile& profile) noexcept {
    std::uint32_t want = 0;
    int slot = 0;
    for (; slot < static_cast<int>(profile.stickers.size()); ++slot)
        if ((want = profile.stickers[slot]) != 0) break;
    if (!want) slot = 0; // no sticker wanted: probe slot 0 (expected to read back 0)
    stickerWant.store(want);
    __try {
        using Check = void* (*)(void*);
        stickerWeapon.store(reinterpret_cast<Check>(client + cs2::build14201::StickerWeaponCheck)(
            reinterpret_cast<void*>(weapon)) ? 1 : 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) { stickerWeapon.store(3); }
    __try {
        using GetInt = std::int32_t (*)(void*, int, int, std::int32_t);
        const auto vtable = *reinterpret_cast<void***>(item);
        stickerRead.store(static_cast<DWORD>(reinterpret_cast<GetInt>(vtable[7])(item, slot, 0, -1)));
    } __except (EXCEPTION_EXECUTE_HANDLER) { stickerRead.store(0xFFFFFFFEu); }
    __try {
        using Schema = void* (*)();
        using Find = void* (*)(void*, std::uint32_t);
        void* schema = reinterpret_cast<Schema>(client + cs2::build14201::ItemSchema)();
        stickerKit.store(schema && reinterpret_cast<Find>(client + cs2::build14201::FindStickerKit)(schema, want) ? 1 : 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) { stickerKit.store(3); }
}

// The builder picks each sticker slot's default position from the model's StickerMarkup
// entry whose LegacyModel flag equals StickerLegacyTest(weapon), which reads the weapon's
// "body" bodygroup choice name ("_legacy"). The legacy/new model was switched only through
// the mesh mask, so the bodygroup kept the networked weapon's choice: stickers used the other
// model's positions and ended up inside the visible geometry. Set the choice so the game's
// own test agrees with the profile; the choice index is checked with that test, not assumed.
// stickerLegacy: bit 0 = profile wants legacy, bit 1 = game says legacy afterwards,
// bit 2 = the choice was changed, bit 3 = the other index was needed, 16 = fault.
void SyncLegacyBodygroup(instrumentation::Address client, instrumentation::Address weapon, bool legacy) noexcept {
    using Test = bool (*)(void*);
    using SetBodygroup = void (*)(void*, const char*, unsigned);
    DWORD state = legacy ? 1 : 0;
    __try {
        auto* entity = reinterpret_cast<void*>(weapon);
        const auto test = reinterpret_cast<Test>(client + cs2::build14201::StickerLegacyTest);
        const auto setBodygroup = reinterpret_cast<SetBodygroup>(client + cs2::build14201::SetBodygroupByName);
        bool current = test(entity);
        if (current != legacy) {
            state |= 4;
            setBodygroup(entity, "body", legacy ? 1u : 0u);
            current = test(entity);
            if (current != legacy) {
                state |= 8;
                setBodygroup(entity, "body", legacy ? 0u : 1u);
                current = test(entity);
            }
        }
        if (current) state |= 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) { state = 16; }
    stickerLegacy.store(state);
}

// Rebuilds the sticker decals the way the game does for this weapon. RefreshWeapon(weapon, 1)
// already calls RebuildWeapon, but the base data-change handler before it sets the material
// gates again, so the BuildStickers inside returns at once after RebuildWeapon has reset
// its per-weapon cache (weapon+0x1AC0) to empty. A direct BuildStickers(..., nullptr) then drew
// the decals without filling that cache, so they went stale: new stickers only appeared after
// a wear change and removed ones stayed. RegenerateSkins handles this class of entity with
// InvalidateMaterials + RebuildWeapon(entity, false); do exactly that. Any other class gets
// the direct BuildStickers that RegenerateSkins uses for it.
bool NeedsStickerOffsets(const instrumentation::ItemProfile& profile, const cs2::StickerAnchors& anchors) noexcept;
void RebuildWeaponStickers(instrumentation::Address client, instrumentation::Address weapon, void* item,
                           const instrumentation::ItemProfile& profile, const cs2::StickerAnchors& anchors) noexcept {
    using Invalidate = void (*)(void*, bool);
    using Filter = bool (*)(void*, void*);
    using Rebuild = void (*)(void*, bool);
    using BuildStickers = void (*)(void*, void*, bool, bool, void*);
    __try {
        auto* entity = reinterpret_cast<void*>(weapon);
        const auto* gateA = reinterpret_cast<const std::int32_t*>(weapon + cs2::build14201::StickerGateA);
        const auto* gateB = reinterpret_cast<const std::int32_t*>(weapon + cs2::build14201::StickerGateB);
        stickerGate.store(static_cast<DWORD>((*gateA > 0 ? 1 : 0) | (*gateB > 0 ? 2 : 0)));
        const bool classA = reinterpret_cast<Filter>(client + cs2::build14201::EntityFilterA)(nullptr, entity);
        stickerClass.store(classA ? 1 : 2);
        reinterpret_cast<Invalidate>(client + cs2::build14201::InvalidateMaterials)(
            reinterpret_cast<void*>(weapon + cs2::build14201::MaterialComponent), true);
        ProbeStickers(client, weapon, item, profile);
        if (classA) reinterpret_cast<Rebuild>(client + cs2::build14201::RebuildWeapon)(entity, false);
        else reinterpret_cast<BuildStickers>(client + cs2::build14201::BuildStickers)(entity, item, false,
            !NeedsStickerOffsets(profile, anchors), nullptr);
        stickerBuilds.fetch_add(1);
        stickerCompositesAfter.store(static_cast<DWORD>(*gateB));
        stickerMaterialsAfter.store(static_cast<DWORD>(*gateA));
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// Slots cujo adesivo usa a ancora de outro Index de StickerMarkup (bit N = slot N).
std::atomic<DWORD> stickerAnchored{0};
// Ha adesivo cuja posicao depende dos deslocamentos: posicao personalizada ou slot sem
// marcacao propria no modelo (a ancora emprestada so faz sentido com o deslocamento).
bool NeedsStickerOffsets(const instrumentation::ItemProfile& profile, const cs2::StickerAnchors& anchors) noexcept {
    if (profile.CustomPlacement()) return true;
    for (std::size_t slot = 0; slot < profile.stickers.size(); ++slot)
        if (profile.stickers[slot] && anchors[slot] != static_cast<std::int32_t>(slot)) return true;
    return false;
}

bool InvokeAppearanceFunctions(instrumentation::Address client, instrumentation::Address weapon,
                               const instrumentation::Address* nodes, std::size_t count,
                               std::uint64_t mask, const instrumentation::ItemProfile& profile,
                               const cs2::StickerAnchors& anchors) noexcept {
    using Initialize = void (*)(void*);
    using SetMesh = void (*)(void*, std::uint64_t);
    using SetAttribute = void (*)(void*, const char*, float);
    using RefreshWeapon = void (*)(void*, int);
    using Invalidate = void (*)(void*, bool);
    __try {
        reinterpret_cast<Initialize>(client + cs2::build14201::InitializeAttributes)(reinterpret_cast<void*>(weapon));
        // Adapt the upstream paint/pattern/wear triplet using engine-owned
        // allocation and change notifications, including explicit zero values.
        auto* item = reinterpret_cast<void*>(weapon + 0x12E0);
        const auto setAttribute = reinterpret_cast<SetAttribute>(client + cs2::build14201::SetAttributeByName);
        setAttribute(item, "set item texture prefab", static_cast<float>(profile.paintKit));
        setAttribute(item, "set item texture seed", static_cast<float>(profile.seed));
        setAttribute(item, "set item texture wear", profile.wear);
        // Inteiros vao nos bits do float, como o jogo guarda "kill eater" e "sticker slot N id".
        const auto bits = [](std::uint32_t value) noexcept { float result; std::memcpy(&result, &value, sizeof(result)); return result; };
        if (profile.statTrak >= 0) {
            setAttribute(item, "kill eater", bits(static_cast<std::uint32_t>(profile.statTrak)));
            setAttribute(item, "kill eater score type", 0.0f);
        }
        if (!profile.knifeDefinition) {
            static constexpr const char* ids[] = {"sticker slot 0 id", "sticker slot 1 id", "sticker slot 2 id", "sticker slot 3 id", "sticker slot 4 id"};
            static constexpr const char* wears[] = {"sticker slot 0 wear", "sticker slot 1 wear", "sticker slot 2 wear", "sticker slot 3 wear", "sticker slot 4 wear"};
            static constexpr const char* rotations[] = {"sticker slot 0 rotation", "sticker slot 1 rotation", "sticker slot 2 rotation", "sticker slot 3 rotation", "sticker slot 4 rotation"};
            static constexpr const char* offsetsX[] = {"sticker slot 0 offset x", "sticker slot 1 offset x", "sticker slot 2 offset x", "sticker slot 3 offset x", "sticker slot 4 offset x"};
            static constexpr const char* offsetsY[] = {"sticker slot 0 offset y", "sticker slot 1 offset y", "sticker slot 2 offset y", "sticker slot 3 offset y", "sticker slot 4 offset y"};
            static constexpr const char* schemas[] = {"sticker slot 0 schema", "sticker slot 1 schema", "sticker slot 2 schema", "sticker slot 3 schema", "sticker slot 4 schema"};
            DWORD anchored = 0;
            for (std::size_t slot = 0; slot < profile.stickers.size(); ++slot) {
                setAttribute(item, ids[slot], bits(profile.stickers[slot])); // 0 remove o adesivo do slot
                if (!profile.stickers[slot]) continue;
                setAttribute(item, wears[slot], 0.0f);
                // Index de StickerMarkup que da a posicao padrao do slot (o proprio, ou o de
                // outro slot quando o modelo nao marca este; ver WeaponPlacement.hpp).
                setAttribute(item, schemas[slot], bits(static_cast<std::uint32_t>(anchors[slot])));
                if (anchors[slot] != static_cast<std::int32_t>(slot)) anchored |= 1u << slot;
                // Posicao personalizada (0 = posicao padrao do slot); so vale com o flag abaixo em 0.
                const auto& placement = profile.placements[slot];
                setAttribute(item, rotations[slot], placement.rotation);
                setAttribute(item, offsetsX[slot], placement.x);
                setAttribute(item, offsetsY[slot], placement.y);
            }
            stickerAnchored.store(anchored);
            // O jogo esconde posicoes personalizadas de itens que nao sao do usuario local
            // (todas as armas aqui). Libera para os rebuilds abaixo (RefreshWeapon e o nosso).
            if (NeedsStickerOffsets(profile, anchors))
                *reinterpret_cast<std::uint8_t*>(weapon + cs2::build14201::StickerPlacementFlag) = 0;
        }
        // Sticker slot positions follow the "body" bodygroup, not the mesh mask: sync it first,
        // then the mask below keeps the visible geometry the same.
        if (!profile.knifeDefinition) SyncLegacyBodygroup(client, weapon, profile.legacyModel);
        for (std::size_t i = 0; i < count; ++i)
            reinterpret_cast<SetMesh>(client + cs2::build14201::SetMeshGroupMask)(reinterpret_cast<void*>(nodes[i]), mask);
        const auto invalidate = reinterpret_cast<Invalidate>(client + cs2::build14201::InvalidateMaterials);
        invalidate(reinterpret_cast<void*>(weapon + cs2::build14201::MaterialComponent), true);
        // This callback also notifies the bound first-person model. The HUD
        // class has a different layout; never use the weapon item accessor on it.
        reinterpret_cast<RefreshWeapon>(client + cs2::build14201::RefreshWeapon)(reinterpret_cast<void*>(weapon), 1);
        if (!profile.knifeDefinition) RebuildWeaponStickers(client, weapon, item, profile, anchors);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// O contador de StatTrak e uma entidade propria que o jogo so cria na montagem da
// arma: cria/remove agora conforme o atributo recem-definido. Guarda tambem as duas
// condicoes que o jogo confere, para o --status (0 = nao lido, 1 = sim, 2 = nao, 3 = falha).
void TrackWeapon(std::uint32_t handle) noexcept;
std::atomic<std::uint64_t> statTrakCalls{0}, statTrakFaults{0};
std::atomic<DWORD> statTrakModel{0}, statTrakItem{0};
void UpdateStatTrak(instrumentation::Address client, instrumentation::Address weapon, instrumentation::Address item) noexcept {
    using namespace cs2::build14201;
    __try {
        unsigned char out[64]{};
        using ModelKey = unsigned char* (*)(void*, void*, std::uint32_t);
        const auto* result = reinterpret_cast<ModelKey>(client + ModelKeyLookup)(reinterpret_cast<void*>(weapon), out, StatTrakModelKey);
        statTrakModel.store(result && *result ? 1 : 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) { statTrakModel.store(3); }
    __try {
        std::uint32_t value = 0;
        using KillEater = bool (*)(void*, std::uint32_t*);
        statTrakItem.store(reinterpret_cast<KillEater>(client + KillEaterLookup)(reinterpret_cast<void*>(item), &value) ? 1 : 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) { statTrakItem.store(3); }
    __try {
        using StatTrakModule = void (*)(void*, void*);
        reinterpret_cast<StatTrakModule>(client + UpdateStatTrakModule)(reinterpret_cast<void*>(weapon), reinterpret_cast<void*>(item));
        statTrakCalls.fetch_add(1);
    } __except (EXCEPTION_EXECUTE_HANDLER) { statTrakFaults.fetch_add(1); }
}

// Chaveiro: entidade propria (C_KeychainModule) que o jogo so cria na montagem da arma
// (UpdateKeychainModule, logo depois do StatTrak). Grava os atributos e chama o mesmo
// construtor. Ele mantem um chaveiro com a mesma definicao e seed mesmo se a posicao mudou,
// entao um chaveiro existente e removido antes (id 0) e criado de novo no lugar novo.
std::atomic<std::uint64_t> keychainCalls{0}, keychainFaults{0};
std::atomic<DWORD> keychainId{0}, keychainModel{0};
// Diagnostico: handle do modulo de chaveiro da arma antes de remover, depois de remover e
// depois de criar (0xFFFFFFFF = nenhum; 0xFFFFFFFD = consulta falhou), e quantos modelos de
// primeira pessoa (nodes) tem um modulo proprio.
std::atomic<DWORD> keychainBefore{0}, keychainRemoved{0}, keychainCreated{0}, keychainOnNodes{0};
DWORD KeychainModuleHandle(instrumentation::Address client, instrumentation::Address entity) noexcept {
    std::array<unsigned char, cs2::build14201::FindKeychainModulePrologue.size()> bytes{};
    if (!memory.Read(client + cs2::build14201::FindKeychainModule, bytes.data(), bytes.size()) ||
        bytes != cs2::build14201::FindKeychainModulePrologue) return 0xFFFFFFFDu;
    __try {
        std::uint32_t handle = 0xFFFFFFFFu;
        using Find = bool (*)(void*, std::uint32_t*);
        reinterpret_cast<Find>(client + cs2::build14201::FindKeychainModule)(reinterpret_cast<void*>(entity), &handle);
        return handle;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFDu; }
}
// Grava `raw` em todas as entradas da lista de atributos do item (item+0x210 contagem,
// +0x218 vetor de 0x48 bytes, definicao em +0x30, valor em +0x34) com essa definicao.
// Devolve quantas havia. No jogo, mudar so a posicao nao movia o chaveiro: o valor visto
// pelo construtor era o primeiro gravado na sessao. Com isso toda copia fica igual.
std::atomic<DWORD> keychainCopies{0};
int OverwriteAttribute(instrumentation::Address item, std::uint16_t definition, std::uint32_t raw) noexcept {
    std::int32_t count = 0;
    instrumentation::Address attributes = 0;
    if (!memory.Read(item + 0x210, &count, sizeof(count)) || count <= 0 || count > 128 ||
        !memory.Read(item + 0x218, &attributes, sizeof(attributes)) || !attributes) return 0;
    int found = 0;
    for (std::int32_t i = 0; i < count; ++i) {
        const auto entry = attributes + static_cast<instrumentation::Address>(i) * 0x48;
        std::uint16_t current = 0;
        if (!memory.Read(entry + 0x30, &current, sizeof(current)) || current != definition) continue;
        ++found;
        std::uint32_t value = 0;
        if (memory.Read(entry + 0x34, &value, sizeof(value)) && value != raw) memory.Write(entry + 0x34, &raw, sizeof(raw));
    }
    return found;
}
void SyncKeychainAttributes(instrumentation::Address item, const instrumentation::KeychainSettings& keychain) noexcept {
    const auto bits = [](float value) noexcept { std::uint32_t raw; std::memcpy(&raw, &value, sizeof(raw)); return raw; };
    int copies = OverwriteAttribute(item, 299, keychain.id);
    copies = std::max(copies, OverwriteAttribute(item, 300, bits(keychain.x)));
    copies = std::max(copies, OverwriteAttribute(item, 301, bits(keychain.y)));
    copies = std::max(copies, OverwriteAttribute(item, 302, bits(keychain.z)));
    copies = std::max(copies, OverwriteAttribute(item, 306, static_cast<std::uint32_t>(keychain.seed)));
    keychainCopies.store(static_cast<DWORD>(copies));
}
// A arma de primeira pessoa guarda uma copia propria do chaveiro e so a clona quando o slot
// "keychain" dela esta vazio (Build14201.hpp, HudAttachments). Limpa o slot do mesmo jeito
// que o jogo (remove a copia e poe 0xFFFFFFFF): no proximo frame ela copia o modulo novo.
std::atomic<DWORD> keychainHudResets{0};
void ResetHudKeychain(instrumentation::Address client, instrumentation::Address weapon, std::uint32_t weaponHandle,
                      const instrumentation::Address* nodes, std::size_t count) noexcept {
    using namespace cs2::build14201;
    std::array<unsigned char, 16> find{}, remove{};
    if (!binding || !memory.Read(client + FindOrAddAttachment, find.data(), find.size()) || find != FindOrAddAttachmentPrologue ||
        !memory.Read(client + RemoveEntity, remove.data(), remove.size()) || remove != RemoveEntityPrologue) return;
    for (std::size_t i = 0; i < count; ++i) {
        instrumentation::Address owner = 0;
        std::uint32_t link = 0;
        if (!memory.Read(nodes[i] + 0x30, &owner, sizeof(owner)) || !owner || owner == weapon ||
            !memory.Read(owner + HudWeaponLink, &link, sizeof(link)) || link != weaponHandle ||
            !memory.Readable(owner + HudAttachments, 0x20)) continue;
        __try {
            using Find = std::uint32_t (*)(void*, const char*, std::uint32_t, void*);
            const auto slot = reinterpret_cast<Find>(client + FindOrAddAttachment)(
                reinterpret_cast<void*>(owner + HudAttachments), "keychain", KeychainModelKey, nullptr);
            std::uint32_t flags = 0;
            instrumentation::Address array = 0;
            if (slot == 0xFFFFFFFFu || !memory.Read(owner + HudAttachmentFlags, &flags, sizeof(flags)) ||
                !(flags & 0x7FFFFFFFu) || !memory.Read(owner + HudAttachmentArray, &array, sizeof(array)) || !array) continue;
            const auto entry = array + static_cast<instrumentation::Address>(slot) * HudAttachmentStride + HudAttachmentHandle;
            std::uint32_t copy = 0xFFFFFFFFu;
            if (!memory.Read(entry, &copy, sizeof(copy)) || copy == 0xFFFFFFFFu) continue;
            if (const auto entity = binding->EntityAddress(copy)) {
                using Remove = void (*)(void*);
                reinterpret_cast<Remove>(client + RemoveEntity)(reinterpret_cast<void*>(entity));
            }
            const std::uint32_t none = 0xFFFFFFFFu;
            memory.Write(entry, &none, sizeof(none));
            keychainHudResets.fetch_add(1);
        } __except (EXCEPTION_EXECUTE_HANDLER) { keychainFaults.fetch_add(1); }
    }
}
void UpdateKeychain(instrumentation::Address client, instrumentation::Address weapon, instrumentation::Address item,
                    const instrumentation::KeychainSettings& keychain,
                    const instrumentation::Address* nodes = nullptr, std::size_t count = 0,
                    std::uint32_t weaponHandle = 0) noexcept {
    keychainBefore.store(KeychainModuleHandle(client, weapon));
    using namespace cs2::build14201;
    using SetAttribute = void (*)(void*, const char*, float);
    using KeychainModule = void (*)(void*, void*, bool);
    const auto bits = [](std::uint32_t value) noexcept { float result; std::memcpy(&result, &value, sizeof(result)); return result; };
    __try {
        unsigned char out[64]{};
        using ModelKey = unsigned char* (*)(void*, void*, std::uint32_t);
        const auto* result = reinterpret_cast<ModelKey>(client + ModelKeyLookup)(reinterpret_cast<void*>(weapon), out, KeychainModelKey);
        keychainModel.store(result && *result ? 1 : 2);
    } __except (EXCEPTION_EXECUTE_HANDLER) { keychainModel.store(3); }
    __try {
        auto* view = reinterpret_cast<void*>(item);
        auto* entity = reinterpret_cast<void*>(weapon);
        const auto setAttribute = reinterpret_cast<SetAttribute>(client + SetAttributeByName);
        const auto build = reinterpret_cast<KeychainModule>(client + UpdateKeychainModule);
        setAttribute(view, "keychain slot 0 id", 0.0f);
        OverwriteAttribute(item, 299, 0); // toda copia do id em 0, senao o modulo nao sai
        build(entity, view, false); // remove o chaveiro atual (se houver)
        keychainCalls.fetch_add(1);
        keychainRemoved.store(KeychainModuleHandle(client, weapon));
        if (keychain.id) {
            setAttribute(view, "keychain slot 0 seed", bits(static_cast<std::uint32_t>(keychain.seed)));
            setAttribute(view, "keychain slot 0 offset x", keychain.x);
            setAttribute(view, "keychain slot 0 offset y", keychain.y);
            setAttribute(view, "keychain slot 0 offset z", keychain.z);
            setAttribute(view, "keychain slot 0 id", bits(keychain.id));
            SyncKeychainAttributes(item, keychain);
            build(entity, view, false);
            keychainCalls.fetch_add(1);
        }
        keychainId.store(keychain.id);
    } __except (EXCEPTION_EXECUTE_HANDLER) { keychainFaults.fetch_add(1); }
    keychainCreated.store(KeychainModuleHandle(client, weapon));
    if (weaponHandle) ResetHudKeychain(client, weapon, weaponHandle, nodes, count);
    DWORD onNodes = 0;
    for (std::size_t i = 0; i < count; ++i) {
        instrumentation::Address owner = 0;
        if (!memory.Read(nodes[i] + 0x30, &owner, sizeof(owner)) || !owner || owner == weapon) continue;
        const auto handle = KeychainModuleHandle(client, owner);
        if (handle < 0xFFFFFFFDu) ++onNodes;
    }
    keychainOnNodes.store(onNodes | (static_cast<DWORD>(count) << 8));
}

bool ApplyAppearance(instrumentation::Address weapon, bool changed, const instrumentation::ItemProfile& profile,
                     void* context) noexcept {
    using instrumentation::Address;
    const auto client = reinterpret_cast<Address>(context);
    cs2::AppearanceBudget::Key current;
    current.weapon = weapon;
    Address identity = 0;
    const auto item = weapon + Offsets::Schema::client_dll::C_EconEntity::m_AttributeManager +
        Offsets::Schema::client_dll::C_AttributeContainer::m_Item;
    const std::array<Address, 5> fields{weapon + 0x18A8, weapon + 0x18AC, weapon + 0x18B0,
        weapon + 0x18B4, item + Offsets::Schema::client_dll::C_EconItemView::m_iItemIDHigh};
    if (!memory.Read(weapon + cs2::build14201::InstanceIdentity, &identity, sizeof(identity)) ||
        !memory.Read(identity + cs2::build14201::IdentityHandle, &current.handle, sizeof(current.handle))) return false;
    for (unsigned i = 0; i < fields.size(); ++i)
        if (!memory.Read(fields[i], &current.values[i], sizeof(current.values[i]))) return false;
    const std::uint64_t mask = profile.knifeDefinition ? (profile.legacyModel ? 1 : 2) : (profile.legacyModel ? 2 : 1);
    current.values[5] = static_cast<std::uint32_t>(mask);
    current.values[6] = profile.knifeDefinition;
    current.stickers = profile.stickers;
    current.placements = profile.placements;
    current.keychain = profile.keychain;
    std::uint16_t definition = 0;
    if (!memory.Read(item + 0x1BA, &definition, sizeof(definition))) return false;
    // Ancora de cada slot de adesivo pela marcacao do modelo desta arma (novo/antigo).
    cs2::StickerAnchors anchors{};
    const auto* markup = profile.knifeDefinition ? nullptr : cs2::FindMarkup(definition, profile.legacyModel);
    for (std::size_t slot = 0; slot < anchors.size(); ++slot) anchors[slot] = cs2::StickerAnchor(markup, slot);
    const bool geometryChanged = profile.knifeDefinition && definition != profile.knifeDefinition;
    // Wear written to the item: keyed per sticker set so the cached weapon material carries
    // the right stickers (see StickerMaterialKey.hpp). Every check below uses this profile.
    auto applied = profile;
    applied.wear = stickerWearKeys.Wear(definition, profile);
    if (!profile.knifeDefinition)
        stickerWearOffset.store(static_cast<LONG>(std::lround((applied.wear - profile.wear) * 1000.0f)));
    const auto now = GetTickCount64();
    if (!KnifeModelReady(client, profile.knifeDefinition)) return false;
    std::array<Address, 8> nodes{};
    auto count = binding ? binding->AppearanceNodes(weapon, nodes) : 0;
    if (!count || !memory.Readable(weapon, 0x1C20)) return false;
    for (std::size_t i = 0; i < count; ++i) {
        Address owner = 0, nodeIdentity = 0;
        if (!memory.Read(nodes[i] + 0x30, &owner, sizeof(owner)) ||
            !memory.Read(owner + cs2::build14201::InstanceIdentity, &nodeIdentity, sizeof(nodeIdentity)) ||
            !memory.Read(nodeIdentity + cs2::build14201::IdentityHandle, &current.nodeHandles[i], sizeof(current.nodeHandles[i]))) return false;
        current.nodes[i] = nodes[i];
    }
    if (!profile.knifeDefinition) {
        bool anySticker = false;
        for (const auto sticker : profile.stickers) anySticker = anySticker || sticker;
        std::int32_t composites = 0, materials = 0;
        if (anySticker && memory.Read(weapon + cs2::build14201::StickerGateB, &composites, sizeof(composites)) &&
            memory.Read(weapon + cs2::build14201::StickerGateA, &materials, sizeof(materials))) {
            stickerCompositesLive.store(static_cast<DWORD>(composites));
            stickerMaterialsLive.store(static_cast<DWORD>(materials));
        }
    }
    if (!changed && !geometryChanged && appearanceBudget.RecentlyApplied(current, now)) {
        cachedScans.fetch_add(1); return true;
    }
    const auto meshesMatch = [&]() noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            std::uint64_t actual = 0;
            if (!memory.Read(nodes[i] + 0x348, &actual, sizeof(actual)) || actual != mask) return false;
        }
        return true;
    };
    const bool synchronized = !geometryChanged && meshesMatch() && cs2::CosmeticAttributesMatch(memory, item, applied) &&
        (profile.knifeDefinition || (cs2::StickerAttributesMatch(memory, item, profile, &anchors) &&
                                     cs2::KeychainAttributesMatch(memory, item, profile.keychain)));
    const auto decision = appearanceBudget.Request(current, synchronized, now);
    if (decision == cs2::AppearanceBudget::Decision::Synchronized) return true;
    if (decision == cs2::AppearanceBudget::Decision::Deferred) return false;
    refreshAttempts.fetch_add(1);
    const auto refreshStart = std::chrono::steady_clock::now();
    // Qualidade: StatTrak (9) em armas com contador; facas ficam em 3 (ApplyKnifeModel).
    if (!profile.knifeDefinition) {
        std::int32_t quality = 0;
        const auto qualityField = item + 0x1BC; // C_EconItemView::m_iEntityQuality (schema)
        if (memory.Read(qualityField, &quality, sizeof(quality))) {
            const std::int32_t next = profile.statTrak >= 0 ? 9 : (quality == 9 ? 4 : quality);
            if (next != quality) memory.Write(qualityField, &next, sizeof(next));
        }
    }
    if (geometryChanged) {
        const auto* model = cs2::FindKnife(profile.knifeDefinition);
        if (!model || !ApplyKnifeModel(client, weapon, nodes.data(), count, *model)) {
            appearanceBudget.Complete(current, false); refreshFailures.fetch_add(1); return false;
        }
        count = binding->AppearanceNodes(weapon, nodes);
        if (!count) { appearanceBudget.Complete(current, false); refreshFailures.fetch_add(1); return false; }
    }
    const bool success = InvokeAppearanceFunctions(client, weapon, nodes.data(), count, mask, applied, anchors) &&
        meshesMatch() && cs2::CosmeticAttributesMatch(memory, item, applied);
    const auto elapsed = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - refreshStart).count());
    lastRefreshUs.store(elapsed);
    auto maximum = maxRefreshUs.load();
    while (maximum < elapsed && !maxRefreshUs.compare_exchange_weak(maximum, elapsed)) {}
    appearanceBudget.Complete(current, success);
    if (success) {
        cosmeticRefreshes.fetch_add(1);
        UpdateStatTrak(client, weapon, item);
        if (!profile.knifeDefinition) UpdateKeychain(client, weapon, item, profile.keychain, nodes.data(), count, current.handle);
        RefreshHudWeapon(client, current.handle);
        TrackWeapon(current.handle);
    }
    else refreshFailures.fetch_add(1);
    return success;
}

// Armas que receberam a skin. Quando uma sai da sua mao (largada, morte, pega por
// outro jogador), volta ao visual padrao: so as armas na sua mao mostram suas skins.
std::array<std::uint32_t, 64> trackedWeapons{};
unsigned trackedCursor = 0;
std::atomic<std::uint64_t> weaponsRestored{0};
void TrackWeapon(std::uint32_t handle) noexcept {
    for (const auto tracked : trackedWeapons) if (tracked == handle) return;
    for (auto& tracked : trackedWeapons) if (!tracked) { tracked = handle; return; }
    trackedWeapons[trackedCursor++ % trackedWeapons.size()] = handle;
}
bool RestoreWeapon(instrumentation::Address client, instrumentation::Address weapon) noexcept {
    using namespace Offsets::Schema::client_dll;
    const auto item = weapon + C_EconEntity::m_AttributeManager + C_AttributeContainer::m_Item;
    const std::int32_t zero = 0, noStatTrak = -1;
    const float noWear = 0.0f;
    if (!memory.Write(weapon + C_EconEntity::m_nFallbackPaintKit, &zero, sizeof(zero)) ||
        !memory.Write(weapon + C_EconEntity::m_nFallbackSeed, &zero, sizeof(zero)) ||
        !memory.Write(weapon + C_EconEntity::m_flFallbackWear, &noWear, sizeof(noWear)) ||
        !memory.Write(weapon + C_EconEntity::m_nFallbackStatTrak, &noStatTrak, sizeof(noStatTrak))) return false;
    std::int32_t quality = 0;
    if (memory.Read(item + 0x1BC, &quality, sizeof(quality)) && quality == 9) { quality = 4; memory.Write(item + 0x1BC, &quality, sizeof(quality)); }
    using SetAttribute = void (*)(void*, const char*, float);
    using SetMesh = void (*)(void*, std::uint64_t);
    using Invalidate = void (*)(void*, bool);
    using RefreshWeapon = void (*)(void*, int);
    instrumentation::Address node = 0;
    const bool hasNode = memory.Read(weapon + 0x330, &node, sizeof(node)) && node;
    __try {
        const auto setAttribute = reinterpret_cast<SetAttribute>(client + cs2::build14201::SetAttributeByName);
        auto* view = reinterpret_cast<void*>(item);
        setAttribute(view, "set item texture prefab", 0.0f);
        setAttribute(view, "set item texture seed", 0.0f);
        setAttribute(view, "set item texture wear", 0.0f);
        static constexpr const char* ids[] = {"sticker slot 0 id", "sticker slot 1 id", "sticker slot 2 id", "sticker slot 3 id", "sticker slot 4 id"};
        for (const auto* id : ids) setAttribute(view, id, 0.0f);
        // Sem chaveiro tambem: id 0 e o construtor so remove o modulo existente.
        setAttribute(view, "keychain slot 0 id", 0.0f);
        using KeychainModule = void (*)(void*, void*, bool);
        reinterpret_cast<KeychainModule>(client + cs2::build14201::UpdateKeychainModule)(reinterpret_cast<void*>(weapon), view, false);
        if (hasNode) reinterpret_cast<SetMesh>(client + cs2::build14201::SetMeshGroupMask)(reinterpret_cast<void*>(node), 1);
        reinterpret_cast<Invalidate>(client + cs2::build14201::InvalidateMaterials)(reinterpret_cast<void*>(weapon + cs2::build14201::MaterialComponent), true);
        reinterpret_cast<RefreshWeapon>(client + cs2::build14201::RefreshWeapon)(reinterpret_cast<void*>(weapon), 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void ReleaseLostWeapons() noexcept {
    auto* current = activeBinding.load(std::memory_order_acquire);
    if (!current || !current->IsSessionAllowed()) return;
    const auto client = reinterpret_cast<instrumentation::Address>(GetModuleHandleW(L"client.dll"));
    for (auto& tracked : trackedWeapons) {
        if (!tracked) continue;
        instrumentation::Address weapon = 0;
        const int state = current->WeaponOwnership(tracked, weapon);
        if (state == 1) continue;                                   // ainda na sua mao
        if (state == 2 && RestoreWeapon(client, weapon)) weaponsRestored.fetch_add(1);
        tracked = 0;                                                // sumiu ou foi restaurada
    }
}

// StatTrak que conta: cada abate novo do jogador local vai para a arma na mao.
// O menu (thread de janela) soma ao perfil, publica e salva no INI.
std::atomic<std::uint64_t> statTrakCredits{0};
void TrackKills() noexcept {
    static std::int32_t lastMatch = -1, lastRound = -1;
    auto* current = activeBinding.load(std::memory_order_acquire);
    if (!current || !current->TryBeginUpdate()) return;
    struct End { cs2::CS2Bindings* value; ~End() { value->EndUpdate(); } } end{current};
    std::int32_t match = 0, round = 0;
    std::uint16_t key = 0;
    if (!current->KillCounters(match, round, key) || match < 0 || round < 0) return;
    if (lastMatch < 0) { lastMatch = match; lastRound = round; return; } // so conta o que acontece daqui em diante
    const std::int32_t byMatch = match > lastMatch ? match - lastMatch : 0;
    const std::int32_t byRound = round > lastRound ? round - lastRound : 0; // zera a cada round
    lastMatch = match; lastRound = round;
    const std::int32_t credit = std::min(std::max(byMatch, byRound), 5);   // 100 ms: nunca mais que um spray de abates
    if (credit > 0 && key) { CreditStatTrakKills(key, credit); statTrakCredits.fetch_add(static_cast<std::uint64_t>(credit)); }
}

void UpdateProperties(void*) noexcept {
    // At most ten scans per second, including unavailable player/menu states.
    static ULONGLONG nextScan = 0;
    const auto now = GetTickCount64();
    if (GetInternalMenuState() == 2) return;
    // Glow, chams roster and the ESP roster run on every network update. The game rewrites the glow
    // fields each update, so a 10 Hz writer lost the race most of the time and the outline flashed.
#if CS2_WALLS
    instrumentation::WindowsProcessMemory::BeginScan();
    UpdateWalls(now);
    instrumentation::WindowsProcessMemory::EndScan();
#endif
    if (now < nextScan) return;
    nextScan = now + 100;
    const auto begin = std::chrono::steady_clock::now();
    instrumentation::ScanReport report;
    instrumentation::WindowsProcessMemory::BeginScan();
    UpdateInternalInstrumentation(&report);
    UpdateWearables(now);
    UpdateSky(now);
    TrackKills();
    ReleaseLostWeapons();
    lastPageQueries.store(instrumentation::WindowsProcessMemory::PageQueries());
    instrumentation::WindowsProcessMemory::EndScan();
    const auto elapsed = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - begin).count());
    scans.fetch_add(1);
    lastScanUs.store(elapsed);
    auto maximum = maxScanUs.load();
    while (maximum < elapsed && !maxScanUs.compare_exchange_weak(maximum, elapsed)) {}
}

void FrameStageNotify(void* instance, int stage) {
    const auto original = originalFrame.load(std::memory_order_acquire);
    if (!original) return;
    original(instance, stage);
    auto* current = activeBinding.load(std::memory_order_acquire);
    if (current && instance == clientInstance.load(std::memory_order_acquire))
        current->AfterFrameStage(stage, UpdateProperties, nullptr);
}

bool IsCS2Process() {
    wchar_t executable[32768]{};
    if (!GetModuleFileNameW(nullptr, executable, 32768)) return false;
    const auto* name = wcsrchr(executable, L'\\');
    return _wcsicmp(name ? name + 1 : executable, L"cs2.exe") == 0;
}

struct WindowSearch { HWND window = nullptr; LONG64 area = 0; };
BOOL CALLBACK FindGameWindow(HWND window, LPARAM data) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
    RECT rect{};
    if (!GetClientRect(window, &rect)) return TRUE;
    const auto area = static_cast<LONG64>(rect.right) * rect.bottom;
    auto& found = *reinterpret_cast<WindowSearch*>(data);
    if (area > found.area) { found.window = window; found.area = area; }
    return TRUE;
}

DWORD StartIntegration() {
    using instrumentation::Address;
    if (integrationState.load() == 1) return ERROR_ALREADY_INITIALIZED;
    if (binding) return ERROR_OPERATION_ABORTED; // Restart the host after stopping.
    if (!IsCS2Process()) return ERROR_ACCESS_DISABLED_BY_POLICY;
    const auto client = GetModuleHandleW(L"client.dll");
    const auto engine = GetModuleHandleW(L"engine2.dll");
    if (!client || !engine) return ERROR_MOD_NOT_FOUND;
    auto candidate = std::make_unique<cs2::CS2Bindings>(memory,
        reinterpret_cast<Address>(client), reinterpret_cast<Address>(engine), CS2_ALLOW_REMOTE_COSMETICS != 0);
    if (!candidate->ValidateImages()) return ERROR_REVISION_MISMATCH;
    if (candidate->ObservedBuild() != cs2::build14201::Revision) return ERROR_NOT_READY;
    candidate->SetAppearanceCallback(ApplyAppearance, client);

    using Factory = void* (*)(const char*, int*);
    auto factory = reinterpret_cast<Factory>(GetProcAddress(client, "CreateInterface"));
    if (!factory) return ERROR_PROC_NOT_FOUND;
    void* instance = factory("Source2Client002", nullptr);
    Address vtable = 0;
    if (!instance || !memory.Read(reinterpret_cast<Address>(instance), &vtable, sizeof(vtable)) ||
        vtable != reinterpret_cast<Address>(client) + cs2::build14201::ClientVtable)
        return ERROR_INVALID_DATA;
    WindowSearch found;
    EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&found));
    if (!found.window) return ERROR_INVALID_WINDOW_HANDLE;
    if (GetWindowThreadProcessId(found.window, nullptr) != GetCurrentThreadId()) return ERROR_INVALID_THREAD_ID;

    // No hook is published before its DLL and target modules have stable lifetimes.
    HMODULE pinned = nullptr;
    const DWORD pinFlags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN;
    for (const auto address : {reinterpret_cast<Address>(client), reinterpret_cast<Address>(engine),
                              reinterpret_cast<Address>(&FrameStageNotify)})
        if (!GetModuleHandleExW(pinFlags, reinterpret_cast<LPCWSTR>(address), &pinned)) return GetLastError();

    const auto inputResult = cs2::InstallInputCapture();
    if (inputResult != ERROR_SUCCESS) return inputResult;
    std::array<void*, cs2::build14201::ClientVtableSlots + 1> callbacks{};
    if (!memory.Read(vtable - sizeof(Address), callbacks.data(), sizeof(callbacks)) ||
        !memory.Writable(reinterpret_cast<Address>(instance), sizeof(Address))) return ERROR_INVALID_DATA;
    const auto layout = candidate->Layout();
    DWORD error = ConfigureInternalInstrumentation(&layout, candidate.get());
    if (error != ERROR_SUCCESS) return error;
    error = StartInternalMenu(found.window);
    if (error != ERROR_SUCCESS) {
        ConfigureInternalInstrumentation(nullptr, nullptr);
        return error;
    }
    binding = std::move(candidate);
    gloveChanger = std::make_unique<cs2::GloveChanger>(memory, reinterpret_cast<Address>(client), ApplyGlove, client, FinishGlove);
    gloveChanger->ValidateBuild();
    agentChanger = std::make_unique<cs2::AgentChanger>(memory, ApplyAgent, client);
    originalFrame.store(reinterpret_cast<FrameFn>(callbacks[cs2::build14201::FrameStageSlot + 1]), std::memory_order_release);
    clientInstance.store(instance, std::memory_order_release);
    error = frameCallbacks.Install(instance, reinterpret_cast<void**>(vtable), callbacks,
                                   cs2::build14201::FrameStageSlot, reinterpret_cast<void*>(&FrameStageNotify));
    if (error != ERROR_SUCCESS) {
        StopInternalSkinChanger();
        return error;
    }
    activeBinding.store(binding.get(), std::memory_order_release);
    return ERROR_SUCCESS;
}
} // namespace

extern "C" void WINAPI StopCS2Callbacks() {
    activeBinding.store(nullptr, std::memory_order_release);
    frameCallbacks.Restore();
    if (integrationState.load() == 1) integrationState.store(3);
}

// Compatible with a normal Win32 thread entry; never invoke from DllMain.
extern "C" __declspec(dllexport) DWORD WINAPI StartCS2Integration(LPVOID) {
    try {
        // UI creation may dispatch nested messages on this same thread. A
        // second launcher must not deadlock by reentering startup here.
        std::unique_lock<std::mutex> lock(startupMutex, std::try_to_lock);
        if (!lock.owns_lock()) return ERROR_BUSY;
        const auto result = StartIntegration();
        if (result != ERROR_ALREADY_INITIALIZED) {
            integrationError.store(result);
            integrationState.store(result == ERROR_SUCCESS ? 1 : 2);
        }
        return result;
    } catch (...) {
        integrationError.store(ERROR_GEN_FAILURE);
        integrationState.store(2);
        return ERROR_GEN_FAILURE;
    }
}

extern "C" __declspec(dllexport) BOOL WINAPI GetCS2IntegrationStatus(CS2IntegrationStatus* status) {
    if (!status || status->size != sizeof(CS2IntegrationStatus)) return FALSE;
    status->state = integrationState.load();
    status->lastError = integrationError.load();
    status->menuState = GetInternalMenuState();
    auto* current = activeBinding.load(std::memory_order_acquire);
    status->observedBuild = current ? current->ObservedBuild() : 0;
    status->networkUpdates = current ? current->PhaseCount() : 0;
    status->cosmeticRefreshes = cosmeticRefreshes.load();
    status->scans = scans.load();
    status->refreshAttempts = refreshAttempts.load();
    status->refreshFailures = refreshFailures.load();
    status->lastScanUs = lastScanUs.load();
    status->maxScanUs = maxScanUs.load();
    status->lastRefreshUs = lastRefreshUs.load();
    status->maxRefreshUs = maxRefreshUs.load();
    status->cachedScans = cachedScans.load();
    status->lastPageQueries = lastPageQueries.load();
    status->localSession = current && current->IsLocalSession() ? TRUE : FALSE;
    status->remoteSessionsAllowed = current && current->AllowsRemoteSessions() ? TRUE : FALSE;
    status->gloveUpdates = gloveUpdates.load(); status->gloveFailures = gloveFailures.load();
    status->agentUpdates = agentUpdates.load(); status->agentFailures = agentFailures.load();
    status->gloveState = gloveState.load(); status->agentState = agentState.load();
    status->hudRefreshes = hudRefreshes.load(); status->hudMisses = hudMisses.load();
    status->statTrakCalls = statTrakCalls.load(); status->statTrakFaults = statTrakFaults.load();
    status->statTrakModel = statTrakModel.load(); status->statTrakItem = statTrakItem.load();
    status->statTrakCredits = statTrakCredits.load();
    status->weaponsRestored = weaponsRestored.load();
    status->stickerBuilds = stickerBuilds.load();
    status->stickerGate = stickerGate.load();
    status->stickerRead = stickerRead.load(); status->stickerWant = stickerWant.load();
    status->stickerKit = stickerKit.load(); status->stickerWeapon = stickerWeapon.load();
    status->stickerClass = stickerClass.load(); status->stickerLegacy = stickerLegacy.load();
    status->stickerCompositesAfter = stickerCompositesAfter.load(); status->stickerMaterialsAfter = stickerMaterialsAfter.load();
    status->stickerCompositesLive = stickerCompositesLive.load(); status->stickerMaterialsLive = stickerMaterialsLive.load();
    status->stickerWearOffset = stickerWearOffset.load();
    status->stickerAnchored = stickerAnchored.load();
    status->keychainCalls = keychainCalls.load(); status->keychainFaults = keychainFaults.load();
    status->keychainId = keychainId.load(); status->keychainModel = keychainModel.load();
    status->keychainBefore = keychainBefore.load(); status->keychainRemoved = keychainRemoved.load();
    status->keychainCreated = keychainCreated.load(); status->keychainOnNodes = keychainOnNodes.load();
    status->keychainCopies = keychainCopies.load(); status->keychainHudResets = keychainHudResets.load();
    status->skyState = skyState.load(); status->skyEntities = skyEntities.load(); status->skyUpdates = skyUpdates.load();
#if CS2_WALLS
    status->wallState = wallState.load(); status->wallTargets = wallTargets.load();
    status->wallWrites = wallWrites.load(); status->wallFailures = wallFailures.load();
    { const auto chams = cs2::GetChamsStatus(); status->chamsState = chams.prepared; status->chamsHooked = chams.hooked;
      status->chamsApplied = chams.applied; status->chamsFaults = chams.faults; status->chamsGlowWrites = chams.glowWrites; }
    { const auto esp = cs2::GetEspOverlayStatus(); status->espState = esp.state; status->espPlayers = esp.players;
      status->espFrames = esp.frames; status->espLastFrameUs = esp.lastFrameUs; }
#endif
    return TRUE;
}
