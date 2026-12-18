#include "ItemPropertyManager.hpp"

#include <atomic>
#include <cmath>
#include <cstring>
#include <utility>

namespace instrumentation {
namespace {

bool Fits(std::size_t size, std::size_t offset, std::size_t bytes) noexcept {
    return bytes != 0 && offset != Unset && offset <= size && bytes <= size - offset;
}

bool Add(Address base, std::size_t offset, Address& result) noexcept {
    if (!base || offset == Unset || offset > std::numeric_limits<Address>::max() - base)
        return false;
    result = base + offset;
    return true;
}

struct Range { std::size_t offset; std::size_t bytes; };

bool Disjoint(Range a, Range b) noexcept {
    // Chamado somente depois de Fits, logo as somas nao transbordam.
    return a.offset + a.bytes <= b.offset || b.offset + b.bytes <= a.offset;
}

class EngineScope final {
public:
    explicit EngineScope(IEntityAccess& entities) noexcept : entities_(entities) {}
    ~EngineScope() { entities_.EndUpdate(); }
    EngineScope(const EngineScope&) = delete;
    EngineScope& operator=(const EngineScope&) = delete;
private:
    IEntityAccess& entities_;
};

class UpdateScope final {
public:
    explicit UpdateScope(std::atomic_flag& flag) noexcept : flag_(flag) {}
    ~UpdateScope() { flag_.clear(std::memory_order_release); }
    UpdateScope(const UpdateScope&) = delete;
    UpdateScope& operator=(const UpdateScope&) = delete;
private:
    std::atomic_flag& flag_;
};

} // namespace

bool ItemLayout::Valid() const noexcept {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    if (!schemaRevision || !localPlayerPointerSlot || maxWeapons == 0 || maxWeapons > 4096)
        return false;
    if (localPlayerPointerSlot > std::numeric_limits<Address>::max() - (sizeof(Address) - 1))
        return false;
    if (!Fits(pawnSize, m_pWeaponServices, sizeof(Address)) ||
        !Fits(weaponServicesSize, m_hMyWeapons, weaponVectorSize) ||
        !Fits(weaponVectorSize, vectorCount, sizeof(std::int32_t)) ||
        !Fits(weaponVectorSize, vectorData, sizeof(Address)) ||
        !Disjoint({vectorCount, sizeof(std::int32_t)}, {vectorData, sizeof(Address)}) ||
        !Fits(weaponSize, m_AttributeManager, attributeManagerSize) ||
        !Fits(attributeManagerSize, m_Item, itemViewSize) ||
        !Fits(itemViewSize, m_iItemDefinitionIndex, sizeof(std::uint16_t)))
        return false;

    if (m_iItemIDHigh != Unset &&
        (!Fits(itemViewSize, m_iItemIDHigh, sizeof(std::uint32_t)) ||
         !Disjoint({m_iItemIDHigh, sizeof(std::uint32_t)},
                   {m_iItemDefinitionIndex, sizeof(std::uint16_t)}))) return false;

    const std::array<Range, 4> fields{{
        {m_nFallbackPaintKit, sizeof(std::int32_t)},
        {m_flFallbackWear, sizeof(float)},
        {m_nFallbackSeed, sizeof(std::int32_t)},
        {m_nFallbackStatTrak, sizeof(std::int32_t)}
    }};
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (!Fits(weaponSize, fields[i].offset, fields[i].bytes) ||
            !Disjoint(fields[i], {m_AttributeManager, attributeManagerSize}))
            return false;
        for (std::size_t j = 0; j < i; ++j)
            if (!Disjoint(fields[i], fields[j])) return false;
    }
    return true;
}

bool ItemProfile::Valid() const noexcept {
    for (const auto& placement : placements)
        if (!std::isfinite(placement.x) || !std::isfinite(placement.y) || !std::isfinite(placement.rotation) ||
            std::fabs(placement.x) > StickerPlacement::MaxOffset || std::fabs(placement.y) > StickerPlacement::MaxOffset ||
            std::fabs(placement.rotation) > 360.0f) return false;
    for (const float scrape : stickerWear)
        if (!std::isfinite(scrape) || scrape < 0.0f || scrape > 1.0f) return false;
    const auto offsetValid = [](float value) {
        return std::isfinite(value) && std::fabs(value) <= KeychainSettings::MaxOffset;
    };
    if (!offsetValid(keychain.x) || !offsetValid(keychain.y) || !offsetValid(keychain.z) ||
        keychain.seed < 0 || keychain.seed > KeychainSettings::MaxSeed) return false;
    return paintKit >= 0 && seed >= 0 && statTrak >= -1 && statTrak <= 999999 &&
        std::isfinite(wear) && wear >= 0.0f && wear <= 1.0f;
}

ItemPropertyManager::ItemPropertyManager(ItemLayout layout, IMemory& memory, IEntityAccess& entities)
    : layout_(layout), memory_(memory), entities_(entities),
      profiles_(std::make_shared<const ProfileTable>()) {}

bool ItemPropertyManager::ReplaceProfiles(ProfileTable profiles) {
    for (const auto& entry : profiles)
        if (entry.first == 0 || !entry.second.Valid()) return false;
    auto snapshot = std::make_shared<const ProfileTable>(std::move(profiles));
    std::atomic_store_explicit(&profiles_, std::move(snapshot), std::memory_order_release);
    return true;
}

ItemPropertyManager::ApplyResult ItemPropertyManager::Apply(
    Address weapon, const ItemProfile& profile) noexcept {
    // Ordem fisica arbitraria: nao se presume que os campos sejam contiguos.
    struct Patch {
        Address address = 0;
        std::array<std::byte, 4> before{};
        std::array<std::byte, 4> after{};
    };
    std::array<Patch, 5> patches{};
    const std::size_t patchCount = layout_.m_iItemIDHigh == Unset ? 4 : 5;
    const std::array<std::size_t, 4> offsets{{
        layout_.m_nFallbackPaintKit, layout_.m_flFallbackWear,
        layout_.m_nFallbackSeed, layout_.m_nFallbackStatTrak
    }};
    const std::uint32_t fallbackItemID = 0xFFFFFFFFu;
    const std::array<const void*, 5> values{{
        &profile.paintKit, &profile.wear, &profile.seed, &profile.statTrak, &fallbackItemID
    }};
    bool changed = false;
    for (std::size_t i = 0; i < patchCount; ++i) {
        auto& patch = patches[i];
        bool addressValid = false;
        if (i < 4) addressValid = Add(weapon, offsets[i], patch.address);
        else {
            Address attributes = 0, item = 0;
            addressValid = Add(weapon, layout_.m_AttributeManager, attributes) &&
                Add(attributes, layout_.m_Item, item) && Add(item, layout_.m_iItemIDHigh, patch.address);
        }
        if (!addressValid ||
            !memory_.Writable(patch.address, patch.before.size()) ||
            !memory_.Read(patch.address, patch.before.data(), patch.before.size()))
            return ApplyResult::InvalidMemory;
        std::memcpy(patch.after.data(), values[i], patch.after.size());
        changed = changed || patch.before != patch.after;
    }
    if (!changed) return ApplyResult::Unchanged;

    // O guard do motor e necessario para a coerencia destes quatro campos.
    // Rollback e best effort; nem WriteProcessMemory nem quatro stores sao
    // uma transacao atomica perante outras threads ou falhas de mapeamento.
    const auto rollback = [&](std::size_t attempted) noexcept {
        bool restored = true;
        while (attempted != 0) {
            const auto& patch = patches[--attempted];
            const bool written = memory_.Write(patch.address, patch.before.data(), patch.before.size());
            std::array<std::byte, 4> check{};
            const bool verified = memory_.Read(patch.address, check.data(), check.size()) && check == patch.before;
            restored = written && verified && restored;
        }
        return restored ? ApplyResult::RolledBack : ApplyResult::RollbackFailed;
    };

    for (std::size_t i = 0; i < patchCount; ++i) {
        const auto& patch = patches[i];
        if (patch.before == patch.after) continue;
        if (!memory_.Write(patch.address, patch.after.data(), patch.after.size()))
            return rollback(i + 1); // Inclui a escrita que pode ter sido parcial.
    }
    for (std::size_t i = 0; i < patchCount; ++i) {
        const auto& patch = patches[i];
        std::array<std::byte, 4> check{};
        if (!memory_.Read(patch.address, check.data(), check.size()) || check != patch.after)
            return rollback(patchCount);
    }
    return ApplyResult::Updated;
}

ScanReport ItemPropertyManager::Update() {
    ScanReport report;
    if (updating_.test_and_set(std::memory_order_acquire)) {
        report.status = ScanStatus::Busy;
        return report;
    }
    UpdateScope updateScope(updating_);
    if (!layout_.Valid()) { report.status = ScanStatus::InvalidLayout; return report; }
    const auto profiles = std::atomic_load_explicit(&profiles_, std::memory_order_acquire);
    if (!entities_.BeginUpdate(layout_.schemaRevision)) {
        report.status = ScanStatus::EngineUnavailable;
        return report;
    }
    EngineScope scope(entities_);

    const auto readField = [&](Address base, std::size_t offset, auto& value) noexcept {
        Address field = 0;
        return Add(base, offset, field) && ReadValue(field, value);
    };
    Address pawn = entities_.SubjectPawn();
    if (!pawn && !ReadValue(layout_.localPlayerPointerSlot, pawn)) {
        report.status = ScanStatus::InvalidMemory;
        return report;
    }
    if (!pawn) { report.status = ScanStatus::NoLocalPlayer; return report; }
    Address services = 0;
    if (!memory_.Readable(pawn, layout_.pawnSize) ||
        !readField(pawn, layout_.m_pWeaponServices, services)) {
        report.status = ScanStatus::InvalidMemory;
        return report;
    }
    if (!services) { report.status = ScanStatus::NoWeaponServices; return report; }
    Address vector = 0;
    Address handles = 0;
    std::int32_t count = 0;
    if (!memory_.Readable(services, layout_.weaponServicesSize) ||
        !Add(services, layout_.m_hMyWeapons, vector) ||
        !readField(vector, layout_.vectorCount, count) ||
        !readField(vector, layout_.vectorData, handles)) {
        report.status = ScanStatus::InvalidMemory;
        return report;
    }
    if (count < 0 || static_cast<std::size_t>(count) > layout_.maxWeapons) {
        report.status = ScanStatus::InvalidVector;
        return report;
    }
    if (count == 0) return report;
    const auto length = static_cast<std::size_t>(count);
    if (!handles || length > std::numeric_limits<std::size_t>::max() / sizeof(WeaponHandle) ||
        !memory_.Readable(handles, length * sizeof(WeaponHandle))) {
        report.status = ScanStatus::InvalidVector;
        return report;
    }

    // Limite validado por ItemLayout::Valid. Sem alocacoes durante a varredura.
    std::array<WeaponHandle, 4096> snapshot; // sem zerar: Read preenche so `length` entradas
    if (!memory_.Read(handles, snapshot.data(), length * sizeof(WeaponHandle))) {
        report.status = ScanStatus::InvalidMemory;
        return report;
    }
    bool refreshPending = false;
    for (std::size_t i = 0; i < length; ++i) {
        ++report.handles;
        // Inclusive handles sentinela vao ao resolvedor: sua representacao e
        // responsabilidade do adaptador, nao uma constante inventada aqui.
        const Address weapon = entities_.ResolveOwnedWeapon(snapshot[i], pawn);
        Address manager = 0;
        Address item = 0;
        std::uint16_t definition = 0;
        if (!weapon || !memory_.Readable(weapon, layout_.weaponSize) ||
            !Add(weapon, layout_.m_AttributeManager, manager) ||
            !Add(manager, layout_.m_Item, item) ||
            !readField(item, layout_.m_iItemDefinitionIndex, definition) || !definition) {
            ++report.invalidEntities;
            continue;
        }
        const auto found = profiles->find(entities_.ProfileKey(definition));
        if (found == profiles->end() || !found->second.enabled) {
            ++report.skipped;
            continue;
        }
        if (!entities_.AcceptsProfile(definition, found->second)) {
            report.status = ScanStatus::IncompatiblePaintKit;
            return report;
        }
        const auto applied = Apply(weapon, found->second);
        switch (applied) {
        case ApplyResult::Updated: ++report.updated; break;
        case ApplyResult::Unchanged: ++report.unchanged; break;
        case ApplyResult::InvalidMemory: ++report.invalidEntities; break;
        case ApplyResult::RolledBack:
            report.status = ScanStatus::WriteFailedRolledBack;
            return report;
        case ApplyResult::RollbackFailed:
            report.status = ScanStatus::RollbackFailed;
            return report;
        }
        // A pending/deferred visual refresh on one weapon must not stop the scan:
        // returning here left every later weapon untouched until the next scan.
        if ((applied == ApplyResult::Updated || applied == ApplyResult::Unchanged) &&
            !entities_.OnItemPropertiesChanged(weapon, applied == ApplyResult::Updated, found->second))
            refreshPending = true;
    }
    if (refreshPending) report.status = ScanStatus::AppearanceRefreshFailed;
    return report;
}

} // namespace instrumentation
