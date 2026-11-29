#include "WindowCommand.hpp"
extern "C" DWORD WINAPI StartCS2Integration(LPVOID);
extern "C" BOOL WINAPI GetCS2IntegrationStatus(CS2IntegrationStatus*);
extern "C" BOOL WINAPI GetInternalInstrumentationReport(instrumentation::ScanReport*);
extern "C" void WINAPI StopInternalSkinChanger();
extern "C" DWORD WINAPI ReloadInternalProfiles();

// Windows calls this on the existing owner of the selected window, after the
// loader lock has been released. No arbitrary function addresses are accepted.
extern "C" __declspec(dllexport) LRESULT CALLBACK OfflineWindowHook(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0 && lp) {
        const auto& message = *reinterpret_cast<const CWPSTRUCT*>(lp);
        const auto control = RegisterWindowMessageW(window_command::MessageName);
        if (control && message.message == control) {
            HANDLE mapping = nullptr;
            window_command::Request* shared = nullptr;
            try {
                const auto name = window_command::MappingName(static_cast<DWORD>(message.wParam), static_cast<ULONG_PTR>(message.lParam));
                mapping = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
                if (mapping) shared = static_cast<window_command::Request*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(*shared)));
                if (shared) {
                    const auto input = *shared;
                    if (input.magic == window_command::Magic && input.size == sizeof(input) &&
                        input.targetProcess == GetCurrentProcessId() && input.targetThread == GetCurrentThreadId() &&
                        InterlockedCompareExchange(&shared->completion, window_command::Running, window_command::Pending) == window_command::Pending) {
                        auto output = input;
                        output.executionThread = GetCurrentThreadId();
                        output.result = ERROR_SUCCESS;
                        switch (input.command) {
                        case window_command::Command::Start: output.result = StartCS2Integration(nullptr); break;
                        case window_command::Command::Status: break;
                        case window_command::Command::Stop: StopInternalSkinChanger(); break;
                        case window_command::Command::Reload: output.result = ReloadInternalProfiles(); break;
                        default: output.result = ERROR_INVALID_PARAMETER; break;
                        }
                        if (!GetCS2IntegrationStatus(&output.status) || !GetInternalInstrumentationReport(&output.report))
                            output.result = ERROR_GEN_FAILURE;
                        output.completion = window_command::Running;
                        *shared = output;
                        InterlockedExchange(&shared->completion, window_command::Complete);
                    }
                }
            } catch (...) {
                if (shared) {
                    shared->result = ERROR_GEN_FAILURE;
                    InterlockedExchange(&shared->completion, window_command::Complete);
                }
            }
            if (shared) UnmapViewOfFile(shared);
            if (mapping) CloseHandle(mapping);
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}
BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(module);
    return TRUE;
}
