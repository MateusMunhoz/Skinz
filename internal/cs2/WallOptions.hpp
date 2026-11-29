#pragma once
#include "WallGlow.hpp"
#include <array>
#include <cstdint>
#include <string>

// The Walls options as data: one table drives the menu rows, the click-to-cycle behavior and the
// INI keys, so the three cannot drift apart. Pure, checked in WallGlowTests.cpp.
namespace cs2 {

enum class WallOpt : int {
    GlowTargets, ChamsTargets, GlowColor, GlowAlpha, GlowRange, GlowStyle, GlowWeapons, GlowBomb,
    ColorCT, ColorT, ColorEnemy, ColorAlly, VisibleColorOn, ColorVisible,
    EspTargets, Box, Skeleton, HeadDot, Name, Health, Armor, Weapon, Distance, Lines, ViewLine, Flags,
    EspWeapons, EspBomb, EspFill, EspFillAlpha,
    Count
};
inline constexpr int WallOptCount = static_cast<int>(WallOpt::Count);
enum class WallGroup : int { Glow, Colors, Esp };

inline constexpr std::array<std::uint8_t, 4> AlphaChoices{64, 128, 192, 255};
inline constexpr std::array<std::uint8_t, 4> FillAlphaChoices{50, 90, 130, 170};
inline constexpr std::array<std::int32_t, 5> RangeChoices{1000, 2000, 4000, 8192, 16384};
inline constexpr std::array<Rgb, 8> Palette{{
    {64, 160, 255}, {255, 170, 40}, {255, 70, 70}, {70, 230, 120},
    {255, 255, 255}, {200, 90, 255}, {255, 230, 60}, {60, 230, 230}}};

struct OptionInfo { const wchar_t* label; const wchar_t* key; WallGroup group; };
inline constexpr std::array<OptionInfo, WallOptCount> OptionTable{{
    {L"Alvos do glow", L"GlowTargets", WallGroup::Glow},
    {L"Alvos dos chams", L"ChamsTargets", WallGroup::Glow},
    {L"Cor (glow, chams, ESP)", L"ColorMode", WallGroup::Glow},
    {L"Opacidade do glow", L"GlowAlpha", WallGroup::Glow},
    {L"Alcance do glow", L"GlowRange", WallGroup::Glow},
    {L"Estilo do glow", L"GlowStyle", WallGroup::Glow},
    {L"Glow em armas no chão", L"GlowWeapons", WallGroup::Glow},
    {L"Glow na bomba", L"GlowBomb", WallGroup::Glow},
    {L"Cor CT", L"ColorCT", WallGroup::Colors},
    {L"Cor T", L"ColorT", WallGroup::Colors},
    {L"Cor inimigo", L"ColorEnemy", WallGroup::Colors},
    {L"Cor aliado", L"ColorAlly", WallGroup::Colors},
    {L"Cor diferente se vis\u00edvel", L"VisibleColor", WallGroup::Colors},
    {L"Cor vis\u00edvel", L"ColorVisible", WallGroup::Colors},
    {L"Alvos do ESP", L"EspTargets", WallGroup::Esp},
    {L"Caixa", L"Box", WallGroup::Esp},
    {L"Esqueleto", L"Skeleton", WallGroup::Esp},
    {L"Ponto na cabeça", L"HeadDot", WallGroup::Esp},
    {L"Nome", L"Name", WallGroup::Esp},
    {L"Barra de vida", L"Health", WallGroup::Esp},
    {L"Colete", L"Armor", WallGroup::Esp},
    {L"Arma", L"Weapon", WallGroup::Esp},
    {L"Distância", L"Distance", WallGroup::Esp},
    {L"Linhas", L"Lines", WallGroup::Esp},
    {L"Direção da mira", L"ViewLine", WallGroup::Esp},
    {L"Marcas (mira, desarme)", L"Flags", WallGroup::Esp},
    {L"Armas no chão", L"EspWeapons", WallGroup::Esp},
    {L"Bomba", L"EspBomb", WallGroup::Esp},
    {L"Preenchimento (silhueta)", L"EspFill", WallGroup::Esp},
    {L"Opacidade do preenchimento", L"EspFillAlpha", WallGroup::Esp}}};
inline constexpr const OptionInfo& Info(WallOpt option) noexcept { return OptionTable[static_cast<std::size_t>(option)]; }

constexpr int PackRgb(Rgb c) noexcept { return c.r << 16 | c.g << 8 | c.b; }
constexpr Rgb UnpackRgb(int v) noexcept {
    return {static_cast<std::uint8_t>(v >> 16 & 0xFF), static_cast<std::uint8_t>(v >> 8 & 0xFF), static_cast<std::uint8_t>(v & 0xFF)};
}

// The option's value as an integer (colors packed as 0xRRGGBB). This is also what the INI stores.
constexpr int GetOption(const WallSettings& s, WallOpt o) noexcept {
    switch (o) {
    case WallOpt::GlowTargets: return static_cast<int>(s.glow);
    case WallOpt::ChamsTargets: return static_cast<int>(s.chams);
    case WallOpt::GlowColor: return static_cast<int>(s.colorMode);
    case WallOpt::GlowAlpha: return s.glowAlpha;
    case WallOpt::GlowRange: return s.glowRange;
    case WallOpt::GlowStyle: return s.glowStyle;
    case WallOpt::GlowWeapons: return s.glowWeapons;
    case WallOpt::GlowBomb: return s.glowBomb;
    case WallOpt::ColorCT: return PackRgb(s.colorCT);
    case WallOpt::ColorT: return PackRgb(s.colorT);
    case WallOpt::ColorEnemy: return PackRgb(s.colorEnemy);
    case WallOpt::ColorAlly: return PackRgb(s.colorAlly);
    case WallOpt::VisibleColorOn: return s.visibleColor;
    case WallOpt::ColorVisible: return PackRgb(s.colorVisible);
    case WallOpt::EspTargets: return static_cast<int>(s.esp);
    case WallOpt::Box: return static_cast<int>(s.box);
    case WallOpt::Skeleton: return s.skeleton;
    case WallOpt::HeadDot: return s.headDot;
    case WallOpt::Name: return s.name;
    case WallOpt::Health: return s.health;
    case WallOpt::Armor: return s.armor;
    case WallOpt::Weapon: return s.weapon;
    case WallOpt::Distance: return s.distance;
    case WallOpt::Lines: return static_cast<int>(s.lines);
    case WallOpt::ViewLine: return s.viewLine;
    case WallOpt::Flags: return s.flags;
    case WallOpt::EspWeapons: return s.espWeapons;
    case WallOpt::EspBomb: return s.espBomb;
    case WallOpt::EspFill: return s.espFill;
    case WallOpt::EspFillAlpha: return s.fillAlpha;
    default: return 0;
    }
}

// Sets an option from an INI/UI integer; out-of-range values leave the option unchanged.
constexpr WallSettings SetOption(WallSettings s, WallOpt o, long v) noexcept {
    const bool flag = v == 1;
    switch (o) {
    case WallOpt::GlowTargets: if (v >= 0 && v <= 2) s.glow = static_cast<WallMode>(v); break;
    case WallOpt::ChamsTargets: if (v >= 0 && v <= 2) s.chams = static_cast<WallMode>(v); break;
    case WallOpt::GlowColor: if (v >= 0 && v <= 2) s.colorMode = static_cast<GlowColorMode>(v); break;
    case WallOpt::GlowAlpha: for (const auto a : AlphaChoices) if (a == v) s.glowAlpha = a; break;
    case WallOpt::GlowRange: for (const auto r : RangeChoices) if (r == v) s.glowRange = r; break;
    case WallOpt::GlowStyle: if (IsGlowStyle(v)) s.glowStyle = static_cast<std::int32_t>(v); break;
    case WallOpt::GlowWeapons: if (v == 0 || v == 1) s.glowWeapons = flag; break;
    case WallOpt::GlowBomb: if (v == 0 || v == 1) s.glowBomb = flag; break;
    case WallOpt::ColorCT: if (v >= 0 && v <= 0xFFFFFF) s.colorCT = UnpackRgb(static_cast<int>(v)); break;
    case WallOpt::ColorT: if (v >= 0 && v <= 0xFFFFFF) s.colorT = UnpackRgb(static_cast<int>(v)); break;
    case WallOpt::ColorEnemy: if (v >= 0 && v <= 0xFFFFFF) s.colorEnemy = UnpackRgb(static_cast<int>(v)); break;
    case WallOpt::ColorAlly: if (v >= 0 && v <= 0xFFFFFF) s.colorAlly = UnpackRgb(static_cast<int>(v)); break;
    case WallOpt::VisibleColorOn: if (v == 0 || v == 1) s.visibleColor = flag; break;
    case WallOpt::ColorVisible: if (v >= 0 && v <= 0xFFFFFF) s.colorVisible = UnpackRgb(static_cast<int>(v)); break;
    case WallOpt::EspTargets: if (v >= 0 && v <= 2) s.esp = static_cast<WallMode>(v); break;
    case WallOpt::Box: if (v >= 0 && v <= 2) s.box = static_cast<BoxStyle>(v); break;
    case WallOpt::Skeleton: if (v == 0 || v == 1) s.skeleton = flag; break;
    case WallOpt::HeadDot: if (v == 0 || v == 1) s.headDot = flag; break;
    case WallOpt::Name: if (v == 0 || v == 1) s.name = flag; break;
    case WallOpt::Health: if (v == 0 || v == 1) s.health = flag; break;
    case WallOpt::Armor: if (v == 0 || v == 1) s.armor = flag; break;
    case WallOpt::Weapon: if (v == 0 || v == 1) s.weapon = flag; break;
    case WallOpt::Distance: if (v == 0 || v == 1) s.distance = flag; break;
    case WallOpt::Lines: if (v >= 0 && v <= 3) s.lines = static_cast<LineMode>(v); break;
    case WallOpt::ViewLine: if (v == 0 || v == 1) s.viewLine = flag; break;
    case WallOpt::Flags: if (v == 0 || v == 1) s.flags = flag; break;
    case WallOpt::EspWeapons: if (v == 0 || v == 1) s.espWeapons = flag; break;
    case WallOpt::EspBomb: if (v == 0 || v == 1) s.espBomb = flag; break;
    case WallOpt::EspFill: if (v == 0 || v == 1) s.espFill = flag; break;
    case WallOpt::EspFillAlpha: for (const auto a : FillAlphaChoices) if (a == v) s.fillAlpha = a; break;
    default: break;
    }
    return s;
}

// What a click does: advance the option to its next value, wrapping.
constexpr WallSettings StepOption(const WallSettings& s, WallOpt o) noexcept {
    const int current = GetOption(s, o);
    switch (o) {
    case WallOpt::GlowTargets: case WallOpt::ChamsTargets: case WallOpt::EspTargets: case WallOpt::GlowColor: return SetOption(s, o, (current + 1) % 3);
    case WallOpt::Box: return SetOption(s, o, (current + 1) % 3);
    case WallOpt::GlowStyle: return SetOption(s, o, current % 3 + 1);
    case WallOpt::Lines: return SetOption(s, o, (current + 1) % 4);
    case WallOpt::GlowAlpha: {
        std::size_t i = 0;
        for (std::size_t k = 0; k < AlphaChoices.size(); ++k) if (AlphaChoices[k] == current) i = k;
        return SetOption(s, o, AlphaChoices[(i + 1) % AlphaChoices.size()]);
    }
    case WallOpt::EspFillAlpha: {
        std::size_t i = 0;
        for (std::size_t k = 0; k < FillAlphaChoices.size(); ++k) if (FillAlphaChoices[k] == current) i = k;
        return SetOption(s, o, FillAlphaChoices[(i + 1) % FillAlphaChoices.size()]);
    }
    case WallOpt::GlowRange: {
        std::size_t i = 0;
        for (std::size_t k = 0; k < RangeChoices.size(); ++k) if (RangeChoices[k] == current) i = k;
        return SetOption(s, o, RangeChoices[(i + 1) % RangeChoices.size()]);
    }
    case WallOpt::ColorCT: case WallOpt::ColorT: case WallOpt::ColorEnemy: case WallOpt::ColorAlly: case WallOpt::ColorVisible: {
        std::size_t i = Palette.size() - 1; // an unknown color starts the cycle at the first swatch
        for (std::size_t k = 0; k < Palette.size(); ++k) if (PackRgb(Palette[k]) == current) i = k;
        return SetOption(s, o, PackRgb(Palette[(i + 1) % Palette.size()]));
    }
    default: return SetOption(s, o, current ? 0 : 1);
    }
}

// What the menu shows for an option's value.
inline std::wstring ValueText(const WallSettings& s, WallOpt o) {
    const int v = GetOption(s, o);
    switch (o) {
    case WallOpt::GlowTargets: case WallOpt::ChamsTargets: case WallOpt::EspTargets: return v == 0 ? L"Desligado" : v == 1 ? L"Inimigos" : L"Todos";
    case WallOpt::GlowColor: return v == 0 ? L"Por time" : v == 1 ? L"Inimigo / aliado" : L"Por vida";
    case WallOpt::GlowAlpha: case WallOpt::EspFillAlpha: return std::to_wstring(v * 100 / 255) + L"%";
    case WallOpt::GlowRange: return std::to_wstring(v);
    case WallOpt::GlowStyle: return v == 3 ? L"Contorno" : v == 2 ? L"Halo 2" : L"Halo 1";
    case WallOpt::Box: return v == 0 ? L"Nenhuma" : v == 1 ? L"Completa" : L"Cantos";
    case WallOpt::Lines: return v == 0 ? L"Nenhuma" : v == 1 ? L"Embaixo" : v == 2 ? L"Centro" : L"Topo";
    case WallOpt::ColorCT: case WallOpt::ColorT: case WallOpt::ColorEnemy: case WallOpt::ColorAlly: case WallOpt::ColorVisible: return L"";
    default: return v ? L"Ligado" : L"Desligado";
    }
}
// Highlighted in the menu when the option does something.
constexpr bool IsActive(const WallSettings& s, WallOpt o) noexcept {
    switch (o) {
    case WallOpt::GlowTargets: case WallOpt::ChamsTargets: case WallOpt::EspTargets: case WallOpt::Box: case WallOpt::Lines: return GetOption(s, o) != 0;
    case WallOpt::GlowColor: return s.glow != WallMode::Off || s.chams != WallMode::Off || s.esp != WallMode::Off;
    case WallOpt::GlowAlpha: case WallOpt::GlowRange: case WallOpt::GlowStyle: return s.glow != WallMode::Off;
    case WallOpt::EspFillAlpha: return s.espFill && s.esp != WallMode::Off;
    case WallOpt::ColorCT: case WallOpt::ColorT: case WallOpt::ColorEnemy: case WallOpt::ColorAlly: case WallOpt::ColorVisible: return false;
    default: return GetOption(s, o) != 0;
    }
}
constexpr bool AnyWallActive(const WallSettings& s) noexcept {
    return s.glow != WallMode::Off || s.chams != WallMode::Off || s.esp != WallMode::Off || s.glowWeapons || s.glowBomb || s.espWeapons || s.espBomb;
}

} // namespace cs2
