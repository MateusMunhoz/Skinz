"""Generate glove catalog after verifying installed item/paint/model/image assets."""
from pathlib import Path
import argparse
import json
import re
from vpk_reader import VPK

ROOT = Path(__file__).resolve().parent.parent


def blocks(text, key):
    for match in re.finditer(r'"' + re.escape(str(key)) + r'"\s*\{', text):
        start = cursor = match.end()
        depth, quoted, escaped = 1, False, False
        while depth:
            char = text[cursor]
            if quoted:
                if escaped:
                    escaped = False
                elif char == '\\':
                    escaped = True
                elif char == '"':
                    quoted = False
            elif char == '"':
                quoted = True
            elif char == '{':
                depth += 1
            elif char == '}':
                depth -= 1
            cursor += 1
        yield text[start:cursor - 1]


def value(text, key):
    match = re.search(r'"' + re.escape(key) + r'"\s*"([^"\r\n]+)"', text)
    return match[1] if match else None


def generate(path):
    package = VPK(path)
    items_bytes = package.read('scripts/items/items_game.txt')
    items = items_bytes.decode('utf-8')
    paints = list(blocks(items, 'paint_kits'))
    rows = json.loads((ROOT / 'research/skins-snapshot.json').read_text(encoding='utf-8'))
    selected, models = [], {}
    for row in rows:
        if row.get('category', {}).get('name') != 'Gloves':
            continue
        definition, paint = int(row['weapon']['weapon_id']), int(row['paint_index'])
        item = next(blocks(items, definition))
        item_name, model = value(item, 'name'), value(item, 'model_player')
        possible = [entry for group in paints for entry in blocks(group, paint)]
        paint_name = row['pattern']['id']
        if not any(value(entry, 'name') == paint_name for entry in possible):
            raise ValueError(f'Installed paint mismatch: {definition}/{paint}: {paint_name}')
        candidates = [f'panorama/images/econ/default_generated/{item_name}_{paint_name}_{condition}_png.vtex_c'
                      for condition in ('light', 'medium', 'heavy')]
        image = next((entry for entry in candidates if entry in package.entries), None)
        if image is None or model + '_c' not in package.entries:
            raise ValueError(f'Installed image/model missing: {definition}/{paint}')
        models[definition] = {'definition': definition, 'name': row['weapon']['name'], 'path': model}
        selected.append({'definition': definition, 'paint': paint, 'name': row['name'].removeprefix('★ '),
                         'minWear': row['min_float'], 'maxWear': row['max_float'],
                         'image': row.get('image'), 'model': model, 'installedImage': image})
    selected.sort(key=lambda entry: (entry['definition'], entry['paint']))
    manifest = {'source': 'Installed items_game.txt and generated image/model asset existence; existing snapshot supplies English names/wear',
                'models': list(models.values()), 'skins': selected}
    (ROOT / 'data/gloves.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    lines = ['#pragma once', '#include "SkinCatalog.hpp"', '#include <cmath>', 'namespace cs2 {',
             'struct GloveModel { unsigned definition; const wchar_t* name; const char* path; };',
             'inline constexpr GloveModel GloveModels[] = {']
    for definition, model in sorted(models.items()):
        lines.append(f'    {{{definition}, L{json.dumps(model["name"])}, {json.dumps(model["path"])}}},')
    lines += ['};', 'inline constexpr CatalogSkin GloveCatalog[] = {']
    for row in selected:
        lines.append('    {%d, %d, L%s, false, %sf, %sf},' %
                     (row['definition'], row['paint'], json.dumps(row['name']),
                      repr(float(row['minWear'])), repr(float(row['maxWear']))))
    lines += ['};',
              'inline const GloveModel* FindGloveModel(unsigned definition) noexcept {',
              '    for (const auto& model : GloveModels) if (model.definition == definition) return &model;',
              '    return nullptr;', '}',
              'inline const CatalogSkin* FindGloveSkin(unsigned definition, int paint) noexcept {',
              '    const auto key = std::pair<unsigned, int>{definition, paint};',
              '    const auto* first = std::begin(GloveCatalog); const auto* last = std::end(GloveCatalog);',
              '    const auto* found = std::lower_bound(first, last, key, [](const CatalogSkin& skin, const auto& value) {',
              '        return std::pair<unsigned, int>{skin.weapon, skin.paint} < value;',
              '    });',
              '    return found != last && found->weapon == definition && found->paint == paint ? found : nullptr;', '}',
              'struct GloveProfile {', '    bool enabled = false;', '    std::uint16_t definition = 5030;',
              '    std::int32_t paint = 10038;', '    float wear = 0.01f;', '    std::int32_t seed = 0;', '};',
              'inline bool NormalizeGloveProfile(GloveProfile& profile) noexcept {',
              '    const auto* skin = FindGloveSkin(profile.definition, profile.paint);',
              '    if (!skin || !std::isfinite(profile.wear) || profile.seed < 0 || profile.seed > 1000) return false;',
              '    profile.wear = std::clamp(profile.wear, skin->minWear, skin->maxWear);',
              '    return true;', '}', '} // namespace cs2']
    (ROOT / 'internal/cs2/GloveCatalog.hpp').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print(f'Verified {len(models)} glove models and {len(selected)} finishes against installed assets.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--vpk', default=r'C:\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\pak01_dir.vpk')
    generate(parser.parse_args().vpk)
