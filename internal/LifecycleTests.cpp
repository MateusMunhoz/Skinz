#include "overlay/overlay.h"
#include "ui/MenuView.hpp"
#include <filesystem>
#include <iostream>
#include <thread>
#include "cs2/CS2Bindings.hpp"
#include "instrumentation/WindowsProcessMemory.hpp"
template<class Predicate> bool Await(Predicate predicate) {
    const auto end = GetTickCount64() + 3000;
    do {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        if (predicate()) return true;
        Sleep(10);
    } while (GetTickCount64() < end);
    return false;
}
int main() {
    wchar_t executable[32768]{};
    GetModuleFileNameW(nullptr, executable, 32768);
    const auto path = std::filesystem::path(executable).parent_path() / L"OfflineSkinChanger.dll";
    const auto module = LoadLibraryW(path.c_str());
    if (!module) return 1;
    auto start = reinterpret_cast<StartCS2IntegrationFn>(GetProcAddress(module, "StartCS2Integration"));
    auto query = reinterpret_cast<GetCS2IntegrationStatusFn>(GetProcAddress(module, "GetCS2IntegrationStatus"));
    auto update = reinterpret_cast<UpdateInternalInstrumentationFn>(GetProcAddress(module, "UpdateInternalInstrumentation"));
    CS2IntegrationStatus status;
    instrumentation::ScanReport report;
    bool ok = start && query && update && query(&status) && status.state == 0 && status.menuState == 0 &&
        start(nullptr) == ERROR_ACCESS_DISABLED_BY_POLICY &&
        query(&status) && status.state == 2 && status.menuState == 0 &&
        !update(&report) && report.status == instrumentation::ScanStatus::EngineUnavailable;
    // Explicitly exercise the native UI in this controlled host. The CS2 entry
    // above must still refuse it. No engine callback/native code runs.
    auto configure = reinterpret_cast<ConfigureInternalInstrumentationFn>(GetProcAddress(module, "ConfigureInternalInstrumentation"));
    auto menuStart = reinterpret_cast<StartInternalMenuFn>(GetProcAddress(module, "StartInternalMenu"));
    auto stop = reinterpret_cast<StopInternalSkinChangerFn>(GetProcAddress(module, "StopInternalSkinChanger"));
    auto state = reinterpret_cast<GetInternalMenuStateFn>(GetProcAddress(module, "GetInternalMenuState"));
    const auto game = CreateWindowW(L"STATIC", L"Controlled UI test", WS_OVERLAPPEDWINDOW, 0, 0, 1280, 800,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ShowWindow(game, SW_SHOWNOACTIVATE);
    const auto previous = GetWindowLongPtrW(game, GWLP_WNDPROC);
    instrumentation::WindowsProcessMemory memory;
    cs2::CS2Bindings binding(memory, 0x180000000, 0x200000000);
    auto layout = binding.Layout();
    ok = ok && configure && menuStart && stop && state && game &&
        configure(&layout, &binding) == ERROR_SUCCESS;
    if (menuStart && game) {
        DWORD wrongThreadResult = ERROR_SUCCESS;
        std::thread wrongThread([&] { wrongThreadResult = menuStart(game); });
        wrongThread.join();
        ok = ok && wrongThreadResult == ERROR_INVALID_THREAD_ID;
    }
    ok = ok && menuStart(game) == ERROR_SUCCESS && Await([&] { return state() == 1; });
    auto panel = FindWindowExW(game, nullptr, L"OfflineSkinChangerV2", nullptr);
    ok = ok && panel && IsWindowVisible(panel) && GetParent(panel) == game &&
        GetWindowThreadProcessId(panel, nullptr) == GetCurrentThreadId() &&
        (GetWindowLongPtrW(panel, GWL_STYLE) & WS_CHILD) && !(GetWindowLongPtrW(panel, GWL_EXSTYLE) & WS_EX_APPWINDOW);
    if (ok) {
        SendMessageW(game, WM_KEYDOWN, VK_INSERT, 1);
        ok = Await([&] { return !IsWindowVisible(panel); });
        SendMessageW(game, WM_KEYDOWN, VK_INSERT, 1 | (1LL << 30));
        Sleep(50);
        ok = ok && !IsWindowVisible(panel);
        SendMessageW(game, WM_KEYDOWN, VK_INSERT, 1);
        ok = ok && Await([&] { return IsWindowVisible(panel); });
        // The menu has no child controls; drive it through its automation messages.
        using namespace ui::MenuMessage;
        ok = ok && SendMessageW(panel, QueryEquipmentCount, 0, 0) == std::size(ui::EquipmentList);
        ok = ok && SendMessageW(panel, SelectEquipment, 6, 0) == 1;  // Desert Eagle
        ok = ok && SendMessageW(panel, SelectSkin, 37, 0) == 1;      // Desert Eagle | Blaze
        ok = ok && SendMessageW(panel, QueryPaint, 0, 0) == 37 && SendMessageW(panel, QueryLegacy, 0, 0) == 0;
        ok = ok && SendMessageW(panel, SelectSkin, 999999, 0) == 0 && SendMessageW(panel, QueryPaint, 0, 0) == 37;
        ok = ok && SendMessageW(panel, SelectKnife, 507, 0) == 0;    // knife models only apply to the knife slot
        ok = ok && SendMessageW(panel, SelectEquipment, 7, 0) == 1;  // Faca
        ok = ok && SendMessageW(panel, SelectKnife, 507, 0) == 1;    // Karambit
        ok = ok && SendMessageW(panel, SelectSkin, 419, 0) == 1;     // Doppler - Phase 2
        ok = ok && SendMessageW(panel, QueryPaint, 0, 0) == 419;
        ok = ok && SendMessageW(panel, SelectEquipment, 8, 0) == 1;
        ok = ok && SendMessageW(panel, SelectGlove, 5030, 0) == 1;
        ok = ok && SendMessageW(panel, SelectSkin, 10038, 0) == 1;
        ok = ok && SendMessageW(panel, SelectSkin, 419, 0) == 0;
        ok = ok && SendMessageW(panel, SelectEquipment, 9, 0) == 1;
        ok = ok && SendMessageW(panel, SelectSkin, 4613, 0) == 1;
        // CT preset: the Rifles strip starts with the M4A4 (the AK-47 is T-only).
        SendMessageW(panel, SelectEquipment, 1, 0);
        const auto riflePaint = SendMessageW(panel, QueryPaint, 0, 0);
        SendMessageW(panel, SelectEquipment, 2, 0);                  // M4A1-S, same strip
        ok = ok && SendMessageW(panel, SelectSkin, 430, 0) == 1;     // Hyper Beast, so the M4A4 click is observable
        ok = ok && SendMessageW(panel, SetSeed, 4321, 0) == 1000 && SendMessageW(panel, QuerySeed, 0, 0) == 1000;
        // Open the Rifles tab's list; its first item is the M4A4 (the AK-47 is T-only).
        const auto first = SendMessageW(panel, OpenCategory, 2, 0);
        ok = ok && first != 0;
        // Reproduce SDL retaining parent capture: a parent-coordinate click on
        // the M4A4 item must reach the embedded, scaled child and release capture.
        RECT client{}; GetClientRect(panel, &client);
        const float scale = client.right / 1200.0f;
        POINT point{static_cast<LONG>(LOWORD(first) * scale), static_cast<LONG>(HIWORD(first) * scale)};
        MapWindowPoints(panel, game, &point, 1);
        SetCapture(game);
        SendMessageW(game, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(point.x, point.y));
        ok = ok && GetCapture() != game && Await([&] { return SendMessageW(panel, QueryPaint, 0, 0) == riflePaint; });
    }
    if (stop) stop();
    ok = ok && Await([&] { return state && state() == 2; }) && GetWindowLongPtrW(game, GWLP_WNDPROC) == previous;
    MSG quit{};
    ok = ok && !PeekMessageW(&quit, nullptr, WM_QUIT, WM_QUIT, PM_REMOVE);
    if (game) DestroyWindow(game);
    // Deliberately leave the module resident through process exit.
    std::cout << (ok ? "Explicit non-CS2 entry rejected; menu used the existing owner thread; Insert and cleanup passed without WM_QUIT.\n" : "Lifecycle failed\n");
    return ok ? 0 : 2;
}
