#include "WindowCommandClient.hpp"
#include <filesystem>
#include <iostream>
#include <cwchar>

namespace {
struct HostInfo { HWND window = nullptr; DWORD thread = 0; };
constexpr UINT PauseHost = WM_APP + 80;
HANDLE paused = nullptr, resumed = nullptr;
LRESULT CALLBACK HostProcedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_CLOSE) { DestroyWindow(window); return 0; }
    if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (message == PauseHost) {
        SetEvent(paused);
        Sleep(300);
        SetEvent(resumed);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}
int RunHost(const std::wstring& name) {
    window_command::Handle mapping(OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name.c_str()));
    if (!mapping.value) return 10;
    auto* info = static_cast<HostInfo*>(MapViewOfFile(mapping.value, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(HostInfo)));
    if (!info) return 11;
    window_command::Handle ready(OpenEventW(EVENT_MODIFY_STATE, FALSE, (name + L".ready").c_str()));
    window_command::Handle pauseEvent(OpenEventW(EVENT_MODIFY_STATE, FALSE, (name + L".paused").c_str()));
    window_command::Handle resumeEvent(OpenEventW(EVENT_MODIFY_STATE, FALSE, (name + L".resumed").c_str()));
    paused = pauseEvent.value; resumed = resumeEvent.value;
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr); cls.lpfnWndProc = HostProcedure;
    cls.lpszClassName = L"OfflineWindowCommandTestHost";
    if (!RegisterClassW(&cls)) return 12;
    info->thread = GetCurrentThreadId();
    info->window = CreateWindowW(cls.lpszClassName, L"Controlled command host", WS_OVERLAPPEDWINDOW,
        0, 0, 320, 240, nullptr, nullptr, cls.hInstance, nullptr);
    if (!info->window) return 13;
    SetEvent(ready.value);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    UnmapViewOfFile(info);
    return 0;
}
void Check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc == 3 && std::wcscmp(argv[1], L"--host") == 0) return RunHost(argv[2]);
    HWND hostWindow = nullptr;
    try {
        wchar_t executable[32768]{};
        GetModuleFileNameW(nullptr, executable, 32768);
        const auto dll = std::filesystem::path(executable).parent_path() / L"OfflineSkinChanger.dll";
        const auto name = L"Local\\OfflineWindowCommandTest." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount64());
        window_command::Handle mapping(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(HostInfo), name.c_str()));
        Check(mapping.value != nullptr, "Host mapping failed");
        auto* info = static_cast<HostInfo*>(MapViewOfFile(mapping.value, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(HostInfo)));
        Check(info != nullptr, "Host mapping view failed");
        struct View { void* data; ~View() { UnmapViewOfFile(data); } } view{info};
        *info = {};
        window_command::Handle ready(CreateEventW(nullptr, TRUE, FALSE, (name + L".ready").c_str()));
        window_command::Handle pauseEvent(CreateEventW(nullptr, TRUE, FALSE, (name + L".paused").c_str()));
        window_command::Handle resumeEvent(CreateEventW(nullptr, TRUE, FALSE, (name + L".resumed").c_str()));
        Check(ready.value && pauseEvent.value && resumeEvent.value, "Host events failed");
        auto command = L"\"" + std::wstring(executable) + L"\" --host \"" + name + L"\"";
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        Check(CreateProcessW(executable, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
            nullptr, nullptr, &startup, &process) != FALSE, "Controlled host launch failed");
        window_command::Handle processHandle(process.hProcess), primaryThread(process.hThread);
        Check(WaitForSingleObject(ready.value, 5000) == WAIT_OBJECT_0, "Controlled host was not ready");
        hostWindow = info->window;
        Check(info->thread == process.dwThreadId, "Host window is not on the original process thread");
        {
            window_command::Client client(hostWindow, dll.c_str());
            const auto status = client.Execute(window_command::Command::Status);
            Check(status.result == ERROR_SUCCESS && status.status.state == 0 && status.status.menuState == 0,
                "Loading the hook must not automatically initialize the integration");
            Check(status.executionThread == process.dwThreadId, "Status ran outside the existing primary thread");
            const auto start = client.Execute(window_command::Command::Start);
            Check(start.result == ERROR_ACCESS_DISABLED_BY_POLICY && start.executionThread == process.dwThreadId,
                "Explicit non-CS2 start must be rejected on the existing thread");
            const auto after = client.Execute(window_command::Command::Status);
            Check(after.status.state == 2 && after.status.lastError == ERROR_ACCESS_DISABLED_BY_POLICY,
                "Command state was not preserved");
            const auto invalid = client.Execute(static_cast<window_command::Command>(99));
            Check(invalid.result == ERROR_INVALID_PARAMETER, "Unknown command was not rejected");
            PostMessageW(hostWindow, PauseHost, 0, 0);
            Check(WaitForSingleObject(pauseEvent.value, 1000) == WAIT_OBJECT_0, "Host did not pause");
            bool timedOut = false;
            try { client.Execute(window_command::Command::Status, 25); }
            catch (const std::runtime_error& error) {
                timedOut = std::string(error.what()).find("outcome is unknown") != std::string::npos;
            }
            Check(timedOut, "Unresponsive owner did not produce the expected timeout");
            Check(WaitForSingleObject(resumeEvent.value, 2000) == WAIT_OBJECT_0, "Host did not resume");
            const auto recovered = client.Execute(window_command::Command::Status);
            Check(recovered.result == ERROR_SUCCESS && recovered.executionThread == process.dwThreadId,
                "Command transport did not recover after timeout");
            const auto stop = client.Execute(window_command::Command::Stop);
            Check(stop.result == ERROR_SUCCESS && stop.executionThread == process.dwThreadId, "Stop used the wrong thread");
        }
        PostMessageW(hostWindow, WM_CLOSE, 0, 0);
        Check(WaitForSingleObject(processHandle.value, 3000) == WAIT_OBJECT_0, "Host did not exit cleanly");
        hostWindow = nullptr;
        DWORD exitCode = 0;
        GetExitCodeProcess(processHandle.value, &exitCode);
        Check(exitCode == 0, "Controlled host failed");
        std::cout << "Cross-process hook commands used the original window thread; rejection, status, stop and timeout recovery passed.\n";
        return 0;
    } catch (const std::exception& error) {
        if (hostWindow) PostMessageW(hostWindow, WM_CLOSE, 0, 0);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
