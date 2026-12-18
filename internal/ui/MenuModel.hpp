#pragma once
// Estado e regras do menu, sem nenhuma chamada Win32: qual equipamento esta
// selecionado, o rascunho em edicao e o que acontece em cada acao do usuario.
// A janela (MenuView) so desenha este modelo e repassa cliques para ele.
#include "EquipmentCatalog.hpp"
#include "../cs2/StickerCatalog.hpp"
#include "SkinRarity.hpp"
#include "PresetStore.hpp"
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <algorithm>
#include <iterator>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace ui {

enum class Kind { Rifle, Pistol, Smg, Heavy, Utility, Knife, Glove, Agent };
struct Equipment { unsigned definition; const wchar_t* name; Kind kind; };
constexpr unsigned KnifeSlot = 42;
// Os 11 primeiros mantem a ordem anterior (indices usados por testes e pelo
// ui_preview --equip). As demais armas com acabamento no jogo vem depois,
// agrupadas por tipo; o catalogo e gerado por tools/gen_skin_catalog.py.
inline constexpr Equipment EquipmentList[] = {
    {7, L"AK-47", Kind::Rifle}, {16, L"M4A4", Kind::Rifle}, {60, L"M4A1-S", Kind::Rifle},
    {9, L"AWP", Kind::Rifle}, {4, L"Glock-18", Kind::Pistol}, {61, L"USP-S", Kind::Pistol},
    {1, L"Desert Eagle", Kind::Pistol}, {KnifeSlot, L"Faca", Kind::Knife},
    {GloveSlot, L"Luvas", Kind::Glove}, {cs2::AgentTSlot, L"Agente T", Kind::Agent},
    {cs2::AgentCTSlot, L"Agente CT", Kind::Agent},
    {32, L"P2000", Kind::Pistol}, {2, L"Dual Berettas", Kind::Pistol}, {36, L"P250", Kind::Pistol},
    {3, L"Five-SeveN", Kind::Pistol}, {30, L"Tec-9", Kind::Pistol}, {63, L"CZ75-Auto", Kind::Pistol},
    {64, L"R8 Revolver", Kind::Pistol},
    {17, L"MAC-10", Kind::Smg}, {34, L"MP9", Kind::Smg}, {33, L"MP7", Kind::Smg}, {23, L"MP5-SD", Kind::Smg},
    {24, L"UMP-45", Kind::Smg}, {19, L"P90", Kind::Smg}, {26, L"PP-Bizon", Kind::Smg},
    {10, L"FAMAS", Kind::Rifle}, {13, L"Galil AR", Kind::Rifle}, {8, L"AUG", Kind::Rifle},
    {39, L"SG 553", Kind::Rifle}, {40, L"SSG 08", Kind::Rifle}, {38, L"SCAR-20", Kind::Rifle},
    {11, L"G3SG1", Kind::Rifle},
    {35, L"Nova", Kind::Heavy}, {25, L"XM1014", Kind::Heavy}, {27, L"MAG-7", Kind::Heavy},
    {29, L"Sawed-Off", Kind::Heavy}, {14, L"M249", Kind::Heavy}, {28, L"Negev", Kind::Heavy},
    {31, L"Zeus x27", Kind::Utility},
};

// "AK-47 | Asiimov" -> "Asiimov". Sem separador, devolve o nome inteiro.
inline const wchar_t* ShortName(const cs2::CatalogSkin& skin) noexcept {
    if (IsAgentSlot(skin.weapon)) return skin.name;
    const auto* separator = std::wcsstr(skin.name, L" | ");
    return separator ? separator + 3 : skin.name;
}

inline const wchar_t* WearLabel(float wear) noexcept {
    if (wear < 0.07f) return L"Nova de F\u00e1brica";
    if (wear < 0.15f) return L"Pouco Usada";
    if (wear < 0.38f) return L"Testada em Campo";
    if (wear < 0.45f) return L"Bem Desgastada";
    return L"Veterana de Guerra";
}

struct PublishResult { bool accepted; const wchar_t* status; };
enum class Team { CT, T };

// Uma linha da lista de skins de um preset (so perfis ativos).
struct PresetEntry {
    Team team = Team::CT;
    unsigned slot = 0;
    std::wstring weapon, skin, detail;
    unsigned rarity = 0; // cor da raridade; 0 = desconhecida
};
struct StoredPreset { unsigned id = 0; Preset preset; };

class MenuModel {
public:
    // saved: perfis ja publicados, mantidos pelo dono (a DLL ou o preview).
    // publish: publica e persiste um perfil validado; atualiza `saved` se aceitar.
    using Publish = std::function<PublishResult(unsigned slot, const instrumentation::ItemProfile&)>;
    // Uma tabela de perfis por equipe (presets CT e T). Com uma so, as duas equipes a compartilham.
    MenuModel(const instrumentation::ProfileTable& saved, Publish publish, std::function<void()> stop)
        : MenuModel(saved, saved, std::move(publish), std::move(stop)) {}
    MenuModel(const instrumentation::ProfileTable& counterTerrorists, const instrumentation::ProfileTable& terrorists,
              Publish publish, std::function<void()> stop)
        : ct_(&counterTerrorists), t_(&terrorists), publish_(std::move(publish)), stop_(std::move(stop)) { SelectEquipment(0); FitSelection(); }

    // Equipamentos que a equipe pode usar no jogo. Exclusivos de T: Glock-18, Tec-9,
    // AK-47, Galil AR, SG 553, G3SG1, MAC-10, Sawed-Off e Agente T. Exclusivos de CT:
    // USP-S, P2000, Five-SeveN, M4A4, M4A1-S, FAMAS, AUG, SCAR-20, MP9, MAG-7 e Agente CT.
    static bool AvailableFor(unsigned slot, Team team) noexcept {
        switch (slot) {
        case 4: case 30: case 7: case 13: case 39: case 11: case 17: case 29: return team == Team::T;
        case 61: case 32: case 3: case 16: case 60: case 10: case 8: case 38: case 34: case 27: return team == Team::CT;
        default:
            if (slot == cs2::AgentTSlot) return team == Team::T;
            if (slot == cs2::AgentCTSlot) return team == Team::CT;
            return true;
        }
    }
    bool Available(std::size_t index) const noexcept {
        return index < std::size(EquipmentList) && AvailableFor(EquipmentList[index].definition, team_);
    }
    // Preset em edicao. Os slots de agente sao fixos na propria equipe. Se o
    // equipamento atual nao existe na nova equipe, vai para o primeiro do mesmo tipo.
    Team CurrentTeam() const noexcept { return team_; }
    void SetTeam(Team team) {
        if (team == team_) return;
        team_ = team;
        if (FitSelection()) return;
        draft_ = Saved(Slot());
    }
    // Troca para o primeiro equipamento do mesmo tipo quando o atual nao existe na equipe.
    bool FitSelection() {
        if (Available(selection_)) return false;
        std::size_t fallback = std::size(EquipmentList);
        for (std::size_t i = 0; i < std::size(EquipmentList); ++i) {
            if (!Available(i)) continue;
            if (fallback == std::size(EquipmentList)) fallback = i;
            if (EquipmentList[i].kind == EquipmentList[selection_].kind) { fallback = i; break; }
        }
        if (fallback >= std::size(EquipmentList)) return false;
        SelectEquipment(fallback);
        return true;
    }
    static Team TeamOfSlot(unsigned slot, Team current) noexcept {
        return slot == cs2::AgentTSlot ? Team::T : slot == cs2::AgentCTSlot ? Team::CT : current;
    }
    const instrumentation::ProfileTable& TableFor(unsigned slot) const noexcept {
        return TeamOfSlot(slot, team_) == Team::T ? *t_ : *ct_;
    }

    std::size_t Selection() const noexcept { return selection_; }
    const Equipment& Current() const noexcept { return EquipmentList[selection_]; }
    unsigned Slot() const noexcept { return Current().definition; }
    const instrumentation::ItemProfile& Draft() const noexcept { return draft_; }
    const std::wstring& Query() const noexcept { return query_; }
    bool Stopped() const noexcept { return stopped_; }

    instrumentation::ItemProfile Saved(unsigned slot) const {
        const auto& table = TableFor(slot);
        const auto found = table.find(static_cast<std::uint16_t>(slot));
        if (found != table.end()) return found->second;
        return Blank(slot);
    }
    // Perfil desativado de um equipamento ainda sem configuracao.
    static instrumentation::ItemProfile Blank(unsigned slot) {
        instrumentation::ItemProfile blank{false};
        if (slot == KnifeSlot) { blank.knifeDefinition = 507; blank.legacyModel = false; }
        if (slot == GloveSlot) { blank.knifeDefinition = 5030; blank.paintKit = 10038; blank.wear = 0.06f; blank.legacyModel = false; }
        return blank;
    }
    // Definicao usada no catalogo: o modelo escolhido quando o slot e a faca.
    static unsigned CatalogDefinition(unsigned slot, const instrumentation::ItemProfile& profile) noexcept {
        return slot == KnifeSlot || slot == GloveSlot ? profile.knifeDefinition : slot;
    }
    unsigned CatalogDefinition() const noexcept { return CatalogDefinition(Slot(), draft_); }
    const cs2::CatalogSkin* Skin() const noexcept { return FindEquipmentSkin(CatalogDefinition(), draft_.paintKit); }

    void SelectEquipment(std::size_t index) {
        if (index >= std::size(EquipmentList)) return;
        selection_ = index;
        draft_ = Saved(Slot());
        query_.clear();
    }
    bool SelectKnife(unsigned definition) {
        if (Slot() != KnifeSlot || !cs2::FindKnife(definition)) return false;
        draft_.knifeDefinition = static_cast<std::uint16_t>(definition);
        if (!FindEquipmentSkin(definition, draft_.paintKit)) draft_.paintKit = 0;
        FitToSkin();
        return true;
    }
    bool SelectGlove(unsigned definition) {
        if (Slot() != GloveSlot || !cs2::FindGloveModel(definition)) return false;
        draft_.knifeDefinition = static_cast<std::uint16_t>(definition);
        if (!FindEquipmentSkin(definition, draft_.paintKit)) {
            for (const auto& skin : cs2::GloveCatalog) if (skin.weapon == definition) { draft_.paintKit = skin.paint; break; }
        }
        FitToSkin();
        return true;
    }
    bool SelectSkin(int paint) {
        if (!FindEquipmentSkin(CatalogDefinition(), paint)) return false;
        draft_.paintKit = paint;
        draft_.enabled = true;   // escolher uma skin ja a ativa; "Remover" desativa
        FitToSkin();
        return true;
    }
    void SetWear(float wear) {
        if (!std::isfinite(wear)) return;
        draft_.wear = std::clamp(wear, 0.0f, 1.0f);
        FitToSkin();
    }
    // Padrao (pattern seed) do acabamento: 0 a 1000, como no jogo.
    static constexpr int MaxSeed = 1000;
    void SetSeed(int seed) noexcept { draft_.seed = std::clamp(seed, 0, MaxSeed); }
    // StatTrak: -1 desliga; 0..999999 e o contador exibido. So armas e facas.
    static constexpr int MaxStatTrak = 999999;
    bool SupportsStatTrak() const noexcept { return !IsWearableSlot(Slot()); }
    // A skin escolhida existe como StatTrak? (o jogo nao mostra o contador nas que nao existem)
    bool SkinHasStatTrak() const noexcept {
        const auto* skin = Skin();
        return SupportsStatTrak() && (!skin || cs2::HasStatTrakVersion(skin->weapon, skin->paint));
    }
    bool SetStatTrak(int count) noexcept {
        if (!SupportsStatTrak() || (count >= 0 && !SkinHasStatTrak())) return false;
        draft_.statTrak = count < 0 ? -1 : std::min(count, MaxStatTrak);
        return true;
    }
    // O contador publicado subiu por abates no jogo: o rascunho acompanha, salvo se
    // o usuario ja estiver editando o numero deste equipamento.
    void ExternalStatTrak(unsigned slot, Team team, int previous, int next) noexcept {
        if (Slot() == slot && TeamOfSlot(slot, team_) == team && draft_.statTrak == previous) draft_.statTrak = next;
    }
    void ExternalStatTrak(unsigned slot, int previous, int next) noexcept { ExternalStatTrak(slot, team_, previous, next); }
    // Adesivos: so armas de fogo (facas, luvas e agentes nao tem slots).
    bool SupportsStickers() const noexcept { return Slot() != KnifeSlot && !IsWearableSlot(Slot()); }
    bool SetSticker(std::size_t slot, std::uint32_t id) noexcept {
        if (!SupportsStickers() || slot >= draft_.stickers.size() || (id && !cs2::FindSticker(id))) return false;
        // Slot sem marcacao no modelo: o adesivo novo comeca no meio da area da arma.
        if (id && !draft_.stickers[slot] && SupportsStickerPlacement())
            draft_.placements[slot] = cs2::StickerStartPlacement(Markup(), slot);
        draft_.stickers[slot] = id;
        if (!id) { draft_.placements[slot] = {}; draft_.stickerWear[slot] = 0.0f; } // slot vazio volta ao padrao
        return true;
    }
    // Desgaste (arranhao) do adesivo do slot: 0 = novo, 1 = todo raspado. Passo de 0,01.
    bool SetStickerWear(std::size_t slot, float wear) noexcept {
        if (!SupportsStickers() || slot >= draft_.stickers.size() || !draft_.stickers[slot] || !std::isfinite(wear)) return false;
        wear = std::round(std::clamp(wear, 0.0f, 1.0f) * 100.0f) / 100.0f;
        draft_.stickerWear[slot] = wear;
        return true;
    }
    // "Atualizar material": pede ao jogo um material de arma novo (o guardado em cache pode
    // ter ficado com adesivos/desgaste antigos). Conta como mudanca ate ser aplicado.
    bool RefreshMaterial() noexcept {
        if (!SupportsStickers() || !draft_.enabled) return false;
        ++draft_.materialRevision;
        return true;
    }
    // Marcacao do modelo atual (novo ou antigo, conforme a skin); nullptr = sem dados.
    const cs2::MarkupVariant* Markup() const noexcept {
        return SupportsStickers() ? cs2::FindMarkup(Slot(), draft_.legacyModel) : nullptr;
    }
    // Slot sem posicao propria no modelo: o adesivo usa a ancora de outro slot e fica onde
    // o deslocamento mandar (ver WeaponPlacement.hpp).
    bool StickerSlotFree(std::size_t slot) const noexcept {
        const auto* markup = Markup();
        return markup && markup->stickerMask && !cs2::StickerSlotMarked(markup, slot);
    }
    // Posicao personalizada de um adesivo (toda arma com marcacao, so em slot com adesivo).
    bool SupportsStickerPlacement() const noexcept { return SupportsStickers() && ui::SupportsStickerPlacement(Slot()); }
    bool SetStickerPlacement(std::size_t slot, instrumentation::StickerPlacement placement) noexcept {
        if (!SupportsStickerPlacement() || slot >= draft_.stickers.size() || !draft_.stickers[slot] ||
            !std::isfinite(placement.x) || !std::isfinite(placement.y) || !std::isfinite(placement.rotation)) return false;
        const auto snap = [](float value, float step) { return std::round(value / step) * step; };
        const auto range = cs2::StickerOffsetRange(Markup(), slot);
        placement.x = std::clamp(snap(placement.x, 0.001f), range.minX, range.maxX);
        placement.y = std::clamp(snap(placement.y, 0.001f), range.minY, range.maxY);
        placement.rotation = std::fmod(snap(placement.rotation, 1.0f), 360.0f);
        if (placement.rotation > 180.0f) placement.rotation -= 360.0f;
        if (placement.rotation < -180.0f) placement.rotation += 360.0f;
        if (placement.x == 0.0f) placement.x = 0.0f; // sem -0
        if (placement.y == 0.0f) placement.y = 0.0f;
        if (placement.rotation == 0.0f) placement.rotation = 0.0f;
        draft_.placements[slot] = placement;
        return true;
    }
    // Chaveiro (charm): armas de fogo cujo modelo tem KeychainMarkup.
    bool SupportsKeychain() const noexcept { return SupportsStickers() && ui::SupportsKeychain(Slot()); }
    bool SetKeychain(std::uint32_t id) noexcept {
        if (!SupportsKeychain() || (id && !cs2::FindKeychain(id))) return false;
        if (!id) { draft_.keychain = {}; return true; }  // remover volta tudo ao padrao
        draft_.keychain.id = id;
        return true;
    }
    // Ponto (x, y, z) no espaco do modelo; o jogo o leva a superficie marcada mais proxima.
    // Passo de 0,05 unidade; fica dentro da caixa da marcacao (com folga).
    bool SetKeychainOffset(float x, float y, float z) noexcept {
        if (!SupportsKeychain() || !draft_.keychain.id ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
        const auto snap = [](float value) { return std::round(value / 0.05f) * 0.05f; };
        auto next = draft_.keychain;
        next.x = snap(x); next.y = snap(y); next.z = snap(z);
        draft_.keychain = cs2::ClampKeychain(cs2::FindMarkup(Slot(), draft_.legacyModel), next);
        return true;
    }
    // Move o chaveiro para o ponto vizinho do modelo (ver StepKeychain); false = fim da linha.
    bool StepKeychain(cs2::KeychainStep step) noexcept {
        if (!SupportsKeychain() || !draft_.keychain.id) return false;
        auto next = draft_.keychain;
        if (!cs2::StepKeychain(cs2::FindMarkup(Slot(), draft_.legacyModel), next, step)) return false;
        draft_.keychain = cs2::ClampKeychain(cs2::FindMarkup(Slot(), draft_.legacyModel), next);
        return true;
    }
    // Indice do ponto atual e total de pontos do modelo (para o texto do menu); -1 = padrao.
    std::pair<int, int> KeychainPointIndex() const noexcept {
        const auto* markup = SupportsKeychain() ? cs2::FindMarkup(Slot(), draft_.legacyModel) : nullptr;
        const int total = markup ? markup->keychainCount : 0;
        if (draft_.keychain.DefaultOffset()) return {-1, total};
        return {cs2::NearestKeychainPoint(markup, draft_.keychain), total};
    }
    // Chaveiros cujo nome contem a busca, em ordem alfabetica.
    static std::vector<const cs2::KeychainKit*> Keychains(const std::wstring& query) {
        // A lista completa ordenada e montada uma vez; filtrar preserva a ordem, entao nenhuma
        // busca reordena (antes: ~160 mil comparacoes por tecla digitada).
        static const std::vector<const cs2::KeychainKit*> sorted = [] {
            std::vector<const cs2::KeychainKit*> all;
            for (const auto& keychain : cs2::KeychainCatalog) all.push_back(&keychain);
            std::sort(all.begin(), all.end(), [](const cs2::KeychainKit* a, const cs2::KeychainKit* b) {
                const int order = _wcsicmp(a->name, b->name);
                return order != 0 ? order < 0 : a->id < b->id;
            });
            return all;
        }();
        const auto needle = Lower(query);
        if (needle.empty()) return sorted;
        const bool numeric = IsDigits(needle);
        std::vector<const cs2::KeychainKit*> result;
        for (const auto* keychain : sorted)
            if (ContainsNoCase(keychain->name, needle) || (numeric && IdEquals(keychain->id, needle))) result.push_back(keychain);
        return result;
    }
    // Adesivos cujo nome contem a busca (sem diferenciar maiusculas), em ordem alfabetica.
    static std::vector<const cs2::StickerKit*> Stickers(const std::wstring& query) {
        static const std::vector<const cs2::StickerKit*> sorted = [] {
            std::vector<const cs2::StickerKit*> all;
            all.reserve(std::size(cs2::StickerCatalog));
            for (const auto& sticker : cs2::StickerCatalog) all.push_back(&sticker);
            std::sort(all.begin(), all.end(), [](const cs2::StickerKit* a, const cs2::StickerKit* b) {
                const int order = _wcsicmp(a->name, b->name);
                return order != 0 ? order < 0 : a->id < b->id;
            });
            return all;
        }();
        const auto needle = Lower(query);
        if (needle.empty()) return sorted;
        const bool numeric = IsDigits(needle);
        std::vector<const cs2::StickerKit*> result;
        for (const auto* sticker : sorted)
            if (ContainsNoCase(sticker->name, needle) || (numeric && IdEquals(sticker->id, needle))) result.push_back(sticker);
        return result;
    }
    void SetEnabled(bool enabled) noexcept { draft_.enabled = enabled; }
    void SetQuery(std::wstring query) { query_ = std::move(query); }

    bool Dirty() const {
        const auto saved = Saved(Slot());
        return saved.enabled != draft_.enabled || saved.paintKit != draft_.paintKit ||
            saved.knifeDefinition != draft_.knifeDefinition || saved.seed != draft_.seed ||
            saved.statTrak != draft_.statTrak || saved.stickers != draft_.stickers || saved.placements != draft_.placements ||
            saved.stickerWear != draft_.stickerWear || saved.materialRevision != draft_.materialRevision ||
            saved.keychain != draft_.keychain ||
            std::fabs(saved.wear - draft_.wear) > 0.0005f;
    }
    // A skin deste cartao esta publicada e ativa para o equipamento atual?
    bool Applied(const cs2::CatalogSkin& skin) const {
        const auto saved = Saved(Slot());
        return saved.enabled && CatalogDefinition(Slot(), saved) == skin.weapon && saved.paintKit == skin.paint;
    }

    // Nivel de raridade para ordenar (maior = mais rara); -1 = sem raridade conhecida.
    static int RarityRank(const cs2::CatalogSkin& skin) noexcept {
        const auto* rarity = FindRarity(skin.weapon, skin.paint);
        if (!rarity) return -1;
        switch (rarity->color) {
        case 0xb0c3d9: return 0; // Consumer Grade
        case 0x5e98d9: return 1; // Industrial Grade
        case 0x4b69ff: return 2; // Mil-Spec Grade
        case 0x8847ff: return 3; // Restricted
        case 0xd32ce6: return 4; // Classified
        case 0xeb4b4b: return 5; // Covert
        case 0xe4ae39: return 6; // Contraband
        default: return -1;
        }
    }
    // Skins do equipamento atual que correspondem a busca (nome ou Paint Kit), da
    // raridade mais alta para a mais baixa e, dentro dela, em ordem alfabetica.
    // O catalogo em si fica ordenado por Paint Kit.
    std::vector<const cs2::CatalogSkin*> Skins() const {
        std::vector<const cs2::CatalogSkin*> result;
        const auto definition = CatalogDefinition();
        const auto needle = Lower(query_);
        // Chave de ordenacao (raridade, nome minusculo) calculada uma vez por skin: o
        // comparador antes recalculava a raridade e alocava dois nomes a cada comparacao.
        struct Keyed { int rank; std::wstring name; const cs2::CatalogSkin* skin; };
        std::vector<Keyed> keyed;
        ForEachEquipmentSkin([&](const cs2::CatalogSkin& skin) {
            if (skin.weapon != definition) return;
            auto name = Lower(ShortName(skin));
            if (!needle.empty() && name.find(needle) == std::wstring::npos &&
                std::to_wstring(skin.paint).find(needle) == std::wstring::npos) return;
            keyed.push_back({RarityRank(skin), std::move(name), &skin});
        });
        std::sort(keyed.begin(), keyed.end(), [](const Keyed& left, const Keyed& right) {
            if (left.rank != right.rank) return left.rank > right.rank;
            return left.name < right.name;
        });
        result.reserve(keyed.size());
        for (const auto& entry : keyed) result.push_back(entry.skin);
        return result;
    }
    std::size_t CatalogCount() const noexcept {
        std::size_t count = 0;
        ForEachEquipmentSkin([&](const cs2::CatalogSkin& skin) { count += skin.weapon == CatalogDefinition(); });
        return count;
    }

    // ---- presets -----------------------------------------------------------
    // save/erase: o dono grava e apaga no disco (podem ser nulos: so em memoria).
    using PresetSink = std::function<bool(unsigned id, const Preset&)>;
    using PresetEraser = std::function<bool(unsigned id)>;
    void SetPresets(std::vector<StoredPreset> presets, PresetSink save, PresetEraser erase) {
        presets_.clear();
        for (auto& stored : presets) {
            Sanitize(stored.preset);
            if (!stored.preset.name.empty() && stored.id) presets_.push_back(std::move(stored));
        }
        saveSink_ = std::move(save); eraseSink_ = std::move(erase);
    }
    const std::vector<StoredPreset>& Presets() const noexcept { return presets_; }
    // Guarda as skins ativas agora (CT e T) sob este nome; nome ja existente = atualiza.
    const wchar_t* SavePreset(const std::wstring& rawName) {
        const auto name = CleanPresetName(rawName);
        if (name.empty()) return L"Digite um nome para o preset.";
        Preset snapshot = Snapshot(name);
        if (snapshot.ct.empty() && snapshot.t.empty()) return L"Nenhuma skin ativa para salvar.";
        auto existing = std::find_if(presets_.begin(), presets_.end(),
            [&](const StoredPreset& stored) { return SamePresetName(stored.preset.name, name); });
        const bool update = existing != presets_.end();
        unsigned id = update ? existing->id : 1;
        if (!update) for (const auto& stored : presets_) id = std::max(id, stored.id + 1);
        if (saveSink_ && !saveSink_(id, snapshot)) return L"N\u00e3o foi poss\u00edvel salvar o preset.";
        if (update) existing->preset = std::move(snapshot);
        else presets_.push_back({id, std::move(snapshot)});
        lastSavedPreset_ = id;
        return update ? L"Preset atualizado." : L"Preset salvo.";
    }
    // Id do ultimo preset salvo ou atualizado (para a lista selecionar), 0 = nenhum.
    unsigned LastSavedPreset() const noexcept { return lastSavedPreset_; }
    // Aplica o preset ao jogo: CT e T, armas, faca, luvas e agentes. O que o preset nao
    // tem fica desativado. Uma equipe de cada vez, pelo mesmo caminho do botao Aplicar.
    const wchar_t* LoadPreset(std::size_t index) {
        if (stopped_) return L"Integra\u00e7\u00e3o parada. Reinicie o jogo para reativar.";
        if (index >= presets_.size()) return L"Preset inexistente.";
        const auto& preset = presets_[index].preset;
        const Team original = team_;
        unsigned failed = 0;
        for (const Team team : {Team::CT, Team::T}) {
            team_ = team;
            const auto& wanted = team == Team::T ? preset.t : preset.ct;
            for (const auto& equipment : EquipmentList) {
                const unsigned slot = equipment.definition;
                if (!AvailableFor(slot, team)) continue;
                const auto found = wanted.find(static_cast<std::uint16_t>(slot));
                auto next = found != wanted.end() && found->second.enabled ? found->second : Blank(slot);
                if (next.enabled) {
                    // Como Apply: o que e publicado ja vem normalizado (desgaste preso ao acabamento etc.).
                    if (!NormalizeEquipment(slot, next)) { ++failed; continue; }
                    if (const auto* skin = FindEquipmentSkin(CatalogDefinition(slot, next), next.paintKit)) next.legacyModel = skin->legacy;
                }
                if (SameProfile(Saved(slot), next)) continue;
                if (!publish_(slot, next).accepted) ++failed;
            }
        }
        team_ = original;
        draft_ = Saved(Slot());
        return failed ? L"Preset carregado, mas algumas pe\u00e7as foram recusadas." : L"Preset carregado.";
    }
    const wchar_t* DeletePreset(std::size_t index) {
        if (index >= presets_.size()) return L"Preset inexistente.";
        if (eraseSink_ && !eraseSink_(presets_[index].id)) return L"N\u00e3o foi poss\u00edvel apagar o preset.";
        presets_.erase(presets_.begin() + static_cast<std::ptrdiff_t>(index));
        return L"Preset apagado.";
    }
    // Nome do equipamento de uma linha do preset (a faca/luva mostra o modelo escolhido).
    static std::wstring PresetWeaponLabel(unsigned slot, const instrumentation::ItemProfile& profile) {
        if (slot == KnifeSlot || slot == GloveSlot) {
            if (const auto* glove = cs2::FindGloveModel(profile.knifeDefinition)) return glove->name;
            if (const auto* knife = cs2::FindKnife(profile.knifeDefinition)) {
                std::wstring label = knife->name;
                const std::wstring suffix = L" Knife";
                if (label.size() > suffix.size() && label.compare(label.size() - suffix.size(), suffix.size(), suffix) == 0)
                    label.resize(label.size() - suffix.size());
                return label;
            }
            return slot == KnifeSlot ? L"Faca" : L"Luvas";
        }
        for (const auto& equipment : EquipmentList) if (equipment.definition == slot) return equipment.name;
        return L"#" + std::to_wstring(slot);
    }
    // Skins ativas do preset na ordem do menu, CT antes de T; team = -1 todas, 0 CT, 1 T.
    static std::vector<PresetEntry> PresetEntries(const Preset& preset, int team = -1) {
        std::vector<PresetEntry> entries;
        for (const Team which : {Team::CT, Team::T}) {
            if (team >= 0 && static_cast<int>(which) != team) continue;
            const auto& table = which == Team::T ? preset.t : preset.ct;
            for (const auto& equipment : EquipmentList) {
                const auto found = table.find(static_cast<std::uint16_t>(equipment.definition));
                if (found == table.end() || !found->second.enabled) continue;
                const auto& profile = found->second;
                const auto* skin = FindEquipmentSkin(CatalogDefinition(equipment.definition, profile), profile.paintKit);
                if (!skin) continue;
                PresetEntry entry;
                entry.team = which; entry.slot = equipment.definition;
                entry.weapon = PresetWeaponLabel(equipment.definition, profile);
                entry.skin = ShortName(*skin);
                const auto* rarity = FindRarity(skin->weapon, skin->paint);
                entry.rarity = rarity ? rarity->color : 0u;
                if (!IsWearableSlot(equipment.definition)) {
                    wchar_t wear[32]{};
                    std::swprintf(wear, std::size(wear), L"%.2f", static_cast<double>(profile.wear));
                    entry.detail = wear;
                    if (profile.seed > 0) entry.detail += L" \u00b7 Padr\u00e3o " + std::to_wstring(profile.seed);
                    if (profile.statTrak >= 0) entry.detail += L" \u00b7 StatTrak";
                    std::size_t stickers = 0;
                    for (const auto sticker : profile.stickers) stickers += sticker != 0;
                    if (stickers) entry.detail += L" \u00b7 " + std::to_wstring(stickers) + (stickers == 1 ? L" adesivo" : L" adesivos");
                    if (profile.keychain.id) entry.detail += L" \u00b7 Chaveiro";
                }
                entries.push_back(std::move(entry));
            }
        }
        return entries;
    }
    static std::pair<std::size_t, std::size_t> PresetCounts(const Preset& preset) {
        return {PresetEntries(preset, 0).size(), PresetEntries(preset, 1).size()};
    }

    // Valida o rascunho e o entrega ao dono. Devolve o texto de status.
    const wchar_t* Apply() {
        if (stopped_) return L"Integra\u00e7\u00e3o parada. Reinicie o jogo para reativar.";
        auto next = draft_;
        if (!std::isfinite(next.wear) || next.wear < 0 || next.wear > 1 || next.paintKit < 0 ||
            next.seed < 0 || next.seed > MaxSeed)
            return L"Valores inv\u00e1lidos: desgaste entre 0 e 1; padr\u00e3o entre 0 e 1000.";
        if (next.enabled && !NormalizeEquipment(Slot(), next))
            return L"Skin incompat\u00edvel. Escolha uma skin da lista desta arma.";
        if (const auto* skin = FindEquipmentSkin(CatalogDefinition(Slot(), next), next.paintKit)) next.legacyModel = skin->legacy;
        const auto result = publish_(Slot(), next);
        if (result.accepted) draft_ = Saved(Slot());
        return result.status;
    }
    void Stop() {
        if (stopped_) return;
        stopped_ = true;
        if (stop_) stop_();
    }

private:
    static bool SameProfile(const instrumentation::ItemProfile& a, const instrumentation::ItemProfile& b) noexcept {
        if (!a.enabled && !b.enabled) return true;
        return a.enabled == b.enabled && a.paintKit == b.paintKit && a.knifeDefinition == b.knifeDefinition &&
            a.seed == b.seed && a.statTrak == b.statTrak && a.stickers == b.stickers && a.placements == b.placements &&
            a.stickerWear == b.stickerWear && a.keychain == b.keychain && std::fabs(a.wear - b.wear) <= 0.0005f;
    }
    // Skins ativas das duas equipes, como estao publicadas agora.
    Preset Snapshot(const std::wstring& name) const {
        Preset preset;
        preset.name = name;
        for (const Team team : {Team::CT, Team::T}) {
            const auto& table = team == Team::T ? *t_ : *ct_;
            for (const auto& equipment : EquipmentList) {
                const unsigned slot = equipment.definition;
                if (!AvailableFor(slot, team)) continue;
                const auto found = table.find(static_cast<std::uint16_t>(slot));
                if (found == table.end() || !found->second.enabled) continue;
                if (!FindEquipmentSkin(CatalogDefinition(slot, found->second), found->second.paintKit)) continue;
                (team == Team::T ? preset.t : preset.ct)[static_cast<std::uint16_t>(slot)] = found->second;
            }
        }
        return preset;
    }
    // Presets vindos do disco: so equipamentos da equipe, perfis ativos e validos.
    static void Sanitize(Preset& preset) {
        for (const Team team : {Team::CT, Team::T}) {
            auto& table = team == Team::T ? preset.t : preset.ct;
            for (auto entry = table.begin(); entry != table.end();) {
                const unsigned slot = entry->first;
                bool keep = entry->second.enabled && AvailableFor(slot, team) &&
                    std::any_of(std::begin(EquipmentList), std::end(EquipmentList),
                                [&](const Equipment& equipment) { return equipment.definition == slot; });
                if (keep) keep = NormalizeEquipment(slot, entry->second) &&
                    FindEquipmentSkin(CatalogDefinition(slot, entry->second), entry->second.paintKit) != nullptr;
                if (keep) {
                    if (const auto* skin = FindEquipmentSkin(CatalogDefinition(slot, entry->second), entry->second.paintKit))
                        entry->second.legacyModel = skin->legacy;
                    ++entry;
                } else entry = table.erase(entry);
            }
        }
    }
    void FitToSkin() noexcept {
        if (const auto* skin = Skin()) {
            draft_.legacyModel = skin->legacy;
            draft_.wear = std::clamp(draft_.wear, skin->minWear, skin->maxWear);
            if (!cs2::HasStatTrakVersion(skin->weapon, skin->paint)) draft_.statTrak = -1;
        }
    }
    static std::wstring Lower(std::wstring text) {
        for (auto& character : text) character = static_cast<wchar_t>(std::towlower(character));
        return text;
    }
    // `needle` ja em minusculas; equivale a Lower(haystack).find(needle) sem alocar.
    static bool ContainsNoCase(const wchar_t* haystack, const std::wstring& needle) noexcept {
        const std::size_t length = needle.size();
        for (; *haystack; ++haystack) {
            std::size_t i = 0;
            while (i < length && haystack[i] && static_cast<wchar_t>(std::towlower(haystack[i])) == needle[i]) ++i;
            if (i == length) return true;
            if (!haystack[i]) return false; // resto menor que a busca
        }
        return length == 0;
    }
    static bool IsDigits(const std::wstring& text) noexcept {
        for (const auto character : text) if (character < L'0' || character > L'9') return false;
        return !text.empty();
    }
    // Equivale a std::to_wstring(id) == needle sem alocar.
    static bool IdEquals(std::uint32_t id, const std::wstring& needle) noexcept {
        wchar_t digits[16]{};
        std::swprintf(digits, std::size(digits), L"%u", id);
        return needle == digits;
    }

    const instrumentation::ProfileTable* ct_;
    const instrumentation::ProfileTable* t_;
    Team team_ = Team::CT;
    Publish publish_;
    std::function<void()> stop_;
    std::size_t selection_ = 0;
    instrumentation::ItemProfile draft_;
    std::wstring query_;
    bool stopped_ = false;
    std::vector<StoredPreset> presets_;
    PresetSink saveSink_;
    PresetEraser eraseSink_;
    unsigned lastSavedPreset_ = 0;
};

} // namespace ui
