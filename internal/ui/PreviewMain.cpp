// ui_preview.exe: abre a janela do menu sem o jogo e sem a DLL, para iterar no
// visual. Os perfis ficam so em memoria; "Aplicar" nao envia nada a lugar nenhum.
//
//   ui_preview.exe [--equip N] [--knife DEF] [--skin PAINT] [--seed N] [--stattrak N] [--stickers A,B,...] [--keychain ID] [--query TEXTO] [--enable] [--apply]
//   ui_preview.exe --bench      mede o custo de pintura e grava ui_bench.txt ao lado do exe
//
// --equip e o indice em ui::EquipmentList (0 = AK-47 ... 7 = Faca).
// --weapon DEF escolhe pelo ID da arma; --team CT|T muda a equipe da previa.
#include "MenuView.hpp"
#include <shellapi.h>
#include <cmath>
#include <cwchar>
#include <cstdio>
#include <vector>

namespace {
instrumentation::ProfileTable profiles, profilesT; // presets CT e T
ui::MenuModel* previewModel = nullptr;
ui::MenuView* view = nullptr;

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
    LRESULT result = 0;
    if (view && view->Handle(window, message, wp, lp, result)) return result;
    return DefWindowProcW(window, message, wp, lp);
}

// Copia os pixels da janela, para comparar pinturas parciais com uma pintura completa.
std::vector<std::uint32_t> Capture(HWND window) {
    RECT client{};
    GetClientRect(window, &client);
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(client.right) * client.bottom);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = client.right; info.bmiHeader.biHeight = -client.bottom;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    const auto screen = GetDC(window);
    const auto memory = CreateCompatibleDC(screen);
    const auto bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
    const auto previous = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, client.right, client.bottom, screen, 0, 0, SRCCOPY);
    SelectObject(memory, previous);
    GetDIBits(memory, bitmap, 0, client.bottom, pixels.data(), &info, DIB_RGB_COLORS);
    DeleteObject(bitmap); DeleteDC(memory); ReleaseDC(window, screen);
    return pixels;
}

// Simula interacoes e mede quanto tempo cada uma leva ate a janela estar pintada.
void Benchmark(HWND window, const std::wstring& directory, float scale) {
    LARGE_INTEGER frequency{}, start{}, end{};
    QueryPerformanceFrequency(&frequency);
    const auto at = [scale](int x, int y) { return MAKELPARAM(static_cast<int>(x * scale), static_cast<int>(y * scale)); };
    // A roda usa coordenadas de tela, sobre a grade de skins.
    POINT gridPoint{static_cast<LONG>(520 * scale), static_cast<LONG>(400 * scale)};
    ClientToScreen(window, &gridPoint);
    const LPARAM overGrid = MAKELPARAM(gridPoint.x, gridPoint.y);
    const auto measure = [&](int rounds, auto&& step) {
        QueryPerformanceCounter(&start);
        for (int i = 0; i < rounds; ++i) { step(i); UpdateWindow(window); }
        QueryPerformanceCounter(&end);
        return (end.QuadPart - start.QuadPart) * 1000.0 / frequency.QuadPart / rounds;
    };
    UpdateWindow(window);
    const double hover = measure(60, [&](int i) { SendMessageW(window, WM_MOUSEMOVE, 0, at(i % 2 ? 400 : 600, 230)); });
    const double slider = [&] {
        SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, at(860, 305));
        const double result = measure(60, [&](int i) { SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, at(860 + i * 4, 305)); });
        SendMessageW(window, WM_LBUTTONUP, 0, at(1100, 305));
        return result;
    }();
    const double scroll = measure(40, [&](int i) { SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, i < 20 ? -120 : 120), overGrid); });
    const double full = measure(20, [&](int) { InvalidateRect(window, nullptr, FALSE); });
    // Depois de varias pinturas parciais a janela tem que estar identica a uma pintura completa.
    SendMessageW(window, WM_MOUSEMOVE, 0, at(600, 230)); UpdateWindow(window);
    SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, -120), overGrid); UpdateWindow(window); // cartao destacado continua visivel
    SendMessageW(window, WM_MOUSEMOVE, 0, at(100, 300)); UpdateWindow(window);
    SendMessageW(window, WM_CHAR, L'a', 0); UpdateWindow(window);
    SendMessageW(window, WM_CHAR, 8, 0); UpdateWindow(window);
    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, at(900, 305));
    SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, at(1000, 305)); UpdateWindow(window);
    SendMessageW(window, WM_LBUTTONUP, 0, at(1000, 305)); UpdateWindow(window);
    SendMessageW(window, WM_MOUSEMOVE, 0, at(400, 686)); UpdateWindow(window);
    for (int i = 0; i < 20; ++i) { UpdateWindow(window); Sleep(5); } // deixa as miniaturas pendentes carregarem
    const auto partial = Capture(window);
    InvalidateRect(window, nullptr, FALSE); UpdateWindow(window);
    const auto complete = Capture(window);
    std::size_t stale = partial.size() == complete.size() ? 0 : partial.size();
    for (std::size_t i = 0; i < partial.size() && i < complete.size(); ++i) stale += partial[i] != complete[i];
    if (auto* file = _wfopen((directory + L"\\ui_bench.txt").c_str(), L"w")) {
        std::fprintf(file, "hover %.2f ms\nslider %.2f ms\nscroll %.2f ms\nfull %.2f ms\nstale pixels %u\n", hover, slider, scroll, full,
            static_cast<unsigned>(stale));
        std::fclose(file);
    }
}
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    for (const auto& equipment : ui::EquipmentList) {
        auto blank = ui::DefaultEquipmentProfile(equipment.definition);
        profiles[static_cast<std::uint16_t>(equipment.definition)] = blank;
        profilesT[static_cast<std::uint16_t>(equipment.definition)] = blank;
    }
    ui::MenuModel model(profiles, profilesT,
        [](unsigned slot, const instrumentation::ItemProfile& profile) {
            const auto team = ui::MenuModel::TeamOfSlot(slot, previewModel ? previewModel->CurrentTeam() : ui::Team::CT);
            (team == ui::Team::T ? profilesT : profiles)[static_cast<std::uint16_t>(slot)] = profile;
            return ui::PublishResult{true, L"Perfil publicado (preview: nada foi enviado ao jogo)."};
        },
        [] {});
    previewModel = &model;

    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr, path, 32768);
    std::wstring directory = path;
    directory.resize(directory.find_last_of(L"\\/"));
    ui::MenuView menu(model, ui::MenuView::FindThumbnails(directory), true);
    view = &menu;

    int count = 0;
    bool apply = false, bench = false;
    std::wstring snapshotPath;
    if (auto** arguments = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i < count; ++i) {
            const std::wstring option = arguments[i];
            const long value = i + 1 < count ? std::wcstol(arguments[i + 1], nullptr, 10) : 0;
            if (option == L"--equip") { model.SelectEquipment(static_cast<std::size_t>(value)); ++i; }
            else if (option == L"--team" && i + 1 < count) {
                model.SetTeam(_wcsicmp(arguments[++i], L"T") == 0 ? ui::Team::T : ui::Team::CT);
            }
            else if (option == L"--weapon" && i + 1 < count) {
                for (std::size_t index = 0; index < std::size(ui::EquipmentList); ++index) {
                    if (value < 0 || ui::EquipmentList[index].definition != static_cast<unsigned long>(value)) continue;
                    model.SelectEquipment(index);
                    break;
                }
                ++i;
            }
            else if (option == L"--knife") { model.SelectKnife(static_cast<unsigned>(value)); ++i; }
            else if (option == L"--skin") { model.SelectSkin(static_cast<int>(value)); ++i; }
            else if (option == L"--wear" && i + 1 < count) {
                const float wear = std::wcstof(arguments[++i], nullptr);
                if (std::isfinite(wear)) model.SetWear(wear);
            }
            else if (option == L"--query" && i + 1 < count) { model.SetQuery(arguments[i + 1]); ++i; }
            else if (option == L"--seed") { model.SetSeed(static_cast<int>(value)); ++i; }
            else if (option == L"--stattrak") { model.SetStatTrak(static_cast<int>(value)); ++i; }
            else if (option == L"--stickers" && i + 1 < count) { // ex.: --stickers 37,0,103
                const wchar_t* cursor = arguments[++i];
                for (std::size_t slot = 0; slot < 5 && *cursor; ++slot) {
                    wchar_t* next = nullptr;
                    model.SetSticker(slot, static_cast<std::uint32_t>(std::wcstoul(cursor, &next, 10)));
                    if (next == cursor) break;
                    cursor = *next == L',' ? next + 1 : next;
                }
            }
            else if (option == L"--keychain") { model.SetKeychain(static_cast<std::uint32_t>(value)); ++i; } // id do chaveiro
            else if (option == L"--enable") model.SetEnabled(true);
            else if (option == L"--apply") apply = true;
            else if (option == L"--bench") bench = true;
            else if (option == L"--snapshot" && i+1<count) snapshotPath=arguments[++i];
            else if (option == L"--team-t") model.SetTeam(ui::Team::T);
        }
        LocalFree(arguments);
    }

    if (!snapshotPath.empty()) return menu.SavePreview(snapshotPath) ? 0 : 2;

    WNDCLASSW cls{};
    cls.lpfnWndProc = Procedure; cls.hInstance = instance; cls.lpszClassName = L"OfflineSkinChangerPreview";
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW); cls.style = CS_DROPSHADOW;
    if (!RegisterClassW(&cls)) return 1;
    const auto size = menu.WindowSize();
    const auto window = CreateWindowExW(WS_EX_APPWINDOW, cls.lpszClassName, L"CS2 Offline SkinChanger (preview)",
        WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU,
        (GetSystemMetrics(SM_CXSCREEN) - size.cx) / 2, (GetSystemMetrics(SM_CYSCREEN) - size.cy) / 2, size.cx, size.cy,
        nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    if (apply) SendMessageW(window, ui::MenuMessage::Apply, 0, 0);
    ShowWindow(window, SW_SHOW);
    if (bench) { Benchmark(window, directory, static_cast<float>(size.cx) / ui::MenuView::Width); DestroyWindow(window); }
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    view = nullptr;
    return 0;
}
