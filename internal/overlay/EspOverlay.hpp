#pragma once
#include <windows.h>

namespace cs2 {
// Starts the ESP overlay: an owned, click-through, per-pixel-alpha window over the game window,
// drawn from its own thread. Idempotent. Returns a Win32 error code.
DWORD StartEspOverlay(HWND game) noexcept;
// Stops and joins the thread and destroys the window. Idempotent; never call from the overlay thread.
void StopEspOverlay() noexcept;
// Counters for --status: frames drawn, last frame time in microseconds, players drawn last frame,
// and the overlay state (0 = not running, 1 = hidden, 2 = drawing, 3 = failed to start).
struct EspOverlayStatus { unsigned long long frames = 0, lastFrameUs = 0; unsigned players = 0, state = 0; };
EspOverlayStatus GetEspOverlayStatus() noexcept;
}
