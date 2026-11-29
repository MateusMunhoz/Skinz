#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// Pure ESP geometry, checkable without the game.
// Coordinate system: Source 2 world, +Z up, units are game units (16 units = 1 foot).
// The view matrix is the game's combined view-projection, ROW-major, 4x4 floats, applied to a
// column vector (x, y, z, 1): clip = M * p. Row 0 gives X, row 1 gives Y, row 3 gives W (the
// depth along the camera forward). Row 2 (depth for the z-buffer) is not used here.
// Screen space: pixels, origin top-left, y down. Angles in degrees.
namespace cs2 {

struct Vec3 { float x = 0, y = 0, z = 0; };
struct Vec2 { float x = 0, y = 0; };
using Matrix4 = std::array<float, 16>;

inline bool IsFinite(const Vec3& v) noexcept { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
inline bool IsFinite(const Matrix4& m) noexcept {
    for (const float v : m) if (!std::isfinite(v)) return false;
    return true;
}
inline float Distance(const Vec3& a, const Vec3& b) noexcept {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// 16 units = 1 foot = 0.3048 m.
inline float UnitsToMeters(float units) noexcept { return units * (0.3048f / 16.0f); }

// A world point to pixels. False for points behind the camera (w <= epsilon), non-finite input,
// or a degenerate viewport. Points far outside the viewport still project (callers clip).
inline bool WorldToScreen(const Matrix4& m, const Vec3& p, float width, float height, Vec2& out) noexcept {
    if (!(width >= 1.0f) || !(height >= 1.0f) || !IsFinite(p)) return false;
    const float w = m[12] * p.x + m[13] * p.y + m[14] * p.z + m[15];
    if (!(w > 0.001f)) return false;
    const float sx = (m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3]) / w;
    const float sy = (m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7]) / w;
    if (!std::isfinite(sx) || !std::isfinite(sy)) return false;
    out = {width * 0.5f + sx * width * 0.5f, height * 0.5f - sy * height * 0.5f};
    return true;
}

struct Box { float left = 0, top = 0, right = 0, bottom = 0;
    float Width() const noexcept { return right - left; }
    float Height() const noexcept { return bottom - top; } };

// 2D box from the feet point and a point above the head. Width is a fixed fraction of the
// screen height, the usual upright-player approximation.
inline bool PlayerBox(const Matrix4& m, const Vec3& feet, const Vec3& headTop, float width, float height, Box& out) noexcept {
    Vec2 f, h;
    if (!WorldToScreen(m, feet, width, height, f) || !WorldToScreen(m, headTop, width, height, h)) return false;
    const float boxHeight = f.y - h.y;
    if (!(boxHeight > 1.0f) || boxHeight > height * 4.0f) return false;
    const float boxWidth = boxHeight * 0.5f, centerX = (f.x + h.x) * 0.5f;
    out = {centerX - boxWidth * 0.5f, h.y, centerX + boxWidth * 0.5f, f.y};
    return true;
}

// True if the box overlaps the viewport at all (cheap cull before drawing).
inline bool OnScreen(const Box& b, float width, float height) noexcept {
    return b.right >= 0 && b.bottom >= 0 && b.left <= width && b.top <= height;
}

// Player skeleton, indices into the bone array of the player models on 1.42.0.1. Read from the live
// game on 2026-11-28 for ctm_st6, ctm_sas and tm_phoenix (same layout in all three): 0 root,
// 1 pelvis, 2..4 spine, 5 chest, 6 neck, 7 head, 8..11 one arm, 12..15 the other arm,
// 17..19 one leg, 20..22 the other leg (hip, knee, ankle). Layout of an entry: float3 position,
// float scale, float4 rotation, 32 bytes.
inline constexpr std::size_t BoneCount = 23;
inline constexpr std::size_t BoneHead = 7, BoneNeck = 6;
struct BoneLink { std::uint8_t from, to; };
inline constexpr std::array<BoneLink, 20> SkeletonLinks{{
    {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7},
    {5, 8}, {8, 9}, {9, 10}, {10, 11},
    {5, 12}, {12, 13}, {13, 14}, {14, 15},
    {1, 17}, {17, 18}, {18, 19},
    {1, 20}, {20, 21}, {21, 22}}};

// Every bone of a skeleton must sit near the player's origin; a stale or wrong array fails this.
inline bool BonesPlausible(const std::array<Vec3, BoneCount>& bones, const Vec3& origin) noexcept {
    for (const auto& b : bones) {
        if (!IsFinite(b)) return false;
        if (std::fabs(b.x - origin.x) > 150.0f || std::fabs(b.y - origin.y) > 150.0f ||
            b.z < origin.z - 40.0f || b.z > origin.z + 160.0f) return false;
    }
    return true;
}

// Point along the player's view direction (pitch positive = looking down), `length` units from `from`.
inline Vec3 ViewRayEnd(const Vec3& from, float pitchDegrees, float yawDegrees, float length) noexcept {
    constexpr float kDegToRad = 3.14159265358979f / 180.0f;
    const float pitch = pitchDegrees * kDegToRad, yaw = yawDegrees * kDegToRad;
    return {from.x + std::cos(pitch) * std::cos(yaw) * length,
            from.y + std::cos(pitch) * std::sin(yaw) * length,
            from.z - std::sin(pitch) * length};
}

// Health bar fill height in pixels for a bar of `barHeight`.
inline float HealthFill(std::int32_t health, float barHeight) noexcept {
    const float t = health < 0 ? 0.0f : health > 100 ? 1.0f : static_cast<float>(health) / 100.0f;
    return barHeight * t;
}

// Item definition index to a short weapon name. Indices from the CS item schema, the same
// numbering SkinCatalog.hpp uses for weapons; grenade, C4 and knife numbers are not in this
// project's catalogs and are unverified on this build. Unknown -> nullptr (callers print the id).
inline const char* WeaponName(unsigned definition) noexcept {
    switch (definition) {
    case 1: return "Desert Eagle"; case 2: return "Dual Berettas"; case 3: return "Five-SeveN";
    case 4: return "Glock-18"; case 7: return "AK-47"; case 8: return "AUG"; case 9: return "AWP";
    case 10: return "FAMAS"; case 11: return "G3SG1"; case 13: return "Galil AR"; case 14: return "M249";
    case 16: return "M4A4"; case 17: return "MAC-10"; case 19: return "P90"; case 23: return "MP5-SD";
    case 24: return "UMP-45"; case 25: return "XM1014"; case 26: return "PP-Bizon"; case 27: return "MAG-7";
    case 28: return "Negev"; case 29: return "Sawed-Off"; case 30: return "Tec-9"; case 31: return "Zeus x27";
    case 32: return "P2000"; case 33: return "MP7"; case 34: return "MP9"; case 35: return "Nova";
    case 36: return "P250"; case 38: return "SCAR-20"; case 39: return "SG 553"; case 40: return "SSG 08";
    case 60: return "M4A1-S"; case 61: return "USP-S"; case 63: return "CZ75-Auto"; case 64: return "R8 Revolver";
    case 43: return "Flashbang"; case 44: return "HE Grenade"; case 45: return "Smoke"; case 46: return "Molotov";
    case 47: return "Decoy"; case 48: return "Incendiary"; case 49: return "C4";
    default: return (definition == 42 || definition == 59 || (definition >= 500 && definition <= 526)) ? "Knife" : nullptr;
    }
}

} // namespace cs2
