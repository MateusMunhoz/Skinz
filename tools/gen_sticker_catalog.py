"""Gera internal/cs2/StickerCatalog.hpp com os adesivos do jogo instalado.

Fonte: scripts/items/items_game.txt (secao sticker_kits) e resource/csgo_english.txt
do pak01_dir.vpk instalado. Entram so adesivos de arma: entradas com
sticker_material; grafites (spray), patches e o kit 0 ficam de fora. Kits sem
item_rarity tambem ficam: sao os adesivos beta da DreamHack 2013 (ids 1-12,
Shooter, Polar Bears...), que nunca viraram item.

Uso (na raiz do projeto):
    python tools/gen_sticker_catalog.py
"""
import argparse
import re
from pathlib import Path

from gen_glove_catalog import value
from gen_skin_catalog import DEFAULT_VPK, entries, wide
from vpk_reader import VPK

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "internal" / "cs2" / "StickerCatalog.hpp"
# Raridade do kit -> cor exibida (mesmas cores das skins).
RARITY = {"common": 0xb0c3d9, "uncommon": 0x5e98d9, "rare": 0x4b69ff, "mythical": 0x8847ff,
          "legendary": 0xd32ce6, "ancient": 0xeb4b4b, "immortal": 0xe4ae39, "contraband": 0xe4ae39}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--vpk", default=DEFAULT_VPK)
    args = parser.parse_args()
    pak = VPK(args.vpk)
    items_game = pak.read("scripts/items/items_game.txt").decode("utf-8")
    english = {}
    text = pak.read("resource/csgo_english.txt").decode("utf-8-sig", "replace")
    for key, val in re.findall(r'^\s*"([^"]+)"\s+"((?:[^"\\]|\\.)*)"', text, re.M):
        english.setdefault(key.lower(), val.replace('\\"', '"'))

    rows = []
    for kid, body in entries(items_game, "sticker_kits"):
        name = value(body, "name") or ""
        if kid == 0 or not value(body, "sticker_material") or name.startswith(("spray_", "patch_")):
            continue
        tag = (value(body, "item_name") or "").lstrip("#")
        if tag.lower().startswith(("spraykit", "patchkit")):
            continue
        grade = (value(body, "item_rarity") or "").lower()
        if not grade:  # beta nunca lancado
            continue
        label = english.get(tag.lower()) or name
        rarity = RARITY.get(grade, 0xb0c3d9)
        rows.append((kid, label.strip(), rarity))
    rows.sort()

    lines = [
        "// Gerado por tools/gen_sticker_catalog.py a partir do jogo instalado. Nao edite a mao.",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <iterator>",
        "namespace cs2 {",
        "struct StickerKit { std::uint32_t id; const wchar_t* name; unsigned color; };",
        "// Ordenado por id (busca binaria).",
        "inline constexpr StickerKit StickerCatalog[] = {",
    ]
    lines += [f'    {{{kid}, L"{wide(label)}", 0x{rarity:06x}}},' for kid, label, rarity in rows]
    lines += [
        "};",
        "inline const StickerKit* FindSticker(std::uint32_t id) noexcept {",
        "    std::size_t low = 0, high = std::size(StickerCatalog);",
        "    while (low < high) {",
        "        const auto middle = low + (high - low) / 2;",
        "        if (StickerCatalog[middle].id < id) low = middle + 1; else high = middle;",
        "    }",
        "    return low < std::size(StickerCatalog) && StickerCatalog[low].id == id ? &StickerCatalog[low] : nullptr;",
        "}",
        "} // namespace cs2",
        "",
    ]
    OUTPUT.write_text("\n".join(lines), encoding="utf-8")
    print(f"{OUTPUT.relative_to(ROOT)}: {len(rows)} adesivos")


if __name__ == "__main__":
    main()
