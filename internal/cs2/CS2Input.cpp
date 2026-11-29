#include "CS2Input.hpp"
extern "C" BOOL WINAPI IsInternalMenuVisible();
namespace cs2 {
namespace {
using Window = void*;
using SetMode = bool (*)(Window, bool);
using GetMode = bool (*)(Window);
using Focus = Window (*)();
using IsMain = bool (*)();
SetMode setRelative = nullptr, setGrab = nullptr;
GetMode getRelative = nullptr, getGrab = nullptr;
Focus getFocus = nullptr;
IsMain isMain = nullptr;
Window capturedWindow = nullptr;
bool restoreRelative = false, restoreGrab = false;
}
void ReleaseInputCapture() noexcept {
    if (!isMain || !isMain() || !capturedWindow) return;
    const auto window = capturedWindow;
    capturedWindow = nullptr;
    setGrab(window, restoreGrab);
    setRelative(window, restoreRelative);
}
void UpdateInputCapture() noexcept {
    if (!isMain || !isMain()) return;
    if (!IsInternalMenuVisible()) { ReleaseInputCapture(); return; }
    if (!capturedWindow) {
        capturedWindow = getFocus();
        if (!capturedWindow) return;
        restoreRelative = getRelative(capturedWindow);
        restoreGrab = getGrab(capturedWindow);
    }
    // Reconcile through SDL on the owner thread. No code or event filters change.
    if (getRelative(capturedWindow)) setRelative(capturedWindow, false);
    if (getGrab(capturedWindow)) setGrab(capturedWindow, false);
}
DWORD InstallInputCapture() {
    const auto sdl = GetModuleHandleW(L"SDL3.dll");
    if (!sdl) return ERROR_MOD_NOT_FOUND;
    getRelative = reinterpret_cast<GetMode>(GetProcAddress(sdl, "SDL_GetWindowRelativeMouseMode"));
    getGrab = reinterpret_cast<GetMode>(GetProcAddress(sdl, "SDL_GetWindowMouseGrab"));
    getFocus = reinterpret_cast<Focus>(GetProcAddress(sdl, "SDL_GetKeyboardFocus"));
    isMain = reinterpret_cast<IsMain>(GetProcAddress(sdl, "SDL_IsMainThread"));
    setRelative = reinterpret_cast<SetMode>(GetProcAddress(sdl, "SDL_SetWindowRelativeMouseMode"));
    setGrab = reinterpret_cast<SetMode>(GetProcAddress(sdl, "SDL_SetWindowMouseGrab"));
    if (!getRelative || !getGrab || !getFocus || !isMain || !setRelative || !setGrab)
        return ERROR_PROC_NOT_FOUND;
    HMODULE pinned = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                           reinterpret_cast<LPCWSTR>(setRelative), &pinned)) return GetLastError();
    return ERROR_SUCCESS;
}
} // namespace cs2
