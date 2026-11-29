#include "GloveChanger.hpp"
#include "Build14201.hpp"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

namespace {
using instrumentation::Address;
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
class Memory final : public instrumentation::IMemory {
public:
    std::map<Address, std::vector<unsigned char>> regions;
    unsigned writes = 0;
    bool writable = true;
    void Add(Address address, std::size_t size) { regions.emplace(address, std::vector<unsigned char>(size)); }
    const unsigned char* Find(Address address, std::size_t size) const noexcept {
        auto found = regions.upper_bound(address);
        if (found == regions.begin()) return nullptr;
        --found;
        const auto offset = address - found->first;
        return offset <= found->second.size() && size <= found->second.size() - offset ? found->second.data() + offset : nullptr;
    }
    bool Readable(Address address, std::size_t size) const noexcept override { return Find(address, size) != nullptr; }
    bool Writable(Address address, std::size_t size) const noexcept override { return writable && Readable(address, size); }
    bool Read(Address address, void* out, std::size_t size) const noexcept override {
        const auto* source = Find(address, size);
        if (!source) return false;
        std::memcpy(out, source, size); return true;
    }
    bool Write(Address address, const void* in, std::size_t size) noexcept override {
        auto* target = const_cast<unsigned char*>(Find(address, size));
        if (!target || !writable) return false;
        ++writes; std::memcpy(target, in, size); return true;
    }
    template<class T> void Put(Address address, const T& value) { Check(Write(address, &value, sizeof(value)), "Fixture write failed"); }
    template<class T> T Get(Address address) const { T value{}; Check(Read(address, &value, sizeof(value)), "Fixture read failed"); return value; }
};
struct Fixture {
    static constexpr Address Client = 0x180000000, Pawn = 0x400000000, Identity = 0x400010000, Attributes = 0x400020000;
    static constexpr Address Item = Pawn + cs2::glove14201::EconGloves;
    Memory memory;
    unsigned nativeCalls = 0, finishCalls = 0;
    Address finishedPawn = 0;
    bool nativeSuccess = true, finishSuccess = true;
    cs2::GloveChanger gloves;
    cs2::GloveProfile profile{true, 5030, 10038, 0.1f, 7};
    Fixture() : gloves(memory, Client, [](Address item, const cs2::GloveProfile& value, void* context) noexcept {
        auto& f = *static_cast<Fixture*>(context); ++f.nativeCalls;
        if (!f.nativeSuccess) return false;
        const std::array<float, 3> values{static_cast<float>(value.paint), static_cast<float>(value.seed), value.wear};
        f.memory.Put(item + 0x210, std::int32_t{3}); f.memory.Put(item + 0x218, Attributes);
        for (unsigned i = 0; i < 3; ++i) {
            f.memory.Put(Attributes + i * 0x48 + 0x30, static_cast<std::uint16_t>(i + 6));
            f.memory.Put(Attributes + i * 0x48 + 0x34, values[i]);
        }
        return true;
    }, this, [](Address pawn, void* context) noexcept {
        auto& f = *static_cast<Fixture*>(context);
        ++f.finishCalls; f.finishedPawn = pawn;
        return f.finishSuccess;
    }) {
        memory.Add(Client + cs2::glove14201::ConsumerTest, 20); memory.Put(Client + cs2::glove14201::ConsumerTest, cs2::glove14201::ConsumerTestBytes);
        memory.Add(Client + cs2::glove14201::ConsumerItem, 20); memory.Put(Client + cs2::glove14201::ConsumerItem, cs2::glove14201::ConsumerItemBytes);
        memory.Add(Client + cs2::glove14201::ConsumerClear, 20); memory.Put(Client + cs2::glove14201::ConsumerClear, cs2::glove14201::ConsumerClearBytes);
        memory.Add(Pawn, 0x1E00); memory.Add(Identity, 0x80); memory.Add(Attributes, 3 * 0x48);
        memory.Put(Pawn + cs2::build14201::InstanceIdentity, Identity);
        memory.Put(Identity + cs2::build14201::IdentityHandle, std::uint32_t{0x50001});
        memory.Put(Pawn + cs2::glove14201::Health, std::int32_t{100});
        memory.Put(Pawn + cs2::glove14201::Team, std::uint8_t{2});
        memory.Put(Pawn + cs2::glove14201::SpawnTime, 1.0f);
        memory.Put(Item, Client + cs2::glove14201::ItemVtable);
        memory.Put(Item + 0x1BA, std::uint16_t{5028}); memory.Put(Item + 0x1E8, std::uint8_t{1});
        memory.writes = 0;
    }
    cs2::GloveResult Run(std::uint64_t now = 1000) { return gloves.Update(Pawn, profile, now); }
};
void TestAppliedAndCached() {
    Fixture f;
    Check(f.gloves.ValidateBuild() && f.Run() == cs2::GloveResult::Applied, "Valid glove did not apply");
    Check(f.memory.Get<std::uint16_t>(Fixture::Item + 0x1BA) == f.profile.definition &&
          f.memory.Get<std::uint8_t>(Fixture::Pawn + cs2::glove14201::Reapply) == 1, "Native refresh fields were not published");
    Check(f.finishCalls == 1 && f.finishedPawn == Fixture::Pawn, "Body group was not set on the local pawn after applying");
    f.memory.writes = 0;
    for (unsigned i = 0; i < 100; ++i) Check(f.Run(1001 + i) == cs2::GloveResult::Unchanged, "Stable glove was rebuilt");
    Check(f.nativeCalls == 1 && f.memory.writes == 0 && f.gloves.Metrics().cached == 100, "Stable glove caused native calls or writes");
    // One settle reapply a second after the first apply of a life, then quiet.
    Check(f.Run(2100) == cs2::GloveResult::Applied && f.nativeCalls == 2 && f.finishCalls == 2, "Settle reapply did not run");
    f.memory.writes = 0;
    Check(f.Run(3200) == cs2::GloveResult::Unchanged && f.memory.writes == 0, "Detailed stable check caused writes");
    Check(f.Run(5000) == cs2::GloveResult::Unchanged && f.nativeCalls == 2, "Settle reapply repeated");
    f.memory.Put(Fixture::Attributes + 0x34, 1.0f);
    Check(f.Run(6200) == cs2::GloveResult::Applied && f.nativeCalls == 3, "Engine attribute reset was not repaired");
    f.gloves.RequestRefresh(); f.memory.writes = 0;
    Check(f.Run(6201) == cs2::GloveResult::Deferred && f.memory.writes == 0, "Forced refresh escaped budget");
    Check(f.Run(6700) == cs2::GloveResult::Applied && f.nativeCalls == 4, "Agent model refresh request was lost");
    Check(f.Run(6701) == cs2::GloveResult::Unchanged, "Forced refresh did not clear");
    f.profile.enabled = false; f.memory.writes = 0;
    Check(f.Run(7000) == cs2::GloveResult::Disabled && f.memory.writes == 0, "Disabled profile wrote glove fields");
}
// Reported in matches: after dying the default gloves came back and only returned
// "randomly". The reused pawn's glove item still held our values after the respawn,
// so the old shortcut saw matching fields and never asked the game to reapply.
void TestRespawnReapplies() {
    Fixture f;
    Check(f.Run(1000) == cs2::GloveResult::Applied && f.Run(2100) == cs2::GloveResult::Applied, "Initial apply and settle failed");
    f.memory.Put(Fixture::Pawn + cs2::glove14201::Health, std::int32_t{0});
    Check(f.Run(3000) == cs2::GloveResult::WaitingForPawn, "Dead pawn was updated");
    // Respawn: same pawn object, new spawn time; the game consumed the reapply flag.
    f.memory.Put(Fixture::Pawn + cs2::glove14201::Health, std::int32_t{100});
    f.memory.Put(Fixture::Pawn + cs2::glove14201::SpawnTime, 9.0f);
    f.memory.Put(Fixture::Pawn + cs2::glove14201::Reapply, std::uint8_t{0});
    Check(f.Run(3100) == cs2::GloveResult::Applied && f.nativeCalls == 3 && f.finishCalls == 3 &&
          f.memory.Get<std::uint8_t>(Fixture::Pawn + cs2::glove14201::Reapply) == 1, "Respawn kept the default gloves");
    // The game rebuilds the first-person arms a moment later: they need the gloves too.
    f.memory.Put(Fixture::Pawn + cs2::build14201::HudModelArms, std::uint32_t{0x70002});
    Check(f.Run(3200) == cs2::GloveResult::Applied && f.nativeCalls == 4, "New first-person arms kept the default gloves");
    Check(f.Run(3300) == cs2::GloveResult::Unchanged, "Stable new arms were rebuilt");
    Check(f.Run(4300) == cs2::GloveResult::Applied && f.nativeCalls == 5, "Respawn settle reapply did not run");
    Check(f.Run(6000) == cs2::GloveResult::Unchanged && f.nativeCalls == 5, "Glove kept reapplying after settling");
}
void TestInvalidObjectsAndBuild() {
    for (unsigned fault = 0; fault < 8; ++fault) {
        Fixture f;
        switch (fault) {
        case 0: f.memory.Put(Fixture::Pawn + cs2::glove14201::Health, std::int32_t{0}); break;
        case 1: f.memory.Put(Fixture::Pawn + cs2::glove14201::Team, std::uint8_t{1}); break;
        case 2: f.memory.Put(Fixture::Pawn + cs2::glove14201::SpawnTime, std::numeric_limits<float>::quiet_NaN()); break;
        case 3: f.memory.Put(Fixture::Item, Fixture::Client + cs2::glove14201::ItemVtable + 8); break;
        case 4: f.memory.Put(Fixture::Identity + cs2::build14201::IdentityHandle, std::uint32_t{0}); break;
        case 5: f.memory.Put(Fixture::Identity + cs2::build14201::IdentityFlags, std::uint32_t{0x10}); break;
        case 6: f.memory.Put(Fixture::Item + 0x1E8, std::uint8_t{2}); break;
        case 7: f.memory.Put(Fixture::Pawn + cs2::build14201::InstanceIdentity, Address{1}); break;
        }
        f.memory.writes = 0;
        Check(f.Run() == cs2::GloveResult::WaitingForPawn && f.nativeCalls == 0 && f.memory.writes == 0, "Invalid glove owner caused writes");
    }
    Fixture f; f.memory.Put(Fixture::Client + cs2::glove14201::ConsumerTest, std::uint8_t{0xC3}); f.memory.writes = 0;
    Check(f.Run() == cs2::GloveResult::IncompatibleBuild && f.memory.writes == 0, "Unknown native glove consumer accepted");
    Fixture invalid; invalid.profile.definition = 5032; invalid.memory.writes = 0;
    Check(invalid.Run() == cs2::GloveResult::InvalidProfile && invalid.memory.writes == 0, "Incompatible glove paint accepted");
}
void TestFailuresAndRespawn() {
    Fixture f; f.nativeSuccess = false;
    Check(f.Run() == cs2::GloveResult::Failed, "Failed native update accepted");
    Check(f.Run(1100) == cs2::GloveResult::Deferred && f.nativeCalls == 1, "Failed update retried too quickly");
    Check(f.Run(1500) == cs2::GloveResult::Failed && f.nativeCalls == 2, "Failed update never retried");
    f.nativeSuccess = true;
    f.memory.Put(Fixture::Pawn + cs2::glove14201::SpawnTime, 2.0f);
    Check(f.Run(1501) == cs2::GloveResult::Applied, "Fresh spawn incorrectly inherited retry budget");
    f.memory.Put(Fixture::Item + 0x1BA, std::uint16_t{0});
    f.memory.Put(Fixture::Identity + cs2::build14201::IdentityHandle, std::uint32_t{0x60001});
    Check(f.Run(1502) == cs2::GloveResult::Applied, "Recycled pawn serial did not reset state");
    Fixture readonly; readonly.memory.writable = false;
    Check(readonly.Run() == cs2::GloveResult::Failed && readonly.nativeCalls == 0, "Read-only glove called native mutator");
    Fixture bodygroup; bodygroup.finishSuccess = false;
    Check(bodygroup.Run() == cs2::GloveResult::Failed && bodygroup.finishCalls == 1, "Failed body group update accepted");
    Check(bodygroup.Run(1100) == cs2::GloveResult::Deferred, "Failed body group update retried too quickly");
    bodygroup.finishSuccess = true;
    Check(bodygroup.Run(1500) == cs2::GloveResult::Applied && bodygroup.finishCalls == 2, "Failed body group update never retried");
    Check(bodygroup.Run(1501) == cs2::GloveResult::Unchanged, "Successful body group retry did not settle");
}
}
int main() {
    try {
        Check(std::size(cs2::GloveModels) == 8 && std::size(cs2::GloveCatalog) == 94, "Installed glove catalog is incomplete");
        Check(cs2::FindGloveModel(4725) && cs2::FindGloveSkin(5030, 10038), "Known glove model/paint absent");
        TestAppliedAndCached(); TestInvalidObjectsAndBuild(); TestFailuresAndRespawn(); TestRespawnReapplies();
        std::cout << "Glove catalog, phase-owned update, budget and native refresh checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
