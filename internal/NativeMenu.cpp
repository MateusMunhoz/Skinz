#include "overlay/overlay.h"
#include "instrumentation/InstrumentationSession.hpp"
#include "cs2/SkinCatalog.hpp"
#include "ui/MenuView.hpp"
#include "cs2/CS2Input.hpp"
#include "cs2/WearableSettings.hpp"
#include "cs2/SkyCatalog.hpp"
#include "cs2/GloveChanger.hpp"
#include <algorithm>
#include <atomic>
#include <array>
#include <cwchar>
#include <string>
#include <vector>
#include <memory>
extern "C" BOOL WINAPI GetCS2IntegrationStatus(CS2IntegrationStatus*);
extern "C" void WINAPI StopCS2Callbacks();
extern "C" __declspec(dllexport) void WINAPI StopInternalSkinChanger();

// Dono do menu dentro do processo do jogo: guarda os perfis, publica na sessao,
// salva o INI e cuida do ciclo de vida da janela. O desenho e a interacao ficam
// em ui/MenuView; as regras de edicao, em ui/MenuModel.
namespace {
instrumentation::InstrumentationSession session;
instrumentation::ProfileTable profiles;
std::atomic<bool> started{false}, stopped{false};
std::atomic<int> menuState{0};
HWND panel = nullptr;
HWND gameWindow = nullptr;
std::atomic<HWND> menuHandle{nullptr};
std::atomic<WNDPROC> originalProcedure{nullptr};
std::atomic<bool> menuOpen{false};
ui::MenuView* view = nullptr; // acessado apenas pela thread dona da janela do jogo
constexpr UINT ToggleMenu = WM_APP + 1;
constexpr UINT FitMenu = WM_APP + 2;
constexpr UINT CreditKills = WM_APP + 3; // wParam = slot do perfil, lParam = abates
LRESULT CALLBACK GameProcedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_SIZE || message == WM_DPICHANGED)
        if (auto menu = menuHandle.load()) PostMessageW(menu, FitMenu, 0, 0);
    if ((message == WM_KEYDOWN || message == WM_KEYUP) && wp == VK_INSERT) {
        if (message == WM_KEYDOWN && !(lp & (1LL << 30)))
            if (auto menu = menuHandle.load()) PostMessageW(menu, ToggleMenu, 0, 0);
        return 0;
    }
    if (menuOpen.load()) {
        if (message == WM_INPUT) return DefWindowProcW(window, message, wp, lp);
        // SDL can retain Win32 mouse capture on the parent after the panel
        // opens. Release it on its owning thread so the child receives clicks.
        if (GetCapture() == window) ReleaseCapture();
        if (message == WM_SETCURSOR) { SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return TRUE; }
        if (message == WM_CHAR || message == WM_SYSCHAR || message == WM_KEYUP || message == WM_SYSKEYUP) {
            if (auto menu = menuHandle.load()) PostMessageW(menu, message, wp, lp);
            return 0;
        }
        if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
            // The game's TranslateMessage already produces printable WM_CHAR.
            // Forward only navigation/control keydowns to avoid double typing.
            if ((wp >= VK_PRIOR && wp <= VK_DOWN) || (GetKeyState(VK_CONTROL) & 0x8000))
                if (auto menu = menuHandle.load()) PostMessageW(menu, message, wp, lp);
            return 0;
        }
        if (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) {
            if (auto menu = menuHandle.load()) {
                const bool wheel = message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL;
                if (!wheel) {
                    POINT point{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
                    ClientToScreen(window, &point);
                    ScreenToClient(menu, &point);
                    lp = MAKELPARAM(point.x, point.y);
                }
                PostMessageW(menu, message, wp, lp);
            }
            return 0;
        }
    }
    const auto previous = originalProcedure.load();
    return previous ? CallWindowProcW(previous, window, message, wp, lp) : DefWindowProcW(window, message, wp, lp);
}
HMODULE selfModule = nullptr;
std::wstring iniPath;
ULONGLONG nextStatusAt = 0;
// Preset T (o CT fica em `profiles`). Agentes ficam na tabela da propria equipe.
instrumentation::ProfileTable profilesT;
constexpr std::uint16_t TeamKeyT = 0x4000; // igual a cs2::build14201::TeamKeyT
// Tabela unica da sessao: armas CT pela definicao, T pela definicao + TeamKeyT.
instrumentation::ProfileTable WeaponProfiles(const instrumentation::ProfileTable& ct, const instrumentation::ProfileTable& t) {
    instrumentation::ProfileTable weapons;
    for (const auto& entry : ct) if (!ui::IsWearableSlot(entry.first)) weapons.insert(entry);
    for (const auto& entry : t)
        if (!ui::IsWearableSlot(entry.first) && entry.first < TeamKeyT)
            weapons.emplace(static_cast<std::uint16_t>(entry.first | TeamKeyT), entry.second);
    return weapons;
}
cs2::GloveProfile GloveOf(const instrumentation::ProfileTable& table) {
    cs2::GloveProfile gloves;
    const auto glove = table.find(ui::GloveSlot);
    if (glove != table.end()) {
        const auto& profile = glove->second;
        gloves = {profile.enabled, profile.knifeDefinition, profile.paintKit, profile.wear, profile.seed};
        if (!cs2::NormalizeGloveProfile(gloves)) gloves.enabled = false;
    }
    return gloves;
}
// Ceu escolhido (SkyCatalog id, 0 = original do mapa), secao [Sky] Id= do INI.
std::uint16_t skyId = 0;
cs2::WearableSettings Wearables(const instrumentation::ProfileTable& ct, const instrumentation::ProfileTable& t) {
    cs2::WearableSettings settings;
    settings.sky = skyId;
    settings.gloves = GloveOf(ct);
    settings.glovesT = GloveOf(t);
    for (const auto slot : {cs2::AgentTSlot, cs2::AgentCTSlot}) {
        const auto& all = slot == cs2::AgentTSlot ? t : ct;
        const auto found = all.find(static_cast<std::uint16_t>(slot));
        if (found == all.end()) continue;
        const auto& profile = found->second;
        auto& target = slot == cs2::AgentTSlot ? settings.terrorists : settings.counterTerrorists;
        target = {profile.enabled && cs2::FindAgentSkin(slot, profile.paintKit), static_cast<unsigned>(profile.paintKit)};
    }
    return settings;
}
void SetMenuOpen(bool open) {
    menuOpen.store(open);
    cs2::UpdateInputCapture();
    if (panel) ShowWindow(panel, open ? SW_SHOWNOACTIVATE : SW_HIDE);
    if (!open && view) view->ReleaseCaches(); // nada de bitmaps do menu na RAM durante a partida
    if (open && panel) SetFocus(panel);
    else if (IsWindow(gameWindow)) SetFocus(gameWindow);
}
void FitToGame() {
    if (!view || !panel || !IsWindow(gameWindow)) return;
    RECT client{}; GetClientRect(gameWindow, &client);
    if (client.right < 32 || client.bottom < 32) return;
    view->FitViewport({client.right, client.bottom});
    const auto size = view->WindowSize();
    SetWindowPos(panel, HWND_TOP, (client.right - size.cx) / 2, (client.bottom - size.cy) / 2,
        size.cx, size.cy, SWP_NOACTIVATE);
    InvalidateRect(panel, nullptr, FALSE);
}
std::wstring ModuleDirectory() {
    wchar_t path[32768]{};
    GetModuleFileNameW(selfModule, path, 32768);
    std::wstring directory = path;
    directory.resize(directory.find_last_of(L"\\/") + 1);
    return directory;
}
// Secao do INI: CT (e agentes) em "Weapon<id>", preset T em "T_Weapon<id>".
bool IsAgentSlotNumber(unsigned slot) { return slot == cs2::AgentTSlot || slot == cs2::AgentCTSlot; }
std::wstring SectionFor(unsigned slot, ui::Team team) {
    return (team == ui::Team::T && !IsAgentSlotNumber(slot) ? L"T_Weapon" : L"Weapon") + std::to_wstring(slot);
}
instrumentation::ProfileTable& TableFor(unsigned slot, ui::Team team) {
    return ui::MenuModel::TeamOfSlot(slot, team) == ui::Team::T ? profilesT : profiles;
}
void LoadProfile(const std::wstring& section, unsigned definition, instrumentation::ItemProfile& profile);
void LoadProfiles() {
    iniPath = ModuleDirectory() + L"OfflineSkins.ini";
    const auto sky = GetPrivateProfileIntW(L"Sky", L"Id", 0, iniPath.c_str());
    skyId = cs2::FindSky(sky) ? static_cast<std::uint16_t>(sky) : 0;
    for (const auto& equipment : ui::EquipmentList) {
        const auto definition = equipment.definition;
        LoadProfile(SectionFor(definition, ui::Team::CT), definition, profiles[static_cast<std::uint16_t>(definition)]);
        if (IsAgentSlotNumber(definition)) {
            // Agente T mora no preset T; Agente CT no CT.
            if (definition == cs2::AgentTSlot) { profilesT[static_cast<std::uint16_t>(definition)] = profiles[static_cast<std::uint16_t>(definition)]; profiles.erase(static_cast<std::uint16_t>(definition)); }
            continue;
        }
        const auto tSection = SectionFor(definition, ui::Team::T);
        auto& t = profilesT[static_cast<std::uint16_t>(definition)];
        // Sem preset T salvo ainda: comeca igual ao CT.
        if (GetPrivateProfileIntW(tSection.c_str(), L"Paint", -12345, iniPath.c_str()) == -12345) t = profiles[static_cast<std::uint16_t>(definition)];
        else LoadProfile(tSection, definition, t);
    }
}
void LoadProfile(const std::wstring& sectionName, unsigned definition, instrumentation::ItemProfile& profile) {
    {
        const auto& section = sectionName;
        const auto defaults = ui::DefaultEquipmentProfile(definition);
        profile.knifeDefinition = definition == ui::KnifeSlot || definition == ui::GloveSlot ? static_cast<std::uint16_t>(GetPrivateProfileIntW(section.c_str(), L"KnifeDefinition", defaults.knifeDefinition, iniPath.c_str())) : 0;
        profile.enabled = GetPrivateProfileIntW(section.c_str(), L"Enabled", 0, iniPath.c_str()) == 1;
        profile.paintKit = GetPrivateProfileIntW(section.c_str(), L"Paint", defaults.paintKit, iniPath.c_str());
        profile.legacyModel = GetPrivateProfileIntW(section.c_str(), L"Legacy", 1, iniPath.c_str()) == 1;
        profile.seed = std::clamp(static_cast<int>(GetPrivateProfileIntW(section.c_str(), L"Seed", 0, iniPath.c_str())), 0, ui::MenuModel::MaxSeed);
        profile.statTrak = std::clamp(static_cast<int>(GetPrivateProfileIntW(section.c_str(), L"StatTrak", -1, iniPath.c_str())), -1, ui::MenuModel::MaxStatTrak);
        wchar_t stickers[128]{};
        GetPrivateProfileStringW(section.c_str(), L"Stickers", L"", stickers, 128, iniPath.c_str());
        std::size_t slot = 0;
        for (wchar_t* cursor = stickers; *cursor && slot < profile.stickers.size(); ++slot) {
            wchar_t* next = nullptr;
            const auto id = static_cast<std::uint32_t>(std::wcstoul(cursor, &next, 10));
            profile.stickers[slot] = cs2::FindSticker(id) ? id : 0;
            if (next == cursor) break;
            cursor = *next == L',' ? next + 1 : next;
        }
        // StickerPlacement=x:y:rotacao por slot (virgula entre slots); ausente = posicao padrao.
        wchar_t placements[256]{};
        GetPrivateProfileStringW(section.c_str(), L"StickerPlacement", L"", placements, 256, iniPath.c_str());
        slot = 0;
        for (wchar_t* cursor = placements; *cursor && slot < profile.placements.size(); ++slot) {
            auto& placement = profile.placements[slot];
            wchar_t* next = nullptr;
            placement.x = std::wcstof(cursor, &next);
            if (*next == L':') placement.y = std::wcstof(next + 1, &next);
            if (*next == L':') placement.rotation = std::wcstof(next + 1, &next);
            while (*next && *next != L',') ++next;
            cursor = *next == L',' ? next + 1 : next;
        }
        // Keychain=id:seed:x:y:z (chaveiro); ausente = sem chaveiro. NormalizeEquipment
        // descarta id desconhecido e prende a posicao na marcacao do modelo.
        wchar_t keychain[128]{};
        GetPrivateProfileStringW(section.c_str(), L"Keychain", L"", keychain, 128, iniPath.c_str());
        profile.keychain = cs2::ParseKeychain(keychain);
        wchar_t value[64]{};
        GetPrivateProfileStringW(section.c_str(), L"Wear", L"0.01", value, 64, iniPath.c_str());
        wchar_t* end = nullptr;
        profile.wear = static_cast<float>(wcstod(value, &end));
        if (!end || *end || !ui::NormalizeEquipment(definition, profile)) {
            profile = defaults;
        }
    }
}
// Chamado pelo modelo com um perfil ja validado: publica na sessao e salva o INI.
ui::Team EditingTeam();
ui::PublishResult PublishProfile(unsigned slot, const instrumentation::ItemProfile& next) {
    nextStatusAt = 0; // o chip de estado acompanha a aplicacao
    const auto team = ui::MenuModel::TeamOfSlot(slot, EditingTeam());
    auto ct = profiles, t = profilesT;
    (team == ui::Team::T ? t : ct)[static_cast<std::uint16_t>(slot)] = next;
    auto settings = Wearables(ct, t);
    if (!session.PublishProfiles(WeaponProfiles(ct, t))) return {false, L"Perfil recusado."};
    cs2::PublishWearableSettings(settings);
    profiles = std::move(ct); profilesT = std::move(t);
    const auto section = SectionFor(slot, team);
    bool saved = true;
    std::wstring stickers;
    for (std::size_t slot = 0; slot < next.stickers.size(); ++slot)
        stickers += (slot ? L"," : L"") + std::to_wstring(next.stickers[slot]);
    // Apaga a chave da previa antiga (outro sistema de coordenadas); a posicao no jogo fica
    // em StickerPlacement, gravada so quando algum slot sai da posicao padrao.
    WritePrivateProfileStringW(section.c_str(), L"StickerPos", nullptr, iniPath.c_str());
    std::wstring placements;
    bool customPlacement = false;
    for (std::size_t slot = 0; slot < next.placements.size(); ++slot) {
        const auto& placement = next.placements[slot];
        customPlacement = customPlacement || !placement.Default();
        wchar_t text[64]{};
        swprintf_s(text, L"%s%.4f:%.4f:%.1f", slot ? L"," : L"", placement.x, placement.y, placement.rotation);
        placements += text;
    }
    WritePrivateProfileStringW(section.c_str(), L"StickerPlacement", customPlacement ? placements.c_str() : nullptr, iniPath.c_str());
    const auto keychain = cs2::FormatKeychain(next.keychain);
    WritePrivateProfileStringW(section.c_str(), L"Keychain", keychain.empty() ? nullptr : keychain.c_str(), iniPath.c_str());
    for (const auto& field : std::array<std::pair<const wchar_t*, std::wstring>, 8>{{
        {L"Paint", std::to_wstring(next.paintKit)}, {L"Wear", std::to_wstring(next.wear)},
        {L"Enabled", next.enabled ? L"1" : L"0"}, {L"Legacy", next.legacyModel ? L"1" : L"0"},
        {L"KnifeDefinition", std::to_wstring(next.knifeDefinition)}, {L"Seed", std::to_wstring(next.seed)},
        {L"StatTrak", std::to_wstring(next.statTrak)}, {L"Stickers", stickers}}})
        saved = WritePrivateProfileStringW(section.c_str(), field.first, field.second.c_str(), iniPath.c_str()) && saved;
    return {true, saved ? L"Perfil publicado e salvo. Aguardando jogador local." : L"Perfil publicado; n\u00e3o foi poss\u00edvel salvar o INI."};
}
// Presets nomeados: um arquivo proprio (OfflinePresets.ini) ao lado da DLL, secoes "Preset.<id>".
// Criado em UTF-16 para o nome aceitar qualquer letra.
std::wstring PresetsPath() { return ModuleDirectory() + L"OfflinePresets.ini"; }
std::wstring PresetSection(unsigned id) { return L"Preset." + std::to_wstring(id); }
std::vector<ui::StoredPreset> LoadPresets() {
    std::vector<ui::StoredPreset> list;
    const auto path = PresetsPath();
    std::vector<wchar_t> names(32768, 0), body(65536, 0);
    GetPrivateProfileSectionNamesW(names.data(), static_cast<DWORD>(names.size()), path.c_str());
    for (const wchar_t* name = names.data(); *name; name += std::wcslen(name) + 1) {
        if (std::wcsncmp(name, L"Preset.", 7) != 0) continue;
        wchar_t* end = nullptr;
        const auto id = std::wcstoul(name + 7, &end, 10);
        if (!end || *end || id == 0 || id > 100000) continue;
        std::fill(body.begin(), body.end(), L'\0');
        GetPrivateProfileSectionW(name, body.data(), static_cast<DWORD>(body.size()), path.c_str());
        ui::PresetFields fields;
        for (const wchar_t* line = body.data(); *line; line += std::wcslen(line) + 1) {
            const auto* equals = std::wcschr(line, L'=');
            if (equals) fields.emplace_back(std::wstring(line, equals), std::wstring(equals + 1));
        }
        ui::Preset preset;
        if (ui::FromFields(fields, preset)) list.push_back({static_cast<unsigned>(id), std::move(preset)});
    }
    std::sort(list.begin(), list.end(), [](const ui::StoredPreset& a, const ui::StoredPreset& b) { return a.id < b.id; });
    return list;
}
bool SavePresetToDisk(unsigned id, const ui::Preset& preset) {
    const auto path = PresetsPath();
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            const unsigned char bom[2]{0xFF, 0xFE};
            DWORD written = 0;
            WriteFile(file, bom, sizeof(bom), &written, nullptr);
            CloseHandle(file);
        }
    }
    const auto section = PresetSection(id);
    WritePrivateProfileStringW(section.c_str(), nullptr, nullptr, path.c_str()); // chaves antigas somem
    bool saved = true;
    for (const auto& field : ui::ToFields(preset))
        saved = WritePrivateProfileStringW(section.c_str(), field.first.c_str(), field.second.c_str(), path.c_str()) != FALSE && saved;
    return saved;
}
bool ErasePresetFromDisk(unsigned id) {
    const auto section = PresetSection(id);
    return WritePrivateProfileStringW(section.c_str(), nullptr, nullptr, PresetsPath().c_str()) != FALSE;
}
struct MenuContext {
    ui::MenuModel model;
    ui::MenuView menu;
    MenuContext() : model(profiles, profilesT, PublishProfile, [] {
        StopInternalSkinChanger();
        SetMenuOpen(false);
    }), menu(model, ui::MenuView::FindThumbnails(ModuleDirectory())) {}
};
// Explicitly destroyed on WM_NCDESTROY, never by a DLL static destructor under
// the loader lock. The host's existing message loop owns all UI dispatch.
MenuContext* context = nullptr;
ui::Team EditingTeam() { return context ? context->model.CurrentTeam() : ui::Team::CT; }
// Abates contados pela DLL: soma ao StatTrak do perfil, publica e salva no INI.
// A chave vem da sessao: definicao (CT) ou definicao + TeamKeyT (T).
void ApplyKillCredit(unsigned key, int kills) {
    const auto team = key >= TeamKeyT && key < 2 * TeamKeyT ? ui::Team::T : ui::Team::CT;
    const unsigned slot = team == ui::Team::T ? key - TeamKeyT : key;
    auto& table = TableFor(slot, team);
    const auto found = table.find(static_cast<std::uint16_t>(slot));
    if (kills <= 0 || stopped.load() || found == table.end() || !found->second.enabled || found->second.statTrak < 0) return;
    auto ct = profiles, t = profilesT;
    auto& profile = (team == ui::Team::T ? t : ct)[static_cast<std::uint16_t>(slot)];
    const int previous = profile.statTrak;
    profile.statTrak = std::min(previous + kills, ui::MenuModel::MaxStatTrak);
    const int next = profile.statTrak;
    if (!session.PublishProfiles(WeaponProfiles(ct, t))) return;
    profiles = std::move(ct); profilesT = std::move(t);
    WritePrivateProfileStringW(SectionFor(slot, team).c_str(), L"StatTrak", std::to_wstring(next).c_str(), iniPath.c_str());
    if (context) {
        context->model.ExternalStatTrak(slot, team, previous, next);
        if (panel) InvalidateRect(panel, nullptr, FALSE);
    }
}
void ReleaseMenu() {
    cs2::ReleaseInputCapture();
    StopCS2Callbacks();
    menuHandle.store(nullptr);
    menuOpen.store(false);
    if (IsWindow(gameWindow) && reinterpret_cast<WNDPROC>(GetWindowLongPtrW(gameWindow, GWLP_WNDPROC)) == GameProcedure)
        SetWindowLongPtrW(gameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(originalProcedure.load()));
    panel = nullptr;
    view = nullptr;
    delete context; context = nullptr;
}
LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    try {
        if (message == WM_NCCREATE) panel = window;
        if (message == WM_NCDESTROY) {
            const auto result = DefWindowProcW(window, message, wp, lp);
            stopped.store(true);
            menuState.store(2);
            ReleaseMenu();
            return result;
        }
        if (message == WM_CLOSE) { SetMenuOpen(false); return 0; }
        if (message == FitMenu) { FitToGame(); return 0; }
        if (message == CreditKills) { ApplyKillCredit(static_cast<unsigned>(wp), static_cast<int>(lp)); return 0; }
        if (message == ToggleMenu || (message == WM_KEYDOWN && wp == VK_INSERT && !(lp & (1LL << 30)))) {
            SetMenuOpen(!menuOpen.load());
            return 0;
        }
        if (message == WM_TIMER) {
            cs2::UpdateInputCapture();
            if (stopped.load()) {
                if (session.TryClear()) {
                    KillTimer(window, 1);
                    DestroyWindow(window);
                }
                return 0;
            }
            const auto now = GetTickCount64();
            if (view && IsWindowVisible(window) && now >= nextStatusAt) {
                nextStatusAt = now + 250;
                const auto report = session.LastReport();
                // Frases curtas: o chip so diz se a skin ja esta no jogo ou o que falta.
                const wchar_t* label = L"Aguardando partida";
                if (report.status == instrumentation::ScanStatus::Completed) label = report.updated + report.unchanged ? L"Aplicado no jogo" : L"Arma não equipada";
                else if (report.status == instrumentation::ScanStatus::IncompatiblePaintKit) label = L"Skin incompatível";
                CS2IntegrationStatus integration;
                if (GetCS2IntegrationStatus(&integration) && integration.state == 1 &&
                    !integration.remoteSessionsAllowed && !integration.localSession)
                    label = L"Só em mapa local";
                else if (report.status == instrumentation::ScanStatus::AppearanceRefreshFailed) label = L"Atualizando…";
                if (context && context->model.Slot() == ui::GloveSlot) {
                    const auto result = static_cast<cs2::GloveResult>(integration.gloveState);
                    label = result == cs2::GloveResult::Applied || result == cs2::GloveResult::Unchanged ? L"Aplicado no jogo" :
                        result == cs2::GloveResult::Disabled ? L"Volta ao normal ao renascer" :
                        result == cs2::GloveResult::WaitingForPawn ? L"Aguardando jogador vivo" : L"Atualizando…";
                } else if (context && ui::IsAgentSlot(context->model.Slot())) {
                    const auto result = static_cast<cs2::AgentResult>(integration.agentState);
                    label = result == cs2::AgentResult::Applied || result == cs2::AgentResult::Unchanged ? L"Aplicado no jogo" :
                        result == cs2::AgentResult::Pending ? L"Carregando modelo…" :
                        result == cs2::AgentResult::Disabled || result == cs2::AgentResult::Restored ? L"Agente padrão" :
                        L"Aguardando jogador nesta equipe";
                }
                view->SetStatus(window, label);
            }
            return 0;
        }
        LRESULT result = 0;
        if (view && view->Handle(window, message, wp, lp, result)) return result;
    } catch (...) { stopped.store(true); }
    return DefWindowProcW(window, message, wp, lp);
}
DWORD CreateNativeMenu() try {
    auto candidate = std::make_unique<MenuContext>();
    WNDCLASSW cls{}; cls.lpfnWndProc = Procedure; cls.hInstance = selfModule;
    cls.lpszClassName = L"OfflineSkinChangerV2"; cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.style = 0;
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return GetLastError();
    RECT client{}; GetClientRect(gameWindow, &client);
    candidate->menu.FitViewport({client.right, client.bottom});
    const auto size = candidate->menu.WindowSize();
    context = candidate.release();
    context->model.SetPresets(LoadPresets(), SavePresetToDisk, ErasePresetFromDisk);
    view = &context->menu;
    panel = CreateWindowExW(0, cls.lpszClassName, L"CS2 Offline SkinChanger", WS_CHILD | WS_CLIPSIBLINGS,
        (client.right - size.cx) / 2, (client.bottom - size.cy) / 2, size.cx, size.cy,
        gameWindow, nullptr, selfModule, nullptr);
    if (!panel) { const auto error = GetLastError(); ReleaseMenu(); return error; }
    {
        // Ceu: vale para qualquer mapa ate ser trocado; aplica na hora e fica no INI ([Sky] Id).
        context->menu.SetSkyHandlers([] { return skyId; }, [](std::uint16_t id) {
            skyId = cs2::FindSky(id) ? id : 0;
            WritePrivateProfileStringW(L"Sky", L"Id", skyId ? std::to_wstring(skyId).c_str() : nullptr, iniPath.c_str());
            cs2::PublishWearableSettings(Wearables(profiles, profilesT));
        });

    }
    if (!SetTimer(panel, 1, 50, nullptr)) { const auto error = GetLastError(); DestroyWindow(panel); return error; }
    menuHandle.store(panel);
    SetLastError(ERROR_SUCCESS);
    const auto previous = SetWindowLongPtrW(gameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&GameProcedure));
    if (!previous && GetLastError()) { const auto error = GetLastError(); DestroyWindow(panel); return error; }
    originalProcedure.store(reinterpret_cast<WNDPROC>(previous));
    SetMenuOpen(true); menuState.store(1);
    return ERROR_SUCCESS;
} catch (...) {
    if (panel) DestroyWindow(panel);
    else ReleaseMenu();
    return ERROR_GEN_FAILURE;
}
}
extern "C" __declspec(dllexport) DWORD WINAPI ConfigureInternalInstrumentation(
    const instrumentation::ItemLayout* layout, instrumentation::IEngineBindings* engine) {
    if (started.load()) return ERROR_ALREADY_INITIALIZED;
    if (!layout && !engine) { session.Clear(); return ERROR_SUCCESS; }
    if (!layout || !engine) return ERROR_INVALID_PARAMETER;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&ConfigureInternalInstrumentation), &selfModule);
    try {
        LoadProfiles();
        cs2::PublishWearableSettings(Wearables(profiles, profilesT));
        return session.Configure(*layout, *engine, WeaponProfiles(profiles, profilesT)) ? ERROR_SUCCESS : ERROR_INVALID_DATA;
    }
    catch (...) { return ERROR_GEN_FAILURE; }
}
// Runs on the game window thread (window command), the same thread as the menu.
extern "C" DWORD WINAPI ReloadInternalProfiles() {
    if (!started.load() || stopped.load()) return ERROR_NOT_READY;
    try {
        auto previous = profiles, previousT = profilesT;
        LoadProfiles();
        if (!session.PublishProfiles(WeaponProfiles(profiles, profilesT))) {
            profiles = std::move(previous); profilesT = std::move(previousT);
            return ERROR_INVALID_DATA;
        }
        cs2::PublishWearableSettings(Wearables(profiles, profilesT));
        if (panel) InvalidateRect(panel, nullptr, FALSE);
        return ERROR_SUCCESS;
    } catch (...) { return ERROR_GEN_FAILURE; }
}
extern "C" __declspec(dllexport) DWORD WINAPI StartInternalMenu(HWND game) {
    DWORD pid = 0;
    const auto thread = GetWindowThreadProcessId(game, &pid);
    if (!IsWindow(game) || !thread || pid != GetCurrentProcessId()) return ERROR_INVALID_WINDOW_HANDLE;
    if (thread != GetCurrentThreadId()) return ERROR_INVALID_THREAD_ID;
    if (started.exchange(true)) return ERROR_ALREADY_INITIALIZED;
    gameWindow = game;
    stopped.store(false);
    const auto result = CreateNativeMenu();
    if (result != ERROR_SUCCESS) { menuState.store(3); started.store(false); }
    return result;
}
extern "C" __declspec(dllexport) void WINAPI StopInternalSkinChanger() {
    stopped.store(true);
    StopCS2Callbacks();
    cs2::ReleaseInputCapture();
}
// Chamado pela integracao (fase do motor): so posta; o menu aplica na sua vez.
extern "C" void WINAPI CreditStatTrakKills(unsigned slot, int kills) {
    if (const auto menu = menuHandle.load()) PostMessageW(menu, CreditKills, slot, kills);
}
extern "C" BOOL WINAPI GetInternalMenuScreenRect(RECT* rect) {
    const auto window = menuHandle.load();
    return rect && window && menuOpen.load() && !stopped.load() && IsWindowVisible(window) && GetWindowRect(window, rect);
}
extern "C" BOOL WINAPI IsInternalMenuVisible() { return menuOpen.load() && !stopped.load(); }
extern "C" __declspec(dllexport) int WINAPI GetInternalMenuState() { return menuState.load(); }
extern "C" __declspec(dllexport) BOOL WINAPI UpdateInternalInstrumentation(instrumentation::ScanReport* report) {
    if (!report) return FALSE;
    *report = {}; report->status = instrumentation::ScanStatus::EngineUnavailable;
    if (!started.load() || stopped.load() || menuState.load() == 3) return FALSE;
    try { *report = session.Update(); return report->status == instrumentation::ScanStatus::Completed; }
    catch (...) { return FALSE; }
}
extern "C" __declspec(dllexport) BOOL WINAPI GetInternalInstrumentationReport(instrumentation::ScanReport* report) {
    if (!report) return FALSE;
    *report = session.LastReport(); return TRUE;
}
