#pragma once
#include "WindowCommand.hpp"
#include <bcrypt.h>
#include <stdexcept>

namespace window_command {
inline void Require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(std::string(message) + " (Win32 " + std::to_string(GetLastError()) + ")");
}
struct Handle {
    HANDLE value = nullptr;
    explicit Handle(HANDLE handle) : value(handle) {}
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};
class Client {
    HWND window_ = nullptr;
    DWORD process_ = 0, thread_ = 0;
    HMODULE module_ = nullptr;
    HHOOK hook_ = nullptr;
    UINT message_ = 0;
public:
    Client(HWND window, const wchar_t* dll) : window_(window) {
        thread_ = GetWindowThreadProcessId(window_, &process_);
        Require(thread_ != 0, "Target window no longer exists");
        message_ = RegisterWindowMessageW(MessageName);
        Require(message_ != 0, "Could not register control message");
        // DllMain has no startup work. Windows loads the exported hook on the
        // selected GUI thread when its next sent message is dispatched.
        module_ = LoadLibraryW(dll);
        Require(module_ != nullptr, "Could not load the control DLL");
        const auto callback = reinterpret_cast<HOOKPROC>(GetProcAddress(module_, "OfflineWindowHook"));
        if (callback) hook_ = SetWindowsHookExW(WH_CALLWNDPROC, callback, module_, thread_);
        const auto error = GetLastError();
        if (!hook_) {
            FreeLibrary(module_); module_ = nullptr;
            SetLastError(callback ? error : ERROR_PROC_NOT_FOUND);
            Require(false, "Could not install the window-thread hook");
        }
    }
    ~Client() {
        if (hook_) UnhookWindowsHookEx(hook_);
        if (module_) FreeLibrary(module_);
    }
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    Request Execute(Command command, DWORD timeout = 15000) {
        ULONG_PTR nonce = 0;
        if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&nonce), sizeof(nonce), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
            throw std::runtime_error("Could not generate a command identifier");
        const auto name = MappingName(GetCurrentProcessId(), nonce);
        Handle mapping(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Request), name.c_str()));
        const auto mappingError = GetLastError();
        Require(mapping.value != nullptr, "Could not create command mapping");
        if (mappingError == ERROR_ALREADY_EXISTS) throw std::runtime_error("Command identifier collision; retry the command");
        auto* request = static_cast<Request*>(MapViewOfFile(mapping.value, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Request)));
        Require(request != nullptr, "Could not map command");
        struct View { Request* value; ~View() { UnmapViewOfFile(value); } } view{request};
        Request input;
        input.targetProcess = process_; input.targetThread = thread_; input.command = command;
        *request = input;
        DWORD_PTR ignored = 0;
        SetLastError(ERROR_SUCCESS);
        if (!SendMessageTimeoutW(window_, message_, GetCurrentProcessId(), static_cast<LPARAM>(nonce),
            SMTO_ABORTIFHUNG | SMTO_BLOCK | SMTO_ERRORONEXIT, timeout, &ignored)) {
            const auto error = GetLastError();
            throw std::runtime_error("Window-thread command did not finish (Win32 " + std::to_string(error) +
                "). Its outcome is unknown; check --status before retrying.");
        }
        if (InterlockedCompareExchange(&request->completion, Complete, Complete) != Complete)
            throw std::runtime_error("The target did not acknowledge the window-thread command");
        return *request;
    }
};
}
