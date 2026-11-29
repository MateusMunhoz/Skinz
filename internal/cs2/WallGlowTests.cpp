#include "WallGlow.hpp"
#include "WallOptions.hpp"
#include "EspMath.hpp"
#include "Visibility.hpp"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }
cs2::PawnState Pawn(std::uint8_t team, std::int32_t health = 100, std::uint8_t life = 0, bool local = false) {
    return {team, health, life, local};
}

void GlowSelection() {
    using cs2::WallMode;
    Check(cs2::WantsPlayer(WallMode::Enemies, cs2::TeamCT, Pawn(cs2::TeamT)), "enemy T was not picked by a CT");
    Check(!cs2::WantsPlayer(WallMode::Enemies, cs2::TeamCT, Pawn(cs2::TeamCT)), "teammate was picked in Enemies");
    Check(cs2::WantsPlayer(WallMode::Enemies, cs2::TeamT, Pawn(cs2::TeamCT)), "enemy CT was not picked by a T");
    Check(!cs2::WantsPlayer(WallMode::Enemies, 0, Pawn(cs2::TeamT)), "unknown local team still picked an enemy");
    Check(!cs2::WantsPlayer(WallMode::Enemies, 1, Pawn(cs2::TeamT)), "spectator local team still picked an enemy");
    Check(cs2::WantsPlayer(WallMode::Everyone, cs2::TeamCT, Pawn(cs2::TeamCT)), "teammate skipped in Everyone");
    Check(!cs2::WantsPlayer(WallMode::Everyone, cs2::TeamCT, Pawn(cs2::TeamCT, 100, 0, true)), "local pawn picked");
    Check(cs2::WantsPlayer(WallMode::Everyone, 0, Pawn(cs2::TeamT)), "Everyone needs no local team");
    Check(!cs2::WantsPlayer(WallMode::Off, cs2::TeamCT, Pawn(cs2::TeamT)), "Off picked a pawn");
    Check(!cs2::WantsPlayer(WallMode::Everyone, cs2::TeamCT, Pawn(cs2::TeamT, 0)), "zero health picked");
    Check(!cs2::WantsPlayer(WallMode::Everyone, cs2::TeamCT, Pawn(cs2::TeamT, -5)), "negative health picked");
    Check(!cs2::WantsPlayer(WallMode::Everyone, cs2::TeamCT, Pawn(cs2::TeamT, 100, 1)), "dying pawn picked");
    Check(!cs2::WantsPlayer(WallMode::Everyone, cs2::TeamCT, Pawn(cs2::TeamT, 100000)), "implausible health picked");
    Check(!cs2::WantsPlayer(WallMode::Everyone, cs2::TeamCT, Pawn(0)), "team 0 picked");
    Check(!cs2::WantsPlayer(WallMode::Everyone, cs2::TeamCT, Pawn(1)), "spectator team picked");
}

void Colors() {
    using namespace cs2;
    Check(PackColor(1, 2, 3, 4) == 0x04030201u, "color byte order");
    WallSettings s;
    // Team mode
    Check(PlayerColor(s, TeamCT, Pawn(TeamT)) == s.colorT && PlayerColor(s, TeamT, Pawn(TeamCT)) == s.colorCT, "team colors");
    // Enemy/ally mode, and its fallback
    s.colorMode = GlowColorMode::EnemyAlly;
    Check(PlayerColor(s, TeamCT, Pawn(TeamT)) == s.colorEnemy, "enemy color");
    Check(PlayerColor(s, TeamCT, Pawn(TeamCT)) == s.colorAlly, "ally color");
    Check(PlayerColor(s, 0, Pawn(TeamCT)) == s.colorCT, "unknown local team must fall back to team color");
    // Health mode
    s.colorMode = GlowColorMode::Health;
    Check(HealthColor(100) == (Rgb{0, 255, 0}) && HealthColor(1) == (Rgb{255, 0, 0}), "health color ends");
    Check(HealthColor(500) == HealthColor(100) && HealthColor(-3) == HealthColor(1), "health color clamps");
    const auto mid = HealthColor(50);
    Check(mid.r > 100 && mid.g > 100 && mid.b == 0, "health color mid");
    Check(PlayerColor(s, TeamCT, Pawn(TeamT, 100)) == (Rgb{0, 255, 0}), "health color used");
    // Glow target
    s.colorMode = GlowColorMode::Team; s.glowAlpha = 128; s.glowRange = 2000;
    const auto glow = PlayerGlow(s, TeamCT, Pawn(TeamT));
    Check(glow.glowing && glow.type == GlowTypeOutline && glow.range == 2000 && (glow.color >> 24) == 128, "glow fields");
    s.glowStyle = 1;
    Check(PlayerGlow(s, TeamCT, Pawn(TeamT)).type == 1 && ItemGlow(s, true).type == 1, "glow style not used");
    Check(!IsGlowStyle(0) && !IsGlowStyle(4) && IsGlowStyle(2), "glow style range");
    s.glowStyle = GlowTypeOutline;
    Check((glow.color & 0xFFFFFF) == PackColor(s.colorT, 0), "glow rgb");
    Check(ItemGlow(s, true).color != ItemGlow(s, false).color, "bomb and weapon glow share a color");
    // Delta
    Check(!Difference(glow, glow).any(), "identical targets differ");
    const auto full = Difference(GlowTarget{}, glow);
    Check(full.color && full.type && full.range && full.glowing, "full change not reported");
    auto recolored = glow; recolored.color = PackColor(1, 2, 3, 255);
    const auto partial = Difference(glow, recolored);
    Check(partial.color && !partial.type && !partial.range && !partial.glowing, "partial change wrong");
}

void VisibilityAndColors() {
    using namespace cs2;
    // Slot = controller index - 1; the checked game had the local controller at index 1 and enemies seen with bit 0.
    Check(IsSpottedBy(0x1, 0, 1), "local at index 1 must read bit 0");
    Check(!IsSpottedBy(0x2, 0, 1), "wrong bit accepted");
    Check(IsSpottedBy(0x4, 0, 3) && !IsSpottedBy(0x4, 0, 2), "slot arithmetic");
    Check(IsSpottedBy(0, 0x1, 33) && !IsSpottedBy(0x1, 0, 33), "slots 32 and up use the second mask");
    Check(IsSpottedBy(0x80000000u, 0, 32) && !IsSpottedBy(0xFFFFFFFFu, 0xFFFFFFFFu, 0), "edge slots and index 0");
    Check(!IsSpottedBy(0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu) && !IsSpottedBy(0xFFFFFFFFu, 0xFFFFFFFFu, 65), "invalid controller handle accepted");
    // Hold: visible stays true for VisibleHoldMs after the last sighting, then drops.
    const std::uintptr_t pawn = 0x1234500;
    Check(!HoldVisible(pawn, false, 1000), "never seen must be hidden");
    Check(HoldVisible(pawn, true, 2000), "seen now must be visible");
    Check(HoldVisible(pawn, false, 2000 + VisibleHoldMs), "must be held");
    Check(!HoldVisible(pawn, false, 2000 + VisibleHoldMs + 1), "hold must expire");
    Check(HoldVisible(pawn, true, 5000) && !HoldVisible(0x1234540, false, 5000), "another pawn must be independent");
    Check(!HoldVisible(0, true, 5000), "null pawn accepted");
    // Visible color replaces every color mode, only when switched on.
    WallSettings s;
    PawnState seen{TeamT, 100, 0, false, true}, hidden{TeamT, 100, 0, false, false};
    Check(PlayerColor(s, TeamCT, seen) == s.colorT, "visible color used while off");
    s.visibleColor = true;
    Check(PlayerColor(s, TeamCT, seen) == s.colorVisible && PlayerColor(s, TeamCT, hidden) == s.colorT, "visible color switch");
    s.colorMode = GlowColorMode::Health;
    Check(PlayerColor(s, TeamCT, seen) == s.colorVisible && PlayerColor(s, TeamCT, hidden) == HealthColor(100), "visible color over health mode");
    s.colorMode = GlowColorMode::EnemyAlly;
    Check(PlayerColor(s, TeamCT, seen) == s.colorVisible && PlayerColor(s, TeamCT, hidden) == s.colorEnemy, "visible color over enemy/ally");
    Check(GetOption(SetOption(s, WallOpt::ColorVisible, 0x123456), WallOpt::ColorVisible) == 0x123456, "visible color option");
    Check(GetOption(StepOption(WallSettings{}, WallOpt::VisibleColorOn), WallOpt::VisibleColorOn) == 1, "visible toggle step");
}

void Options() {
    using namespace cs2;
    WallSettings defaults;
    Check(defaults.glow == WallMode::Off && defaults.esp == WallMode::Off, "defaults must be off");
    Check(!AnyWallActive(defaults), "nothing may be active by default");
    for (int i = 0; i < WallOptCount; ++i) {
        const auto option = static_cast<WallOpt>(i);
        // INI round trip.
        Check(GetOption(SetOption(defaults, option, GetOption(defaults, option)), option) == GetOption(defaults, option), "round trip");
        // Stepping always changes the value and eventually returns to the start.
        WallSettings s = defaults;
        const int start = GetOption(s, option);
        bool changed = false, returned = false;
        for (int step = 0; step < 12; ++step) {
            s = StepOption(s, option);
            if (GetOption(s, option) != start) changed = true; else { returned = true; break; }
        }
        Check(changed && returned, "step must change the value and wrap");
        // Garbage never changes anything.
        Check(GetOption(SetOption(defaults, option, -7), option) == start, "negative value accepted");
        Check(GetOption(SetOption(defaults, option, 1000000000), option) == start, "huge value accepted");
        Check(*Info(option).label != 0 && *Info(option).key != 0, "option without label or key");
        // Other options are untouched by a step.
        const auto after = StepOption(defaults, option);
        for (int other = 0; other < WallOptCount; ++other)
            if (other != i) Check(GetOption(after, static_cast<WallOpt>(other)) == GetOption(defaults, static_cast<WallOpt>(other)), "step touched another option");
    }
    // INI keys are unique.
    for (int i = 0; i < WallOptCount; ++i)
        for (int j = i + 1; j < WallOptCount; ++j)
            Check(std::wcscmp(OptionTable[static_cast<std::size_t>(i)].key, OptionTable[static_cast<std::size_t>(j)].key) != 0, "duplicate INI key");
    // Specific values.
    auto s = SetOption(defaults, WallOpt::GlowAlpha, 128);
    Check(s.glowAlpha == 128, "alpha set");
    Check(SetOption(defaults, WallOpt::GlowAlpha, 100).glowAlpha == defaults.glowAlpha, "alpha not in the choice list was accepted");
    Check(SetOption(defaults, WallOpt::GlowRange, 8192).glowRange == 8192 && SetOption(defaults, WallOpt::GlowRange, 5).glowRange == defaults.glowRange, "range choices");
    s = SetOption(defaults, WallOpt::ColorT, 0x123456);
    Check(s.colorT == (Rgb{0x12, 0x34, 0x56}) && GetOption(s, WallOpt::ColorT) == 0x123456, "color pack");
    Check(AnyWallActive(SetOption(defaults, WallOpt::GlowBomb, 1)), "bomb glow must count as active");
    Check(AnyWallActive(StepOption(defaults, WallOpt::EspTargets)), "ESP targets must count as active");
    Check(ValueText(defaults, WallOpt::GlowAlpha) == L"100%", "alpha text");
    Check(ValueText(StepOption(defaults, WallOpt::GlowTargets), WallOpt::GlowTargets) == L"Inimigos", "target text");
}

void Math() {
    using namespace cs2;
    // Camera at the origin looking along +X, right = -Y, up = +Z, 90 degree fov, square pixels.
    Matrix4 m{};
    m[1] = -1; m[6] = 1; m[12] = 1;
    Vec2 out;
    Check(WorldToScreen(m, {100, -50, 25}, 1000, 500, out) && Near(out.x, 750) && Near(out.y, 187.5f), "world to screen");
    Check(WorldToScreen(m, {100, 0, 0}, 1000, 500, out) && Near(out.x, 500) && Near(out.y, 250), "screen center");
    Check(!WorldToScreen(m, {-100, 0, 0}, 1000, 500, out), "point behind the camera projected");
    Check(!WorldToScreen(m, {0, 0, 0}, 1000, 500, out), "point on the camera plane projected");
    Check(!WorldToScreen(m, {std::numeric_limits<float>::quiet_NaN(), 0, 0}, 1000, 500, out), "NaN point projected");
    Check(!WorldToScreen(m, {100, 0, 0}, 0, 500, out), "zero width viewport accepted");
    Matrix4 bad = m; bad[15] = std::numeric_limits<float>::infinity();
    Check(!IsFinite(bad), "infinite matrix reported finite");
    // Box
    Box box;
    Check(PlayerBox(m, {100, 0, 0}, {100, 0, 72}, 1000, 500, box), "box failed");
    Check(Near(box.Height(), 180) && Near(box.Width(), 90) && Near(box.top, 70) && Near(box.bottom, 250), "box geometry");
    Check(!PlayerBox(m, {-100, 0, 0}, {-100, 0, 72}, 1000, 500, box), "box behind camera");
    Check(OnScreen(box, 1000, 500) && !OnScreen({2000, 0, 2100, 100}, 1000, 500), "on-screen test");
    // Distance
    Check(Near(Distance({0, 0, 0}, {3, 4, 0}), 5), "distance");
    Check(Near(UnitsToMeters(16), 0.3048f, 0.0001f), "units to meters");
    // Bones
    std::array<Vec3, BoneCount> bones{};
    for (auto& b : bones) b = {1, 2, 30};
    Check(BonesPlausible(bones, {0, 0, 0}), "good bones rejected");
    bones[5] = {500, 0, 30};
    Check(!BonesPlausible(bones, {0, 0, 0}), "far bone accepted");
    bones[5] = {0, 0, std::numeric_limits<float>::quiet_NaN()};
    Check(!BonesPlausible(bones, {0, 0, 0}), "NaN bone accepted");
    for (const auto& link : SkeletonLinks) Check(link.from < BoneCount && link.to < BoneCount && link.from != link.to, "skeleton link out of range");
    Check(BoneHead < BoneCount, "head bone out of range");
    // View ray
    const auto level = ViewRayEnd({0, 0, 0}, 0, 0, 100);
    Check(Near(level.x, 100) && Near(level.y, 0) && Near(level.z, 0), "level ray");
    const auto down = ViewRayEnd({0, 0, 0}, 90, 0, 100);
    Check(Near(down.x, 0) && Near(down.z, -100), "downward ray");
    const auto left = ViewRayEnd({0, 0, 0}, 0, 90, 100);
    Check(Near(left.y, 100) && Near(left.x, 0), "yaw 90 ray");
    // Health bar
    Check(Near(HealthFill(100, 50), 50) && Near(HealthFill(50, 50), 25) && Near(HealthFill(-5, 50), 0) && Near(HealthFill(900, 50), 50), "health fill");
    // Names
    Check(std::strcmp(WeaponName(7), "AK-47") == 0 && std::strcmp(WeaponName(507), "Knife") == 0 && WeaponName(9999) == nullptr, "weapon names");
}
} // namespace

int main() {
    try {
        GlowSelection();
        Colors();
        Options();
        VisibilityAndColors();
        Math();
        Check(cs2::GetWallSettings()->glow == cs2::WallMode::Off, "published default must be off");
        auto published = cs2::WallSettings{};
        published.esp = cs2::WallMode::Everyone;
        cs2::PublishWallSettings(published);
        Check(cs2::GetWallSettings()->esp == cs2::WallMode::Everyone, "published settings not visible");
        std::cout << "wall glow, options and ESP math tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
