#pragma once
#include <windows.h>
namespace cs2 {
// Resolve SDL public APIs without patching code. Calls use the video thread.
DWORD InstallInputCapture();
void UpdateInputCapture() noexcept;
void ReleaseInputCapture() noexcept;
}
