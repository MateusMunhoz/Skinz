#include "MenuModel.hpp"
#include <iostream>
#include <stdexcept>
namespace {
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
}
int main() try {
    instrumentation::ProfileTable saved;
    unsigned publications = 0, stops = 0;
    bool accept = true;
    ui::MenuModel menu(saved, [&](unsigned slot, const instrumentation::ItemProfile& profile) {
        ++publications;
        if (accept) saved[static_cast<std::uint16_t>(slot)] = profile;
        return ui::PublishResult{accept, accept ? L"saved" : L"rejected"};
    }, [&] { ++stops; });
    // O preset inicial e CT: a AK-47 (indice 0) nao existe nele, entao comeca no primeiro rifle CT.
    Check(menu.Available(menu.Selection()) && menu.Current().kind == ui::Kind::Rifle && menu.Slot() != 7 && !menu.Draft().enabled && !menu.Dirty(), "Default profile is unexpectedly active/dirty");
    menu.SelectEquipment(6);
    Check(menu.SelectSkin(37) && !menu.SelectSkin(36), "Deagle accepts incompatible paint");
    Check(menu.Draft().enabled, "Picking a skin did not activate it");
    menu.SetWear(1.0f);
    Check(menu.Draft().wear == 0.08f && !menu.Draft().legacyModel && saved.empty() && menu.Dirty(),
          "Draft changed live settings or ignored metadata");
    Check(std::wcscmp(menu.Apply(), L"saved") == 0 && publications == 1 && !menu.Dirty(), "Apply failed to publish clean snapshot");
    Check(saved[1].paintKit == 37 && saved[1].enabled, "Published wrong equipment/profile");
    const auto* blaze = cs2::FindSkin(1, 37);
    Check(blaze && menu.Applied(*blaze), "Published skin not marked active");
    menu.SetEnabled(false); menu.Apply();   // "Remover"
    Check(!saved[1].enabled && !menu.Applied(*blaze), "Disable failed to publish");
    menu.SelectSkin(37);
    Check(menu.Draft().enabled && menu.Dirty(), "Picking the removed skin again did not reactivate it");
    menu.SetEnabled(false);
    accept = false;
    menu.SelectSkin(527); menu.SetEnabled(true);
    Check(std::wcscmp(menu.Apply(), L"rejected") == 0 && saved[1].paintKit == 37 && menu.Dirty(), "Rejected profile replaced saved values");
    accept = true;
    menu.SelectEquipment(7);
    Check(menu.SelectKnife(507) && menu.SelectSkin(419) && !menu.SelectKnife(502), "Knife selection failed");
    menu.SetEnabled(true); menu.SetWear(0.5f);
    Check(menu.Draft().knifeDefinition == 507 && menu.Draft().wear == 0.08f, "Knife draft not clamped");
    // Doppler knives only exist as FN/MW in the game (wear_remap 0.00-0.08): a
    // Field-Tested Talon Doppler must be impossible from the menu, the INI or Apply.
    {
        const auto* talonDoppler = cs2::FindSkin(523, 852);
        Check(talonDoppler && talonDoppler->minWear == 0.0f && talonDoppler->maxWear == 0.08f, "Talon Doppler wear range is not FN/MW only");
        Check(menu.SelectKnife(523) && menu.SelectSkin(852), "Talon Doppler missing");
        menu.SetWear(0.25f);
        Check(menu.Draft().wear == 0.08f, "Field-Tested Talon Doppler accepted");
        instrumentation::ItemProfile fromIni{true, 852, 0.25f, 0, -1, false, 523};
        Check(ui::NormalizeEquipment(ui::KnifeSlot, fromIni) && fromIni.wear == 0.08f, "Field-Tested Talon Doppler loaded from the INI");
        Check(menu.SelectKnife(507) && menu.SelectSkin(419), "Returning to the Karambit failed");
        menu.SetWear(0.5f);
    }
    menu.SetQuery(L"dOpPlEr");
    const auto matches = menu.Skins();
    Check(!matches.empty(), "Case-insensitive search failed");
    for (const auto* skin : matches) Check(skin->weapon == 507, "Search crossed weapon boundaries");
    menu.SetQuery(L"419");
    Check(menu.Skins().size() == 1 && menu.Skins()[0]->paint == 419, "Paint ID search failed");
    menu.Apply();
    Check(saved[42].knifeDefinition == 507 && saved[42].paintKit == 419 && !menu.Dirty(), "Knife profile not published");
    menu.SelectEquipment(6); menu.SelectSkin(527); menu.SetWear(0.2f);
    menu.SelectEquipment(7); menu.SelectEquipment(6);
    Check(menu.Draft().paintKit == 37 && !menu.Dirty(), "Switching equipment changed published settings");
    const auto beforeStop = publications;
    menu.SelectEquipment(8);
    Check(menu.SelectGlove(5030) && menu.SelectSkin(10038) && !menu.SelectSkin(419), "Glove compatibility filtering failed");
    menu.SetWear(0); menu.SetEnabled(true); menu.Apply();
    Check(saved[ui::GloveSlot].knifeDefinition == 5030 && saved[ui::GloveSlot].wear == 0.06f,
          "Glove profile was not clamped/published separately");
    menu.SelectEquipment(9);
    Check(menu.SelectSkin(4613), "T agent missing from catalog");
    menu.SetEnabled(true); menu.Apply();
    Check(saved[cs2::AgentTSlot].paintKit == 4613 && saved[cs2::AgentTSlot].wear == 0, "T agent profile not published");
    menu.SelectEquipment(10);
    Check(!menu.SelectSkin(4613), "T agent was accepted for CT");
    // Catalogo gerado de pak01 (tools/gen_skin_catalog.py): toda arma do menu tem
    // acabamentos, a tabela segue ordenada para a busca binaria, e entradas novas
    // carregam o modelo/desgaste do jogo.
    for (std::size_t i = 0; i < std::size(ui::EquipmentList); ++i) {
        const auto slot = ui::EquipmentList[i].definition;
        if (slot == ui::KnifeSlot || ui::IsWearableSlot(slot)) continue;
        menu.SelectEquipment(i);
        Check(!menu.Skins().empty(), "A gun in the equipment list has no finishes");
    }
    // Grade ordenada por raridade (mais rara primeiro) e, empatando, por nome.
    menu.SelectEquipment(0);
    {
        const auto skins = menu.Skins();
        Check(skins.size() > 10, "AK-47 grid unexpectedly small");
        for (std::size_t i = 1; i < skins.size(); ++i)
            Check(ui::MenuModel::RarityRank(*skins[i - 1]) >= ui::MenuModel::RarityRank(*skins[i]), "Grid not sorted by rarity");
        Check(ui::MenuModel::RarityRank(*skins.front()) >= 5, "Rarest AK-47 skins do not come first");
    }
    for (std::size_t i = 1; i < std::size(cs2::SkinCatalog); ++i) {
        const auto& a = cs2::SkinCatalog[i - 1]; const auto& b = cs2::SkinCatalog[i];
        Check(a.weapon < b.weapon || (a.weapon == b.weapon && a.paint < b.paint), "Skin catalog is not sorted/unique");
    }
    const auto* randomAccess = cs2::FindSkin(1, 779);
    const auto* berettas = cs2::FindSkin(2, 28);
    const auto* newDdpat = cs2::FindSkin(507, 1478);
    const auto* oldDdpat = cs2::FindSkin(507, 5);
    Check(randomAccess && randomAccess->legacy && randomAccess->maxWear == 0.5f, "Deagle Random Access missing or wrong");
    Check(berettas && !berettas->legacy && berettas->maxWear == 0.08f, "Dual Berettas Anodized Navy missing or wrong");
    Check(newDdpat && !newDdpat->legacy && oldDdpat && oldDdpat->legacy, "New knife-model finish not distinct from legacy one");
    // Padrao (seed): limitado a 0..1000, marca o rascunho como alterado e e publicado.
    menu.SelectEquipment(0);
    Check(menu.SelectSkin(282), "AK-47 Redline missing");
    menu.SetSeed(5000); Check(menu.Draft().seed == ui::MenuModel::MaxSeed, "Seed above 1000 accepted");
    menu.SetSeed(-3); Check(menu.Draft().seed == 0, "Negative seed accepted");
    menu.SetSeed(661); menu.SetEnabled(true);
    Check(menu.Dirty(), "Seed change not marked dirty");
    menu.Apply();
    Check(saved[7].seed == 661 && !menu.Dirty(), "Seed not published");
    menu.SelectEquipment(1); menu.SelectEquipment(0);
    Check(menu.Draft().seed == 661, "Seed lost when switching equipment");
    // StatTrak e adesivos: limites, slots validos e publicacao junto com o perfil.
    Check(menu.SetStatTrak(1337) && menu.Draft().statTrak == 1337 && menu.Dirty(), "StatTrak not set");
    menu.SetStatTrak(5000000); Check(menu.Draft().statTrak == ui::MenuModel::MaxStatTrak, "StatTrak above limit accepted");
    menu.SetStatTrak(-7); Check(menu.Draft().statTrak == -1, "Negative StatTrak did not disable it");
    menu.SetStatTrak(42);
    Check(menu.SetSticker(0, 37) && menu.SetSticker(4, 103) && !menu.SetSticker(5, 37) && !menu.SetSticker(1, 0xFFFFFFF0u),
          "Sticker slot/id validation failed");
    menu.Apply();
    Check(saved[7].statTrak == 42 && saved[7].stickers[0] == 37 && saved[7].stickers[4] == 103 && saved[7].stickers[1] == 0 &&
          !menu.Dirty(), "StatTrak/stickers not published");
    Check(!ui::MenuModel::Stickers(L"howling dawn").empty() && ui::MenuModel::Stickers(L"howling dawn")[0]->id == 103,
          "Sticker search failed");
    // Posicao do adesivo: limites da marcacao do modelo, slot vazio recusado, publicada e
    // zerada ao remover. Redline usa o modelo antigo da AK: slots 0..3 marcados, 4 livre.
    Check(menu.SupportsStickerPlacement(), "AK must support sticker placement");
    Check(!menu.SetStickerPlacement(1, {0.1f, 0, 0}), "Placement accepted on an empty slot");
    Check(menu.SetStickerPlacement(0, {0.0504f, -5.0f, 200.0f}) && menu.Dirty(), "Placement not set");
    {
        // y: a area marcada da AK antiga vai ate -0,4677 e o slot 0 fica em -0,438.
        const auto& placement = menu.Draft().placements[0];
        const auto range = cs2::StickerOffsetRange(menu.Markup(), 0);
        Check(std::fabs(placement.x - 0.05f) < 1e-6f && std::fabs(placement.y - range.minY) < 0.001f &&
              range.minY > -0.04f && range.minY < -0.02f && placement.rotation == -160.0f,
              "Placement not snapped/clamped to the model area/wrapped");
    }
    menu.Apply();
    Check(saved[7].placements[0] == menu.Draft().placements[0] && !menu.Dirty(), "Placement not published");
    menu.SetSticker(0, 0);
    Check(menu.Draft().placements[0].Default(), "Removing a sticker kept its placement");
    menu.SetSticker(0, 37); menu.Apply();
    // O 5o slot da AK nao tem marcacao: e livre e comecou no meio da area (nao na ancora).
    Check(menu.StickerSlotFree(4) && !menu.StickerSlotFree(3) && !saved[7].placements[4].Default(),
          "AK slot 5 not free or started on top of its anchor");
    // Raspado por slot: so em slot com adesivo, preso em 0..1 com passo de 0,01, publicado e
    // zerado ao remover o adesivo. "Atualizar material" soma uma revisao e conta como mudanca.
    Check(!menu.SetStickerWear(1, 0.5f) && !menu.SetStickerWear(9, 0.5f), "Scrape accepted on an empty/invalid slot");
    Check(menu.SetStickerWear(0, 0.456f) && std::fabs(menu.Draft().stickerWear[0] - 0.46f) < 0.0001f && menu.Dirty(),
          "Scrape not set or not snapped to 0.01");
    menu.SetStickerWear(0, 7.0f);
    Check(menu.Draft().stickerWear[0] == 1.0f && !menu.SetStickerWear(0, std::nanf("")), "Scrape not clamped to 0..1");
    menu.SetStickerWear(0, 0.5f); menu.Apply();
    Check(saved[7].stickerWear[0] == 0.5f && saved[7].stickerWear[2] == 0.0f && !menu.Dirty(), "Scrape not published per slot");
    const auto revision = saved[7].materialRevision;
    Check(!menu.Dirty() && menu.RefreshMaterial() && menu.Dirty(), "Update material did not mark the draft as changed");
    menu.Apply();
    Check(saved[7].materialRevision == revision + 1 && saved[7].stickerWear[0] == 0.5f && !menu.Dirty(),
          "Update material revision not published");
    menu.SetSticker(0, 0);
    Check(menu.Draft().stickerWear[0] == 0.0f, "Removing a sticker kept its scrape");
    menu.SetSticker(0, 37); menu.Apply();
    // Outras armas tambem: M4A4 (antigo, 7 slots marcados) e Glock.
    menu.SelectEquipment(1);
    Check(menu.SupportsStickerPlacement() && menu.SelectSkin(309) && menu.SetSticker(0, 37) &&
          menu.SetStickerPlacement(0, {0.02f, 0.01f, 30.0f}), "Placement refused on the M4A4");
    Check(menu.Draft().legacyModel && !menu.StickerSlotFree(4), "M4A4 legacy slot 5 should be marked");
    menu.SelectEquipment(0);
    // Skin sem versao StatTrak (AK-47 Safari Mesh, de colecao): o toggle recusa e a troca desliga.
    menu.SelectEquipment(0);
    Check(menu.SelectSkin(282) && menu.SetStatTrak(5) && menu.Draft().statTrak == 5, "StatTrak refused on Redline");
    Check(menu.SelectSkin(72) && menu.Draft().statTrak == -1 && !menu.SkinHasStatTrak() && !menu.SetStatTrak(5),
          "StatTrak kept or accepted on a skin without a StatTrak version");
    Check(menu.SetStatTrak(-1), "Disabling StatTrak refused");
    // Abates contados no jogo: o rascunho acompanha, salvo se o numero esta sendo editado.
    menu.SelectSkin(282); menu.SetStatTrak(10);
    menu.ExternalStatTrak(7, 10, 12); Check(menu.Draft().statTrak == 12, "Draft did not follow counted kills");
    menu.SetStatTrak(99);
    menu.ExternalStatTrak(7, 12, 13); Check(menu.Draft().statTrak == 99, "Counted kills overwrote the user's edit");
    menu.ExternalStatTrak(1, 99, 100); Check(menu.Draft().statTrak == 99, "Kills for another weapon changed this draft");
    menu.SetStatTrak(-1);
    menu.SelectSkin(282);
    menu.SelectEquipment(7);
    Check(!menu.SetSticker(0, 37) && menu.SetStatTrak(10), "Knife accepted stickers or refused StatTrak");
    menu.SelectEquipment(8);
    Check(!menu.SetStatTrak(10) && !menu.SetSticker(0, 37), "Gloves accepted StatTrak/stickers");
    Check(!menu.SupportsKeychain() && !menu.SetKeychain(1), "Gloves accepted a keychain");
    menu.SelectEquipment(7);
    Check(!menu.SupportsKeychain() && !menu.SetKeychain(1), "Knife accepted a keychain");
    // Chaveiro na AK: id do catalogo, posicao presa na marcacao, publicado e removido.
    menu.SelectEquipment(0);
    menu.SelectSkin(282); menu.SetEnabled(true);
    Check(menu.SupportsKeychain() && !menu.SetKeychainOffset(1, 0, 0), "Keychain offset accepted without a keychain");
    Check(!menu.SetKeychain(0xFFFFFF) && menu.SetKeychain(1) && menu.Draft().keychain.id == 1 && menu.Dirty(),
          "Keychain id validation failed");
    Check(menu.SetKeychainOffset(2.03f, 500.0f, -500.0f), "Keychain offset refused");
    {
        const auto& keychain = menu.Draft().keychain;
        const auto box = cs2::KeychainOffsetRange(cs2::FindMarkup(7, menu.Draft().legacyModel));
        Check(std::fabs(keychain.x - 2.05f) < 1e-4f && keychain.y == box.max[1] && keychain.z == box.min[2] &&
              box.max[1] < 5.0f && box.min[2] > -5.0f, "Keychain offset not snapped/clamped to the model");
    }
    menu.Apply();
    Check(saved[7].keychain == menu.Draft().keychain && saved[7].keychain.id == 1 && !menu.Dirty(), "Keychain not published");
    // Botoes: ponto a ponto do modelo; Padrao volta a 0, 0, 0.
    Check(menu.SetKeychainOffset(0, 0, 0) && menu.StepKeychain(cs2::KeychainStep::Forward) &&
          !menu.Draft().keychain.DefaultOffset() && menu.KeychainPointIndex().first >= 0 &&
          menu.KeychainPointIndex().second > 20, "Keychain step did not land on a model point");
    Check(menu.SetKeychainOffset(0, 0, 0) && menu.KeychainPointIndex().first == -1, "Keychain reset not at default");
    Check(!ui::MenuModel::Keychains(L"bananas").empty() && ui::MenuModel::Keychains(L"bananas")[0]->id == 2,
          "Keychain search failed");
    Check(menu.SetKeychain(0) && menu.Draft().keychain == instrumentation::KeychainSettings{}, "Removing the keychain kept its settings");
    menu.Apply();
    Check(saved[7].keychain.id == 0, "Keychain removal not published");
    menu.SelectEquipment(0);
    {
        // Presets CT/T: cada equipe tem sua propria skin; agentes ficam na propria equipe.
        instrumentation::ProfileTable ct, t;
        ui::MenuModel teams(ct, t, [&](unsigned slot, const instrumentation::ItemProfile& profile) {
            (ui::MenuModel::TeamOfSlot(slot, ui::Team::CT) == ui::Team::T ? t : ct)[static_cast<std::uint16_t>(slot)] = profile;
            return ui::PublishResult{true, L"saved"};
        }, [] {});
        teams.SelectEquipment(3); // AWP, usada pelas duas equipes
        teams.SelectSkin(344); teams.SetEnabled(true); teams.Apply();
        Check(ct[9].paintKit == 344 && t.find(9) == t.end(), "CT preset leaked into T");
        teams.SetTeam(ui::Team::T);
        Check(!teams.Draft().enabled && teams.Draft().paintKit != 344, "T preset showed the CT profile");
        Check(ui::MenuModel::TeamOfSlot(cs2::AgentTSlot, ui::Team::CT) == ui::Team::T &&
              ui::MenuModel::TeamOfSlot(cs2::AgentCTSlot, ui::Team::T) == ui::Team::CT, "Agent slots not fixed to their team");
        teams.SetTeam(ui::Team::CT);
        Check(teams.Draft().paintKit == 344 && teams.Draft().enabled, "CT preset lost after switching back");
        // So as armas da equipe: AK-47 e de T, M4A4 de CT, AWP das duas.
        Check(ui::MenuModel::AvailableFor(7, ui::Team::T) && !ui::MenuModel::AvailableFor(7, ui::Team::CT) &&
              ui::MenuModel::AvailableFor(16, ui::Team::CT) && !ui::MenuModel::AvailableFor(16, ui::Team::T) &&
              ui::MenuModel::AvailableFor(9, ui::Team::T) && ui::MenuModel::AvailableFor(9, ui::Team::CT) &&
              !ui::MenuModel::AvailableFor(cs2::AgentCTSlot, ui::Team::T), "Team weapon filter wrong");
        teams.SelectEquipment(1); // M4A4 (CT)
        teams.SetTeam(ui::Team::T);
        Check(teams.Slot() != 16 && ui::MenuModel::AvailableFor(teams.Slot(), ui::Team::T) && teams.Current().kind == ui::Kind::Rifle,
              "Switching to T kept a CT-only rifle selected");
    }
    // Presets: salvar com nome livre, listar com filtro CT/T, carregar e apagar.
    {
        instrumentation::ProfileTable ct, t;
        ui::MenuModel* self = nullptr;
        unsigned published = 0;
        const auto profile = [](unsigned weapon, int paint, float wear) {
            const auto* skin = cs2::FindSkin(weapon, paint);
            Check(skin != nullptr, "Preset test skin missing");
            instrumentation::ItemProfile item{true, paint, wear, 0, -1, skin->legacy};
            return item;
        };
        ct[9] = profile(9, 344, 0.02f);
        t[9] = profile(9, 344, 0.02f);
        t[7] = profile(7, 282, 0.05f);
        t[7].seed = 661;
        ct[16] = profile(16, 255, 0.03f);
        ui::MenuModel presets(ct, t, [&](unsigned slot, const instrumentation::ItemProfile& next) {
            ++published;
            (ui::MenuModel::TeamOfSlot(slot, self->CurrentTeam()) == ui::Team::T ? t : ct)[static_cast<std::uint16_t>(slot)] = next;
            return ui::PublishResult{true, L"saved"};
        }, [] {});
        self = &presets;
        std::vector<unsigned> erased;
        std::vector<std::pair<unsigned, ui::Preset>> disk;
        presets.SetPresets({}, [&](unsigned id, const ui::Preset& preset) { disk.emplace_back(id, preset); return true; },
                           [&](unsigned id) { erased.push_back(id); return true; });
        Check(std::wcscmp(presets.SavePreset(L"   "), L"Digite um nome para o preset.") == 0, "Blank preset name accepted");
        Check(std::wcscmp(presets.SavePreset(L"  Meu Preset \t"), L"Preset salvo.") == 0 && presets.Presets().size() == 1 &&
              presets.Presets()[0].preset.name == L"Meu Preset" && disk.size() == 1, "Preset not saved with a trimmed name");
        const ui::Preset saved0 = presets.Presets()[0].preset; // copia: a lista muda adiante
        const auto counts = ui::MenuModel::PresetCounts(saved0);
        Check(counts.first == 2 && counts.second == 2, "Preset CT/T skin counts wrong");
        const auto all = ui::MenuModel::PresetEntries(saved0);
        Check(all.size() == 4 && all.front().team == ui::Team::CT && all.back().team == ui::Team::T, "Preset entries not CT first");
        const auto onlyT = ui::MenuModel::PresetEntries(saved0, 1);
        Check(onlyT.size() == 2 && onlyT[0].weapon == L"AK-47" && onlyT[0].detail.find(L"661") != std::wstring::npos, "T filter or detail wrong");
        for (const auto& entry : ui::MenuModel::PresetEntries(saved0, 0)) Check(entry.team == ui::Team::CT, "CT filter leaked T entries");
        Check(std::wcscmp(presets.SavePreset(L"meu PRESET"), L"Preset atualizado.") == 0 && presets.Presets().size() == 1 &&
              disk.size() == 2 && disk[1].first == disk[0].first, "Same name (any case) did not update the preset");
        Check(std::wcscmp(presets.SavePreset(L"Outro"), L"Preset salvo.") == 0 && presets.Presets()[1].id != presets.Presets()[0].id,
              "Second preset reused an id");
        // Carregar traz tudo de volta e desliga o que o preset nao tem.
        ct[9].enabled = false; t[7].paintKit = 180; t[63] = profile(63, 12, 0.1f);
        const auto before = published;
        Check(std::wcscmp(presets.LoadPreset(0), L"Preset carregado.") == 0, "Preset load failed");
        Check(ct[9].enabled && ct[9].paintKit == 344 && t[7].paintKit == 282 && t[7].seed == 661 && !t[63].enabled && published - before >= 3,
              "Preset load did not restore every changed slot");
        Check(presets.CurrentTeam() == ui::Team::CT, "Preset load changed the editing team");
        const auto again = published;
        presets.LoadPreset(0);
        Check(published == again, "Loading an already-loaded preset published again");
        Check(std::wcscmp(presets.DeletePreset(0), L"Preset apagado.") == 0 && presets.Presets().size() == 1 && erased.size() == 1,
              "Preset not deleted");
        Check(std::wcscmp(presets.LoadPreset(9), L"Preset inexistente.") == 0, "Out-of-range preset loaded");
        // Formato em texto: ida e volta sem perder campos; lixo do arquivo e descartado.
        instrumentation::ItemProfile rich = profile(7, 282, 0.0723f);
        rich.seed = 412; rich.statTrak = 12; rich.stickers = {37, 0, 60, 0, 0};
        rich.placements[0] = {0.05f, -0.02f, 15.0f};
        rich.stickerWear[0] = 0.25f; rich.stickerWear[2] = 0.5f;
        rich.keychain.id = 72; rich.keychain.seed = 5; rich.keychain.x = 1.5f;
        instrumentation::ItemProfile back;
        Check(ui::ParseProfile(ui::FormatProfile(rich), back) && back.paintKit == 282 && back.seed == 412 && back.statTrak == 12 &&
              back.stickers == rich.stickers && back.placements[0] == rich.placements[0] && back.keychain == rich.keychain &&
              back.stickerWear == rich.stickerWear && std::fabs(back.wear - 0.0723f) < 0.0001f, "Profile text round trip lost fields");
        Check(!ui::ParseProfile(L"1;5;nope;1;0;0;-1", back) && !ui::ParseProfile(L"1;5", back) && !ui::ParseProfile(L"1;5;0.1;1;0;9999;-1", back),
              "Malformed profile text accepted");
        ui::Preset restored;
        Check(ui::FromFields(ui::ToFields(saved0), restored) && restored.name == saved0.name && restored.ct.size() == 2 && restored.t.size() == 2,
              "Preset fields round trip failed");
        Check(!ui::FromFields({{L"CT.9", L"1;344;0.02;0;0;0;-1"}}, restored), "Preset without a name accepted");
        // Do disco: AK-47 no CT nao existe (so T) e slot desconhecido e descartado.
        ui::Preset junk;
        junk.name = L"Lixo";
        junk.ct[7] = profile(7, 282, 0.05f);
        junk.ct[9] = profile(9, 344, 0.02f);
        junk.ct[9999] = profile(9, 344, 0.02f);
        presets.SetPresets({{5, junk}}, nullptr, nullptr);
        Check(presets.Presets().size() == 1 && presets.Presets()[0].preset.ct.size() == 1 && presets.Presets()[0].preset.ct.count(9) == 1,
              "Invalid preset entries survived loading");
    }
    const auto finalPublications = publications;
    menu.Stop(); menu.Stop(); menu.Apply();
    Check(menu.Stopped() && stops == 1 && publications == finalPublications, "Stopped menu still publishes or stops twice");
    std::cout << "UI draft, publish/reject, disable, knife, search and stop tests passed.\n";
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
