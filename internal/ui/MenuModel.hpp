#pragma once
// Estado e regras do menu, sem nenhuma chamada Win32: qual equipamento esta
// selecionado, o rascunho em edicao e o que acontece em cada acao do usuario.
// A janela (MenuView) so desenha este modelo e repassa cliques para ele.
#include "EquipmentCatalog.hpp"
#include "../cs2/StickerCatalog.hpp"
#include "SkinRarity.hpp"
#include <cmath>
#include <cwchar>
#include <cwctype>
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
        if (!id) draft_.placements[slot] = {}; // slot vazio volta para a posicao padrao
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
        std::vector<const cs2::KeychainKit*> result;
        const auto needle = Lower(query);
        for (const auto& keychain : cs2::KeychainCatalog)
            if (needle.empty() || Lower(keychain.name).find(needle) != std::wstring::npos ||
                std::to_wstring(keychain.id) == needle) result.push_back(&keychain);
        std::sort(result.begin(), result.end(), [](const cs2::KeychainKit* a, const cs2::KeychainKit* b) {
            const int order = _wcsicmp(a->name, b->name);
            return order != 0 ? order < 0 : a->id < b->id;
        });
        return result;
    }
    // Adesivos cujo nome contem a busca (sem diferenciar maiusculas), em ordem alfabetica.
    static std::vector<const cs2::StickerKit*> Stickers(const std::wstring& query) {
        std::vector<const cs2::StickerKit*> result;
        const auto needle = Lower(query);
        for (const auto& sticker : cs2::StickerCatalog)
            if (needle.empty() || Lower(sticker.name).find(needle) != std::wstring::npos ||
                std::to_wstring(sticker.id) == needle) result.push_back(&sticker);
        std::sort(result.begin(), result.end(), [](const cs2::StickerKit* a, const cs2::StickerKit* b) {
            const int order = _wcsicmp(a->name, b->name);
            return order != 0 ? order < 0 : a->id < b->id;
        });
        return result;
    }
    void SetEnabled(bool enabled) noexcept { draft_.enabled = enabled; }
    void SetQuery(std::wstring query) { query_ = std::move(query); }

    bool Dirty() const {
        const auto saved = Saved(Slot());
        return saved.enabled != draft_.enabled || saved.paintKit != draft_.paintKit ||
            saved.knifeDefinition != draft_.knifeDefinition || saved.seed != draft_.seed ||
            saved.statTrak != draft_.statTrak || saved.stickers != draft_.stickers || saved.placements != draft_.placements ||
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
        ForEachEquipmentSkin([&](const cs2::CatalogSkin& skin) {
            if (skin.weapon != definition) return;
            if (!needle.empty() && Lower(ShortName(skin)).find(needle) == std::wstring::npos &&
                std::to_wstring(skin.paint).find(needle) == std::wstring::npos) return;
            result.push_back(&skin);
        });
        std::sort(result.begin(), result.end(), [](const cs2::CatalogSkin* left, const cs2::CatalogSkin* right) {
            const int a = RarityRank(*left), b = RarityRank(*right);
            if (a != b) return a > b;
            return Lower(ShortName(*left)) < Lower(ShortName(*right));
        });
        return result;
    }
    std::size_t CatalogCount() const noexcept {
        std::size_t count = 0;
        ForEachEquipmentSkin([&](const cs2::CatalogSkin& skin) { count += skin.weapon == CatalogDefinition(); });
        return count;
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

    const instrumentation::ProfileTable* ct_;
    const instrumentation::ProfileTable* t_;
    Team team_ = Team::CT;
    Publish publish_;
    std::function<void()> stop_;
    std::size_t selection_ = 0;
    instrumentation::ItemProfile draft_;
    std::wstring query_;
    bool stopped_ = false;
};

} // namespace ui
