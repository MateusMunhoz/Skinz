#ifndef WIN32_LEAN_AND_MEAN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#ifndef NOMINMAX
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <windows.h>

#include "ItemPropertyManager.hpp"
#include "WindowsProcessMemory.hpp"
#include "InstrumentationSession.hpp"
#include "../CS2EngineAccess.hpp"

#include <future>
#include <thread>
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace instrumentation;

namespace {

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// ABI de um host controlado de teste. NAO representa o layout binario do CS2.
struct TestItem { std::uint32_t prefix = 0; std::uint16_t definition = 7; };
struct TestAttributes { std::uint64_t prefix = 0; TestItem item; };
struct TestWeapon {
    TestAttributes attributes;
    std::int32_t paintKit = 10;
    std::array<std::byte, 12> unrelated{};
    float wear = 0.8f;
    std::int32_t seed = 20;
    std::int32_t statTrak = -1;
};
struct TestVector {
    std::int32_t count = 0;
    std::uint32_t untouched = 0xDEADBEEF;
    WeaponHandle* data = nullptr;
};
struct TestServices { std::uint64_t prefix = 0; TestVector weapons; };
struct TestPawn { std::uint64_t prefix = 0; TestServices* services = nullptr; };

class TestEngine final : public IEntityAccess {
public:
    static constexpr std::uint64_t Revision = 42;
    static constexpr WeaponHandle First = 0x00030001u;
    static constexpr WeaponHandle Second = 0x00040002u;
    TestPawn* pawn = nullptr;
    std::array<TestWeapon, 2>* weapons = nullptr;
    bool available = true;
    bool held = false;
    unsigned begins = 0;
    unsigned ends = 0;
    ItemPropertyManager* reenter = nullptr;
    ScanStatus recursiveStatus = ScanStatus::Completed;

    bool BeginUpdate(std::uint64_t revision) noexcept override {
        if (!available || held || revision != Revision) return false;
        held = true;
        ++begins;
        if (reenter) recursiveStatus = reenter->Update().status;
        return true;
    }
    void EndUpdate() noexcept override { held = false; ++ends; }
    Address ResolveOwnedWeapon(WeaponHandle handle, Address owner) noexcept override {
        if (!held || owner != reinterpret_cast<Address>(pawn)) return 0;
        if (handle == First) return reinterpret_cast<Address>(&(*weapons)[0]);
        if (handle == Second) return reinterpret_cast<Address>(&(*weapons)[1]);
        return 0; // Inclui serial antigo e handle invalido.
    }
    Address pendingAppearance = 0; // arma cuja atualizacao visual fica pendente
    bool OnItemPropertiesChanged(Address weapon, bool, const ItemProfile&) noexcept override {
        return weapon != pendingAppearance;
    }
};

class FaultMemory final : public IMemory {
public:
    WindowsProcessMemory native;
    Address denied = 0;
    unsigned writeCalls = 0;
    unsigned failAt = 0;
    bool persistent = false;
    bool corruptSuccessfulWrite = false;

    bool Readable(Address p, std::size_t n) const noexcept override { return native.Readable(p, n); }
    bool Writable(Address p, std::size_t n) const noexcept override {
        return p != denied && native.Writable(p, n);
    }
    bool Read(Address p, void* out, std::size_t n) const noexcept override { return native.Read(p, out, n); }
    bool Write(Address p, const void* in, std::size_t n) noexcept override {
        ++writeCalls;
        if (failAt && (writeCalls == failAt || (persistent && writeCalls >= failAt))) {
            if (writeCalls == failAt && n > 1) native.Write(p, in, n / 2);
            return false;
        }
        if (corruptSuccessfulWrite && writeCalls == 1) return true;
        return Writable(p, n) && native.Write(p, in, n);
    }
};

struct Fixture {
    std::array<TestWeapon, 2> weapons{};
    std::array<WeaponHandle, 4> handles{{TestEngine::First, TestEngine::Second, 0x00020001u, 0xFFFFFFFFu}};
    TestServices services{};
    TestPawn pawn{};
    TestPawn* local = &pawn;
    TestEngine engine;
    FaultMemory memory;
    ItemLayout layout;

    Fixture() {
        services.weapons.count = static_cast<std::int32_t>(handles.size());
        services.weapons.data = handles.data();
        pawn.services = &services;
        engine.pawn = &pawn;
        engine.weapons = &weapons;
        weapons[1].attributes.item.definition = 16;
        layout.schemaRevision = TestEngine::Revision;
        layout.localPlayerPointerSlot = reinterpret_cast<Address>(&local);
        layout.pawnSize = sizeof(TestPawn);
        layout.weaponServicesSize = sizeof(TestServices);
        layout.weaponSize = sizeof(TestWeapon);
        layout.attributeManagerSize = sizeof(TestAttributes);
        layout.itemViewSize = sizeof(TestItem);
        layout.m_pWeaponServices = offsetof(TestPawn, services);
        layout.m_hMyWeapons = offsetof(TestServices, weapons);
        layout.weaponVectorSize = sizeof(TestVector);
        layout.vectorCount = offsetof(TestVector, count);
        layout.vectorData = offsetof(TestVector, data);
        layout.m_AttributeManager = offsetof(TestWeapon, attributes);
        layout.m_Item = offsetof(TestAttributes, item);
        layout.m_iItemDefinitionIndex = offsetof(TestItem, definition);
        layout.m_nFallbackPaintKit = offsetof(TestWeapon, paintKit);
        layout.m_flFallbackWear = offsetof(TestWeapon, wear);
        layout.m_nFallbackSeed = offsetof(TestWeapon, seed);
        layout.m_nFallbackStatTrak = offsetof(TestWeapon, statTrak);
    }
};

const ItemProfile Desired{true, 801, 0.02f, 99, 123};

void CheckOriginal(const TestWeapon& w) {
    Check(w.paintKit == 10 && w.wear == 0.8f && w.seed == 20 && w.statTrak == -1,
          "Failed update did not restore original fields");
}

void TestScanAndProfiles() {
    Fixture f;
    ItemPropertyManager manager(f.layout, f.memory, f.engine);
    Check(f.layout.Valid(), "Synthetic layout rejected");
    Check(manager.ReplaceProfiles({{7, Desired}}), "Valid profiles rejected");
    auto report = manager.Update();
    Check(report.status == ScanStatus::Completed && report.updated == 1 &&
          report.skipped == 1 && report.invalidEntities == 2 && report.handles == 4,
          "Scan did not filter definition, stale serial and invalid handle");
    const auto& w = f.weapons[0];
    Check(w.paintKit == 801 && w.wear == 0.02f && w.seed == 99 && w.statTrak == 123,
          "Fallback update failed");
    Check(w.attributes.item.definition == 7 && f.services.weapons.untouched == 0xDEADBEEF,
          "Update damaged unrelated fields");
    for (auto byte : w.unrelated) Check(byte == std::byte{}, "Gap between fields modified");
    CheckOriginal(f.weapons[1]);
    const auto writes = f.memory.writeCalls;
    report = manager.Update();
    Check(report.unchanged == 1 && f.memory.writeCalls == writes, "Unchanged fields were rewritten");

    auto invalid = Desired;
    invalid.wear = std::numeric_limits<float>::quiet_NaN();
    Check(!manager.ReplaceProfiles({{7, invalid}}), "NaN wear accepted");
    invalid.wear = 1.1f;
    Check(!manager.ReplaceProfiles({{7, invalid}}), "Out-of-range wear accepted");
    invalid = Desired;
    invalid.statTrak = -2;
    Check(!manager.ReplaceProfiles({{7, invalid}}), "Invalid StatTrak accepted");
    Check(!manager.ReplaceProfiles({{0, Desired}}), "Invalid definition accepted");
    f.weapons[0].paintKit = 0;
    Check(manager.Update().updated == 1 && f.weapons[0].paintKit == 801,
          "Rejected profiles replaced the previous snapshot");
    auto disabled = Desired;
    disabled.enabled = false;
    Check(manager.ReplaceProfiles({{7, disabled}}), "Disabled profile rejected");
    Check(manager.Update().skipped == 2, "Disabled profile applied");
    Check(manager.ReplaceProfiles({}), "Empty table rejected");
    Check(manager.Update().skipped == 2, "Empty table applied a profile");
    Check(f.engine.begins == f.engine.ends && !f.engine.held, "Engine scope leaked");
}

void TestInputAndLifecycle() {
    Fixture f;
    ItemPropertyManager manager(f.layout, f.memory, f.engine);
    f.local = nullptr;
    Check(manager.Update().status == ScanStatus::NoLocalPlayer, "Null pawn not detected");
    f.local = &f.pawn;
    f.pawn.services = nullptr;
    Check(manager.Update().status == ScanStatus::NoWeaponServices, "Null services not detected");
    f.pawn.services = &f.services;
    f.services.weapons.count = -1;
    Check(manager.Update().status == ScanStatus::InvalidVector, "Negative count accepted");
    f.services.weapons.count = 129;
    Check(manager.Update().status == ScanStatus::InvalidVector, "Huge count accepted");
    f.services.weapons.count = 1;
    f.services.weapons.data = nullptr;
    Check(manager.Update().status == ScanStatus::InvalidVector, "Null nonempty vector accepted");
    f.services.weapons.count = 0;
    Check(manager.Update().status == ScanStatus::Completed, "Empty vector rejected");
    f.engine.available = false;
    Check(manager.Update().status == ScanStatus::EngineUnavailable, "Unavailable engine accepted");
    f.engine.available = true;
    f.engine.reenter = &manager;
    manager.Update();
    Check(f.engine.recursiveStatus == ScanStatus::Busy, "Reentrant scan not blocked");
    f.engine.reenter = nullptr;
    Check(f.engine.begins == f.engine.ends, "Early return leaked engine scope");

    auto badLayout = f.layout;
    badLayout.m_flFallbackWear = badLayout.m_nFallbackPaintKit;
    ItemPropertyManager overlapping(badLayout, f.memory, f.engine);
    Check(overlapping.Update().status == ScanStatus::InvalidLayout, "Overlapping fields accepted");
    badLayout = f.layout;
    badLayout.m_Item = Unset;
    Check(!badLayout.Valid(), "Missing embedded item offset accepted");
    badLayout = f.layout;
    badLayout.schemaRevision = TestEngine::Revision + 1;
    ItemPropertyManager wrongRevision(badLayout, f.memory, f.engine);
    Check(wrongRevision.Update().status == ScanStatus::EngineUnavailable, "Wrong schema accepted");
}

void TestWriteFailures() {
    {
        Fixture f;
        f.memory.denied = reinterpret_cast<Address>(&f.weapons[0].statTrak);
        ItemPropertyManager manager(f.layout, f.memory, f.engine);
        manager.ReplaceProfiles({{7, Desired}});
        Check(manager.Update().invalidEntities == 3 && f.memory.writeCalls == 0,
              "Preflight did not prevent all writes");
        CheckOriginal(f.weapons[0]);
    }
    for (unsigned failAt = 1; failAt <= 4; ++failAt) {
        Fixture f;
        f.memory.failAt = failAt;
        ItemPropertyManager manager(f.layout, f.memory, f.engine);
        manager.ReplaceProfiles({{7, Desired}});
        const auto report = manager.Update();
        Check(report.status == ScanStatus::WriteFailedRolledBack && report.updated == 0,
              "Partial write failure not reported");
        CheckOriginal(f.weapons[0]);
        Check(f.engine.begins == f.engine.ends, "Write failure leaked scope");
    }
    {
        Fixture f;
        f.memory.failAt = 2;
        f.memory.persistent = true;
        ItemPropertyManager manager(f.layout, f.memory, f.engine);
        manager.ReplaceProfiles({{7, Desired}});
        const auto report = manager.Update();
        Check(report.status == ScanStatus::RollbackFailed && report.handles == 1,
              "Failed rollback did not stop the scan");
    }
    {
        Fixture f;
        f.memory.corruptSuccessfulWrite = true;
        ItemPropertyManager manager(f.layout, f.memory, f.engine);
        manager.ReplaceProfiles({{7, Desired}});
        Check(manager.Update().status == ScanStatus::WriteFailedRolledBack,
              "Readback did not detect a write that was silently discarded");
        CheckOriginal(f.weapons[0]);
    }
}

class ValidatedBindings final : public IEngineBindings {
public:
    Fixture& fixture;
    std::uint64_t revision = TestEngine::Revision;
    bool correctPhase = true;
    bool weaponClass = true;
    WeaponHandle resolvedHandle = TestEngine::First;
    Address owner;
    Address address;
    std::promise<void>* entered = nullptr;
    std::shared_future<void> release;

    explicit ValidatedBindings(Fixture& value) : fixture(value),
        owner(reinterpret_cast<Address>(&value.pawn)),
        address(reinterpret_cast<Address>(&value.weapons[0])) {}

    bool TryBeginUpdate() noexcept override {
        return correctPhase && fixture.engine.BeginUpdate(TestEngine::Revision);
    }
    std::uint64_t CurrentSchemaRevision() noexcept override {
        if (entered) { entered->set_value(); release.wait(); }
        return revision;
    }
    ResolvedWeapon ResolveWeapon(WeaponHandle) noexcept override {
        // Deliberately permissive binding: the adapter must reject stale metadata.
        return {address, resolvedHandle, owner, weaponClass};
    }
    void EndUpdate() noexcept override { fixture.engine.EndUpdate(); }
};

void TestValidatedEngineAccess() {
    Fixture f;
    ValidatedBindings bindings(f);
    CS2EngineAccess access(f.memory, bindings, f.layout.localPlayerPointerSlot, f.layout.pawnSize);
    const auto pawn = reinterpret_cast<Address>(&f.pawn);
    Check(access.ResolveOwnedWeapon(TestEngine::First, pawn) == 0, "Resolved outside guard");
    bindings.correctPhase = false;
    Check(!access.BeginUpdate(TestEngine::Revision) && f.engine.begins == 0,
          "Wrong engine phase accepted");
    bindings.correctPhase = true;
    bindings.revision = TestEngine::Revision + 1;
    Check(!access.BeginUpdate(TestEngine::Revision) && f.engine.begins == f.engine.ends,
          "Running build mismatch accepted or guard leaked");
    bindings.revision = 0;
    Check(!access.BeginUpdate(TestEngine::Revision), "Unknown running build accepted");
    bindings.revision = TestEngine::Revision;
    CS2EngineAccess badSlot(f.memory, bindings, 1, f.layout.pawnSize);
    Check(!badSlot.BeginUpdate(TestEngine::Revision), "Unreadable pawn slot accepted");
    f.local = reinterpret_cast<TestPawn*>(1);
    Check(!access.BeginUpdate(TestEngine::Revision), "Unreadable pawn accepted");
    f.local = nullptr;
    Check(!access.BeginUpdate(TestEngine::Revision), "Null pawn accepted");
    f.local = &f.pawn;
    Check(access.BeginUpdate(TestEngine::Revision), "Valid guard rejected");
    Check(!access.BeginUpdate(TestEngine::Revision), "Nested guard accepted");
    Check(access.ResolveOwnedWeapon(TestEngine::First, pawn) == bindings.address,
          "Valid owned weapon rejected");
    Check(access.ResolveOwnedWeapon(0x00020001u, pawn) == 0, "Stale serial accepted");
    Check(access.ResolveOwnedWeapon(0, pawn) == 0 &&
          access.ResolveOwnedWeapon(0xFFFFFFFFu, pawn) == 0, "Invalid handle accepted");
    Check(access.ResolveOwnedWeapon(TestEngine::First, pawn + 1) == 0, "Other pawn accepted");
    bindings.owner = pawn + 1;
    Check(access.ResolveOwnedWeapon(TestEngine::First, pawn) == 0, "Other owner accepted");
    bindings.owner = pawn;
    bindings.weaponClass = false;
    Check(access.ResolveOwnedWeapon(TestEngine::First, pawn) == 0, "Nonweapon class accepted");
    bindings.weaponClass = true;
    bindings.address = 1;
    Check(access.ResolveOwnedWeapon(TestEngine::First, pawn) == 0, "Unreadable entity accepted");
    access.EndUpdate();
    access.EndUpdate();
    Check(f.engine.begins == f.engine.ends, "Engine guard was not released exactly once");
    Check(access.ResolveOwnedWeapon(TestEngine::First, pawn) == 0, "Resolved after guard");
}

void TestInstrumentationSession() {
    Fixture f;
    ValidatedBindings bindings(f);
    InstrumentationSession session;
    Check(session.Update().status == ScanStatus::EngineUnavailable, "Unconfigured session ran");
    ProfileTable profiles{{7, Desired}};
    Check(session.Configure(f.layout, bindings, profiles), "Valid configuration rejected");
    profiles[7].paintKit = 302; // Caller changes must not mutate the published snapshot.
    auto report = session.Update();
    Check(report.status == ScanStatus::Completed && report.updated == 1 &&
          f.weapons[0].paintKit == Desired.paintKit, "Snapshot was aliased or scan failed");
    Check(session.LastReport().updated == 1, "Scan report discarded");
    auto badLayout = f.layout;
    badLayout.pawnSize = 0;
    Check(!session.Configure(badLayout, bindings, profiles), "Invalid layout accepted");
    auto invalid = profiles;
    invalid[7].wear = -1;
    Check(!session.PublishProfiles(invalid) && !session.Configure(f.layout, bindings, invalid),
          "Invalid profiles accepted");
    f.weapons[0].paintKit = 0;
    Check(session.Update().updated == 1 && f.weapons[0].paintKit == Desired.paintKit,
          "Rejected configuration replaced the active session");
    bindings.revision++;
    Check(session.Update().status == ScanStatus::EngineUnavailable, "Changed running build accepted");
    bindings.revision--;

    std::atomic<bool> published{true};
    std::thread ui([&] {
        for (int i = 0; i < 400; ++i) {
            auto copy = profiles;
            copy[7].paintKit = i % 2 ? 801 : 302;
            if (!session.PublishProfiles(std::move(copy))) published.store(false);
        }
    });
    std::thread engine([&] { for (int i = 0; i < 400; ++i) session.Update(); });
    ui.join();
    engine.join();
    Check(published.load(), "Concurrent profile publication failed");
    Check(session.PublishProfiles(profiles) && session.Update().status == ScanStatus::Completed &&
          f.weapons[0].paintKit == 302, "Final published snapshot was lost");

    // Hold an update open to verify Busy and that Clear drains engine callbacks.
    std::promise<void> entered, release;
    bindings.entered = &entered;
    bindings.release = release.get_future().share();
    auto updating = std::async(std::launch::async, [&] { return session.Update(); });
    entered.get_future().wait();
    const auto competing = session.Update();
    // A render-frame report/profile edit must finish while the engine callback
    // is blocked; otherwise the renderer and engine can wait on each other.
    auto rendering = std::async(std::launch::async, [&] {
        const auto previous = session.LastReport();
        return previous.status == ScanStatus::Completed && session.PublishProfiles(profiles) && !session.TryClear();
    });
    const bool responsive = rendering.wait_for(std::chrono::milliseconds(250)) == std::future_status::ready;
    std::promise<void> clearingStarted;
    auto clearing = std::async(std::launch::async, [&] {
        clearingStarted.set_value();
        session.Clear();
    });
    clearingStarted.get_future().wait();
    const bool waited = clearing.wait_for(std::chrono::milliseconds(25)) == std::future_status::timeout;
    release.set_value(); // Always release before any throwing assertion.
    report = updating.get();
    clearing.get();
    Check(responsive && rendering.get(), "UI waited for an engine callback or teardown released it early");
    Check(competing.status == ScanStatus::Busy && waited, "Concurrent scan or teardown was unsafe");
    Check(report.status == ScanStatus::Completed, "Guarded update did not finish before teardown");
    Check(session.Update().status == ScanStatus::EngineUnavailable &&
          !session.PublishProfiles(profiles), "Cleared session remained active");
    Check(f.engine.begins == f.engine.ends, "Session leaked engine guard");
}

void TestPageBoundaries() {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const std::size_t page = info.dwPageSize;
    auto* allocation = static_cast<std::byte*>(VirtualAlloc(nullptr, page * 2,
        MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    Check(allocation != nullptr, "VirtualAlloc failed");
    struct AllocationGuard {
        void* value;
        ~AllocationGuard() { VirtualFree(value, 0, MEM_RELEASE); }
    } guard{allocation};
    WindowsProcessMemory memory;
    const auto address = reinterpret_cast<Address>(allocation);
    DWORD previous = 0;
    Check(memory.Writable(address + page - 2, 4), "Valid multi-page range rejected");
    Check(VirtualProtect(allocation + page, page, PAGE_READONLY, &previous) != FALSE,
          "Could not make second page read-only");
    Check(memory.Readable(address + page - 2, 4) && !memory.Writable(address + page - 2, 4),
          "Second-page protection was ignored");
    std::uint32_t value = 0x12345678;
    Check(!memory.Write(address + page - 2, &value, sizeof(value)), "Read-only crossing written");
    Check(VirtualProtect(allocation + page, page, PAGE_NOACCESS, &previous) != FALSE,
          "Could not protect second page");
    Check(!memory.Readable(address + page - 2, 4) &&
          !memory.Read(address + page - 2, &value, sizeof(value)), "No-access page read");
    Check(VirtualProtect(allocation + page, page, PAGE_READWRITE | PAGE_GUARD, &previous) != FALSE,
          "Could not set guard page");
    Check(!memory.Readable(address + page, 4), "Guard page accepted");
    MEMORY_BASIC_INFORMATION mbi{};
    Check(VirtualQuery(allocation + page, &mbi, sizeof(mbi)) == sizeof(mbi) &&
          (mbi.Protect & PAGE_GUARD), "Validation consumed the guard-page alarm");
    Check(!memory.Readable(0, 4) && !memory.Readable(address, 0) &&
          !memory.Readable(std::numeric_limits<Address>::max() - 1, 4),
          "Null, empty or overflowing range accepted");
    Check(!memory.Readable(1, 4), "Unmapped address accepted");
}

void TestScanPageCache() {
    SYSTEM_INFO info{}; GetSystemInfo(&info);
    auto* allocation = static_cast<std::byte*>(VirtualAlloc(nullptr, info.dwPageSize,
        MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    Check(allocation != nullptr, "Scan cache allocation failed");
    WindowsProcessMemory memory;
    const auto address = reinterpret_cast<Address>(allocation);
    std::uint64_t value = 0;
    WindowsProcessMemory::BeginScan();
    const bool first = memory.Read(address, &value, sizeof(value));
    const bool second = memory.Read(address + 16, &value, sizeof(value));
    const auto queries = WindowsProcessMemory::PageQueries();
    WindowsProcessMemory::EndScan();
    DWORD previous = 0;
    const bool protectedPage = VirtualProtect(allocation, info.dwPageSize, PAGE_NOACCESS, &previous) != FALSE;
    WindowsProcessMemory::BeginScan();
    const bool staleAccepted = memory.Read(address, &value, sizeof(value));
    WindowsProcessMemory::EndScan();
    VirtualFree(allocation, 0, MEM_RELEASE);
    Check(first && second && queries == 1, "Same-scan mapping was queried repeatedly");
    Check(protectedPage && !staleAccepted, "A stale mapping survived the scan boundary");
}

void TestScanPageCacheCapacity() {
    // More regions than the bounded cache can retain. Each new region should
    // still be cached for its following field reads, and reset at scan end.
    struct Allocations {
        std::array<void*, 96> values{};
        ~Allocations() { for (auto* value : values) if (value) VirtualFree(value, 0, MEM_RELEASE); }
    } allocations;
    for (auto& region : allocations.values) {
        region = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        Check(region != nullptr, "Cache capacity allocation failed");
    }
    WindowsProcessMemory memory;
    WindowsProcessMemory::BeginScan();
    bool read = true;
    std::uint64_t value = 0;
    for (auto* region : allocations.values) {
        const auto address = reinterpret_cast<Address>(region);
        read = memory.Read(address, &value, sizeof(value)) && read;
        read = memory.Read(address + 16, &value, sizeof(value)) && read;
    }
    const auto queries = WindowsProcessMemory::PageQueries();
    WindowsProcessMemory::EndScan();
    Check(read && queries == allocations.values.size(), "Full cache stopped learning newly visited regions");

    DWORD previous = 0;
    Check(VirtualProtect(allocations.values.back(), 4096, PAGE_READONLY, &previous) != FALSE,
          "Could not change an overflow region's protection");
    WindowsProcessMemory::BeginScan();
    const auto address = reinterpret_cast<Address>(allocations.values.back());
    const bool readable = memory.Read(address, &value, sizeof(value));
    const bool writable = memory.Writable(address, sizeof(value));
    WindowsProcessMemory::EndScan();
    Check(readable && !writable, "Overflow cache entry survived its scan or lost protection metadata");
}

void TestPendingAppearanceDoesNotStopScan() {
    // Regressao do atraso apos renascer: a primeira arma com atualizacao visual
    // adiada encerrava a varredura e as seguintes esperavam a proxima.
    Fixture f;
    ItemPropertyManager manager(f.layout, f.memory, f.engine);
    Check(manager.ReplaceProfiles({{7, Desired}, {16, Desired}}), "Two-weapon profiles rejected");
    f.engine.pendingAppearance = reinterpret_cast<Address>(&f.weapons[0]);
    const auto report = manager.Update();
    Check(report.status == ScanStatus::AppearanceRefreshFailed, "Pending refresh not reported");
    Check(report.updated == 2 && f.weapons[1].paintKit == 801,
          "Weapon after a pending refresh was not processed in the same scan");
}

void TestResidentPagesSkipRegionQuery() {
    // Regressao do travamento in-game: VirtualQuery custa ~18 ms numa regiao de
    // 2 GB. Paginas residentes devem ser validadas sem ela, mesmo em regioes grandes.
    constexpr SIZE_T size = SIZE_T(256) << 20;
    auto* allocation = static_cast<std::byte*>(VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    Check(allocation != nullptr, "Large region allocation failed");
    if (!allocation) return;
    struct Release { void* value; ~Release() { VirtualFree(value, 0, MEM_RELEASE); } } release{allocation};
    const auto middle = reinterpret_cast<Address>(allocation) + size / 2;
    std::memset(reinterpret_cast<void*>(middle - 4096), 1, 3 * 4096); // residentes, como um heap vivo
    WindowsProcessMemory memory;
    std::uint64_t value = 0;
    WindowsProcessMemory::BeginScan();
    const bool read = memory.Read(middle - 4, &value, sizeof(value)) && memory.Writable(middle - 4096, 3 * 4096);
    const auto queries = WindowsProcessMemory::PageQueries();
    WindowsProcessMemory::EndScan();
    Check(read && queries == 0, "Resident pages fell back to VirtualQuery");
}

} // namespace

int main() {
    try {
        TestScanAndProfiles();
        TestInputAndLifecycle();
        TestWriteFailures();
        TestPageBoundaries();
        TestScanPageCache();
        TestScanPageCacheCapacity();
        TestResidentPagesSkipRegionQuery();
        TestPendingAppearanceDoesNotStopScan();
        TestValidatedEngineAccess();
        TestInstrumentationSession();
        std::cout << "Item scan, profile validation, serial checks, lifecycle, partial-write rollback, "
                     "readback and Windows page protection tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
