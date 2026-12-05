#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "CS2Bindings.hpp"
#include "Build14201.hpp"
#include "AppearanceBudget.hpp"
#include "AppearanceAttributes.hpp"
#include "StickerMaterialKey.hpp"
#include "WeaponPlacement.hpp"
#include "KeychainCatalog.hpp"
#include "SkinCatalog.hpp"
#include "../CS2EngineAccess.hpp"
#include "../Offsets.hpp"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace instrumentation;
namespace {
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }

class SparseMemory final : public IMemory {
public:
    std::map<Address, std::vector<unsigned char>> regions;
    unsigned writes = 0;
    void Add(Address address, std::size_t size) { regions.emplace(address, std::vector<unsigned char>(size)); }
    const unsigned char* Find(Address address, std::size_t size) const noexcept {
        auto found = regions.upper_bound(address);
        if (found == regions.begin()) return nullptr;
        --found;
        const auto offset = address - found->first;
        return size && offset <= found->second.size() && size <= found->second.size() - offset
            ? found->second.data() + offset : nullptr;
    }
    bool Readable(Address address, std::size_t size) const noexcept override { return Find(address, size) != nullptr; }
    bool Writable(Address address, std::size_t size) const noexcept override { return Readable(address, size); }
    bool Read(Address address, void* out, std::size_t size) const noexcept override {
        const auto* bytes = Find(address, size);
        if (!bytes || !out) return false;
        std::memcpy(out, bytes, size);
        return true;
    }
    bool Write(Address address, const void* in, std::size_t size) noexcept override {
        auto* bytes = const_cast<unsigned char*>(Find(address, size));
        if (!bytes || !in) return false;
        ++writes;
        std::memcpy(bytes, in, size);
        return true;
    }
    template<class T> void Put(Address address, const T& value) {
        Check(Write(address, &value, sizeof(value)), "Fixture write out of range");
    }
    template<class T> T Get(Address address) const {
        T value{};
        Check(Read(address, &value, sizeof(value)), "Fixture read out of range");
        return value;
    }
};

struct Fixture {
    static constexpr Address Client = 0x180000000, Engine = 0x200000000;
    static constexpr Address Pawn = 0x400000000, Services = 0x400010000, Weapon = 0x400020000;
    static constexpr Address System = 0x400030000, Chunk = 0x400040000, Handles = 0x400050000;
    static constexpr Address Network = 0x400060000, Controller = 0x400070000;
    static constexpr WeaponHandle PawnHandle = 0x00050001, WeaponHandleValue = 0x00080002, ControllerHandle = 0x00060009;
    SparseMemory memory;
    cs2::CS2Bindings binding;
    ItemLayout layout = binding.Layout();
    CS2EngineAccess access{memory, binding, layout.localPlayerPointerSlot, layout.pawnSize};
    ItemPropertyManager manager{layout, memory, access};
    ScanReport report;
    unsigned callbacks = 0;

    void Image(Address base, DWORD stamp, DWORD size) {
        IMAGE_DOS_HEADER dos{}; dos.e_magic = IMAGE_DOS_SIGNATURE; dos.e_lfanew = 0x100;
        IMAGE_NT_HEADERS64 nt{}; nt.Signature = IMAGE_NT_SIGNATURE;
        nt.FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64; nt.FileHeader.TimeDateStamp = stamp;
        nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC; nt.OptionalHeader.SizeOfImage = size;
        memory.Add(base, sizeof(dos)); memory.Add(base + 0x100, sizeof(nt));
        memory.Put(base, dos); memory.Put(base + 0x100, nt);
    }
    void Rtti(std::uint32_t rva, const char* name, Address instance) {
        memory.Add(Client + rva, 0x200);
        const std::array<std::uint32_t, 6> col{1, 0, 0, rva + 0x180, rva + 0x120, rva + 0x100};
        const std::array<std::uint32_t, 4> chd{0, 0, 1, rva + 0x140};
        memory.Put(Client + rva, Client + rva + 0x100);
        memory.Put(Client + rva + 0x100, col);
        memory.Put(Client + rva + 0x120, chd);
        memory.Put(Client + rva + 0x140, rva + 0x160);
        memory.Put(Client + rva + 0x160, rva + 0x180);
        Check(memory.Write(Client + rva + 0x190, name, std::strlen(name) + 1), "RTTI fixture failed");
        memory.Put(instance, Client + rva + 8);
    }
    void Identity(unsigned index, Address instance, WeaponHandle handle) {
        const auto identity = Chunk + index * cs2::build14201::IdentityStride;
        memory.Put(identity, instance);
        memory.Put(identity + cs2::build14201::IdentityHandle, handle);
        memory.Put(instance + cs2::build14201::InstanceIdentity, identity);
    }
    Fixture(bool allowRemote = false) : binding(memory, Client, Engine, allowRemote) {
        binding.SetAppearanceCallback([](Address, bool, const ItemProfile&, void*) noexcept { return true; }, nullptr);
        using namespace cs2::build14201;
        Image(Client, ClientTimestamp, ClientImageSize);
        Image(Engine, EngineTimestamp, EngineImageSize);
        memory.Add(Client + ClientVtable + FrameStageSlot * sizeof(Address), sizeof(Address));
        memory.Put(Client + ClientVtable + FrameStageSlot * sizeof(Address), Client + FrameStageNotify);
        memory.Add(Client + FrameStageNotify, FramePrologue.size());
        memory.Put(Client + FrameStageNotify, FramePrologue);
        memory.Add(Client + InitializeAttributes, AttributePrologue.size());
        memory.Put(Client + InitializeAttributes, AttributePrologue);
        memory.Add(Client + SetAttributeByName, SetAttributePrologue.size());
        memory.Put(Client + SetAttributeByName, SetAttributePrologue);
        memory.Add(Client + RefreshWeapon, RefreshWeaponPrologue.size());
        memory.Put(Client + RefreshWeapon, RefreshWeaponPrologue);
        memory.Add(Client + InvalidateMaterials, InvalidateMaterialsPrologue.size()); memory.Put(Client + InvalidateMaterials, InvalidateMaterialsPrologue);
        memory.Add(Client + SetModel, SetModelPrologue.size()); memory.Put(Client + SetModel, SetModelPrologue);
        memory.Add(Client + SetBodygroupByName, SetBodygroupPrologue.size()); memory.Put(Client + SetBodygroupByName, SetBodygroupPrologue);
        memory.Add(Client + FindHudElement, FindHudElementPrologue.size()); memory.Put(Client + FindHudElement, FindHudElementPrologue);
        memory.Add(Client + ClearHudWeapon, ClearHudWeaponPrologue.size()); memory.Put(Client + ClearHudWeapon, ClearHudWeaponPrologue);
        memory.Add(Client + UpdateStatTrakModule, StatTrakModulePrologue.size()); memory.Put(Client + UpdateStatTrakModule, StatTrakModulePrologue);
        memory.Add(Client + ModelKeyLookup, ModelKeyLookupPrologue.size()); memory.Put(Client + ModelKeyLookup, ModelKeyLookupPrologue);
        memory.Add(Client + KillEaterLookup, KillEaterLookupPrologue.size()); memory.Put(Client + KillEaterLookup, KillEaterLookupPrologue);
        memory.Add(Client + BuildStickers, BuildStickersPrologue.size()); memory.Put(Client + BuildStickers, BuildStickersPrologue);
        memory.Add(Client + RebuildWeapon, RebuildWeaponPrologue.size()); memory.Put(Client + RebuildWeapon, RebuildWeaponPrologue);
        memory.Add(Client + EntityFilterA, EntityFilterAPrologue.size()); memory.Put(Client + EntityFilterA, EntityFilterAPrologue);
        memory.Add(Client + StickerLegacyTest, StickerLegacyTestPrologue.size()); memory.Put(Client + StickerLegacyTest, StickerLegacyTestPrologue);
        memory.Add(Client + UpdateKeychainModule, KeychainModulePrologue.size()); memory.Put(Client + UpdateKeychainModule, KeychainModulePrologue);
        memory.Add(Client + SkyStateChanged, SkyStateChangedPrologue.size()); memory.Put(Client + SkyStateChanged, SkyStateChangedPrologue);
        memory.Add(Client + UpdateSubclass, SubclassPrologue.size()); memory.Put(Client + UpdateSubclass, SubclassPrologue);
        memory.Add(Client + RegenerateSkins, RegeneratePrologue.size());
        memory.Put(Client + RegenerateSkins, RegeneratePrologue);
        memory.Add(Client + SetMeshGroupMask, MeshPrologue.size());
        memory.Put(Client + SetMeshGroupMask, MeshPrologue);
        memory.Add(Engine + BuildNumber, sizeof(std::uint32_t));
        memory.Put(Engine + BuildNumber, Revision);
        memory.Add(Engine + LoopbackBranch, LoopbackBranchBytes.size()); memory.Put(Engine + LoopbackBranch, LoopbackBranchBytes);
        memory.Add(Engine + NetworkClient, sizeof(Address)); memory.Put(Engine + NetworkClient, Network);
        memory.Add(Network, 0x300);
        memory.Put(Network, Engine + NetworkClientVtable);
        memory.Put(Network + SignOnState, std::int32_t{6});
        memory.Put(Network + EngineLoopback, std::uint8_t{1});
        memory.Add(layout.localPlayerPointerSlot, sizeof(Address));
        memory.Put(layout.localPlayerPointerSlot, Pawn);
        memory.Add(Client + Offsets::Globals::client_dll::dwEntityList, sizeof(Address));
        memory.Put(Client + Offsets::Globals::client_dll::dwEntityList, System);
        memory.Add(Pawn, 0x1600); memory.Add(Services, layout.weaponServicesSize); // pawn covers m_hController
        memory.Add(Controller, 0x1000);
        memory.Add(Weapon, layout.weaponSize); memory.Add(System, 0x210);
        memory.Add(Chunk, 512 * IdentityStride); memory.Add(Handles, sizeof(WeaponHandle) * 2);
        memory.Put(System + IdentityChunks, Chunk);
        Identity(1, Pawn, PawnHandle); Identity(2, Weapon, WeaponHandleValue);
        Rtti(0x10000, ".?AVC_CSPlayerPawn@@", Pawn);
        Rtti(0x11000, ".?AVC_CSWeaponBase@@", Weapon);
        // The local controller owns the pawn and points back at it.
        Identity(9, Controller, ControllerHandle);
        Rtti(0x1A000, ".?AVCCSPlayerController@@", Controller);
        memory.Put(Pawn + PawnController, ControllerHandle);
        memory.Put(Controller + ControllerIsLocal, std::uint8_t{1});
        memory.Put(Controller + ControllerPlayerPawn, PawnHandle);
        memory.Put(Pawn + layout.m_pWeaponServices, Services);
        memory.Put(Services + layout.m_hMyWeapons + layout.vectorCount, std::int32_t{2});
        memory.Put(Services + layout.m_hMyWeapons + layout.vectorData, Handles);
        memory.Put(Handles, WeaponHandleValue); memory.Put(Handles + 4, WeaponHandle{0x00070002});
        memory.Put(Weapon + OwnerHandle, PawnHandle);
        memory.Put(Weapon + layout.m_AttributeManager + layout.m_Item + layout.m_iItemDefinitionIndex,
                   std::uint16_t{7});
        Check(manager.ReplaceProfiles({{7, {true, 801, 0.02f, 99, -1}}}), "Profiles rejected");
        memory.writes = 0;
    }
    static void Update(void* context) noexcept {
        auto& self = *static_cast<Fixture*>(context);
        ++self.callbacks;
        self.report = self.manager.Update();
    }
    void Run(int stage = cs2::build14201::NetworkUpdateEnd) {
        binding.AfterFrameStage(stage, Update, this);
    }
};

void TestSupportedBuildAndPhase() {
    Fixture f;
    Check(f.layout.Valid() && f.binding.ValidateImages(), "Supported layout/images rejected");
    Check(f.manager.Update().status == ScanStatus::EngineUnavailable && f.memory.writes == 0,
          "Update outside frame phase performed writes");
    f.Run(4);
    Check(f.callbacks == 0, "Old frame-stage number was accepted");
    f.Run();
    Check(f.callbacks == 1 && f.report.status == ScanStatus::Completed && f.report.updated == 1 &&
          f.report.invalidEntities == 1, "Full handle lookup did not reject stale serial");
    Check(f.memory.Get<std::int32_t>(Fixture::Weapon + f.layout.m_nFallbackPaintKit) == 801,
          "Selected profile not applied");
    Check(f.memory.Get<std::uint32_t>(Fixture::Weapon + f.layout.m_AttributeManager +
          f.layout.m_Item + f.layout.m_iItemIDHigh) == 0xFFFFFFFFu, "Fallback item mode not applied");
    Check(!f.binding.TryBeginUpdate() && f.binding.CurrentSchemaRevision() == 0,
          "Phase authorization leaked");
    std::thread wrongThread([&] { f.Run(); });
    wrongThread.join();
    Check(f.callbacks == 1, "A different thread was allowed into the engine phase");
}

void TestSpectatedPawnRejected() {
    // After death dwLocalPlayerPawn can be the spectated player: never skin their weapons.
    for (int fault = 0; fault < 3; ++fault) {
        Fixture f;
        switch (fault) {
        case 0: f.memory.Put(Fixture::Controller + cs2::build14201::ControllerIsLocal, std::uint8_t{0}); break;
        case 1: f.memory.Put(Fixture::Controller + cs2::build14201::ControllerPlayerPawn, WeaponHandle{0x00090001}); break;
        case 2: f.memory.Put(Fixture::Pawn + cs2::build14201::PawnController, WeaponHandle{0x00070009}); break;
        }
        f.memory.writes = 0;
        f.Run();
        Check(f.report.status == ScanStatus::EngineUnavailable && f.memory.writes == 0,
              "A pawn not owned by the local controller received the local profiles");
    }
}

void TestKillCounters() {
    // StatTrak que conta: abates da partida/round e a arma na mao, so sob a guarda.
    Fixture f;
    constexpr Address Tracking = 0x400080000;
    f.memory.Add(Tracking, 0x200);
    f.memory.Put(Fixture::Controller + cs2::build14201::ControllerActionTracking, Tracking);
    f.memory.Put(Tracking + cs2::build14201::TrackingMatchKills, std::int32_t{7});
    f.memory.Put(Tracking + cs2::build14201::TrackingRoundKills, std::int32_t{2});
    f.memory.Put(Fixture::Services + cs2::build14201::WeaponServicesActiveWeapon, Fixture::WeaponHandleValue);
    std::int32_t match = -1, round = -1;
    std::uint16_t key = 0;
    Check(!f.binding.KillCounters(match, round, key), "Kill counters read outside the engine phase");
    struct Result { cs2::CS2Bindings* binding; bool ok = false; std::int32_t match = 0, round = 0; std::uint16_t key = 0; } result{&f.binding};
    f.binding.AfterFrameStage(cs2::build14201::NetworkUpdateEnd, [](void* context) noexcept {
        auto& r = *static_cast<Result*>(context);
        if (!r.binding->TryBeginUpdate()) return;
        r.ok = r.binding->KillCounters(r.match, r.round, r.key);
        r.binding->EndUpdate();
    }, &result);
    Check(result.ok && result.match == 7 && result.round == 2 && result.key == 7, "Kill counters or active weapon not read");
    // No time T a mesma arma usa o preset T (definicao + TeamKeyT).
    f.memory.Put(Fixture::Pawn + cs2::build14201::PawnTeam, std::uint8_t{2});
    f.binding.AfterFrameStage(cs2::build14201::NetworkUpdateEnd, [](void* context) noexcept {
        auto& r = *static_cast<Result*>(context);
        if (!r.binding->TryBeginUpdate()) return;
        r.ok = r.binding->KillCounters(r.match, r.round, r.key);
        r.binding->EndUpdate();
    }, &result);
    Check(result.ok && result.key == (7 | cs2::build14201::TeamKeyT), "T player did not use the T preset key");
}

void TestWeaponOwnership() {
    // Armas que saem da mao (largadas/pegas por outro) sao restauradas ao padrao.
    struct Result { cs2::CS2Bindings* binding; int state = -1; Address weapon = 0; WeaponHandle handle = 0; } result{nullptr};
    const auto probe = [&](Fixture& f, WeaponHandle handle) {
        result = {&f.binding, -1, 0, handle};
        f.binding.AfterFrameStage(cs2::build14201::NetworkUpdateEnd, [](void* context) noexcept {
            auto& r = *static_cast<Result*>(context);
            r.state = r.binding->WeaponOwnership(r.handle, r.weapon);
        }, &result);
        return result.state;
    };
    Fixture f;
    Check(f.binding.WeaponOwnership(Fixture::WeaponHandleValue, result.weapon) == 0, "Ownership read outside the engine phase");
    Check(probe(f, Fixture::WeaponHandleValue) == 1 && result.weapon == Fixture::Weapon, "Weapon in hand not recognised");
    f.memory.Put(Fixture::Weapon + cs2::build14201::OwnerHandle, WeaponHandle{0xFFFFFFFFu});
    Check(probe(f, Fixture::WeaponHandleValue) == 2, "Dropped weapon still counted as ours");
    f.memory.Put(Fixture::Weapon + cs2::build14201::OwnerHandle, Fixture::PawnHandle);
    f.memory.Put(Fixture::Controller + cs2::build14201::ControllerIsLocal, std::uint8_t{0});
    Check(probe(f, Fixture::WeaponHandleValue) == 2, "Weapon of a spectated pawn counted as ours");
    Check(probe(f, WeaponHandle{0x00070002}) == 0, "Stale handle not reported as gone");
}

void TestRejectedEntities() {
    for (int fault = 0; fault < 8; ++fault) {
        Fixture f;
        const auto identity = Fixture::Chunk + 2 * cs2::build14201::IdentityStride;
        switch (fault) {
        case 0: f.memory.Put(Fixture::Weapon + cs2::build14201::OwnerHandle, WeaponHandle{0x00040001}); break;
        case 1: f.memory.Put(identity + cs2::build14201::IdentityHandle, WeaponHandle{0x00090002}); break;
        case 2: f.memory.Put(identity + cs2::build14201::IdentityFlags, std::uint32_t{0x10}); break;
        case 3: f.memory.Put(Fixture::Weapon + cs2::build14201::InstanceIdentity, Address{1}); break;
        case 4: f.memory.Put(Fixture::Weapon, Fixture::Client + 0x10000 + 8); break;
        case 5: f.memory.Put(Fixture::System + cs2::build14201::IdentityChunks, Address{1}); break;
        case 6: f.memory.Put(Fixture::Weapon, std::numeric_limits<Address>::max()); break;
        case 7: f.memory.Put(Fixture::Client + 0x11000 + 0x120 + 8, std::uint32_t{0xFFFFFFFF}); break;
        }
        f.memory.writes = 0;
        f.Run();
        Check(f.report.updated == 0 && f.memory.writes == 0, "Invalid entity caused a write");
    }
}

void TestRejectedBuildsAndPointers() {
    Fixture f;
    f.memory.Put(Fixture::Engine + cs2::build14201::BuildNumber, std::uint32_t{cs2::build14201::Revision + 1});
    f.memory.writes = 0;
    f.Run();
    Check(f.report.status == ScanStatus::EngineUnavailable && f.memory.writes == 0,
          "Different running build was accepted");
    f.memory.Put(Fixture::Engine + cs2::build14201::BuildNumber, cs2::build14201::Revision);
    f.memory.Put(f.layout.localPlayerPointerSlot, Address{1});
    f.memory.writes = 0;
    f.Run();
    Check(f.report.status == ScanStatus::EngineUnavailable && f.memory.writes == 0,
          "Invalid local pawn was accepted");
    f.memory.Put(Fixture::Client + cs2::build14201::FrameStageNotify, std::uint8_t{0xE9});
    Check(!f.binding.ValidateImages(), "Changed method fingerprint accepted");
    f.memory.Put(Fixture::Client + cs2::build14201::FrameStageNotify, cs2::build14201::FramePrologue);
    f.memory.Put(Fixture::Client + cs2::build14201::InvalidateMaterials, std::uint8_t{0xC3});
    Check(!f.binding.ValidateImages(), "Changed material invalidator fingerprint accepted");
    f.memory.Put(Fixture::Client + cs2::build14201::InvalidateMaterials, cs2::build14201::InvalidateMaterialsPrologue);
    f.memory.Put(Fixture::Client + cs2::build14201::SetBodygroupByName, std::uint8_t{0xC3});
    Check(!f.binding.ValidateImages(), "Changed body group setter fingerprint accepted");
    f.memory.Put(Fixture::Client + cs2::build14201::SetBodygroupByName, cs2::build14201::SetBodygroupPrologue);
    for (const auto& [offset, prologue] : {std::pair{cs2::build14201::FindHudElement, cs2::build14201::FindHudElementPrologue},
                                           std::pair{cs2::build14201::ClearHudWeapon, cs2::build14201::ClearHudWeaponPrologue},
                                           std::pair{cs2::build14201::UpdateStatTrakModule, cs2::build14201::StatTrakModulePrologue},
                                           std::pair{cs2::build14201::UpdateKeychainModule, cs2::build14201::KeychainModulePrologue}}) {
        f.memory.Put(Fixture::Client + offset, std::uint8_t{0xC3});
        Check(!f.binding.ValidateImages(), "Changed HUD helper fingerprint accepted");
        f.memory.Put(Fixture::Client + offset, prologue);
    }
    f.memory.Put(Fixture::Client + 0x100 + offsetof(IMAGE_NT_HEADERS64, FileHeader) +
                 offsetof(IMAGE_FILE_HEADER, TimeDateStamp), std::uint32_t{0});
    Check(!f.binding.ValidateImages(), "Changed image timestamp accepted");
}

void TestAppearanceRetryAndItemRollback() {
    Fixture f;
    f.binding.SetAppearanceCallback([](Address, bool, const ItemProfile&, void*) noexcept { return false; }, nullptr);
    f.Run();
    Check(f.report.status == ScanStatus::AppearanceRefreshFailed && f.report.updated == 1,
          "Appearance failure was incorrectly reported as success");
    f.Run();
    Check(f.report.status == ScanStatus::AppearanceRefreshFailed && f.report.unchanged == 1,
          "Pending appearance update was not retried");
    f.binding.SetAppearanceCallback([](Address, bool, const ItemProfile&, void*) noexcept { return true; }, nullptr);
    f.Run();
    Check(f.report.status == ScanStatus::Completed && f.report.unchanged == 1,
          "Appearance retry did not recover");
    auto invalid = f.layout;
    invalid.m_iItemIDHigh = invalid.m_iItemDefinitionIndex;
    Check(!invalid.Valid(), "Item ID overlapping definition was accepted");
    invalid.m_iItemIDHigh = invalid.itemViewSize;
    Check(!invalid.Valid(), "Out-of-range item ID accepted");
}

void TestLocalSessionGuard() {
    using namespace cs2::build14201;
    for (unsigned fault = 0; fault < 6; ++fault) {
        Fixture f;
        switch (fault) {
        case 0: f.memory.Put(Fixture::Engine + NetworkClient, Address{0}); break;
        case 1: f.memory.Put(Fixture::Engine + NetworkClient, Address{1}); break;
        case 2: f.memory.Put(Fixture::Network, Fixture::Engine + NetworkClientVtable + 8); break;
        case 3: f.memory.Put(Fixture::Network + SignOnState, std::int32_t{5}); break;
        case 4: f.memory.Put(Fixture::Network + EngineLoopback, std::uint8_t{0}); break;
        case 5: f.memory.Put(Fixture::Network + EngineLoopback, std::uint8_t{2}); break;
        }
        f.memory.writes = 0;
        f.Run();
        Check(!f.binding.IsLocalSession() && f.report.updated == 0 && f.memory.writes == 0,
              "Disconnected, remote or unverified network session caused cosmetic writes");
    }
    Fixture f;
    Check(f.binding.IsLocalSession(), "Connected loopback session rejected");
    f.Run();
    Check(f.report.updated == 1, "Local session could not apply paint");
    f.memory.Put(Fixture::Network + EngineLoopback, std::uint8_t{0});
    Check(f.manager.ReplaceProfiles({{7, {true, 302, 0.02f, 99, -1}}}), "Edited profile rejected");
    f.memory.writes = 0;
    f.Run();
    Check(f.report.updated == 0 && f.memory.writes == 0, "Local-to-remote transition still updated skins");
    f.memory.Put(Fixture::Engine + LoopbackBranch, std::uint8_t{0x90});
    Check(!f.binding.ValidateImages(), "Unknown loopback layout accepted");
}

void TestRemoteSessionOptIn() {
    using namespace cs2::build14201;
    Fixture remote(true);
    remote.memory.Put(Fixture::Network + EngineLoopback, std::uint8_t{0});
    Check(remote.binding.AllowsRemoteSessions() && !remote.binding.IsLocalSession() &&
          remote.binding.IsSessionAllowed(), "Remote session opt-in was not honored");
    remote.Run();
    Check(remote.report.updated == 1, "Connected remote session could not apply paint");
    // Permission to use a remote server never authorizes unknown/disconnected
    // objects or calling the update outside the engine's network phase.
    Check(!remote.binding.TryBeginUpdate(), "Remote mode bypassed phase authorization");
    for (unsigned fault = 0; fault < 5; ++fault) {
        Fixture f(true);
        f.memory.Put(Fixture::Network + EngineLoopback, std::uint8_t{0});
        switch (fault) {
        case 0: f.memory.Put(Fixture::Engine + NetworkClient, Address{0}); break;
        case 1: f.memory.Put(Fixture::Network, Fixture::Engine + NetworkClientVtable + 8); break;
        case 2: f.memory.Put(Fixture::Network + SignOnState, std::int32_t{5}); break;
        case 3: f.memory.Put(Fixture::Network + EngineLoopback, std::uint8_t{2}); break;
        case 4: f.memory.Put(Fixture::Engine + BuildNumber, std::uint32_t{cs2::build14201::Revision + 1}); break;
        }
        f.memory.writes = 0;
        f.Run();
        Check(f.report.updated == 0 && f.memory.writes == 0, "Remote opt-in bypassed network/build validation");
    }
}

void TestDemoSubject() {
    using namespace cs2::build14201;
    constexpr std::uint64_t Me = 76561197960265729ull;
    constexpr Address Observer = 0x400080000;
    // 0 = demo of me, 1 = demo mode off, 2 = demo without me, 3 = live game (local controller has a SteamID)
    for (unsigned scenario = 0; scenario < 4; ++scenario) {
        Fixture f(true);
        f.memory.Put(Fixture::Network + EngineLoopback, std::uint8_t{0});
        f.memory.Add(Observer, 0x1000);
        f.Identity(3, Observer, WeaponHandle{0x000A0003});
        f.Rtti(0x1B000, ".?AVCCSPlayerController@@", Observer);
        f.memory.Put(Observer + ControllerIsLocal, std::uint8_t{1});
        f.memory.Put(Observer + ControllerSteamId, scenario == 3 ? Me + 7 : std::uint64_t{0});
        f.memory.Put(Fixture::Controller + ControllerIsLocal, std::uint8_t{0});
        f.memory.Put(Fixture::Controller + ControllerSteamId, Me);
        f.memory.Put(f.layout.localPlayerPointerSlot, Address{0});
        if (scenario != 1) f.binding.SetDemoSubject(scenario == 2 ? Me + 1 : Me);
        f.memory.writes = 0;
        f.Run();
        Check(f.binding.ProfileKey(42) != 0, "Knife skipped although the demo knife is on");
        f.binding.SetDemoKnife(false);
        Check((f.binding.ProfileKey(42) == 0) == (scenario == 0), "Knife switch must act in demos only");
        if (scenario == 0)
            Check(f.report.updated == 1, "Demo subject did not receive the profile");
        else
            Check(f.report.updated == 0 && f.memory.writes == 0, "Demo mode applied outside its own demo player");
    }
}

void TestAppearanceBudget() {
    cs2::AppearanceBudget budget;
    using Decision = cs2::AppearanceBudget::Decision;
    cs2::AppearanceBudget::Key key{0x100000, 0x80001, {801, 0, 0, 0, 0xFFFFFFFFu, 2}};
    Check(budget.Request(key, false, 0) == Decision::Ready, "Initial rebuild blocked");
    budget.Complete(key, false);
    for (unsigned tick = 1; tick < 2000; ++tick)
        Check(budget.Request(key, false, tick) == Decision::Deferred, "Failed rebuild became a hot loop");
    Check(budget.Request(key, false, 2000) == Decision::Ready, "Failure never became retryable");
    budget.Complete(key, true);
    Check(budget.Request(key, true, 2001) == Decision::Synchronized, "Unchanged item rebuilt");
    Check(budget.RecentlyApplied(key, 2500) && !budget.RecentlyApplied(key, 3001),
          "Cached verification interval is wrong");
    auto recycled = key; ++recycled.handle;
    Check(budget.Request(recycled, true, 3000) == Decision::Ready, "Recycled handle inherited cached success");
    budget.Complete(recycled, true);
    auto edited = recycled; edited.values[0] = 302;
    Check(budget.Request(edited, true, 3001) == Decision::Deferred, "Edits bypassed global rebuild budget");
    Check(budget.Request(edited, true, 4000) == Decision::Ready, "Paint edit inherited cached success");
    budget.Complete(edited, true);
    auto firstPerson = edited; firstPerson.nodes[1] = 0x200000; firstPerson.nodeHandles[1] = 0x90003;
    Check(!budget.RecentlyApplied(firstPerson, 4001), "New HUD model inherited world material cache");
    Check(budget.Request(firstPerson, true, 5000) == Decision::Ready, "Late HUD model did not request materials");
    budget.Complete(firstPerson, true);
    auto recycledHud = firstPerson; ++recycledHud.nodeHandles[1];
    Check(budget.Request(recycledHud, true, 6000) == Decision::Ready, "Recycled HUD serial inherited old materials");
    Check(budget.Request(edited, false, 7000) == Decision::Ready, "Reset model/attributes not repaired");
}

void TestAppearanceBudgetRespawn() {
    // A respawn creates new knife/pistol/rifle entities at once. They must be
    // spread over consecutive scans, not one per second.
    cs2::AppearanceBudget budget;
    using Decision = cs2::AppearanceBudget::Decision;
    constexpr auto spacing = cs2::AppearanceBudget::GlobalSpacingMs;
    std::array<cs2::AppearanceBudget::Key, 3> loadout{};
    for (unsigned i = 0; i < loadout.size(); ++i) loadout[i] = {0x100000 + i * 0x2000, 0x80001u + i, {801 + i}};
    const std::uint64_t spawn = 10000;
    Check(budget.Request(loadout[0], false, spawn) == Decision::Ready, "First respawned weapon blocked");
    Check(budget.Request(loadout[1], false, spawn + spacing / 2) == Decision::Deferred, "Rebuilds not spread across scans");
    Check(budget.Request(loadout[1], false, spawn + spacing) == Decision::Ready, "Second weapon waited more than one scan");
    Check(budget.Request(loadout[2], false, spawn + 2 * spacing) == Decision::Ready, "Third weapon waited more than one scan");
    Check(spawn + 2 * spacing - spawn <= 300, "Respawn loadout takes longer than 300 ms");
}

void TestAppearanceNodes() {
    Fixture f;
    constexpr Address World = 0x400100000, PawnNode = World + 0x1000;
    constexpr Address HudNode = World + 0x2000, Hud = World + 0x10000;
    constexpr WeaponHandle HudHandle = 0x90003, ArmsHandle = 0x90004;
    constexpr Address Arms = World + 0x20000;
    for (auto node : {World, PawnNode, HudNode}) f.memory.Add(node, 0x350);
    f.memory.Add(Hud, f.layout.weaponSize);
    f.memory.Add(Arms, f.layout.weaponSize);
    f.memory.regions[Fixture::Pawn].resize(cs2::build14201::HudModelArms + 4);
    f.Identity(4, Arms, ArmsHandle);
    f.Rtti(0x14000, ".?AVC_CS2HudModelArms@@", Arms);
    f.memory.Put(Fixture::Pawn + cs2::build14201::HudModelArms, ArmsHandle);
    f.memory.Put(Arms + 0x330, PawnNode);
    f.memory.Put(PawnNode + 0x30, Arms);
    f.memory.Put(Fixture::Weapon + 0x330, World);
    f.memory.Put(World + 0x30, Fixture::Weapon);
    f.Rtti(0x12000, ".?AVCSkeletonInstance@@", World);
    f.memory.Put(HudNode, f.memory.Get<Address>(World));
    // Arms are intentionally detached from the pawn scene tree. The explicit
    // handle must resolve them even while the game reparents scene nodes.
    f.memory.Put(PawnNode + 0x40, HudNode);
    f.memory.Put(HudNode + 0x30, Hud);
    f.memory.Put(HudNode + 0x48, HudNode); // Malformed cycle must be bounded.
    f.memory.Put(Hud + 0x330, HudNode);
    f.Identity(3, Hud, HudHandle);
    f.Rtti(0x13000, ".?AVC_CS2HudModelWeapon@@", Hud);
    f.memory.Put(Hud + cs2::build14201::OwnerHandle, Fixture::WeaponHandleValue);
    struct Capture { cs2::CS2Bindings* binding; std::array<Address, 8> nodes{}; std::size_t count = 0; } capture{&f.binding};
    f.binding.SetAppearanceCallback([](Address weapon, bool, const ItemProfile&, void* context) noexcept {
        auto& result = *static_cast<Capture*>(context);
        result.count = result.binding->AppearanceNodes(weapon, result.nodes);
        return true;
    }, &capture);
    Check(f.binding.AppearanceNodes(Fixture::Weapon, capture.nodes) == 0, "Skeleton lookup escaped engine phase");
    f.Run();
    Check(capture.count == 2 && capture.nodes[0] == World && capture.nodes[1] == HudNode,
          "Linked first-person skeleton was not selected");
    f.memory.Put(Hud + cs2::build14201::OwnerHandle, WeaponHandle{0x70002});
    f.Run();
    Check(capture.count == 1, "HUD linked to a stale weapon serial was selected");
    f.memory.Put(Hud + cs2::build14201::OwnerHandle, Fixture::WeaponHandleValue);
    f.memory.Put(Fixture::Chunk + 3 * cs2::build14201::IdentityStride + cs2::build14201::IdentityFlags,
                 std::uint32_t{0x10});
    f.Run();
    Check(capture.count == 1, "Deleted HUD model was selected");
    f.memory.Put(Fixture::Chunk + 3 * cs2::build14201::IdentityStride + cs2::build14201::IdentityFlags,
                 std::uint32_t{0});
    f.memory.Put(Fixture::Pawn + cs2::build14201::HudModelArms, WeaponHandle{0x80004});
    f.Run();
    Check(capture.count == 1, "Stale arms handle accepted");
}

// "%.3f" text of a wear, as the composite key writes it.
std::string WearKeyText(float wear) { char text[32]{}; std::snprintf(text, sizeof(text), "%.3f", wear); return text; }

void TestStickerWearKeys() {
    cs2::StickerWearKeys keys;
    ItemProfile titan{true, 282, 0.15f, 0, -1};
    titan.stickers = {343, 0, 0, 0, 0};
    auto crown = titan; crown.stickers = {37, 0, 0, 0, 0};
    auto none = titan; none.stickers = {};
    const float first = keys.Wear(7, titan);
    Check(first == 0.15f, "First sticker set must keep the exact wear");
    const float second = keys.Wear(7, crown), third = keys.Wear(7, none);
    Check(WearKeyText(second) != WearKeyText(first) && WearKeyText(third) != WearKeyText(first) &&
          WearKeyText(third) != WearKeyText(second), "Sticker sets must get distinct %.3f wear keys");
    Check(std::fabs(second - 0.15f) < 0.0015f && std::fabs(third - 0.15f) < 0.0015f, "Wear keys must stay within one or two thousandths");
    Check(keys.Wear(7, crown) == second && keys.Wear(7, titan) == first, "A sticker set must keep its wear key");
    auto awp = titan; Check(keys.Wear(9, awp) == 0.15f, "Another weapon has its own keys");
    auto fn = titan; fn.wear = 0.0f; fn.stickers = {1, 0, 0, 0, 0};
    keys.Wear(7, fn); auto fn2 = fn; fn2.stickers = {2, 0, 0, 0, 0};
    Check(keys.Wear(7, fn2) >= 0.0f, "Wear keys must stay inside 0..1");
    auto knife = titan; knife.knifeDefinition = 507;
    Check(keys.Wear(42, knife) == knife.wear, "Knives keep their wear");
}

void TestCosmeticAttributes() {
    SparseMemory memory;
    constexpr Address Item = 0x400000000, Attributes = Item + 0x1000;
    memory.Add(Item, 0x220); memory.Add(Attributes, 4 * 0x48);
    ItemProfile desired{true, 527, 0.0f, 0, -1};
    memory.Put(Item + 0x210, std::int32_t{3});
    memory.Put(Item + 0x218, Attributes);
    for (unsigned i = 0; i < 3; ++i) {
        memory.Put(Attributes + i * 0x48 + 0x30, static_cast<std::uint16_t>(6 + i));
        memory.Put(Attributes + i * 0x48 + 0x34, i ? 0.0f : 527.0f);
    }
    Check(cs2::CosmeticAttributesMatch(memory, Item, desired), "Explicit zero seed/wear rejected");
    memory.Put(Attributes + 0x48 + 0x34, 99.0f);
    Check(!cs2::CosmeticAttributesMatch(memory, Item, desired), "Stale seed reported synchronized");
    memory.Put(Attributes + 0x48 + 0x34, 0.0f);
    memory.Put(Attributes + 0x90 + 0x34, 0.8f);
    Check(!cs2::CosmeticAttributesMatch(memory, Item, desired), "Stale wear reported synchronized");
    memory.Put(Attributes + 0x90 + 0x34, 0.0f);
    memory.Put(Item + 0x210, std::int32_t{2});
    Check(!cs2::CosmeticAttributesMatch(memory, Item, desired), "Missing attribute accepted");
    memory.Put(Item + 0x210, std::int32_t{4});
    memory.Put(Attributes + 0xD8 + 0x30, std::uint16_t{6});
    memory.Put(Attributes + 0xD8 + 0x34, 527.0f);
    Check(!cs2::CosmeticAttributesMatch(memory, Item, desired), "Duplicate cosmetic attribute accepted");
    memory.Put(Item + 0x210, std::int32_t{3});
    memory.Put(Attributes + 0x90 + 0x34, std::numeric_limits<float>::quiet_NaN());
    Check(!cs2::CosmeticAttributesMatch(memory, Item, desired), "NaN attribute accepted");
    memory.Put(Item + 0x218, std::numeric_limits<Address>::max() - 8);
    Check(!cs2::CosmeticAttributesMatch(memory, Item, desired), "Attribute vector overflow accepted");
    Fixture f;
    f.memory.Put(Fixture::Client + cs2::build14201::SetAttributeByName, std::uint8_t{0xC3});
    Check(!f.binding.ValidateImages(), "Unknown native attribute setter accepted");
}

// Marcacao por arma (WeaponMarkup.hpp, gerada dos modelos 14201) e as regras de posicao.
void TestWeaponPlacement() {
    // Toda arma de fogo do menu tem marcacao de adesivo e de chaveiro.
    for (const unsigned weapon : {1u, 2u, 3u, 4u, 7u, 8u, 9u, 10u, 11u, 13u, 14u, 16u, 17u, 19u, 23u, 24u, 25u, 26u, 27u, 28u,
                                  29u, 30u, 31u, 32u, 33u, 34u, 35u, 36u, 38u, 39u, 40u, 60u, 61u, 63u, 64u})
        for (const bool legacy : {false, true}) {
            const auto* markup = cs2::FindMarkup(weapon, legacy);
            Check(markup && (markup->stickerMask & 0x0F) == 0x0F && cs2::SupportsKeychain(markup),
                  "Weapon without sticker slots 1-4 or keychain markup");
        }
    Check(!cs2::FindMarkup(42, false) && !cs2::FindMarkup(507, false), "Knife has weapon markup");
    // AK: 4 slots marcados nos dois modelos; o 5o usa a ancora do slot 0.
    const auto* ak = cs2::FindMarkup(7, true);
    Check(ak->stickerMask == 0x0F && cs2::StickerAnchor(ak, 3) == 3 && cs2::StickerAnchor(ak, 4) == 0 &&
          !cs2::StickerSlotMarked(ak, 4), "AK slot 5 anchor wrong");
    Check(std::fabs(ak->stickerOffset[0][0] - 0.154f) < 1e-4f && std::fabs(ak->stickerOffset[0][1] + 0.438f) < 1e-4f,
          "AK legacy slot 1 offset not from the model");
    // M4A4 antigo marca 7 slots, o novo 4; MP5-SD antigo 8; CZ75 (sem antigo) 6.
    Check(cs2::FindMarkup(16, true)->stickerMask == 0x7F && cs2::FindMarkup(16, false)->stickerMask == 0x0F &&
          cs2::FindMarkup(23, true)->stickerMask == 0xFF && cs2::FindMarkup(63, true)->stickerMask == 0x3F,
          "Per-weapon sticker slot counts wrong");
    Check(cs2::StickerAnchor(cs2::FindMarkup(16, true), 4) == 4 && cs2::StickerAnchor(cs2::FindMarkup(16, false), 4) == 0,
          "Anchor ignores the model variant");
    Check(cs2::StickerAnchor(nullptr, 4) == 4, "Anchor without markup changed the slot");
    // Faixa: contem 0, fica dentro de +-MaxOffset e leva o centro ate a borda da area.
    for (std::size_t slot = 0; slot < 5; ++slot) {
        const auto range = cs2::StickerOffsetRange(ak, slot);
        const auto anchor = static_cast<std::size_t>(cs2::StickerAnchor(ak, slot));
        Check(range.minX <= 0 && range.maxX >= 0 && range.minY <= 0 && range.maxY >= 0 && range.maxX <= 1.0f && range.minX >= -1.0f,
              "Sticker range must contain the default and stay bounded");
        Check(std::fabs(ak->stickerOffset[anchor][0] + range.maxX - ak->stickerArea[2]) < 1e-4f, "Range does not reach the area edge");
    }
    const auto start = cs2::StickerStartPlacement(ak, 4);
    Check(!start.Default() && cs2::StickerStartPlacement(ak, 0).Default() &&
          std::fabs(ak->stickerOffset[0][0] + start.x - (ak->stickerArea[0] + ak->stickerArea[2]) / 2) < 0.001f,
          "Free slot does not start at the middle of the area");
    const auto edge = cs2::ClampStickerPlacement(ak, 0, {5.0f, -5.0f, 90.0f});
    Check(edge.rotation == 90.0f && edge.x == cs2::StickerOffsetRange(ak, 0).maxX && edge.y == cs2::StickerOffsetRange(ak, 0).minY,
          "Sticker clamp wrong");
    // Chaveiro: caixa com folga, sempre com a origem; clamp troca NaN por 0.
    const auto box = cs2::KeychainOffsetRange(ak);
    Check(box.min[0] < -11.0f && box.max[0] > 24.0f && box.min[1] <= 0 && box.max[2] > 4.0f, "Keychain box wrong");
    instrumentation::KeychainSettings wild{1, -4, std::numeric_limits<float>::quiet_NaN(), 100.0f, -100.0f};
    const auto clamped = cs2::ClampKeychain(ak, wild);
    Check(clamped.x == 0.0f && clamped.y == box.max[1] && clamped.z == box.min[2] && clamped.seed == 0, "Keychain clamp wrong");
    // Pontos de chaveiro: centros das superficies, em ordem de x; navegacao ponto a ponto.
    Check(ak->keychainCount > 20, "AK keychain points missing");
    for (int i = 1; i < ak->keychainCount; ++i)
        Check(cs2::KeychainPoint(ak, i)[0] >= cs2::KeychainPoint(ak, i - 1)[0], "Keychain points not ordered by x");
    Check(!cs2::KeychainPoint(ak, -1) && !cs2::KeychainPoint(ak, ak->keychainCount), "Keychain point bounds wrong");
    {
        instrumentation::KeychainSettings walk{2};
        const int start = cs2::NearestKeychainPoint(ak, walk); // padrao: o ponto mais perto da origem
        Check(start >= 0 && cs2::StepKeychain(ak, walk, cs2::KeychainStep::Forward) &&
              cs2::NearestKeychainPoint(ak, walk) == start + 1, "Forward did not move to the next point");
        Check(cs2::StepKeychain(ak, walk, cs2::KeychainStep::Back) && cs2::NearestKeychainPoint(ak, walk) == start,
              "Back did not return to the previous point");
        const float z = walk.z;
        if (cs2::StepKeychain(ak, walk, cs2::KeychainStep::Up)) Check(walk.z > z, "Up moved down");
        // Ultimo ponto: Forward nao passa do fim e nao muda nada.
        const auto* last = cs2::KeychainPoint(ak, ak->keychainCount - 1);
        walk.x = last[0]; walk.y = last[1]; walk.z = last[2];
        const auto before = walk;
        Check(!cs2::StepKeychain(ak, walk, cs2::KeychainStep::Forward) && walk == before, "Forward passed the last point");
        // O ponto e uma superficie real do modelo: fica dentro da caixa da marcacao.
        const auto range = cs2::KeychainOffsetRange(ak);
        Check(cs2::ClampKeychain(ak, walk) == walk && walk.x <= range.max[0], "Keychain point outside the markup box");
    }
    {
        instrumentation::KeychainSettings none{2};
        Check(!cs2::StepKeychain(nullptr, none, cs2::KeychainStep::Forward), "Step without markup moved");
    }
    // INI: Keychain=id:seed:x:y:z; so o id tambem vale; lixo invalida a linha.
    instrumentation::KeychainSettings keychain{2, 7, 1.25f, -0.5f, 3.0f};
    const auto text = cs2::FormatKeychain(keychain);
    Check(text == L"2:7:1.25:-0.50:3.00" && cs2::ParseKeychain(text.c_str()) == keychain, "Keychain INI round trip failed");
    Check(cs2::FormatKeychain({}).empty() && cs2::ParseKeychain(L"").id == 0 && cs2::ParseKeychain(L"5").id == 5 &&
          cs2::ParseKeychain(L"5:x").id == 0 && cs2::ParseKeychain(L"abc").id == 0, "Keychain INI parse wrong");
    Check(cs2::FindKeychain(1) && cs2::FindKeychain(1)->name && !cs2::FindKeychain(0), "Keychain catalog lookup wrong");
    // Perfil: posicao do chaveiro finita e limitada; o binding recusa chaveiro em faca/id desconhecido.
    ItemProfile profile{true, 282, 0.1f};
    profile.keychain = {1, 0, 1.0f, 0.5f, 2.0f};
    Check(profile.Valid(), "Valid keychain rejected");
    auto bad = profile; bad.keychain.z = std::numeric_limits<float>::infinity();
    Check(!bad.Valid(), "Infinite keychain offset accepted");
    bad = profile; bad.keychain.seed = -1;
    Check(!bad.Valid(), "Negative keychain seed accepted");
    Fixture f;
    profile.legacyModel = cs2::FindSkin(7, 282)->legacy;
    Check(f.binding.AcceptsProfile(7, profile), "AK keychain profile rejected");
    bad = profile; bad.keychain.id = 0xFFFFFF;
    Check(!f.binding.AcceptsProfile(7, bad), "Unknown keychain accepted");
    ItemProfile knife{true, 419, 0.01f};
    knife.knifeDefinition = 507; knife.legacyModel = cs2::FindSkin(507, 419)->legacy;
    Check(f.binding.AcceptsProfile(42, knife), "Plain knife profile rejected");
    knife.keychain.id = 1;
    Check(!f.binding.AcceptsProfile(42, knife), "Keychain on a knife accepted");
}

// Atributos de adesivo (com a ancora "schema") e de chaveiro conferidos no item.
void TestStickerAndKeychainAttributes() {
    SparseMemory memory;
    constexpr Address Item = 0x500000000, Attributes = Item + 0x1000;
    memory.Add(Item, 0x220); memory.Add(Attributes, 16 * 0x48);
    memory.Put(Item + 0x218, Attributes);
    int used = 0;
    const auto put = [&](std::uint16_t definition, std::uint32_t raw) {
        memory.Put(Attributes + used * 0x48 + 0x30, definition);
        memory.Put(Attributes + used * 0x48 + 0x34, raw);
        memory.Put(Item + 0x210, static_cast<std::int32_t>(++used));
    };
    const auto bits = [](float value) { std::uint32_t raw; std::memcpy(&raw, &value, sizeof(raw)); return raw; };
    ItemProfile profile{true, 282, 0.1f};
    profile.stickers = {37, 0, 0, 0, 103};
    profile.placements[4] = {0.1f, 0.05f, 0.0f};
    cs2::StickerAnchors anchors{0, 1, 2, 3, 0};
    put(113, 37); put(113 + 16, 103); put(286, bits(0.1f)); put(287, bits(0.05f));
    Check(cs2::StickerAttributesMatch(memory, Item, profile), "Stickers without anchor check rejected");
    Check(!cs2::StickerAttributesMatch(memory, Item, profile, &anchors), "Missing slot 5 schema accepted");
    put(294, 0); // "sticker slot 4 schema" = 0
    Check(cs2::StickerAttributesMatch(memory, Item, profile, &anchors), "Slot 5 anchored on slot 1 rejected");
    anchors[4] = 4;
    Check(!cs2::StickerAttributesMatch(memory, Item, profile, &anchors), "Wrong schema accepted");
    // Chaveiro: ausente = sem chaveiro; offsets e seed precisam bater.
    instrumentation::KeychainSettings keychain{2, 7, 1.25f, 0.0f, -3.0f};
    Check(cs2::KeychainAttributesMatch(memory, Item, {}) && !cs2::KeychainAttributesMatch(memory, Item, keychain),
          "Keychain match without attributes wrong");
    put(299, 2); put(306, 7); put(300, bits(1.25f)); put(302, bits(-3.0f));
    Check(cs2::KeychainAttributesMatch(memory, Item, keychain) && !cs2::KeychainAttributesMatch(memory, Item, {}),
          "Keychain attributes not matched");
    keychain.z = -2.0f;
    Check(!cs2::KeychainAttributesMatch(memory, Item, keychain), "Moved keychain reported synchronized");
}
} // namespace

void TestCompatiblePaintKits() {
    Fixture f;
    Check(f.manager.ReplaceProfiles({{7, {true, 36, 0.01f}}}), "Profile rejected before binding could validate it");
    f.Run();
    Check(f.report.status == ScanStatus::IncompatiblePaintKit && f.memory.writes == 0,
          "Wrong weapon paint kit changed memory or claimed success");
    Check(!cs2::FindSkin(1, 36) && !cs2::FindSkin(7, 36), "Tec-9 paint was allowed on Deagle/AK");
    ItemProfile blaze{true, 37, 0.5f};
    Check(cs2::NormalizeSkin(1, blaze) && !blaze.legacyModel && blaze.wear == 0.08f,
          "Blaze did not select compatible mesh/wear range");
    Check(f.binding.AcceptsProfile(1, blaze), "Correct Deagle Blaze refused");
    blaze.legacyModel = true;
    Check(!f.binding.AcceptsProfile(1, blaze), "Wrong mesh for Blaze accepted");
    ItemProfile asiimov{true, 801, 0.01f};
    Check(cs2::NormalizeSkin(7, asiimov) && asiimov.legacyModel && asiimov.wear == 0.05f,
          "Asiimov model/wear range wrong");
}

void TestKnifeProfiles() {
    Fixture f;
    ItemProfile knife{true, 419, 0.01f}; knife.knifeDefinition = 507;
    Check(cs2::NormalizeSkin(42, knife) && !knife.legacyModel, "Karambit Doppler catalog rejected");
    Check(f.binding.ProfileKey(42) == 42 && f.binding.ProfileKey(59) == 42 && f.binding.ProfileKey(507) == 42,
          "Knife profile lost after definition replacement");
    Check(f.binding.AcceptsProfile(42, knife) && f.binding.AcceptsProfile(59, knife) &&
          f.binding.AcceptsProfile(507, knife) && !f.binding.AcceptsProfile(7, knife), "Knife profile applied to wrong class");
    const auto item = Fixture::Weapon + f.layout.m_AttributeManager + f.layout.m_Item;
    f.memory.Put(item + f.layout.m_iItemDefinitionIndex, std::uint16_t{59});
    Check(f.manager.ReplaceProfiles({{42, knife}}), "Knife settings rejected");
    f.Run();
    Check(f.report.updated == 1 && f.memory.Get<int>(Fixture::Weapon + f.layout.m_nFallbackPaintKit) == 419,
          "T default knife did not use the canonical knife profile");
    f.memory.Put(item + f.layout.m_iItemDefinitionIndex, std::uint16_t{507});
    f.Run();
    Check(f.report.unchanged == 1 && f.report.status == ScanStatus::Completed, "Knife profile dropped after model swap");
    knife.knifeDefinition = 502;
    Check(!cs2::NormalizeSkin(42, knife), "Unsupported knife resource accepted");
    f.memory.Put(Fixture::Client + cs2::build14201::SetModel, std::uint8_t{0xC3});
    Check(!f.binding.ValidateImages(), "Changed SetModel ABI accepted");
}

int main() {
    try {
        TestSupportedBuildAndPhase(); TestSpectatedPawnRejected(); TestKillCounters(); TestWeaponOwnership(); TestRejectedEntities(); TestRejectedBuildsAndPointers();
        TestAppearanceRetryAndItemRollback();
        TestLocalSessionGuard();
        TestRemoteSessionOptIn();
        TestDemoSubject();
        TestAppearanceBudget();
        TestAppearanceBudgetRespawn();
        TestAppearanceNodes();
        TestCosmeticAttributes();
        TestStickerWearKeys();
        TestWeaponPlacement();
        TestStickerAndKeychainAttributes();
        TestCompatiblePaintKits();
        TestKnifeProfiles();
        std::cout << "CS2 build, frame phase, full handles, ownership, RTTI and invalid memory tests passed.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
