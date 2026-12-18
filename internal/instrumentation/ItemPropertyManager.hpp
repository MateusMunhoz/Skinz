#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <type_traits>

namespace instrumentation {

using Address = std::uintptr_t;
using WeaponHandle = std::uint32_t;
constexpr std::size_t Unset = std::numeric_limits<std::size_t>::max();

// Todos os deslocamentos e tamanhos precisam corresponder ao schema/ABI ativo.
// AttributeManager e Item sao subobjetos EMBUTIDOS, nao campos de ponteiro.
// Os quatro fallbacks pertencem a C_EconEntity, nao a C_EconItemView.
struct ItemLayout {
    std::uint64_t schemaRevision = 0;
    Address localPlayerPointerSlot = 0;
    std::size_t pawnSize = 0;
    std::size_t weaponServicesSize = 0;
    std::size_t weaponSize = 0;
    std::size_t attributeManagerSize = 0;
    std::size_t itemViewSize = 0;

    std::size_t m_pWeaponServices = Unset;
    std::size_t m_hMyWeapons = Unset;
    std::size_t weaponVectorSize = 0;
    std::size_t vectorCount = Unset; // int32, relativo a m_hMyWeapons.
    std::size_t vectorData = Unset;  // WeaponHandle*, relativo ao vetor.
    std::size_t maxWeapons = 128;

    std::size_t m_AttributeManager = Unset;
    std::size_t m_Item = Unset;
    std::size_t m_iItemDefinitionIndex = Unset; // uint16.
    std::size_t m_nFallbackPaintKit = Unset;    // int32, relativo a arma.
    std::size_t m_flFallbackWear = Unset;       // float32, relativo a arma.
    std::size_t m_nFallbackSeed = Unset;        // int32, relativo a arma.
    std::size_t m_nFallbackStatTrak = Unset;    // int32, relativo a arma.
    std::size_t m_iItemIDHigh = Unset;          // optional uint32, relativo ao item.

    bool Valid() const noexcept;
};

// Custom sticker placement for one slot, added by the game to the slot's default position
// from the model (StickerMarkup): offsets in the markup's Offset units, rotation in degrees
// (the builder scales the "sticker slot N rotation" attribute by 1/360). All zero = default.
struct StickerPlacement {
    float x = 0.0f, y = 0.0f, rotation = 0.0f;
    static constexpr float MaxOffset = 1.0f;
    bool Default() const noexcept { return x == 0.0f && y == 0.0f && rotation == 0.0f; }
    bool operator==(const StickerPlacement& other) const noexcept {
        return x == other.x && y == other.y && rotation == other.rotation;
    }
    bool operator!=(const StickerPlacement& other) const noexcept { return !(*this == other); }
};

// Chaveiro (charm) do slot 0: "keychain slot 0 id/seed/offset x/y/z" (atributos 299, 306,
// 300-302). O jogo leva o ponto (x, y, z) do espaco do modelo para a superficie de
// KeychainMarkup mais proxima (client.dll 0x78B990); 0, 0, 0 = posicao padrao do jogo.
struct KeychainSettings {
    std::uint32_t id = 0;   // 0 = sem chaveiro
    std::int32_t seed = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    static constexpr float MaxOffset = 64.0f;
    static constexpr std::int32_t MaxSeed = 100000;
    bool DefaultOffset() const noexcept { return x == 0.0f && y == 0.0f && z == 0.0f; }
    bool operator==(const KeychainSettings& other) const noexcept {
        return id == other.id && seed == other.seed && x == other.x && y == other.y && z == other.z;
    }
    bool operator!=(const KeychainSettings& other) const noexcept { return !(*this == other); }
};

struct ItemProfile {
    bool enabled = true;
    std::int32_t paintKit = 0;
    float wear = 0.01f;
    std::int32_t seed = 0;
    std::int32_t statTrak = -1;              // -1 = sem StatTrak; >= 0 = contador exibido
    bool legacyModel = true;
    std::uint16_t knifeDefinition = 0;
    static constexpr std::size_t StickerSlots = 5;
    std::array<std::uint32_t, StickerSlots> stickers{}; // sticker kit por slot; 0 = vazio
    std::array<StickerPlacement, StickerSlots> placements{}; // posicao personalizada por slot
    // Desgaste (arranhao) de cada adesivo: "sticker slot N wear", 0 = novo, 1 = todo raspado.
    std::array<float, StickerSlots> stickerWear{};
    // So em memoria (nunca salvo): cada "Atualizar material" soma 1 e o jogo monta um
    // material de arma novo, sem reaproveitar o guardado em cache.
    std::uint32_t materialRevision = 0;
    KeychainSettings keychain{};
    bool CustomPlacement() const noexcept {
        for (std::size_t slot = 0; slot < StickerSlots; ++slot)
            if (stickers[slot] && !placements[slot].Default()) return true;
        return false;
    }
    bool Valid() const noexcept;
};

using ProfileTable = std::map<std::uint16_t, ItemProfile>;

class IMemory {
public:
    virtual ~IMemory() = default;
    virtual bool Readable(Address address, std::size_t bytes) const noexcept = 0;
    virtual bool Writable(Address address, std::size_t bytes) const noexcept = 0;
    // false pode significar transferencia parcial. Write nao promete atomicidade.
    virtual bool Read(Address source, void* destination, std::size_t bytes) const noexcept = 0;
    virtual bool Write(Address destination, const void* source, std::size_t bytes) noexcept = 0;
};

class IEntityAccess {
public:
    virtual ~IEntityAccess() = default;

    // O adaptador do motor deve conferir a revisao e garantir, ate EndUpdate:
    // - execucao na thread/fase correta;
    // - estabilidade de pawn, servicos, vetor e entidades;
    // - ausencia de escrita concorrente nos campos modificados.
    // Se nao puder estabelecer essas garantias, deve retornar false.
    // Um mutex exclusivo deste modulo NAO substitui esse contrato.
    virtual bool BeginUpdate(std::uint64_t schemaRevision) noexcept = 0;
    virtual void EndUpdate() noexcept = 0;

    // Resolver pelo handle COMPLETO (indice + serial/geracao), validar classe
    // C_EconEntity/arma e propriedade pelo pawn. Retornar zero se invalido.
    // Mascarar somente o indice pode resolver uma entidade reciclada.
    virtual Address ResolveOwnedWeapon(WeaponHandle handle, Address pawn) noexcept = 0;
    // Pawn a cosmeticos quando nao e o do ponteiro de jogador local (demo); 0 = usar o ponteiro.
    virtual Address SubjectPawn() noexcept { return 0; }
    virtual bool AcceptsProfile(std::uint16_t, const ItemProfile&) const noexcept { return true; }
    virtual std::uint16_t ProfileKey(std::uint16_t definition) const noexcept { return definition; }
    // Called under the same engine guard after verified writes (or for retry).
    // Failure preserves the written values and reports a pending visual update.
    virtual bool OnItemPropertiesChanged(Address, bool, const ItemProfile&) noexcept { return true; }
};

enum class ScanStatus {
    Completed,
    InvalidLayout,
    Busy,
    EngineUnavailable,
    NoLocalPlayer,
    NoWeaponServices,
    InvalidMemory,
    InvalidVector,
    WriteFailedRolledBack,
    RollbackFailed,
    AppearanceRefreshFailed,
    IncompatiblePaintKit
};

struct ScanReport {
    ScanStatus status = ScanStatus::Completed;
    std::size_t handles = 0;
    std::size_t updated = 0;
    std::size_t unchanged = 0;
    std::size_t skipped = 0;
    std::size_t invalidEntities = 0;
};

class ItemPropertyManager final {
public:
    // memory e entities precisam sobreviver ao manager e a todas as chamadas.
    ItemPropertyManager(ItemLayout layout, IMemory& memory, IEntityAccess& entities);
    ItemPropertyManager(const ItemPropertyManager&) = delete;
    ItemPropertyManager& operator=(const ItemPropertyManager&) = delete;

    // Publicacao atomica de um snapshot. Pode ser chamada pela thread de UI.
    // Perfil invalido rejeita a tabela inteira e preserva o snapshot anterior.
    // Falha de alocacao propaga std::bad_alloc, preservando o snapshot anterior.
    bool ReplaceProfiles(ProfileTable profiles);

    // Chamar pela integracao do motor; nao executar em DllMain.
    // Nao instala hooks, nao altera protecoes e nao dispara rebuild visual.
    ScanReport Update();

private:
    enum class ApplyResult { Updated, Unchanged, InvalidMemory, RolledBack, RollbackFailed };
    ApplyResult Apply(Address weapon, const ItemProfile& profile) noexcept;

    template<class T>
    bool ReadValue(Address address, T& value) const noexcept {
        static_assert(std::is_trivially_copyable_v<T>);
        return memory_.Read(address, &value, sizeof(T));
    }

    ItemLayout layout_;
    IMemory& memory_;
    IEntityAccess& entities_;
    std::shared_ptr<const ProfileTable> profiles_;
    std::atomic_flag updating_ = ATOMIC_FLAG_INIT;
};

} // namespace instrumentation
