#pragma once
#include <windows.h>
#include "../instrumentation/EngineBindings.hpp"

// GetProcAddress exports; call on an ordinary thread, never from DllMain.
// StartInternalMenu and StartCS2Integration require the target window's owner
// thread. No worker is created; the host must keep pumping its messages.
// Start returns a Win32 error code; ERROR_SUCCESS means hooks are installed.
using StartInternalMenuFn = DWORD (WINAPI*)(HWND targetWindow);
using StopInternalSkinChangerFn = void (WINAPI*)();
// 0 = not started, 1 = menu running, 2 = stopped, 3 = initialization failed.
using GetInternalMenuStateFn = int (WINAPI*)();

// Configure before StartInternalMenu. Both nullptr clear a configuration.
// Layout/engine must describe the live build; no default offsets are assumed.
// The engine object must live until state 2 and all caller updates have returned.
// Never reenter UI/control exports from an engine binding callback.
using ConfigureInternalInstrumentationFn = DWORD (WINAPI*)(
    const instrumentation::ItemLayout*, instrumentation::IEngineBindings*);
// Invoke only from the engine update phase. FALSE still supplies a failure report.
using UpdateInternalInstrumentationFn = BOOL (WINAPI*)(instrumentation::ScanReport*);
using GetInternalInstrumentationReportFn = BOOL (WINAPI*)(instrumentation::ScanReport*);

struct CS2IntegrationStatus {
    DWORD size = sizeof(CS2IntegrationStatus);
    DWORD state = 0; // 0 = not started, 1 = installed, 2 = failed, 3 = stopped.
    DWORD lastError = 0;
    int menuState = 0;
    DWORD observedBuild = 0;
    std::uint64_t networkUpdates = 0;
    std::uint64_t cosmeticRefreshes = 0;
    std::uint64_t scans = 0, refreshAttempts = 0, refreshFailures = 0;
    std::uint64_t lastScanUs = 0, maxScanUs = 0;
    std::uint64_t lastRefreshUs = 0, maxRefreshUs = 0, cachedScans = 0;
    std::uint64_t lastPageQueries = 0;
    BOOL localSession = FALSE;
    BOOL remoteSessionsAllowed = FALSE;
    std::uint64_t gloveUpdates = 0, gloveFailures = 0, agentUpdates = 0, agentFailures = 0;
    DWORD gloveState = 0, agentState = 0;
    // HUD weapon list (bottom right): rows cleared so they rebuild with the skin,
    // and lookups that did not find/verify the panel.
    std::uint64_t hudRefreshes = 0, hudMisses = 0;
    // StatTrak module: calls/faults and the game's two conditions for the last
    // weapon (0 = not read, 1 = yes, 2 = no, 3 = fault).
    std::uint64_t statTrakCalls = 0, statTrakFaults = 0;
    DWORD statTrakModel = 0, statTrakItem = 0;
    std::uint64_t statTrakCredits = 0; // kills credited to StatTrak counters
    std::uint64_t weaponsRestored = 0; // skinned weapons that left the local player's hands
    std::uint64_t stickerBuilds = 0;   // sticker decals rebuilt (BuildStickers)
    std::uint32_t stickerGate = 0;     // gates RefreshWeapon left set before the last build (diagnostic only)
    // Read-only probes of what the game's own sticker builder sees, taken just before the
    // last build: stickerRead = kit id the item getter returns for the first slot that has
    // one in the profile (compare with the profile id), stickerKit = 1/2 kit found in the
    // schema (3 = fault), stickerWeapon = 1/2 weapon accepted by the builder's entry check.
    std::uint32_t stickerRead = 0, stickerWant = 0, stickerKit = 0, stickerWeapon = 0;
    // stickerClass: 1 = rebuilt with the game's RebuildWeapon, 2 = direct BuildStickers.
    // stickerLegacy: bit 0 = profile wants the legacy model, bit 1 = the game's sticker
    // placement test says legacy afterwards (must equal bit 0), bit 2 = "body" bodygroup
    // changed, bit 3 = the other choice index was needed, 16 = fault.
    std::uint32_t stickerClass = 0, stickerLegacy = 0;
    // Weapon material owner counts (+0xAC8 composite requests, +0xAB0 finished materials):
    // right after our sticker rebuild, and on the latest scan of a weapon with stickers.
    std::uint32_t stickerCompositesAfter = 0, stickerMaterialsAfter = 0;
    std::uint32_t stickerCompositesLive = 0, stickerMaterialsLive = 0;
    // Wear key offset (thousandths) applied for the last weapon's sticker set (StickerMaterialKey.hpp).
    std::int32_t stickerWearOffset = 0;
    // Slots whose sticker borrows another StickerMarkup Index ("sticker slot N schema"),
    // bit N = slot N, for the last weapon rebuilt (WeaponPlacement.hpp).
    std::uint32_t stickerAnchored = 0;
    // Keychain module (UpdateKeychainModule): calls/faults, the id last applied (0 = removed)
    // and whether the weapon model has the "keychain" model key the game checks first
    // (0 = not read, 1 = yes, 2 = no, 3 = fault).
    std::uint64_t keychainCalls = 0, keychainFaults = 0;
    std::uint32_t keychainId = 0, keychainModel = 0;
    // Keychain module handle on the weapon before our removal call, after it and after the
    // create call (0xFFFFFFFF none, 0xFFFFFFFD lookup failed); keychainOnNodes: low byte =
    // first-person entities with their own module, bits 8+ = how many were checked.
    std::uint32_t keychainBefore = 0, keychainRemoved = 0, keychainCreated = 0, keychainOnNodes = 0;
    std::uint32_t keychainHudResets = 0; // first-person charm copies cleared so the game clones the new one
    std::uint32_t keychainCopies = 0; // most entries found for one keychain attribute (duplicates > 1)
    // Sky override: state (0 off, 1 looking for env_sky, 2 applied, 3 restored, 4 material not
    // loaded, 5 write failed, 6 SkyStateChanged faulted, 8 resource-system load slot not as
    // expected, 9 the blocking load faulted),
    // C_EnvSky entities found in the map, material writes done.
    std::uint32_t skyState = 0, skyEntities = 0;
    std::uint64_t skyUpdates = 0;
    // Walls (outline glow on player pawns): state (0 off, 1 on but no pawn qualifies, 2 glowing,
    // 3 a field read or write failed), pawns glowing now, field writes done, failed writes.
    std::uint32_t wallState = 0, wallTargets = 0;
    std::uint64_t wallWrites = 0, wallFailures = 0;
    // ESP overlay: state (0 not running, 1 hidden, 2 drawing, 3 failed), players drawn last frame,
    // frames drawn and the last frame time in microseconds.
    std::uint32_t espState = 0, espPlayers = 0;
    // Chams: 0 not set up, 1 hook point verified, 2 this build is not supported; pawns wrapped now,
    // frames the effect was applied and structured-exception faults while applying.
    std::uint32_t chamsState = 0, chamsHooked = 0;
    std::uint64_t chamsApplied = 0, chamsFaults = 0, chamsGlowWrites = 0; // glow rewrites done by the frame hook
    std::uint64_t espFrames = 0, espLastFrameUs = 0;

};
// In cs2.exe only: verifies the supported build, configures bindings, finds the
// game window and installs an instance-owned frame callback. Cosmetic writes require
// a verified connected session. The default build additionally requires loopback.
using StartCS2IntegrationFn = DWORD (WINAPI*)(LPVOID);
using GetCS2IntegrationStatusFn = BOOL (WINAPI*)(CS2IntegrationStatus*);
