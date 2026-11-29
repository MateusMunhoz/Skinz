"""Gera internal/cs2/WeaponMarkup.hpp com a marcacao de adesivos e chaveiros de cada arma.

Fonte: o modelo de cada arma (model_player do items_game.txt) dentro do pak01_dir.vpk
instalado; ver tools/model_markup.py. Para o modelo novo e o antigo ("LegacyModel"):
  - os slots de adesivo com marcacao (StickerMarkup Index) e a posicao padrao (Offset)
    de cada um; o jogo so desenha um slot sem marcacao se "sticker slot N schema" apontar
    para um Index que exista (client.dll 0x7880C0 / 0x78C740);
  - a caixa dos Polygons (area onde o adesivo pode ficar, nas mesmas unidades do Offset);
  - a caixa dos cantos de KeychainMarkup (o jogo leva "keychain slot 0 offset x/y/z" para o
    ponto mais proximo dessas superficies, 0x78B990).
Varios modelos repetem o mesmo Index (CZ75): vale o primeiro, como no jogo.

Uso (na raiz do projeto):
    python tools/gen_weapon_markup.py
"""
import argparse
import re
from pathlib import Path

import model_markup
from gen_glove_catalog import blocks, value
from gen_skin_catalog import DEFAULT_VPK, NOT_GUNS, entries
from vpk_reader import VPK

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "internal" / "cs2" / "WeaponMarkup.hpp"
MAX_SLOTS = 8  # maior Index visto nos modelos 14201 (MP5-SD antigo: 0..7)


def prefab_table(items_game):
    prefabs = {}
    for group in blocks(items_game, "prefabs"):
        for match in re.finditer(r'\n\t\t"([a-z0-9_]+)"\s*\{', group):
            prefabs.setdefault(match.group(1), next(blocks(group[match.start():], match.group(1))))
    return prefabs


def inherited(prefabs, body, key, depth=0):
    found = value(body, key)
    if found or depth > 8:
        return found
    for name in (value(body, "prefab") or "").split():
        if name in prefabs:
            found = inherited(prefabs, prefabs[name], key, depth + 1)
            if found:
                return found
    return None


def variant(markup, legacy):
    stickers = [s for s in markup["stickers"] if s["legacy"] == legacy and 0 <= s["index"] < MAX_SLOTS]
    slots = {}
    for sticker in stickers:
        slots.setdefault(sticker["index"], sticker)
    points = [p for s in stickers for p in s["points"]] or [tuple(s["offset"]) for s in stickers]
    corners = [c for k in markup["keychains"] if k["legacy"] == legacy for c in k["corners"]]
    # Centro de cada superficie de chaveiro, ao longo da arma (x); pontos quase iguais viram um.
    centers = []
    for quad in sorted((k["corners"] for k in markup["keychains"] if k["legacy"] == legacy),
                       key=lambda q: sum(c[0] for c in q)):
        center = tuple(round(sum(c[i] for c in quad) / 4, 3) for i in range(3))
        if not any(sum((a - b) ** 2 for a, b in zip(center, other)) < 0.25 for other in centers):
            centers.append(center)
    return {
        "mask": sum(1 << i for i in slots),
        "offsets": [tuple(slots[i]["offset"]) if i in slots else (0.0, 0.0) for i in range(MAX_SLOTS)],
        "area": (min(p[0] for p in points), min(p[1] for p in points),
                 max(p[0] for p in points), max(p[1] for p in points)) if points else (0, 0, 0, 0),
        "keychains": len([k for k in markup["keychains"] if k["legacy"] == legacy]),
        "points": centers,
        "box": tuple(min(c[i] for c in corners) for i in range(3)) + tuple(max(c[i] for c in corners) for i in range(3))
        if corners else (0,) * 6,
    }


def number(value_):
    text = f"{value_:.4f}".rstrip("0")
    if text.endswith("."):
        text += "0"
    return ("0.0" if text == "-0.0" else text) + "f"


def cpp_variant(v, points):
    offsets = ", ".join(f"{{{number(x)}, {number(y)}}}" for x, y in v["offsets"])
    area = ", ".join(number(a) for a in v["area"])
    box = ", ".join(number(b) for b in v["box"])
    first = len(points)
    points.extend(v["points"])
    return (f"{{0x{v['mask']:02x}, {{{offsets}}}, {{{area}}}, {v['keychains']}, {{{box}}}, "
            f"{first}, {len(v['points'])}}}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--vpk", default=DEFAULT_VPK)
    args = parser.parse_args()
    pak = VPK(args.vpk)
    items_game = pak.read("scripts/items/items_game.txt").decode("utf-8")
    prefabs = prefab_table(items_game)

    rows = []
    for definition, body in entries(items_game, "items"):
        name = value(body, "name") or ""
        if not name.startswith("weapon_") or NOT_GUNS.match(name) or definition >= 500:
            continue
        model = inherited(prefabs, body, "model_player")
        if not model or model + "_c" not in pak.entries:
            continue
        markup = model_markup.parse(model_markup.markup_text(pak.read(model + "_c")))
        if not markup["stickers"] and not markup["keychains"]:
            continue
        modern, legacy = variant(markup, False), variant(markup, True)
        if not legacy["mask"] and not legacy["keychains"]:
            legacy = modern  # modelo sem versao antiga: o jogo nunca pede LegacyModel
        rows.append((definition, name, modern, legacy))
    rows.sort()

    lines = [
        "// Gerado por tools/gen_weapon_markup.py a partir dos modelos do jogo instalado. Nao edite a mao.",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <iterator>",
        "namespace cs2 {",
        "// Marcacao de um modelo (novo ou antigo) de arma, nas unidades que o jogo usa:",
        "// stickerMask: bit i = o modelo tem StickerMarkup com Index i; stickerOffset[i] = Offset",
        "// padrao desse Index; stickerArea = caixa dos Polygons (minX, minY, maxX, maxY);",
        "// keychainBox = caixa dos cantos de KeychainMarkup (min xyz, max xyz).",
        f"inline constexpr std::size_t MarkupSlots = {MAX_SLOTS};",
        "struct MarkupVariant {",
        "    std::uint8_t stickerMask;",
        "    float stickerOffset[MarkupSlots][2];",
        "    float stickerArea[4];",
        "    std::uint16_t keychainQuads;",
        "    float keychainBox[6];",
        "    std::uint16_t keychainFirst, keychainCount; // pontos em KeychainPoints",
        "};",
        "struct WeaponMarkup { std::uint16_t definition; MarkupVariant modern, legacy; };",
        "// Ordenado por definicao (busca binaria).",
        "inline constexpr WeaponMarkup WeaponMarkupTable[] = {",
    ]
    points = []
    body = []
    for definition, name, modern, legacy in rows:
        body.append(f"    {{{definition}, // {name}")
        body.append(f"        {cpp_variant(modern, points)},")
        body.append(f"        {cpp_variant(legacy, points)}}},")
    # Os pontos precisam vir antes da tabela que os usa.
    table = lines.index("struct WeaponMarkup { std::uint16_t definition; MarkupVariant modern, legacy; };")
    lines[table:table] = [
        "// Centro de cada superficie de KeychainMarkup (x, y, z no espaco do modelo), por variante,",
        "// em ordem de x. Escrito em \"keychain slot 0 offset x/y/z\", leva o chaveiro para la.",
        "inline constexpr float KeychainPoints[][3] = {",
    ] + [f"    {{{number(x)}, {number(y)}, {number(z)}}}," for x, y, z in points] + ["};"]
    lines += body
    lines += [
        "};",
        "inline const WeaponMarkup* FindWeaponMarkup(unsigned definition) noexcept {",
        "    std::size_t low = 0, high = std::size(WeaponMarkupTable);",
        "    while (low < high) {",
        "        const auto middle = low + (high - low) / 2;",
        "        if (WeaponMarkupTable[middle].definition < definition) low = middle + 1; else high = middle;",
        "    }",
        "    return low < std::size(WeaponMarkupTable) && WeaponMarkupTable[low].definition == definition ? &WeaponMarkupTable[low] : nullptr;",
        "}",
        "inline const MarkupVariant* FindMarkup(unsigned definition, bool legacy) noexcept {",
        "    const auto* weapon = FindWeaponMarkup(definition);",
        "    return weapon ? (legacy ? &weapon->legacy : &weapon->modern) : nullptr;",
        "}",
        "} // namespace cs2",
        "",
    ]
    OUTPUT.write_text("\n".join(lines), encoding="utf-8")
    print(f"{OUTPUT.relative_to(ROOT)}: {len(rows)} armas")


if __name__ == "__main__":
    main()
