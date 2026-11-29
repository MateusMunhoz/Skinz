#include "../WindowCommandClient.hpp"
#include "GameBuildCheck.hpp"
#include <tlhelp32.h>
#include <filesystem>
#include <iostream>
#include <cwchar>
using window_command::Handle;
using window_command::Require;
namespace {
DWORD FindCS2() {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    Require(snapshot.value != INVALID_HANDLE_VALUE, "Could not list processes");
    PROCESSENTRY32W entry{sizeof(entry)};
    DWORD found = 0;
    if (Process32FirstW(snapshot.value, &entry)) do {
        if (_wcsicmp(entry.szExeFile, L"cs2.exe") != 0) continue;
        if (found) throw std::runtime_error("Multiple cs2.exe processes found; close the extra test instance");
        found = entry.th32ProcessID;
    } while (Process32NextW(snapshot.value, &entry));
    if (!found) throw std::runtime_error("CS2 is not running. Start the game first");
    return found;
}
std::uintptr_t Module(DWORD pid, const std::wstring& name, std::wstring* path = nullptr) {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid));
    Require(snapshot.value != INVALID_HANDLE_VALUE, "Could not list target modules");
    MODULEENTRY32W entry{sizeof(entry)};
    if (Module32FirstW(snapshot.value, &entry)) do {
        if (_wcsicmp(entry.szModule, name.c_str()) != 0) continue;
        if (path) *path = entry.szExePath;
        return reinterpret_cast<std::uintptr_t>(entry.modBaseAddr);
    } while (Module32NextW(snapshot.value, &entry));
    return 0;
}

struct WindowSearch { DWORD process; HWND window = nullptr; LONG64 area = 0; };
BOOL CALLBACK FindWindow(HWND window, LPARAM data) {
    auto& search = *reinterpret_cast<WindowSearch*>(data);
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != search.process || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
    RECT client{};
    if (!GetClientRect(window, &client)) return TRUE;
    const auto area = static_cast<LONG64>(client.right) * client.bottom;
    if (area > search.area) { search.window = window; search.area = area; }
    return TRUE;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc == 3 && wcscmp(argv[1], L"--check") == 0) {
            const auto bin = std::filesystem::absolute(argv[2]).parent_path();
            cs2::CheckGameFiles(bin.parent_path().parent_path() / L"csgo/bin/win64/client.dll", bin / L"engine2.dll");
            std::cout << "CS2 1.42.0.1 file bindings match (build " << cs2::build14201::Revision
                      << "). Runtime loading and online compatibility are not verified by this check.\n";
            return 0;
        }
        const bool statusOnly = argc == 2 && wcscmp(argv[1], L"--status") == 0;
        const bool stopOnly = argc == 2 && wcscmp(argv[1], L"--stop") == 0;
        const bool reloadOnly = argc == 2 && wcscmp(argv[1], L"--reload") == 0;
        if (argc > 1 && !statusOnly && !stopOnly && !reloadOnly) throw std::runtime_error("Usage: OfflineLauncher.exe [--status|--stop|--reload|--check PATH_TO_CS2_EXE]");
        wchar_t executable[32768]{};
        Require(GetModuleFileNameW(nullptr, executable, 32768) != 0, "Could not locate loader");
        const auto dll = std::filesystem::path(executable).parent_path() / L"OfflineSkinChanger.dll";
        const auto pid = FindCS2();
        std::wstring loadedPath;
        const auto module = Module(pid, L"OfflineSkinChanger.dll", &loadedPath);
        if (module && _wcsicmp(loadedPath.c_str(), dll.c_str()) != 0)
            throw std::runtime_error("Another OfflineSkinChanger.dll is loaded; restart the test game before switching builds");
        if (!module && (statusOnly || stopOnly || reloadOnly)) throw std::runtime_error("Integration is not loaded");
        if (!module) {
            std::wstring clientPath, enginePath;
            Require(Module(pid, L"client.dll", &clientPath) && Module(pid, L"engine2.dll", &enginePath),
                    "Game modules are not ready");
            cs2::CheckGameFiles(clientPath, enginePath);
        }
        WindowSearch search{pid};
        EnumWindows(FindWindow, reinterpret_cast<LPARAM>(&search));
        if (!search.window) throw std::runtime_error("The game window is not ready; retry after it opens");
        window_command::Client control(search.window, dll.c_str());
        const auto response = control.Execute(stopOnly ? window_command::Command::Stop :
            reloadOnly ? window_command::Command::Reload :
            statusOnly ? window_command::Command::Status : window_command::Command::Start);
        if (response.result != ERROR_SUCCESS && response.result != ERROR_ALREADY_INITIALIZED) {
            std::cerr << "Window-thread command returned Win32 " << response.result << '\n';
            if (response.result == ERROR_ACCESS_DISABLED_BY_POLICY) std::cerr << "The DLL can only initialize in cs2.exe.\n";
            if (response.result == ERROR_REVISION_MISMATCH) std::cerr << "A runtime binding did not match the verified layout.\n";
            return 2;
        }
        if (stopOnly) {
            std::cout << "Stop requested on existing window thread " << response.executionThread << ".\n";
            return 0;
        }
        const auto& status = response.status;
        const auto& report = response.report;
        std::cout << "PID=" << pid << " controlThread=" << response.executionThread << " integration=" << status.state << " build=" << status.observedBuild
                  << " overlay=" << status.menuState << " networkUpdates=" << status.networkUpdates
                  << " cosmeticRefreshes=" << status.cosmeticRefreshes
                  << " scans=" << status.scans << " refreshAttempts=" << status.refreshAttempts
                  << " refreshFailures=" << status.refreshFailures << " lastScanUs=" << status.lastScanUs
                  << " maxScanUs=" << status.maxScanUs
                  << " lastRefreshUs=" << status.lastRefreshUs << " maxRefreshUs=" << status.maxRefreshUs
                  << " cachedScans=" << status.cachedScans
                  << " pageQueries=" << status.lastPageQueries
                  << " localSession=" << status.localSession
                  << " remoteSessionsAllowed=" << status.remoteSessionsAllowed
                  << " gloveUpdates=" << status.gloveUpdates << " gloveFailures=" << status.gloveFailures
                  << " gloveState=" << status.gloveState << " agentUpdates=" << status.agentUpdates
                  << " agentFailures=" << status.agentFailures << " agentState=" << status.agentState
                  << " hudRefreshes=" << status.hudRefreshes << " hudMisses=" << status.hudMisses
                  << " statTrakCalls=" << status.statTrakCalls << " statTrakFaults=" << status.statTrakFaults
                  << " statTrakModel=" << status.statTrakModel << " statTrakItem=" << status.statTrakItem
                  << " statTrakCredits=" << status.statTrakCredits << " weaponsRestored=" << status.weaponsRestored << " stickerBuilds=" << status.stickerBuilds << " stickerGate=" << status.stickerGate
                  << " stickerWant=" << status.stickerWant << " stickerRead=" << status.stickerRead
                  << " stickerKit=" << status.stickerKit << " stickerWeapon=" << status.stickerWeapon
                  << " stickerClass=" << status.stickerClass << " stickerLegacy=" << status.stickerLegacy
                  << " composites=" << status.stickerCompositesAfter << "/" << status.stickerCompositesLive
                  << " materials=" << status.stickerMaterialsAfter << "/" << status.stickerMaterialsLive
                  << " stickerWearKey=" << status.stickerWearOffset
                  << " stickerAnchored=" << status.stickerAnchored
                  << " keychainCalls=" << status.keychainCalls << " keychainFaults=" << status.keychainFaults
                  << " keychainId=" << status.keychainId << " keychainModel=" << status.keychainModel
                  << std::hex << " keychainBefore=" << status.keychainBefore << " keychainRemoved=" << status.keychainRemoved
                  << " keychainCreated=" << status.keychainCreated << std::dec << " keychainOnNodes=" << status.keychainOnNodes << " keychainCopies=" << status.keychainCopies << " keychainHudResets=" << status.keychainHudResets
                  << " skyState=" << status.skyState << " skyEntities=" << status.skyEntities << " skyUpdates=" << status.skyUpdates
                  << " wallState=" << status.wallState << " wallTargets=" << status.wallTargets
                  << " wallWrites=" << status.wallWrites << " wallFailures=" << status.wallFailures
                  << " espState=" << status.espState << " espPlayers=" << status.espPlayers
                  << " espFrames=" << status.espFrames << " espLastFrameUs=" << status.espLastFrameUs
                  << " chamsState=" << status.chamsState << " chamsHooked=" << status.chamsHooked
                  << " chamsApplied=" << status.chamsApplied << " chamsFaults=" << status.chamsFaults << " chamsGlowWrites=" << status.chamsGlowWrites
                  << " scanStatus=" << static_cast<int>(report.status) << " updated=" << report.updated
                  << " unchanged=" << report.unchanged << " skipped=" << report.skipped
                  << " handles=" << report.handles
                  << " invalidEntities=" << report.invalidEntities << '\n';
        if (status.state != 1) { std::cerr << "Integration is not running (state=" << status.state << ").\n"; return 2; }
        // Integracao ativa sem o menu na janela do jogo nao serve: o usuario nao tem como escolher skins.
        if (status.menuState != 1) { std::cerr << "The in-game menu was not created (overlay=" << status.menuState << ").\n"; return 3; }
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
