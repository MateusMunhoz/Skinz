#pragma once
#include "overlay/overlay.h"
#include <string>
#include <type_traits>

// A fixed command protocol, not a remote function/pointer invocation API.
// Each request owns a mapping, so timeouts cannot free an active callback's data.
namespace window_command {
inline constexpr wchar_t MessageName[] = L"OfflineSkinChanger.WindowCommand.v1";
inline constexpr DWORD Magic = 0x534B4331;
// Reload re-reads OfflineSkins.ini and publishes it, like Apply in the menu for every slot.
enum class Command : DWORD { Start = 1, Status = 2, Stop = 3, Reload = 4 };
enum : LONG { Pending = 0, Running = 1, Complete = 2 };
struct Request {
    DWORD magic = Magic, size = sizeof(Request);
    DWORD targetProcess = 0, targetThread = 0;
    Command command = Command::Status;
    LONG completion = Pending;
    DWORD result = ERROR_IO_PENDING, executionThread = 0;
    CS2IntegrationStatus status;
    instrumentation::ScanReport report;
};
static_assert(std::is_trivially_copyable_v<Request>);
inline std::wstring MappingName(DWORD caller, ULONG_PTR nonce) {
    return L"Local\\OfflineSkinChanger.Command.v1." + std::to_wstring(caller) + L"." + std::to_wstring(nonce);
}
}
