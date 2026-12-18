#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "CS2Bindings.hpp"
#include "Build14201.hpp"
#include "SkinCatalog.hpp"
#include "StickerCatalog.hpp"
#include "KeychainCatalog.hpp"
#include "WeaponPlacement.hpp"
#include "../Offsets.hpp"
#include <cstring>
#include <limits>

namespace cs2 {
using namespace instrumentation;
namespace {
thread_local CS2Bindings* phaseBinding = nullptr;
thread_local bool guardHeld = false;
constexpr std::uint32_t InvalidEntityFlags = 0x1 | 0x2 | 0x4 | 0x10 | 0x20 | 0x100 | 0x200 | 0x400;
bool InClient(Address client, Address pointer, std::size_t size) noexcept {
    return pointer >= client && pointer - client <= build14201::ClientImageSize &&
           size <= build14201::ClientImageSize - (pointer - client);
}
} // namespace

CS2Bindings::CS2Bindings(IMemory& memory, Address client, Address engine, bool allowRemoteSessions) noexcept
    : memory_(memory), client_(client), engine_(engine), allowRemoteSessions_(allowRemoteSessions) {}

bool CS2Bindings::AcceptsProfile(std::uint16_t definition, const ItemProfile& profile) const noexcept {
    const bool knife = IsKnife(definition);
    // Adesivos so em armas de fogo e so kits que existem no jogo.
    for (const auto sticker : profile.stickers)
        if (sticker && (knife || !FindSticker(sticker))) return false;
    // Chaveiro: so arma com KeychainMarkup e so ids do catalogo do jogo.
    if (profile.keychain.id && (knife || !FindKeychain(profile.keychain.id) ||
        !SupportsKeychain(FindMarkup(definition, profile.legacyModel)))) return false;
    if (knife) {
        if (!FindKnife(profile.knifeDefinition)) return false;
        definition = profile.knifeDefinition;
    } else if (profile.knifeDefinition) return false;
    const auto* skin = FindSkin(definition, profile.paintKit);
    return skin && profile.Valid() && profile.legacyModel == skin->legacy;
}
// Preset por equipe: CT usa a definicao (faca = 42); T soma TeamKeyT.
std::uint16_t CS2Bindings::ProfileKey(std::uint16_t definition) const noexcept {
    // Key 0 has no profile, so a knife switched off for demos is simply skipped.
    if (!demoKnife_ && IsKnife(definition) && DemoPawn()) return 0;
    const std::uint16_t base = IsKnife(definition) ? 42 : definition;
    return LocalTeam() == 2 && base < build14201::TeamKeyT ? static_cast<std::uint16_t>(base | build14201::TeamKeyT) : base;
}

template<class T> bool CS2Bindings::Read(Address base, std::size_t offset, T& value) const noexcept {
    if (!base || offset > std::numeric_limits<Address>::max() - base) return false;
    return memory_.Read(base + offset, &value, sizeof(value));
}

bool CS2Bindings::ValidateImages(bool frameAlreadyHooked) const noexcept {
    const auto validate = [&](Address base, DWORD timestamp, DWORD imageSize) {
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        return Read(base, 0, dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
            dos.e_lfanew > 0 && dos.e_lfanew < 0x1000 &&
            Read(base, static_cast<std::size_t>(dos.e_lfanew), nt) &&
            nt.Signature == IMAGE_NT_SIGNATURE && nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
            nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
            nt.FileHeader.TimeDateStamp == timestamp && nt.OptionalHeader.SizeOfImage == imageSize;
    };
    if (!validate(client_, build14201::ClientTimestamp, build14201::ClientImageSize) ||
        !validate(engine_, build14201::EngineTimestamp, build14201::EngineImageSize)) return false;
    Address method = 0;
    if (!Read(client_, build14201::ClientVtable + build14201::FrameStageSlot * sizeof(Address), method) ||
        method != client_ + build14201::FrameStageNotify) return false;
    if (!frameAlreadyHooked) {
        std::array<unsigned char, build14201::FramePrologue.size()> bytes{};
        if (!Read(client_, build14201::FrameStageNotify, bytes) || bytes != build14201::FramePrologue)
            return false;
    }
    std::array<unsigned char, 20> attributeBytes{}, meshBytes{}, setterBytes{}, refreshBytes{}, modelBytes{}, subclassBytes{};
    std::array<unsigned char, 20> invalidateBytes{}, loopbackBytes{}, bodygroupBytes{}, findHudBytes{}, clearHudBytes{}, statTrakBytes{}, modelKeyBytes{}, killEaterBytes{}, stickerBytes{};
    std::array<unsigned char, 20> rebuildBytes{}, filterBytes{}, legacyTestBytes{}, keychainBytes{};
    std::array<unsigned char, 16> skyBytes{};
    if (!Read(client_, build14201::InitializeAttributes, attributeBytes) ||
        attributeBytes != build14201::AttributePrologue ||
        !Read(client_, build14201::SetMeshGroupMask, meshBytes) || meshBytes != build14201::MeshPrologue ||
        !Read(client_, build14201::SetAttributeByName, setterBytes) ||
        setterBytes != build14201::SetAttributePrologue ||
        !Read(client_, build14201::RefreshWeapon, refreshBytes) || refreshBytes != build14201::RefreshWeaponPrologue ||
        !Read(client_, build14201::SetModel, modelBytes) || modelBytes != build14201::SetModelPrologue ||
        !Read(client_, build14201::UpdateSubclass, subclassBytes) || subclassBytes != build14201::SubclassPrologue ||
        !Read(client_, build14201::InvalidateMaterials, invalidateBytes) || invalidateBytes != build14201::InvalidateMaterialsPrologue ||
        !Read(client_, build14201::SetBodygroupByName, bodygroupBytes) || bodygroupBytes != build14201::SetBodygroupPrologue ||
        !Read(client_, build14201::FindHudElement, findHudBytes) || findHudBytes != build14201::FindHudElementPrologue ||
        !Read(client_, build14201::ClearHudWeapon, clearHudBytes) || clearHudBytes != build14201::ClearHudWeaponPrologue ||
        !Read(client_, build14201::UpdateStatTrakModule, statTrakBytes) || statTrakBytes != build14201::StatTrakModulePrologue ||
        !Read(client_, build14201::ModelKeyLookup, modelKeyBytes) || modelKeyBytes != build14201::ModelKeyLookupPrologue ||
        !Read(client_, build14201::KillEaterLookup, killEaterBytes) || killEaterBytes != build14201::KillEaterLookupPrologue ||
        !Read(client_, build14201::BuildStickers, stickerBytes) || stickerBytes != build14201::BuildStickersPrologue ||
        !Read(client_, build14201::RebuildWeapon, rebuildBytes) || rebuildBytes != build14201::RebuildWeaponPrologue ||
        !Read(client_, build14201::EntityFilterA, filterBytes) || filterBytes != build14201::EntityFilterAPrologue ||
        !Read(client_, build14201::StickerLegacyTest, legacyTestBytes) || legacyTestBytes != build14201::StickerLegacyTestPrologue ||
        !Read(client_, build14201::UpdateKeychainModule, keychainBytes) || keychainBytes != build14201::KeychainModulePrologue ||
        !Read(client_, build14201::SkyStateChanged, skyBytes) || skyBytes != build14201::SkyStateChangedPrologue ||
        !Read(engine_, build14201::LoopbackBranch, loopbackBytes) || loopbackBytes != build14201::LoopbackBranchBytes) return false;
    return true;
}

ItemLayout CS2Bindings::Layout() const noexcept {
    using namespace Offsets::Schema::client_dll;
    ItemLayout layout;
    layout.schemaRevision = build14201::Revision;
    if (client_ > std::numeric_limits<Address>::max() - Offsets::Globals::client_dll::dwLocalPlayerPawn)
        return {};
    layout.localPlayerPointerSlot = client_ + Offsets::Globals::client_dll::dwLocalPlayerPawn;
    // Verified accessed extents, bounded by the next known fields of these types.
    layout.pawnSize = 0x12F8;
    layout.weaponServicesSize = 0xA8;
    layout.weaponSize = 0x1918;
    layout.attributeManagerSize = 0x610;
    layout.itemViewSize = 0x5B0;
    layout.m_pWeaponServices = C_BasePlayerPawn::m_pWeaponServices;
    layout.m_hMyWeapons = CPlayer_WeaponServices::m_hMyWeapons;
    layout.weaponVectorSize = 0x18;
    layout.vectorCount = 0;
    layout.vectorData = 8;
    layout.maxWeapons = 64;
    layout.m_AttributeManager = C_EconEntity::m_AttributeManager;
    layout.m_Item = C_AttributeContainer::m_Item;
    layout.m_iItemDefinitionIndex = C_EconItemView::m_iItemDefinitionIndex;
    layout.m_nFallbackPaintKit = C_EconEntity::m_nFallbackPaintKit;
    layout.m_flFallbackWear = C_EconEntity::m_flFallbackWear;
    layout.m_nFallbackSeed = C_EconEntity::m_nFallbackSeed;
    layout.m_nFallbackStatTrak = C_EconEntity::m_nFallbackStatTrak;
    layout.m_iItemIDHigh = C_EconItemView::m_iItemIDHigh;
    return layout;
}

void CS2Bindings::AfterFrameStage(int stage, UpdateCallback callback, void* context) noexcept {
    if (stage != build14201::NetworkUpdateEnd || !callback || phaseBinding) return;
    auto thread = GetCurrentThreadId();
    unsigned long expected = 0;
    frameThread_.compare_exchange_strong(expected, thread);
    if (frameThread_.load() != thread) return;
    phaseBinding = this;
    guardHeld = false;
    ++phaseSerial_;
    phaseCount_.fetch_add(1);
    callback(context);
    guardHeld = false;
    phaseBinding = nullptr;
}

void CS2Bindings::AfterRenderStart(UpdateCallback callback,void* context) noexcept {
    if (!callback || phaseBinding) return;
    auto thread=GetCurrentThreadId();unsigned long expected=0;
    frameThread_.compare_exchange_strong(expected,thread);
    if (frameThread_.load()!=thread) return;
    phaseBinding=this;guardHeld=false;
    ++phaseSerial_;
    callback(context);
    guardHeld=false;phaseBinding=nullptr;
}

std::uint32_t CS2Bindings::ObservedBuild() const noexcept {
    std::int32_t build = 0;
    return Read(engine_, build14201::BuildNumber, build) && build > 0
        ? static_cast<std::uint32_t>(build) : 0;
}

bool CS2Bindings::NetworkSession(bool requireLoopback) const noexcept {
    Address network = 0, vtable = 0;
    std::int32_t signOn = 0;
    std::uint8_t loopback = 0;
    return Read(engine_, build14201::NetworkClient, network) && network &&
        Read(network, 0, vtable) && vtable == engine_ + build14201::NetworkClientVtable &&
        Read(network, build14201::SignOnState, signOn) && signOn == 6 &&
        Read(network, build14201::EngineLoopback, loopback) && loopback <= 1 &&
        (!requireLoopback || loopback == 1);
}

bool CS2Bindings::IsLocalSession() const noexcept {
    return NetworkSession(true);
}

bool CS2Bindings::IsSessionAllowed() const noexcept {
    return NetworkSession(!allowRemoteSessions_);
}

bool CS2Bindings::TryBeginUpdate() noexcept {
    if (phaseBinding != this || guardHeld) return false;
    // Build, session and pawn ownership were just validated earlier in this same engine
    // phase (several sub-updates each open the guard): one read of the local pawn pointer
    // is enough to know nothing changed. Only successes are remembered.
    Address pawn = 0;
    const bool havePawn = Read(client_, Offsets::Globals::client_dll::dwLocalPlayerPawn, pawn);
    if (havePawn && pawn && validSerial_ == phaseSerial_ && validPawn_ == pawn) { guardHeld = true; return true; }
    if (ObservedBuild() != build14201::Revision || !IsSessionAllowed()) return false;
    const bool own = havePawn && IsA(pawn, ".?AVC_CSPlayerPawn@@") && IsOwnPawn(pawn);
    if (!own && !DemoPawn()) return false;
    guardHeld = true;
    validSerial_ = phaseSerial_; validPawn_ = pawn;
    return true;
}

// A demo (or GOTV) is recognised by its observer: the local controller has no SteamID. In normal play the
// local controller carries your own SteamID, so this returns 0, also while you are dead and spectating.
Address CS2Bindings::DemoPawn() const noexcept {
    if (!demoSteamId_) return 0;
    if (phaseBinding != this) return DemoPawnUncached(); // fora de uma fase: sem cache
    if (demoSerial_ == phaseSerial_) return demoPawn_;
    demoPawn_ = DemoPawnUncached();
    demoSerial_ = phaseSerial_;
    return demoPawn_;
}

Address CS2Bindings::DemoPawnUncached() const noexcept {
    bool observer = false;
    Address subject = 0;
    std::uint32_t subjectHandle = 0;
    Address system = 0, chunk = 0;
    if (!Read(client_, Offsets::Globals::client_dll::dwEntityList, system) || !system ||
        !Read(system, build14201::IdentityChunks, chunk) || !chunk) return 0;
    // Player controllers live in entity indices 1..64.
    for (std::uint32_t index = 1; index <= 64; ++index) {
        const auto identity = chunk + index * build14201::IdentityStride;
        std::uint32_t handle = 0;
        Entity controller;
        if (!Read(identity, build14201::IdentityHandle, handle) || (handle & 0x7FFFu) != index ||
            !Resolve(handle, controller) || !IsA(controller.address, ".?AVCCSPlayerController@@")) continue;
        std::uint8_t local = 0;
        std::uint64_t steamId = 0;
        if (!Read(controller.address, build14201::ControllerIsLocal, local) ||
            !Read(controller.address, build14201::ControllerSteamId, steamId)) continue;
        if (local == 1) {
            if (steamId) return 0; // your own controller: not a demo
            observer = true;
        } else if (steamId == demoSteamId_) {
            subject = controller.address;
            subjectHandle = handle;
        }
    }
    if (!observer || !subject) return 0;
    std::uint32_t pawnHandle = 0, backHandle = 0;
    Entity pawn;
    if (!Read(subject, build14201::ControllerPlayerPawn, pawnHandle) || !Resolve(pawnHandle, pawn) ||
        !IsA(pawn.address, ".?AVC_CSPlayerPawn@@") ||
        !Read(pawn.address, build14201::PawnController, backHandle) || backHandle != subjectHandle) return 0;
    return pawn.address;
}

Address CS2Bindings::ActivePawn() const noexcept {
    if (const auto demo = DemoPawn()) return demo;
    Address pawn = 0;
    return Read(client_, Offsets::Globals::client_dll::dwLocalPlayerPawn, pawn) ? pawn : 0;
}

int CS2Bindings::WeaponOwnership(WeaponHandle handle, Address& weapon) const noexcept {
    // Only the engine phase is required (no update guard): it must also work while the
    // local player is dead and dwLocalPlayerPawn points at someone being spectated.
    if (phaseBinding != this) return 0;
    Entity entity, owner;
    WeaponHandle ownerHandle = 0;
    Address pawn = 0;
    if (!Resolve(handle, entity) || !IsA(entity.address, ".?AVC_CSWeaponBase@@")) return 0;
    weapon = entity.address;
    if (const auto demo = DemoPawn())
        return Read(entity.address, build14201::OwnerHandle, ownerHandle) && Resolve(ownerHandle, owner) &&
            owner.address == demo ? 1 : 2;
    return Read(entity.address, build14201::OwnerHandle, ownerHandle) && Resolve(ownerHandle, owner) &&
        Read(client_, Offsets::Globals::client_dll::dwLocalPlayerPawn, pawn) && owner.address == pawn &&
        IsOwnPawn(pawn) ? 1 : 2;
}

std::uint8_t CS2Bindings::LocalTeam() const noexcept {
    const Address pawn = ActivePawn();
    std::uint8_t team = 0;
    return pawn &&
        Read(pawn, build14201::PawnTeam, team) && (team == 2 || team == 3) ? team : 0;
}

bool CS2Bindings::KillCounters(std::int32_t& matchKills, std::int32_t& roundKills, std::uint16_t& activeKey) const noexcept {
    if (phaseBinding != this || !guardHeld || DemoPawn()) return false; // replayed kills never count
    Address pawn = 0, services = 0, tracking = 0, weaponServices = 0;
    WeaponHandle controllerHandle = 0, activeHandle = 0;
    Entity controller;
    if (!Read(client_, Offsets::Globals::client_dll::dwLocalPlayerPawn, pawn) ||
        !Read(pawn, build14201::PawnController, controllerHandle) || !Resolve(controllerHandle, controller) ||
        !IsA(controller.address, ".?AVCCSPlayerController@@") ||
        !Read(controller.address, build14201::ControllerActionTracking, tracking) || !tracking ||
        !Read(tracking, build14201::TrackingMatchKills, matchKills) ||
        !Read(tracking, build14201::TrackingRoundKills, roundKills)) return false;
    activeKey = 0;
    Entity weapon, owner;
    WeaponHandle ownerHandle = 0;
    std::uint16_t definition = 0;
    if (Read(pawn, Offsets::Schema::client_dll::C_BasePlayerPawn::m_pWeaponServices, weaponServices) && weaponServices &&
        Read(weaponServices, build14201::WeaponServicesActiveWeapon, activeHandle) && Resolve(activeHandle, weapon) &&
        IsA(weapon.address, ".?AVC_CSWeaponBase@@") &&
        Read(weapon.address, build14201::OwnerHandle, ownerHandle) && Resolve(ownerHandle, owner) && owner.address == pawn &&
        Read(weapon.address, Offsets::Schema::client_dll::C_EconEntity::m_AttributeManager +
             Offsets::Schema::client_dll::C_AttributeContainer::m_Item +
             Offsets::Schema::client_dll::C_EconItemView::m_iItemDefinitionIndex, definition))
        activeKey = ProfileKey(definition);
    return true;
}

bool CS2Bindings::IsOwnPawn(Address pawn) const noexcept {
    Address identity = 0;
    WeaponHandle pawnHandle = 0, controllerHandle = 0, backHandle = 0;
    Entity controller;
    std::uint8_t local = 0;
    return Read(pawn, build14201::InstanceIdentity, identity) &&
        Read(identity, build14201::IdentityHandle, pawnHandle) &&
        Read(pawn, build14201::PawnController, controllerHandle) && Resolve(controllerHandle, controller) &&
        IsA(controller.address, ".?AVCCSPlayerController@@") &&
        Read(controller.address, build14201::ControllerIsLocal, local) && local == 1 &&
        Read(controller.address, build14201::ControllerPlayerPawn, backHandle) && backHandle == pawnHandle;
}

std::uint64_t CS2Bindings::CurrentSchemaRevision() noexcept {
    return phaseBinding == this && guardHeld ? ObservedBuild() : 0;
}
void CS2Bindings::EndUpdate() noexcept {
    if (phaseBinding == this) guardHeld = false;
}

bool CS2Bindings::OnItemPropertiesChanged(Address weapon, bool changed, const ItemProfile& profile) noexcept {
    return phaseBinding == this && guardHeld && appearanceCallback_ &&
        appearanceCallback_(weapon, changed, profile, appearanceContext_);
}

bool CS2Bindings::Resolve(WeaponHandle handle, Entity& result) const noexcept {
    if (!handle || handle >= 0xFFFFFFFEu) return false;
    const auto index = handle & 0x7FFFu;
    if (index >= 0x7FFFu) return false;
    Address system = 0, chunk = 0, instance = 0, identityBackref = 0;
    if (!Read(client_, Offsets::Globals::client_dll::dwEntityList, system) ||
        !Read(system, build14201::IdentityChunks + (index >> 9) * sizeof(Address), chunk) || !chunk)
        return false;
    const auto offset = (index & 0x1FFu) * build14201::IdentityStride;
    if (offset > std::numeric_limits<Address>::max() - chunk) return false;
    const auto identity = chunk + offset;
    WeaponHandle actual = 0;
    std::uint32_t flags = 0;
    if (!Read(identity, 0, instance) || !instance ||
        !Read(identity, build14201::IdentityHandle, actual) || actual != handle ||
        !Read(identity, build14201::IdentityFlags, flags) || (flags & InvalidEntityFlags) ||
        !Read(instance, build14201::InstanceIdentity, identityBackref) || identityBackref != identity)
        return false;
    result = {instance, identity};
    return true;
}

ResolvedWeapon CS2Bindings::ResolveWeapon(WeaponHandle handle) noexcept {
    if (phaseBinding != this || !guardHeld) return {};
    Entity weapon, owner;
    WeaponHandle ownerHandle = 0;
    const Address subject = ActivePawn();
    if (!subject || !Resolve(handle, weapon) || !IsA(weapon.address, ".?AVC_CSWeaponBase@@") ||
        !Read(weapon.address, build14201::OwnerHandle, ownerHandle) || !Resolve(ownerHandle, owner) ||
        owner.address != subject || !IsA(owner.address, ".?AVC_CSPlayerPawn@@")) return {};
    return {weapon.address, handle, owner.address, true};
}

std::size_t CS2Bindings::AppearanceNodes(Address weapon, std::array<Address, 8>& nodes) const noexcept {
    if (phaseBinding != this || !guardHeld) return 0;
    Address identity = 0, worldNode = 0, owner = 0;
    WeaponHandle handle = 0;
    if (!Read(weapon, build14201::InstanceIdentity, identity) ||
        !Read(identity, build14201::IdentityHandle, handle) ||
        !Read(weapon, 0x330, worldNode) || !Read(worldNode, 0x30, owner) || owner != weapon ||
        !IsA(worldNode, ".?AVCSkeletonInstance@@")) return 0;
    nodes[0] = worldNode;
    std::size_t count = 1;
    // The arms tree walk is the same for every weapon (only the final "linked to this weapon"
    // test differs), so it runs once per engine phase and each weapon filters the result.
    if (hudSerial_ != phaseSerial_) { CollectHudNodes(); hudSerial_ = phaseSerial_; }
    for (unsigned i = 0; i < hudCount_ && count < nodes.size(); ++i)
        if (hudNodes_[i].linked == handle) nodes[count++] = hudNodes_[i].node;
    return count;
}

// Adapted from SkinChangerCS2::get_hud_weapon (MIT), with full serial,
// class/back-reference checks and bounded traversal. See third-party notice.
// Fills hudNodes_ with every valid HUD weapon skeleton and the weapon handle it is linked to.
void CS2Bindings::CollectHudNodes() const noexcept {
    hudCount_ = 0;
    Address owner = 0, pawn = 0, armsNode = 0;
    WeaponHandle armsHandle = 0;
    Entity arms;
    if (!Read(client_, Offsets::Globals::client_dll::dwLocalPlayerPawn, pawn) ||
        !Read(pawn, build14201::HudModelArms, armsHandle) || !Resolve(armsHandle, arms) ||
        !IsA(arms.address, ".?AVC_CS2HudModelArms@@") || !Read(arms.address, 0x330, armsNode) ||
        !Read(armsNode, 0x30, owner) || owner != arms.address) return;
    std::array<Address, 64> pending{}, visited{};
    unsigned pendingCount = 0, visitedCount = 0;
    Address first = 0;
    if (Read(armsNode, 0x40, first) && first) pending[pendingCount++] = first;
    while (pendingCount && visitedCount < visited.size()) {
        const auto node = pending[--pendingCount];
        bool seen = false;
        for (unsigned i = 0; i < visitedCount; ++i) if (visited[i] == node) seen = true;
        if (seen) continue;
        visited[visitedCount++] = node;
        for (const auto offset : {0x40u, 0x48u}) {
            Address next = 0;
            if (Read(node, offset, next) && next && pendingCount < pending.size()) pending[pendingCount++] = next;
        }
        Address model = 0, backref = 0, modelIdentity = 0;
        WeaponHandle modelHandle = 0, linkedWeapon = 0;
        Entity resolved;
        if (!Read(node, 0x30, model) || !Read(model, 0x330, backref) || backref != node ||
            !Read(model, build14201::InstanceIdentity, modelIdentity) ||
            !Read(modelIdentity, build14201::IdentityHandle, modelHandle) ||
            !Resolve(modelHandle, resolved) || resolved.address != model ||
            !IsA(model, ".?AVC_CS2HudModelWeapon@@") ||
            !Read(model, build14201::OwnerHandle, linkedWeapon) ||
            !IsA(node, ".?AVCSkeletonInstance@@")) continue;
        if (hudCount_ < hudNodes_.size()) hudNodes_[hudCount_++] = {node, linkedWeapon};
    }
}

// MSVC x64 RTTI: validate the primary vtable's complete-object locator and its
// image-relative base-class descriptors, with all reads bounded to client.dll.
std::size_t CS2Bindings::FindEntities(const char* decoratedName, Address* entities, std::uint32_t* handles,
                                      std::size_t capacity) const noexcept {
    if (phaseBinding != this || !guardHeld || !capacity) return 0;
    Address system = 0;
    if (!Read(client_, Offsets::Globals::client_dll::dwEntityList, system) || !system) return 0;
    std::size_t found = 0;
    for (std::size_t chunkIndex = 0; chunkIndex < 64 && found < capacity; ++chunkIndex) {
        Address chunk = 0;
        if (!Read(system, build14201::IdentityChunks + chunkIndex * sizeof(Address), chunk) || !chunk) continue;
        for (std::size_t slot = 0; slot < 512 && found < capacity; ++slot) {
            const auto identity = chunk + slot * build14201::IdentityStride;
            Address instance = 0, backref = 0;
            std::uint32_t handle = 0, flags = 0;
            if (!Read(identity, 0, instance) || !instance) continue;
            if (!Read(identity, build14201::IdentityHandle, handle) || (handle & 0x7FFFu) != chunkIndex * 512 + slot ||
                !Read(identity, build14201::IdentityFlags, flags) || (flags & InvalidEntityFlags) ||
                !Read(instance, build14201::InstanceIdentity, backref) || backref != identity ||
                !IsA(instance, decoratedName)) continue;
            entities[found] = instance;
            handles[found] = handle;
            ++found;
        }
    }
    return found;
}

Address CS2Bindings::EntityOf(std::uint32_t handle, const char* decoratedName) const noexcept {
    if (phaseBinding != this || !guardHeld) return 0;
    Entity entity;
    return Resolve(handle, entity) && IsA(entity.address, decoratedName) ? entity.address : 0;
}

bool CS2Bindings::IsA(Address entity, const char* decoratedName) const noexcept {
    Address vtable = 0, locator = 0;
    std::array<std::uint32_t, 6> col{};
    std::array<std::uint32_t, 4> hierarchy{};
    if (!Read(entity, 0, vtable) || vtable < sizeof(Address) ||
        !InClient(client_, vtable - sizeof(Address), sizeof(Address))) return false;
    for (const auto& cached : typeCache_)
        if (cached.vtable == vtable && cached.name && std::strcmp(cached.name, decoratedName) == 0) return true;
    for (const auto& missed : missCache_)
        if (missed.vtable == vtable && missed.name == decoratedName) return false;
    if (!Read(vtable - sizeof(Address), 0, locator) || !InClient(client_, locator, sizeof(col)) ||
        !Read(locator, 0, col) || col[0] != 1 || col[1] != 0 ||
        col[5] != locator - client_ ||
        !InClient(client_, client_ + col[4], sizeof(hierarchy)) ||
        !Read(client_, col[4], hierarchy) || !hierarchy[2] || hierarchy[2] > 128 ||
        !InClient(client_, client_ + hierarchy[3], hierarchy[2] * sizeof(std::uint32_t))) return false;
    for (std::uint32_t i = 0; i < hierarchy[2]; ++i) {
        std::uint32_t descriptor = 0, type = 0;
        if (!Read(client_, hierarchy[3] + i * sizeof(std::uint32_t), descriptor) ||
            !InClient(client_, client_ + descriptor, sizeof(type)) ||
            !Read(client_, descriptor, type)) return false;
        std::array<char, 64> name{};
        if (type > build14201::ClientImageSize - 16 - name.size() ||
            !Read(client_, static_cast<std::size_t>(type) + 16, name)) return false;
        if (std::memchr(name.data(), 0, name.size()) && std::strcmp(name.data(), decoratedName) == 0) {
            typeCache_[nextType_++ % typeCache_.size()] = {vtable, decoratedName};
            return true;
        }
    }
    // A complete walk with no match is definitive for this vtable (client.dll is pinned).
    missCache_[nextMiss_++ % missCache_.size()] = {vtable, decoratedName};
    return false;
}
} // namespace cs2
