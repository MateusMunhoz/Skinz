#include "instrumentation/WindowsProcessMemory.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace instrumentation;
namespace {
using Clock = std::chrono::steady_clock;
struct Regions {
    std::vector<void*> values;
    explicit Regions(unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            auto* region = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!region) throw std::runtime_error("Benchmark allocation failed");
            values.push_back(region);
            *static_cast<std::uint64_t*>(region) = i + 1;
        }
    }
    ~Regions() { for (auto* region : values) VirtualFree(region, 0, MEM_RELEASE); }
};
struct Result { std::uint64_t queries = 0, checksum = 0; };
template<class F> void Measure(const char* name, unsigned operations, F operation) {
    constexpr unsigned rounds = 9;
    std::array<double, rounds> samples{};
    Result last;
    operation(); // Warm code, page tables and allocator state before timing.
    for (unsigned i = 0; i < rounds; ++i) {
        const auto start = Clock::now();
        last = operation();
        samples[i] = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
    }
    std::sort(samples.begin(), samples.end());
    std::cout << name << ",operations=" << operations << ",median_us=" << samples[rounds / 2]
              << ",max_us=" << samples.back() << ",median_ns_per_op=" << samples[rounds / 2] * 1000 / operations
              << ",page_queries=" << last.queries << ",checksum=" << last.checksum << '\n';
}

struct Item { std::uint32_t idHigh = 0; std::uint16_t definition = 7; };
struct Attributes { Item item; };
struct Weapon { Attributes attributes; int paint = 0; float wear = 0.5f; int seed = 0, statTrak = -1; };
struct Vector { int count = 0; WeaponHandle* data = nullptr; };
struct Services { Vector weapons; };
struct Pawn { Services* services = nullptr; };
struct Engine final : IEntityAccess {
    Pawn* pawn = nullptr;
    std::array<Weapon*, 6> weapons{};
    bool held = false;
    bool BeginUpdate(std::uint64_t revision) noexcept override { return !held && revision == 1 ? (held = true) : false; }
    void EndUpdate() noexcept override { held = false; }
    Address ResolveOwnedWeapon(WeaponHandle handle, Address owner) noexcept override {
        const auto index = handle - 0x10001;
        return held && owner == reinterpret_cast<Address>(pawn) && index < weapons.size()
            ? reinterpret_cast<Address>(weapons[index]) : 0;
    }
};
struct ScanFixture {
    Regions regions{6};
    std::array<WeaponHandle, 6> handles{0x10001,0x10002,0x10003,0x10004,0x10005,0x10006};
    Services services{{6, handles.data()}};
    Pawn pawn{&services};
    Pawn* local = &pawn;
    Engine engine;
    WindowsProcessMemory memory;
    ItemLayout layout;
    ScanFixture() {
        engine.pawn = &pawn;
        for (unsigned i = 0; i < engine.weapons.size(); ++i) {
            engine.weapons[i] = static_cast<Weapon*>(regions.values[i]);
            *engine.weapons[i] = Weapon{};
        }
        layout.schemaRevision = 1;
        layout.localPlayerPointerSlot = reinterpret_cast<Address>(&local);
        layout.pawnSize = sizeof(Pawn); layout.weaponServicesSize = sizeof(Services);
        layout.weaponSize = sizeof(Weapon); layout.attributeManagerSize = sizeof(Attributes); layout.itemViewSize = sizeof(Item);
        layout.m_pWeaponServices = offsetof(Pawn, services); layout.m_hMyWeapons = offsetof(Services, weapons);
        layout.weaponVectorSize = sizeof(Vector); layout.vectorCount = offsetof(Vector, count); layout.vectorData = offsetof(Vector, data);
        layout.m_AttributeManager = offsetof(Weapon, attributes); layout.m_Item = offsetof(Attributes, item);
        layout.m_iItemDefinitionIndex = offsetof(Item, definition); layout.m_iItemIDHigh = offsetof(Item, idHigh);
        layout.m_nFallbackPaintKit = offsetof(Weapon, paint); layout.m_flFallbackWear = offsetof(Weapon, wear);
        layout.m_nFallbackSeed = offsetof(Weapon, seed); layout.m_nFallbackStatTrak = offsetof(Weapon, statTrak);
    }
};
}
int main() try {
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "CPU microbenchmark only; excludes engine callbacks, GPU work and gameplay FPS. Nine warmed rounds.\n";
    WindowsProcessMemory memory;
    Regions regions(96);
    constexpr unsigned reads = 100000;
    for (bool cached : {false, true}) {
        Measure(cached ? "same_region_cached" : "same_region_uncached", reads, [&] {
            Result result;
            if (cached) WindowsProcessMemory::BeginScan();
            const auto queriesBefore = WindowsProcessMemory::PageQueries();
            for (unsigned i = 0; i < reads; ++i) {
                std::uint64_t value = 0;
                if (!memory.Read(reinterpret_cast<Address>(regions.values[0]), &value, sizeof(value))) throw std::runtime_error("Read failed");
                result.checksum += value;
            }
            result.queries = WindowsProcessMemory::PageQueries() - queriesBefore;
            WindowsProcessMemory::EndScan();
            return result;
        });
    }
    for (unsigned regionCount : {16u, 32u, 48u, 96u}) {
        const auto name = "grouped_regions_" + std::to_string(regionCount);
        Measure(name.c_str(), reads, [&] {
            Result result;
            WindowsProcessMemory::BeginScan();
            for (unsigned i = 0; i < reads; ++i) {
                const auto index = (i / 16) % regionCount;
                std::uint64_t value = 0;
                if (!memory.Read(reinterpret_cast<Address>(regions.values[index]), &value, sizeof(value))) throw std::runtime_error("Grouped read failed");
                result.checksum += value;
            }
            result.queries = WindowsProcessMemory::PageQueries();
            WindowsProcessMemory::EndScan();
            return result;
        });
    }
    ScanFixture fixture;
    ItemPropertyManager manager(fixture.layout, fixture.memory, fixture.engine);
    if (!fixture.layout.Valid() || !manager.ReplaceProfiles({{7, {true, 801, 0.02f, 5, -1}}}))
        throw std::runtime_error("Synthetic scan setup failed");
    constexpr unsigned scans = 10000;
    for (bool changed : {false, true}) {
        Measure(changed ? "six_weapons_changed" : "six_weapons_unchanged", scans, [&] {
            Result result;
            for (unsigned i = 0; i < scans; ++i) {
                if (changed) for (auto* weapon : fixture.engine.weapons) weapon->paint = 0;
                WindowsProcessMemory::BeginScan();
                const auto report = manager.Update();
                result.queries += WindowsProcessMemory::PageQueries();
                WindowsProcessMemory::EndScan();
                if (report.status != ScanStatus::Completed || report.handles != 6) throw std::runtime_error("Synthetic scan failed");
                result.checksum += report.handles;
            }
            return result;
        });
    }
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
