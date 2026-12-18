#pragma once
// Presets: um instantaneo nomeado das skins (CT e T). Sem Win32: so o formato em texto,
// para o dono gravar onde quiser (OfflinePresets.ini) e para os testes conferirem sozinhos.
#include "../instrumentation/ItemPropertyManager.hpp"
#include "../cs2/WeaponPlacement.hpp"
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

namespace ui {

struct Preset {
    std::wstring name;
    instrumentation::ProfileTable ct, t; // so perfis ativos, como nas tabelas vivas
};
inline constexpr std::size_t MaxPresetName = 32;

// Tira espacos das pontas e caracteres de controle; limita o tamanho.
inline std::wstring CleanPresetName(const std::wstring& raw) {
    std::wstring name;
    for (const auto character : raw) if (character >= 32 && character != 127) name.push_back(character);
    const auto first = name.find_first_not_of(L' ');
    if (first == std::wstring::npos) return {};
    name = name.substr(first, name.find_last_not_of(L' ') - first + 1);
    if (name.size() > MaxPresetName) {
        name.resize(MaxPresetName);
        const auto last = name.find_last_not_of(L' ');
        name.resize(last == std::wstring::npos ? 0 : last + 1);
    }
    return name;
}
inline bool SamePresetName(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::towlower(a[i]) != std::towlower(b[i])) return false;
    return true;
}

// "enabled;paint;wear;legacy;knife;seed;statTrak;s1,s2,s3,s4,s5;x:y:r,...;keychain;w1,w2,w3,w4,w5"
inline std::wstring FormatProfile(const instrumentation::ItemProfile& profile) {
    std::wstring text = std::to_wstring(profile.enabled ? 1 : 0) + L";" + std::to_wstring(profile.paintKit) + L";";
    wchar_t number[64]{};
    swprintf(number, std::size(number), L"%.4f", static_cast<double>(profile.wear));
    text += number;
    text += L";" + std::to_wstring(profile.legacyModel ? 1 : 0) + L";" + std::to_wstring(profile.knifeDefinition) + L";" +
        std::to_wstring(profile.seed) + L";" + std::to_wstring(profile.statTrak) + L";";
    for (std::size_t slot = 0; slot < profile.stickers.size(); ++slot)
        text += (slot ? L"," : L"") + std::to_wstring(profile.stickers[slot]);
    text += L";";
    for (std::size_t slot = 0; slot < profile.placements.size(); ++slot) {
        swprintf(number, std::size(number), L"%s%.4f:%.4f:%.1f", slot ? L"," : L"",
            static_cast<double>(profile.placements[slot].x), static_cast<double>(profile.placements[slot].y),
            static_cast<double>(profile.placements[slot].rotation));
        text += number;
    }
    text += L";" + cs2::FormatKeychain(profile.keychain) + L";";
    for (std::size_t slot = 0; slot < profile.stickerWear.size(); ++slot) {
        swprintf(number, std::size(number), L"%s%.3f", slot ? L"," : L"", static_cast<double>(profile.stickerWear[slot]));
        text += number;
    }
    return text;
}

inline bool ParseProfile(const std::wstring& text, instrumentation::ItemProfile& profile) {
    std::vector<std::wstring> parts;
    for (std::size_t start = 0;;) {
        const auto end = text.find(L';', start);
        parts.push_back(text.substr(start, end == std::wstring::npos ? end : end - start));
        if (end == std::wstring::npos) break;
        start = end + 1;
    }
    if (parts.size() < 7) return false;
    const auto integer = [](const std::wstring& value, long long& out) {
        wchar_t* end = nullptr;
        out = std::wcstoll(value.c_str(), &end, 10);
        return !value.empty() && end && !*end;
    };
    long long enabled, paint, legacy, knife, seed, statTrak;
    if (!integer(parts[0], enabled) || !integer(parts[1], paint) || !integer(parts[3], legacy) ||
        !integer(parts[4], knife) || !integer(parts[5], seed) || !integer(parts[6], statTrak)) return false;
    wchar_t* end = nullptr;
    const double wear = std::wcstod(parts[2].c_str(), &end);
    if (parts[2].empty() || !end || *end || !(wear >= 0.0 && wear <= 1.0)) return false;
    if (paint < 0 || paint > 100000000 || knife < 0 || knife > 65535 || seed < 0 || seed > 1000 ||
        statTrak < -1 || statTrak > 999999) return false;
    instrumentation::ItemProfile next;
    next.enabled = enabled == 1;
    next.paintKit = static_cast<std::int32_t>(paint);
    next.wear = static_cast<float>(wear);
    next.legacyModel = legacy == 1;
    next.knifeDefinition = static_cast<std::uint16_t>(knife);
    next.seed = static_cast<std::int32_t>(seed);
    next.statTrak = static_cast<std::int32_t>(statTrak);
    if (parts.size() > 7) {
        std::size_t slot = 0;
        for (const wchar_t* cursor = parts[7].c_str(); *cursor && slot < next.stickers.size(); ++slot) {
            wchar_t* stop = nullptr;
            next.stickers[slot] = static_cast<std::uint32_t>(std::wcstoul(cursor, &stop, 10));
            if (stop == cursor) break;
            cursor = *stop == L',' ? stop + 1 : stop;
        }
    }
    if (parts.size() > 8) {
        std::size_t slot = 0;
        for (const wchar_t* cursor = parts[8].c_str(); *cursor && slot < next.placements.size(); ++slot) {
            auto& placement = next.placements[slot];
            wchar_t* stop = nullptr;
            placement.x = std::wcstof(cursor, &stop);
            if (*stop == L':') placement.y = std::wcstof(stop + 1, &stop);
            if (*stop == L':') placement.rotation = std::wcstof(stop + 1, &stop);
            while (*stop && *stop != L',') ++stop;
            cursor = *stop == L',' ? stop + 1 : stop;
        }
    }
    if (parts.size() > 9) next.keychain = cs2::ParseKeychain(parts[9].c_str());
    if (parts.size() > 10) { // desgaste dos adesivos; presets antigos nao tem este campo
        std::size_t slot = 0;
        for (const wchar_t* cursor = parts[10].c_str(); *cursor && slot < next.stickerWear.size(); ++slot) {
            wchar_t* stop = nullptr;
            const float scrape = std::wcstof(cursor, &stop);
            if (stop == cursor) break;
            next.stickerWear[slot] = std::isfinite(scrape) ? std::clamp(scrape, 0.0f, 1.0f) : 0.0f;
            cursor = *stop == L',' ? stop + 1 : stop;
        }
    }
    profile = next;
    return true;
}

// Pares chave/valor de um preset: "Name", "CT.<slot>" e "T.<slot>".
using PresetFields = std::vector<std::pair<std::wstring, std::wstring>>;
inline PresetFields ToFields(const Preset& preset) {
    PresetFields fields{{L"Name", preset.name}};
    for (const auto& entry : preset.ct) fields.emplace_back(L"CT." + std::to_wstring(entry.first), FormatProfile(entry.second));
    for (const auto& entry : preset.t) fields.emplace_back(L"T." + std::to_wstring(entry.first), FormatProfile(entry.second));
    return fields;
}
// Reconstroi um preset; linhas que nao fazem sentido sao ignoradas. false = sem nome valido.
inline bool FromFields(const PresetFields& fields, Preset& preset) {
    Preset next;
    for (const auto& field : fields) {
        if (field.first == L"Name") { next.name = CleanPresetName(field.second); continue; }
        const bool ct = field.first.rfind(L"CT.", 0) == 0, t = field.first.rfind(L"T.", 0) == 0;
        if (!ct && !t) continue;
        wchar_t* end = nullptr;
        const auto slot = std::wcstoul(field.first.c_str() + (ct ? 3 : 2), &end, 10);
        if (!end || *end || slot == 0 || slot > 65535) continue;
        instrumentation::ItemProfile profile;
        if (!ParseProfile(field.second, profile)) continue;
        (ct ? next.ct : next.t)[static_cast<std::uint16_t>(slot)] = profile;
    }
    if (next.name.empty()) return false;
    preset = std::move(next);
    return true;
}

} // namespace ui
