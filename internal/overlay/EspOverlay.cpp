#include "EspOverlay.hpp"
#include "EspData.hpp"
#include "../cs2/Build14201.hpp"
#include "../cs2/EspMath.hpp"
#include "../cs2/WallGlow.hpp"
#include "../cs2/Visibility.hpp"
#include "../Offsets.hpp"
#include <windowsx.h>
#include <objidl.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>
// gdiplus.h uses min/max unqualified and the project builds with NOMINMAX.
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

// ESP overlay. The engine thread only publishes which entities exist (EspData.hpp). This thread
// owns a layered window, reads every field itself with SEH-guarded copies and draws with GDI+.
// Every handle is re-validated against the entity list on each read, so a stale roster can only
// make an entity disappear, never be read as another one. Read-only: nothing is written to the game.
extern "C" BOOL WINAPI GetInternalMenuScreenRect(RECT* rect); // NativeMenu.cpp: screen rect of the open menu panel

namespace cs2 {
namespace {
using Address = std::uintptr_t;
namespace S = Offsets::Schema::client_dll;

// ---- guarded reads ------------------------------------------------------------------------
bool ReadRaw(Address address, void* out, std::size_t bytes) noexcept {
    if (address < 0x10000 || address > 0x7FFFFFFFFFFFull || bytes == 0 || bytes > 4096) return false;
    __try { std::memcpy(out, reinterpret_cast<const void*>(address), bytes); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template<class T> bool Read(Address address, T& value) noexcept { return ReadRaw(address, &value, sizeof(T)); }

// Same identity checks as CS2Bindings::Resolve (flags that mark an entity as being deleted).
constexpr std::uint32_t InvalidEntityFlags = 0x1 | 0x2 | 0x4 | 0x10 | 0x20 | 0x100 | 0x200 | 0x400;
Address Resolve(Address client, std::uint32_t handle) noexcept {
    if (!handle || handle >= 0xFFFFFFFEu) return 0;
    const auto index = handle & 0x7FFFu;
    if (index >= 0x7FFFu) return 0;
    Address system = 0, chunk = 0, instance = 0, backref = 0;
    if (!Read(client + Offsets::Globals::client_dll::dwEntityList, system) || !system ||
        !Read(system + build14201::IdentityChunks + (index >> 9) * sizeof(Address), chunk) || !chunk) return 0;
    const auto identity = chunk + (index & 0x1FFu) * build14201::IdentityStride;
    std::uint32_t actual = 0, flags = 0;
    if (!Read(identity, instance) || !instance ||
        !Read(identity + build14201::IdentityHandle, actual) || actual != handle ||
        !Read(identity + build14201::IdentityFlags, flags) || (flags & InvalidEntityFlags) ||
        !Read(instance + build14201::InstanceIdentity, backref) || backref != identity) return 0;
    return instance;
}

bool ReadOrigin(Address entity, Vec3& origin, Address* nodeOut = nullptr) noexcept {
    Address node = 0;
    if (!Read(entity + S::C_BaseEntity::m_pGameSceneNode, node) || !node ||
        !Read(node + S::CGameSceneNode::m_vecAbsOrigin, origin) || !IsFinite(origin)) return false;
    if (std::fabs(origin.x) > 100000.0f || std::fabs(origin.y) > 100000.0f || std::fabs(origin.z) > 100000.0f) return false;
    if (nodeOut) *nodeOut = node;
    return true;
}

struct EspPlayer {
    Vec3 origin;
    std::array<Vec3, BoneCount> bones{};
    bool hasBones = false;
    std::uint8_t team = 0;
    std::int32_t health = 0, armor = 0, clip = -1;
    bool scoped = false, defusing = false;
    float pitch = 0, yaw = 0;
    std::array<char, 33> name{};
    std::uint16_t weapon = 0;
    bool visible = false;
};
struct EspItem { Vec3 position; std::uint16_t definition = 0; bool bomb = false; };
struct EspFrame {
    Matrix4 view{};
    Vec3 localOrigin;
    std::uint8_t localTeam = 0;
    std::uint32_t localController = 0xFFFFFFFFu;
    std::vector<EspPlayer> players;
    std::vector<EspItem> items;
};

bool ReadPlayer(Address client, std::uint32_t handle, const WallSettings& settings, std::uint8_t localTeam,
                std::uint32_t localController, Address localPawn, EspPlayer& out) noexcept {
    const auto pawn = Resolve(client, handle);
    if (!pawn || pawn == localPawn) return false;
    PawnState state;
    if (!Read(pawn + S::C_BaseEntity::m_iTeamNum, state.team) || !Read(pawn + S::C_BaseEntity::m_iHealth, state.health) ||
        !Read(pawn + S::C_BaseEntity::m_lifeState, state.lifeState)) return false;
    if (!WantsPlayer(settings.esp, localTeam, state)) return false;
    std::uint32_t mask[2]{};
    const bool seenNow = Read(pawn + S::C_CSPlayerPawn::m_entitySpottedState + S::EntitySpottedState_t::m_bSpottedByMask, mask) &&
                         IsSpottedBy(mask[0], mask[1], localController);
    out.visible = HoldVisible(pawn, seenNow, GetTickCount64());
    Address node = 0;
    if (!ReadOrigin(pawn, out.origin, &node)) return false;
    out.team = state.team; out.health = state.health;
    // Bones: an array pointer inside the skeleton; unusable arrays (stale, wrong model) just drop the skeleton.
    out.hasBones = false;
    Address bonesPointer = 0;
    std::array<float, BoneCount * 8> raw{};
    if (Read(node + S::CSkeletonInstance::m_modelState + S::CSkeletonInstance::boneArrayInModelState, bonesPointer) && bonesPointer &&
        ReadRaw(bonesPointer, raw.data(), sizeof(raw))) {
        for (std::size_t i = 0; i < BoneCount; ++i) out.bones[i] = {raw[i * 8], raw[i * 8 + 1], raw[i * 8 + 2]};
        out.hasBones = BonesPlausible(out.bones, out.origin);
    }
    std::int32_t armor = 0;
    if (Read(pawn + S::C_CSPlayerPawn::m_ArmorValue, armor) && armor >= 0 && armor <= 100) out.armor = armor;
    std::uint8_t flag = 0;
    out.scoped = Read(pawn + S::C_CSPlayerPawn::m_bIsScoped, flag) && flag == 1;
    out.defusing = Read(pawn + S::C_CSPlayerPawn::m_bIsDefusing, flag) && flag == 1;
    std::array<float, 3> angles{};
    if (Read(pawn + S::C_CSPlayerPawn::m_angEyeAngles, angles) && std::isfinite(angles[0]) && std::isfinite(angles[1])) {
        out.pitch = angles[0]; out.yaw = angles[1];
    }
    // Name from the controller.
    std::uint32_t controllerHandle = 0;
    out.name = {};
    if (Read(pawn + build14201::PawnController, controllerHandle))
        if (const auto controller = Resolve(client, controllerHandle)) {
            ReadRaw(controller + S::CBasePlayerController::m_iszPlayerName, out.name.data(), out.name.size() - 1);
            out.name.back() = 0;
        }
    // Active weapon.
    Address services = 0;
    std::uint32_t activeHandle = 0;
    out.weapon = 0; out.clip = -1;
    if (Read(pawn + S::C_BasePlayerPawn::m_pWeaponServices, services) && services &&
        Read(services + build14201::WeaponServicesActiveWeapon, activeHandle))
        if (const auto weapon = Resolve(client, activeHandle)) {
            std::uint16_t definition = 0;
            if (Read(weapon + S::C_EconEntity::m_AttributeManager + S::C_AttributeContainer::m_Item +
                     S::C_EconItemView::m_iItemDefinitionIndex, definition)) out.weapon = definition;
            std::int32_t clip = -1;
            if (Read(weapon + S::C_BasePlayerWeapon::m_iClip1, clip) && clip >= 0 && clip < 1000) out.clip = clip;
        }
    return true;
}

bool ReadItem(Address client, const EspRoster::Item& item, EspItem& out) noexcept {
    const auto entity = Resolve(client, item.handle);
    if (!entity || !ReadOrigin(entity, out.position)) return false;
    out.bomb = item.bomb;
    out.definition = 0;
    if (!item.bomb) {
        std::uint32_t owner = 0;
        if (!Read(entity + build14201::OwnerHandle, owner) || owner != 0xFFFFFFFFu) return false; // held, not dropped
        Read(entity + S::C_EconEntity::m_AttributeManager + S::C_AttributeContainer::m_Item +
             S::C_EconItemView::m_iItemDefinitionIndex, out.definition);
    }
    return true;
}

bool ReadFrame(Address client, const WallSettings& settings, const EspRoster& roster, EspFrame& frame) noexcept {
    frame.players.clear(); frame.items.clear();
    if (!Read(client + Offsets::Globals::client_dll::dwViewMatrix, frame.view) || !IsFinite(frame.view)) return false;
    Address localPawn = 0;
    if (!Read(client + Offsets::Globals::client_dll::dwLocalPlayerPawn, localPawn) || !localPawn) return false;
    frame.localTeam = 0;
    std::uint8_t team = 0;
    if (Read(localPawn + S::C_BaseEntity::m_iTeamNum, team) && IsPlayableTeam(team)) frame.localTeam = team;
    if (!ReadOrigin(localPawn, frame.localOrigin)) return false;
    frame.localController = 0xFFFFFFFFu;
    Read(localPawn + build14201::PawnController, frame.localController);
    if (settings.esp != WallMode::Off) {
        frame.players.reserve(roster.pawnCount);
        for (std::size_t i = 0; i < roster.pawnCount && i < roster.pawns.size(); ++i) {
            EspPlayer player;
            if (ReadPlayer(client, roster.pawns[i], settings, frame.localTeam, frame.localController, localPawn, player)) frame.players.push_back(player);
        }
    }
    for (std::size_t i = 0; i < roster.itemCount && i < roster.items.size(); ++i) {
        const auto& item = roster.items[i];
        if (item.bomb ? !settings.espBomb : !settings.espWeapons) continue;
        EspItem out;
        if (ReadItem(client, item, out)) frame.items.push_back(out);
    }
    return true;
}

// ---- drawing -------------------------------------------------------------------------------
using namespace Gdiplus;
Color ToColor(Rgb c, BYTE alpha = 255) { return Color(alpha, c.r, c.g, c.b); }

struct Painter {
    Graphics& g;
    const Font& fontMain;
    const Font& fontTiny;
    float width, height;

    void Label(const std::wstring& text, float x, float y, Rgb color, bool centered, bool smallFont = false) {
        StringFormat format;
        format.SetAlignment(centered ? StringAlignmentCenter : StringAlignmentNear);
        format.SetFormatFlags(StringFormatFlagsNoWrap);
        const auto& f = smallFont ? fontTiny : fontMain;
        SolidBrush shadow(Color(220, 0, 0, 0)), brush(ToColor(color));
        g.DrawString(text.c_str(), -1, &f, PointF(x + 1, y + 1), &format, &shadow);
        g.DrawString(text.c_str(), -1, &f, PointF(x, y), &format, &brush);
    }
    void Line(float x0, float y0, float x1, float y1, Rgb color, float w, BYTE alpha = 255) {
        Pen shadow(Color(110, 0, 0, 0), w + 1.5f), pen(ToColor(color, alpha), w);
        g.DrawLine(&shadow, x0, y0, x1, y1);
        g.DrawLine(&pen, x0, y0, x1, y1);
    }
    void Rect(const Box& b, Rgb color) {
        Pen shadow(Color(130, 0, 0, 0), 3.0f), pen(ToColor(color), 1.5f);
        g.DrawRectangle(&shadow, b.left, b.top, b.Width(), b.Height());
        g.DrawRectangle(&pen, b.left, b.top, b.Width(), b.Height());
    }
    void Corners(const Box& b, Rgb color) {
        const float len = std::max(4.0f, std::min(b.Width(), b.Height()) * 0.28f);
        const float x0 = b.left, x1 = b.right, y0 = b.top, y1 = b.bottom;
        const std::array<std::array<float, 4>, 8> segments{{
            {x0, y0, x0 + len, y0}, {x0, y0, x0, y0 + len}, {x1, y0, x1 - len, y0}, {x1, y0, x1, y0 + len},
            {x0, y1, x0 + len, y1}, {x0, y1, x0, y1 - len}, {x1, y1, x1 - len, y1}, {x1, y1, x1, y1 - len}}};
        for (const auto& s : segments) Line(s[0], s[1], s[2], s[3], color, 1.5f);
    }
    void Bar(const Box& b, float offset, std::int32_t value, Rgb fill) {
        const float x = b.left - offset, h = b.Height();
        SolidBrush back(Color(170, 0, 0, 0)), brush(ToColor(fill));
        g.FillRectangle(&back, x - 1, b.top - 1, 5.0f, h + 2);
        const float filled = HealthFill(value, h);
        g.FillRectangle(&brush, x, b.bottom - filled, 3.0f, filled);
    }
};

std::wstring Widen(const char* utf8) {
    wchar_t buffer[64]{};
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buffer, 63);
    return buffer;
}

// Filled body silhouette: thick round-capped strokes along the skeleton, replacing (not blending with)
// what is under them so overlapping limbs stay one flat color. Drawn before the other elements.
void DrawFill(Painter& p, const WallSettings& s, const EspFrame& f, const EspPlayer& pl) {
    if (!pl.hasBones) return;
    PawnState state{pl.team, pl.health, 0, false, pl.visible};
    const Rgb color = PlayerColor(s, f.localTeam, state);
    const Vec3 headTop{pl.bones[BoneHead].x, pl.bones[BoneHead].y, pl.bones[BoneHead].z + 8.0f};
    Box box;
    if (!PlayerBox(f.view, pl.origin, headTop, p.width, p.height, box) || !OnScreen(box, p.width, p.height)) return;
    const float h = box.Height();
    const Color fill(s.fillAlpha, color.r, color.g, color.b);
    p.g.SetCompositingMode(CompositingModeSourceCopy);
    for (std::size_t i = 0; i < SkeletonLinks.size(); ++i) {
        Vec2 a, b;
        if (!WorldToScreen(f.view, pl.bones[SkeletonLinks[i].from], p.width, p.height, a) ||
            !WorldToScreen(f.view, pl.bones[SkeletonLinks[i].to], p.width, p.height, b)) continue;
        // Torso links are thick, neck and head thinner, arms thinnest, legs between.
        const float width = h * (i < 4 ? 0.17f : i == 4 ? 0.08f : i == 5 ? 0.11f : i < 14 ? 0.07f : 0.085f);
        Pen pen(fill, std::max(2.0f, width));
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        p.g.DrawLine(&pen, a.x, a.y, b.x, b.y);
    }
    Vec2 head;
    if (WorldToScreen(f.view, pl.bones[BoneHead], p.width, p.height, head)) {
        const float r = std::max(2.0f, h * 0.075f);
        SolidBrush brush(fill);
        p.g.FillEllipse(&brush, head.x - r, head.y - r, r * 2, r * 2);
    }
    p.g.SetCompositingMode(CompositingModeSourceOver);
}

void DrawPlayer(Painter& p, const WallSettings& s, const EspFrame& f, const EspPlayer& pl) {
    PawnState state{pl.team, pl.health, 0, false, pl.visible};
    const Rgb color = PlayerColor(s, f.localTeam, state);
    const Vec3 headTop = pl.hasBones ? Vec3{pl.bones[BoneHead].x, pl.bones[BoneHead].y, pl.bones[BoneHead].z + 8.0f}
                                      : Vec3{pl.origin.x, pl.origin.y, pl.origin.z + 72.0f};
    Box box;
    if (!PlayerBox(f.view, pl.origin, headTop, p.width, p.height, box) || !OnScreen(box, p.width, p.height)) return;
    const float centerX = (box.left + box.right) * 0.5f;
    if (s.lines != LineMode::None) {
        const float y = s.lines == LineMode::Bottom ? p.height : s.lines == LineMode::Center ? p.height * 0.5f : 0.0f;
        p.Line(p.width * 0.5f, y, centerX, box.bottom, color, 1.0f, 180);
    }
    if (s.box == BoxStyle::Full) p.Rect(box, color);
    else if (s.box == BoxStyle::Corners) p.Corners(box, color);
    if (s.skeleton && pl.hasBones) {
        for (const auto& link : SkeletonLinks) {
            Vec2 a, b;
            if (WorldToScreen(f.view, pl.bones[link.from], p.width, p.height, a) &&
                WorldToScreen(f.view, pl.bones[link.to], p.width, p.height, b)) p.Line(a.x, a.y, b.x, b.y, color, 1.0f, 230);
        }
    }
    if (s.headDot && pl.hasBones) {
        Vec2 head;
        if (WorldToScreen(f.view, pl.bones[BoneHead], p.width, p.height, head)) {
            const float r = std::max(2.0f, box.Height() * 0.05f);
            Pen pen(ToColor(color), 1.5f);
            p.g.DrawEllipse(&pen, head.x - r, head.y - r, r * 2, r * 2);
        }
    }
    if (s.viewLine && pl.hasBones) {
        const Vec3 eye = pl.bones[BoneHead];
        Vec2 a, b;
        if (WorldToScreen(f.view, eye, p.width, p.height, a) &&
            WorldToScreen(f.view, ViewRayEnd(eye, pl.pitch, pl.yaw, 120.0f), p.width, p.height, b)) p.Line(a.x, a.y, b.x, b.y, {255, 255, 255}, 1.0f, 220);
    }
    float barOffset = 7;
    if (s.health) { p.Bar(box, barOffset, pl.health, HealthColor(pl.health)); barOffset += 6; }
    if (s.armor && pl.armor > 0) p.Bar(box, barOffset, pl.armor, {70, 150, 255});
    if (s.name && pl.name[0]) p.Label(Widen(pl.name.data()), centerX, box.top - 15, {255, 255, 255}, true);
    float below = box.bottom + 2;
    if (s.weapon && pl.weapon) {
        wchar_t text[64];
        const char* name = WeaponName(pl.weapon);
        wchar_t wide[32]{};
        if (name) MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, 31); else swprintf_s(wide, L"#%u", static_cast<unsigned>(pl.weapon));
        if (pl.clip >= 0) swprintf_s(text, L"%s [%d]", wide, pl.clip); else swprintf_s(text, L"%s", wide);
        p.Label(text, centerX, below, {230, 230, 230}, true, true);
        below += 12;
    }
    if (s.distance) {
        wchar_t text[32];
        swprintf_s(text, L"%.0fm", UnitsToMeters(Distance(f.localOrigin, pl.origin)));
        p.Label(text, centerX, below, {180, 180, 180}, true, true);
    }
    if (s.flags) {
        float y = box.top;
        if (pl.scoped) { p.Label(L"SCOPED", box.right + 4, y, {120, 200, 255}, false, true); y += 12; }
        if (pl.defusing) p.Label(L"DEFUSING", box.right + 4, y, {255, 90, 90}, false, true);
    }
}

void DrawItem(Painter& p, const EspFrame& f, const EspItem& item) {
    Vec2 at;
    if (!WorldToScreen(f.view, item.position, p.width, p.height, at) || at.x < -50 || at.y < -50 || at.x > p.width + 50 || at.y > p.height + 50) return;
    wchar_t text[48];
    if (item.bomb) swprintf_s(text, L"C4  %.0fm", UnitsToMeters(Distance(f.localOrigin, item.position)));
    else {
        const char* name = WeaponName(item.definition);
        wchar_t wide[32]{};
        if (name) MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, 31); else swprintf_s(wide, L"#%u", static_cast<unsigned>(item.definition));
        swprintf_s(text, L"%s", wide);
    }
    const Rgb color = item.bomb ? BombGlowColor : WeaponGlowColor;
    SolidBrush brush(ToColor(color));
    p.g.FillEllipse(&brush, at.x - 3, at.y - 3, 6.0f, 6.0f);
    p.Label(text, at.x, at.y + 4, color, true, true);
}

// ---- window and thread ---------------------------------------------------------------------
struct Surface {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr, previous = nullptr;
    void* bits = nullptr;
    int width = 0, height = 0;
    void Release() noexcept {
        if (dc) { if (previous) SelectObject(dc, previous); DeleteDC(dc); }
        if (bitmap) DeleteObject(bitmap);
        *this = {};
    }
    bool Create(int w, int h) noexcept {
        Release();
        if (w < 16 || h < 16 || w > 16384 || h > 16384) return false;
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        dc = CreateCompatibleDC(nullptr);
        if (dc) bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!dc || !bitmap || !bits) { Release(); return false; }
        previous = static_cast<HBITMAP>(SelectObject(dc, bitmap));
        width = w; height = h;
        return true;
    }
};

std::atomic<bool> stopRequested{false};
std::atomic<HANDLE> worker{nullptr};
std::atomic<HWND> overlayWindow{nullptr};
std::atomic<unsigned long long> frames{0}, lastFrameUs{0};
std::atomic<unsigned> playersDrawn{0}, overlayState{0};
HWND gameWindow = nullptr;

LRESULT CALLBACK OverlayProcedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(window, message, wp, lp);
}

HWND CreateOverlay(HWND owner) {
    WNDCLASSW cls{};
    cls.lpfnWndProc = OverlayProcedure;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"OfflineSkinChangerEsp";
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    return CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, cls.lpszClassName, L"",
        WS_POPUP, 0, 0, 16, 16, owner, nullptr, cls.hInstance, nullptr);
}

void Present(HWND window, Surface& surface, int x, int y) {
    POINT destination{x, y}, source{0, 0};
    SIZE size{surface.width, surface.height};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(window, nullptr, &destination, &size, surface.dc, &source, 0, &blend, ULW_ALPHA);
}

DWORD WINAPI OverlayThread(LPVOID) {
    GdiplusStartupInput input;
    ULONG_PTR token = 0;
    if (GdiplusStartup(&token, &input, nullptr) != Ok) { overlayState.store(3); return 1; }
    HWND window = CreateOverlay(gameWindow);
    if (!window) { overlayState.store(3); GdiplusShutdown(token); return 1; }
    overlayWindow.store(window);
    Surface surface;
    bool shown = false;
    int shownX = 0, shownY = 0;
    EspFrame frame;
    {
        FontFamily family(L"Segoe UI");
        Font fontMain(&family, 13, FontStyleBold, UnitPixel), fontTiny(&family, 11, FontStyleBold, UnitPixel);
        const auto hide = [&] { if (shown) { ShowWindow(window, SW_HIDE); shown = false; } overlayState.store(1); };
        while (!stopRequested.load()) {
            const auto begin = std::chrono::steady_clock::now();
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
            const auto settings = GetWallSettings();
            const auto roster = GetEspRoster();
            const bool wanted = settings->esp != WallMode::Off || settings->espWeapons || settings->espBomb;
            RECT client{};
            POINT origin{0, 0};
            const bool gameUsable = IsWindow(gameWindow) && !IsIconic(gameWindow) && IsWindowVisible(gameWindow) &&
                GetClientRect(gameWindow, &client) && ClientToScreen(gameWindow, &origin);
            const auto client_ = reinterpret_cast<Address>(GetModuleHandleW(L"client.dll"));
            const bool fresh = roster && GetTickCount64() - roster->publishedAt < 1500;
            if (!wanted || !gameUsable || !client_ || !fresh || client.right < 16 || client.bottom < 16) {
                hide();
                Sleep(wanted ? 30 : 100);
                continue;
            }
            if (surface.width != client.right || surface.height != client.bottom) {
                if (!surface.Create(client.right, client.bottom)) { overlayState.store(3); Sleep(250); continue; }
            }
            if (!ReadFrame(client_, *settings, *roster, frame)) { hide(); Sleep(30); continue; }
            std::memset(surface.bits, 0, static_cast<std::size_t>(surface.width) * surface.height * 4);
            {
                Bitmap bitmap(surface.width, surface.height, surface.width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(surface.bits));
                Graphics g(&bitmap);
                // Nothing is drawn over the menu panel while it is open.
                RECT menu{};
                if (GetInternalMenuScreenRect(&menu))
                    g.SetClip(Gdiplus::Rect(menu.left - origin.x, menu.top - origin.y, menu.right - menu.left, menu.bottom - menu.top), CombineModeExclude);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetTextRenderingHint(TextRenderingHintAntiAlias);
                Painter painter{g, fontMain, fontTiny, static_cast<float>(surface.width), static_cast<float>(surface.height)};
                if (settings->espFill) for (const auto& player : frame.players) DrawFill(painter, *settings, frame, player);
                for (const auto& player : frame.players) DrawPlayer(painter, *settings, frame, player);
                for (const auto& item : frame.items) DrawItem(painter, frame, item);
            }
            if (!shown || shownX != origin.x || shownY != origin.y) {
                SetWindowPos(window, nullptr, origin.x, origin.y, surface.width, surface.height, SWP_NOACTIVATE | SWP_NOZORDER);
                shownX = origin.x; shownY = origin.y;
            }
            Present(window, surface, origin.x, origin.y);
            if (!shown) { ShowWindow(window, SW_SHOWNOACTIVATE); shown = true; }
            overlayState.store(2);
            playersDrawn.store(static_cast<unsigned>(frame.players.size()));
            frames.fetch_add(1);
            const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - begin).count();
            lastFrameUs.store(static_cast<unsigned long long>(elapsed));
            if (elapsed < 15000) Sleep(static_cast<DWORD>((15000 - elapsed) / 1000));
        }
    }
    overlayWindow.store(nullptr);
    surface.Release();
    DestroyWindow(window);
    GdiplusShutdown(token);
    overlayState.store(0);
    return 0;
}
} // namespace

DWORD StartEspOverlay(HWND game) noexcept {
    if (worker.load()) return ERROR_ALREADY_INITIALIZED;
    if (!IsWindow(game)) return ERROR_INVALID_WINDOW_HANDLE;
    gameWindow = game;
    stopRequested.store(false);
    const HANDLE thread = CreateThread(nullptr, 0, OverlayThread, nullptr, 0, nullptr);
    if (!thread) { overlayState.store(3); return GetLastError(); }
    worker.store(thread);
    return ERROR_SUCCESS;
}

void StopEspOverlay() noexcept {
    const HANDLE thread = worker.exchange(nullptr);
    if (!thread) return;
    stopRequested.store(true);
    if (WaitForSingleObject(thread, 3000) == WAIT_TIMEOUT) { /* the thread owns the window; leaking it beats destroying it from here */ }
    CloseHandle(thread);
}

EspOverlayStatus GetEspOverlayStatus() noexcept {
    return {frames.load(), lastFrameUs.load(), playersDrawn.load(), overlayState.load()};
}
} // namespace cs2
