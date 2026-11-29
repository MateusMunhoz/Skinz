#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

// Walls = outline glow (the game's own renderer, drawn through geometry) plus an ESP overlay.
// Pure decisions and settings live here so they can be checked without the game; the writes are
// in CS2Integration.cpp and the drawing in overlay/EspOverlay.cpp. Field offsets are in
// Offsets.hpp (CGlowProperty).
namespace cs2 {

enum class WallMode : std::uint8_t { Off = 0, Enemies = 1, Everyone = 2 };
enum class GlowColorMode : std::uint8_t { Team = 0, EnemyAlly = 1, Health = 2 };
enum class BoxStyle : std::uint8_t { None = 0, Full = 1, Corners = 2 };
enum class LineMode : std::uint8_t { None = 0, Bottom = 1, Center = 2, Top = 3 };

struct Rgb {
    std::uint8_t r = 0, g = 0, b = 0;
    constexpr bool operator==(const Rgb& o) const noexcept { return r == o.r && g == o.g && b == o.b; }
};

struct WallSettings {
    // --- glow (CGlowProperty written on the entity) ---
    WallMode glow = WallMode::Off;
    WallMode chams = WallMode::Off;                   // model fill drawn by the game's invulnerability effect
    GlowColorMode colorMode = GlowColorMode::Team;   // also colors the ESP
    std::uint8_t glowAlpha = 255;
    std::int32_t glowRange = 8192;                    // game units
    std::int32_t glowStyle = 3;                       // m_iGlowType: 1 and 2 soft halo, 3 crisp outline
    bool glowWeapons = false;                         // dropped weapons
    bool glowBomb = false;                            // planted C4
    // --- ESP overlay ---
    WallMode esp = WallMode::Off;
    BoxStyle box = BoxStyle::Full;
    bool skeleton = true, headDot = false, name = true, health = true, armor = false,
         weapon = true, distance = true, viewLine = false, flags = true;
    LineMode lines = LineMode::None;
    bool espWeapons = false, espBomb = false;
    bool espFill = false;                 // body silhouette filled with the player color, drawn over walls
    std::uint8_t fillAlpha = 130;
    // --- colors ---
    Rgb colorCT{64, 160, 255}, colorT{255, 170, 40}, colorEnemy{255, 70, 70}, colorAlly{70, 230, 120};
    // When on, a player the local player can currently see gets colorVisible instead (glow, chams and ESP).
    bool visibleColor = false;
    Rgb colorVisible{255, 230, 60};
};

inline constexpr std::uint8_t TeamT = 2, TeamCT = 3;
// Source convention: m_lifeState 0 is alive. Health is checked too, so a stale lifeState alone
// never keeps a glow on a dead pawn.
inline constexpr std::uint8_t LifeAlive = 0;
inline constexpr std::int32_t MaxPlausibleHealth = 1000;
// Entity glow types written to m_iGlowType, all seen in game on 1.42.0.1 drawing through walls: 3 is a
// crisp outline, 1 and 2 a softer halo around the silhouette. No type fills the model.
inline constexpr std::int32_t GlowTypeOutline = 3;
inline constexpr bool IsGlowStyle(long v) noexcept { return v >= 1 && v <= 3; }

struct PawnState {
    std::uint8_t team = 0;
    std::int32_t health = 0;
    std::uint8_t lifeState = 0xFF;
    bool isLocal = false;
    bool visible = false; // seen by the local player right now (Visibility.hpp)
};

struct GlowTarget {
    std::uint32_t color = 0;     // bytes R,G,B,A in memory order, i.e. R in the lowest byte
    std::int32_t type = 0;
    std::int32_t range = 0;
    bool glowing = false;
};
constexpr bool operator==(const GlowTarget& a, const GlowTarget& b) noexcept {
    return a.color == b.color && a.type == b.type && a.range == b.range && a.glowing == b.glowing;
}

constexpr std::uint32_t PackColor(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) noexcept {
    return static_cast<std::uint32_t>(r) | static_cast<std::uint32_t>(g) << 8 |
           static_cast<std::uint32_t>(b) << 16 | static_cast<std::uint32_t>(a) << 24;
}
constexpr std::uint32_t PackColor(Rgb c, std::uint8_t a) noexcept { return PackColor(c.r, c.g, c.b, a); }

constexpr bool IsPlayableTeam(std::uint8_t team) noexcept { return team == TeamT || team == TeamCT; }

constexpr bool IsAlive(const PawnState& pawn) noexcept {
    return pawn.lifeState == LifeAlive && pawn.health > 0 && pawn.health <= MaxPlausibleHealth;
}

// localTeam is 0 when unknown; then nothing is picked in Enemies mode (no guessing who is an enemy).
constexpr bool WantsPlayer(WallMode mode, std::uint8_t localTeam, const PawnState& pawn) noexcept {
    if (mode == WallMode::Off || pawn.isLocal || !IsPlayableTeam(pawn.team) || !IsAlive(pawn)) return false;
    if (mode == WallMode::Everyone) return true;
    return IsPlayableTeam(localTeam) && pawn.team != localTeam;
}

// Green at full health to red at 1, linear.
constexpr Rgb HealthColor(std::int32_t health) noexcept {
    const std::int32_t h = health < 1 ? 1 : health > 100 ? 100 : health;
    const auto t = static_cast<std::uint32_t>(h - 1) * 255u / 99u;
    return {static_cast<std::uint8_t>(255u - t), static_cast<std::uint8_t>(t), 0};
}

// The color a player gets in glow and ESP. EnemyAlly falls back to the team color when the local
// team is unknown.
constexpr Rgb PlayerColor(const WallSettings& s, std::uint8_t localTeam, const PawnState& pawn) noexcept {
    if (s.visibleColor && pawn.visible) return s.colorVisible;
    switch (s.colorMode) {
    case GlowColorMode::Health: return HealthColor(pawn.health);
    case GlowColorMode::EnemyAlly:
        if (IsPlayableTeam(localTeam)) return pawn.team == localTeam ? s.colorAlly : s.colorEnemy;
        [[fallthrough]];
    case GlowColorMode::Team:
    default: return pawn.team == TeamCT ? s.colorCT : s.colorT;
    }
}

constexpr GlowTarget PlayerGlow(const WallSettings& s, std::uint8_t localTeam, const PawnState& pawn) noexcept {
    return {PackColor(PlayerColor(s, localTeam, pawn), s.glowAlpha), s.glowStyle, s.glowRange, true};
}
// Dropped weapons and the planted bomb: one fixed color each, not team based.
inline constexpr Rgb WeaponGlowColor{255, 255, 255}, BombGlowColor{255, 40, 40};
constexpr GlowTarget ItemGlow(const WallSettings& s, bool bomb) noexcept {
    return {PackColor(bomb ? BombGlowColor : WeaponGlowColor, s.glowAlpha), s.glowStyle, s.glowRange, true};
}

// The write needed to go from `current` to `wanted`, per field, so unchanged fields are never touched.
struct GlowDelta { bool color = false, type = false, range = false, glowing = false;
    constexpr bool any() const noexcept { return color || type || range || glowing; } };
constexpr GlowDelta Difference(const GlowTarget& current, const GlowTarget& wanted) noexcept {
    return {current.color != wanted.color, current.type != wanted.type,
            current.range != wanted.range, current.glowing != wanted.glowing};
}

inline std::shared_ptr<const WallSettings> wallSettings = std::make_shared<const WallSettings>();
inline std::shared_ptr<const WallSettings> GetWallSettings() noexcept {
    return std::atomic_load_explicit(&wallSettings, std::memory_order_acquire);
}
inline void PublishWallSettings(const WallSettings& settings) {
    std::atomic_store_explicit(&wallSettings, std::make_shared<const WallSettings>(settings), std::memory_order_release);
}

constexpr WallMode WallModeFromInt(long value) noexcept {
    return value == 1 ? WallMode::Enemies : value == 2 ? WallMode::Everyone : WallMode::Off;
}
constexpr WallMode NextWallMode(WallMode mode) noexcept {
    return mode == WallMode::Off ? WallMode::Enemies : mode == WallMode::Enemies ? WallMode::Everyone : WallMode::Off;
}

} // namespace cs2
