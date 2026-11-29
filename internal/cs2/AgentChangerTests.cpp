#include "AgentChanger.hpp"
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using instrumentation::Address;
namespace {
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

class Memory final : public instrumentation::IMemory {
public:
    std::map<Address, std::vector<unsigned char>> regions;
    mutable unsigned reads = 0, modelReads = 0;
    Address modelAddress = 0;
    void Add(Address address, std::size_t size) { regions.emplace(address, std::vector<unsigned char>(size)); }
    unsigned char* Bytes(Address address, std::size_t size) const noexcept {
        auto found = regions.upper_bound(address);
        if (found == regions.begin()) return nullptr;
        --found;
        const auto offset = address - found->first;
        return size && offset <= found->second.size() && size <= found->second.size() - offset
            ? const_cast<unsigned char*>(found->second.data()) + offset : nullptr;
    }
    bool Readable(Address address, std::size_t size) const noexcept override { return Bytes(address, size) != nullptr; }
    bool Writable(Address, std::size_t) const noexcept override { return false; }
    bool Read(Address address, void* value, std::size_t size) const noexcept override {
        ++reads;
        if (address >= modelAddress && address < modelAddress + 192) ++modelReads;
        auto* bytes = Bytes(address, size);
        if (!bytes || !value) return false;
        std::memcpy(value, bytes, size);
        return true;
    }
    bool Write(Address, const void*, std::size_t) noexcept override { return false; }
    template<class T> void Put(Address address, const T& value) {
        auto* bytes = Bytes(address, sizeof(value));
        Check(bytes != nullptr, "Fixture field is unmapped");
        std::memcpy(bytes, &value, sizeof(value));
    }
    void Text(Address address, const char* value) {
        const auto size = std::strlen(value) + 1;
        auto* bytes = Bytes(address, size);
        Check(bytes != nullptr, "Fixture string is unmapped");
        std::memcpy(bytes, value, size);
    }
};

const cs2::AgentModel& Model(unsigned team, unsigned index = 0) {
    for (const auto& model : cs2::AgentModels) if (model.team == team) {
        if (index-- == 0) return model;
    }
    throw std::runtime_error("Agent catalog lacks a test model");
}
cs2::AgentProfile Profile(unsigned team, unsigned index = 0) { return {true, Model(team, index).definition}; }
constexpr cs2::AgentProfile Disabled{};

struct Fixture {
    static constexpr Address Pawn = 0x100000, OtherPawn = 0x200000;
    static constexpr Address Node = 0x300000, OtherNode = 0x310000;
    static constexpr Address Name = 0x400000, OtherName = 0x410000;
    static constexpr std::uint32_t Handle = 0x10001;
    static constexpr const char* Base = "characters/models/base_t.vmdl";
    Memory memory;
    unsigned calls = 0;
    bool failNative = false;
    Address lastPawn = 0;
    std::string lastPath;
    cs2::AgentChanger changer;
    Fixture() : changer(memory, Apply, this) {
        Create(Pawn, Node, Name, 2, 1.0f, Base);
        Create(OtherPawn, OtherNode, OtherName, 2, 1.0f, "characters/models/other_t.vmdl");
        memory.modelAddress = Name;
    }
    void Create(Address pawn, Address node, Address name, unsigned team, float spawn, const char* path) {
        memory.Add(pawn, 0x2000); memory.Add(node, 0x400); memory.Add(name, 256);
        memory.Put(pawn + 0x34C, std::int32_t{100}); memory.Put(pawn + 0x3E7, static_cast<std::uint8_t>(team));
        memory.Put(pawn + 0x14EC, spawn); memory.Put(pawn + 0x330, node);
        memory.Put(node + 0x140 + 0xA8, name); memory.Text(name, path);
    }
    void Current(const char* path, Address pawn = Pawn) {
        memory.Text(pawn == Pawn ? Name : OtherName, path);
    }
    std::string Current(Address pawn = Pawn) const {
        return reinterpret_cast<const char*>(memory.Bytes(pawn == Pawn ? Name : OtherName, 1));
    }
    static bool Apply(Address pawn, const char* path, void* context) noexcept {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.calls; fixture.lastPawn = pawn; fixture.lastPath = path;
        if (fixture.failNative) return false;
        fixture.Current(path, pawn);
        return true;
    }
    cs2::AgentResult Update(std::uint64_t now, cs2::AgentProfile t = Profile(2),
                            cs2::AgentProfile ct = Profile(3), Address pawn = Pawn, std::uint32_t handle = Handle) {
        return changer.Update(pawn, handle, t, ct, now);
    }
};

void TestTeamFilteringAndInvalidState() {
    Fixture terrorists;
    Check(terrorists.Update(0) == cs2::AgentResult::Applied && terrorists.lastPath == Model(2).path,
          "T pawn did not select the T profile");
    Fixture counterTerrorists;
    counterTerrorists.memory.Put(Fixture::Pawn + 0x3E7, std::uint8_t{3});
    Check(counterTerrorists.Update(0) == cs2::AgentResult::Applied && counterTerrorists.lastPath == Model(3).path,
          "CT pawn did not select the CT profile");
    Fixture wrongTeam;
    Check(wrongTeam.Update(0, Profile(3), Disabled) == cs2::AgentResult::Failed && !wrongTeam.calls,
          "A wrong-team agent was applied");
    Fixture invalid;
    Check(invalid.Update(0, Profile(2), Profile(3), 0) == cs2::AgentResult::Waiting && !invalid.memory.reads,
          "Null pawn was dereferenced");
    Check(invalid.Update(0, Profile(2), Profile(3), Fixture::Pawn, 0xFFFFFFFEu) == cs2::AgentResult::Waiting &&
          !invalid.memory.reads, "Sentinel handle was accepted");
    invalid.memory.Put(Fixture::Pawn + 0x34C, std::int32_t{0});
    Check(invalid.Update(0) == cs2::AgentResult::Waiting && !invalid.calls, "Dead pawn received a model");
    invalid.memory.Put(Fixture::Pawn + 0x34C, std::int32_t{100});
    invalid.memory.Put(Fixture::Pawn + 0x3E7, std::uint8_t{1});
    Check(invalid.Update(0) == cs2::AgentResult::Waiting && !invalid.calls, "Spectator pawn received a model");
    invalid.memory.Put(Fixture::Pawn + 0x3E7, std::uint8_t{2});
    invalid.memory.Put(Fixture::Pawn + 0x14EC, std::numeric_limits<float>::quiet_NaN());
    Check(invalid.Update(0) == cs2::AgentResult::Waiting && !invalid.calls, "Invalid spawn key was accepted");
}

void TestUnchangedAndProfileChange() {
    Fixture fixture;
    Check(fixture.Update(100) == cs2::AgentResult::Applied && fixture.changer.HasOverride(), "Initial application failed");
    const auto pathReads = fixture.memory.modelReads;
    Check(fixture.Update(200) == cs2::AgentResult::Unchanged && fixture.calls == 1 &&
          fixture.memory.modelReads == pathReads, "Cached agent repeated model reads or a native apply");
    Check(fixture.Update(1100) == cs2::AgentResult::Unchanged && fixture.calls == 1,
          "Matching model was reapplied during detailed validation");
    Check(fixture.Update(1200, Profile(2, 1)) == cs2::AgentResult::Applied && fixture.calls == 2 &&
          fixture.lastPath == Model(2, 1).path, "Profile change was delayed or ignored");
    Check(fixture.Update(1250, Disabled) == cs2::AgentResult::Restored && fixture.calls == 3 &&
          fixture.Current() == Fixture::Base && !fixture.changer.HasOverride(), "Disable did not restore the original model");
    Check(fixture.Update(1300, Disabled) == cs2::AgentResult::Disabled && fixture.calls == 3,
          "Disabled profile repeated the native restoration");
    Fixture alreadySelected;
    alreadySelected.Current(Model(2).path);
    Check(alreadySelected.Update(0) == cs2::AgentResult::Unchanged && !alreadySelected.calls,
          "Already selected native model was needlessly applied");
    Check(alreadySelected.Update(1, Disabled) == cs2::AgentResult::Disabled && !alreadySelected.calls,
          "Changer restored a model it did not override");
}

void TestRespawnSerialAndPawnKeys() {
    Fixture fixture;
    Check(fixture.Update(0) == cs2::AgentResult::Applied, "Initial spawn application failed");
    fixture.memory.Put(Fixture::Pawn + 0x14EC, 2.0f);
    fixture.Current("characters/models/respawn_base.vmdl");
    Check(fixture.Update(100) == cs2::AgentResult::Applied && fixture.calls == 2,
          "Respawn did not invalidate the applied-model cache");
    Check(fixture.Update(200, Disabled) == cs2::AgentResult::Restored &&
          fixture.Current() == "characters/models/respawn_base.vmdl", "Respawn restored another lifetime's original model");
    fixture.Current("characters/models/recycled_base.vmdl");
    Check(fixture.Update(300, Profile(2), Profile(3), Fixture::Pawn, 0x20001) == cs2::AgentResult::Applied,
          "Recycled entity serial was treated as the same model instance");
    Check(fixture.Update(400, Disabled, Profile(3), Fixture::Pawn, 0x20001) == cs2::AgentResult::Restored &&
          fixture.Current() == "characters/models/recycled_base.vmdl", "Serial change reused stale original-model state");
    Check(fixture.Update(500, Profile(2), Profile(3), Fixture::OtherPawn, 0x20001) == cs2::AgentResult::Applied &&
          fixture.lastPawn == Fixture::OtherPawn, "Pawn-address change did not invalidate the cache");
    Check(fixture.Update(600, Disabled, Profile(3), Fixture::OtherPawn, 0x20001) == cs2::AgentResult::Restored &&
          fixture.Current(Fixture::OtherPawn) == "characters/models/other_t.vmdl", "Other pawn inherited stale restoration state");

    Fixture stillOverridden;
    Check(stillOverridden.Update(0) == cs2::AgentResult::Applied, "Retained respawn fixture failed");
    stillOverridden.memory.Put(Fixture::Pawn + 0x14EC, 2.0f);
    Check(stillOverridden.Update(100) == cs2::AgentResult::Unchanged && stillOverridden.calls == 1 &&
          stillOverridden.changer.HasOverride(), "Respawn lost ownership of the still-applied model");
    Check(stillOverridden.Update(200, Disabled) == cs2::AgentResult::Restored &&
          stillOverridden.Current() == Fixture::Base, "Respawn captured the override as the original model");
}

void TestTeamTransition() {
    Fixture fixture;
    Check(fixture.Update(0) == cs2::AgentResult::Applied, "Initial T model failed");
    fixture.memory.Put(Fixture::Pawn + 0x3E7, std::uint8_t{3});
    fixture.Current("characters/models/base_ct.vmdl");
    Check(fixture.Update(100) == cs2::AgentResult::Applied && fixture.lastPath == Model(3).path,
          "Team change did not select the CT profile");
    Check(fixture.Update(200, Disabled) == cs2::AgentResult::Unchanged && fixture.calls == 2,
          "Disabling T also disabled the CT model");
    Check(fixture.Update(300, Disabled, Disabled) == cs2::AgentResult::Restored &&
          fixture.Current() == "characters/models/base_ct.vmdl", "CT disable restored a T model");
}

void TestNativeFailureBackoff() {
    Fixture fixture;
    fixture.failNative = true;
    Check(fixture.Update(0) == cs2::AgentResult::Pending && fixture.calls == 1, "Failed native application was reported successful");
    Check(fixture.Update(500) == cs2::AgentResult::Pending && fixture.calls == 1,
          "Failed native application was labeled unchanged or retried during backoff");
    fixture.failNative = false;
    Check(fixture.Update(999) == cs2::AgentResult::Pending && fixture.calls == 1, "Backoff ended early");
    Check(fixture.Update(1000) == cs2::AgentResult::Applied && fixture.calls == 2, "Native failure did not retry at the deadline");
    fixture.failNative = true;
    Check(fixture.Update(1100, Profile(2, 1)) == cs2::AgentResult::Pending && fixture.calls == 3,
          "Failed profile switch was reported successful");
    Check(fixture.Update(1200, Profile(2, 1)) == cs2::AgentResult::Pending && fixture.calls == 3,
          "Old applied model hid a pending profile switch");
    fixture.failNative = false;
    Check(fixture.Update(1300, Disabled) == cs2::AgentResult::Restored && fixture.Current() == Fixture::Base,
          "Disable after a failed switch did not restore the first original model");

    Fixture restoration;
    Check(restoration.Update(0) == cs2::AgentResult::Applied, "Restoration fixture failed");
    restoration.failNative = true;
    Check(restoration.Update(50, Disabled) == cs2::AgentResult::Pending && restoration.calls == 2,
          "Failed restoration was reported successful");
    Check(restoration.Update(500, Disabled) == cs2::AgentResult::Pending && restoration.calls == 2,
          "Failed restoration was labeled unchanged or retried during backoff");
    restoration.failNative = false;
    Check(restoration.Update(1050, Disabled) == cs2::AgentResult::Restored && restoration.calls == 3,
          "Restoration did not retry at the deadline");
}

void TestModelReadWaitingBackoff() {
    Fixture fixture;
    fixture.memory.Put(Fixture::Node + 0x140 + 0xA8, Address{0});
    Check(fixture.Update(0) == cs2::AgentResult::Waiting && !fixture.calls,
          "Missing engine model path was applied");
    fixture.memory.Put(Fixture::Node + 0x140 + 0xA8, Fixture::Name);
    Check(fixture.Update(500) == cs2::AgentResult::Waiting && !fixture.calls,
          "A waiting model was incorrectly labeled unchanged during backoff");
    Check(fixture.Update(1000) == cs2::AgentResult::Applied && fixture.calls == 1,
          "Model-path availability did not retry after backoff");
}

void TestOriginalModelFollowsNewOverrideLifetime() {
    Fixture fixture;
    Check(fixture.Update(0) == cs2::AgentResult::Applied &&
          fixture.Update(100, Disabled) == cs2::AgentResult::Restored, "Initial restore lifetime failed");
    fixture.Current("characters/models/changed_while_disabled.vmdl");
    Check(fixture.Update(200) == cs2::AgentResult::Applied, "Re-enabled profile did not apply");
    Check(fixture.Update(300, Disabled) == cs2::AgentResult::Restored &&
          fixture.Current() == "characters/models/changed_while_disabled.vmdl",
          "Re-enabled profile restored a previous override lifetime's original model");

    Fixture pending;
    pending.failNative = true;
    Check(pending.Update(0) == cs2::AgentResult::Pending, "Pending original fixture did not defer");
    pending.Current("characters/models/changed_before_first_success.vmdl");
    pending.failNative = false;
    Check(pending.Update(1000) == cs2::AgentResult::Applied, "Pending original fixture did not apply");
    Check(pending.Update(1100, Disabled) == cs2::AgentResult::Restored &&
          pending.Current() == "characters/models/changed_before_first_success.vmdl",
          "First successful application restored the failed attempt's stale model");
}
}

int main() {
    try {
        TestTeamFilteringAndInvalidState(); TestUnchangedAndProfileChange();
        TestRespawnSerialAndPawnKeys(); TestTeamTransition(); TestNativeFailureBackoff(); TestModelReadWaitingBackoff();
        TestOriginalModelFollowsNewOverrideLifetime();
        std::cout << "Agent team filtering, cached dispatch, profile changes, restoration, lifetime keys and backoff passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
