"""Gera internal/cs2/KeychainCatalog.hpp com os chaveiros (charms) do jogo instalado.

Fonte: scripts/items/items_game.txt (secao keychain_definitions) e resource/csgo_english.txt
do pak01_dir.vpk instalado. O id e o valor de "keychain slot 0 id" (atributo 299); o
client.dll 14201 resolve o modelo pelo proprio id (FUN 0x7FFB70 cria o C_KeychainModule).

Uso (na raiz do projeto):
    python tools/gen_keychain_catalog.py
"""
import argparse
import re
from pathlib import Path

from gen_glove_catalog import value
from gen_skin_catalog import DEFAULT_VPK, entries, wide
from gen_sticker_catalog import RARITY
from vpk_reader import VPK

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "internal" / "cs2" / "KeychainCatalog.hpp"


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
    for kid, body in entries(items_game, "keychain_definitions"):
        model = value(body, "pedestal_display_model")
        if kid <= 0 or not model:
            continue
        tag = (value(body, "loc_name") or "").lstrip("#")
        label = english.get(tag.lower()) or value(body, "name") or str(kid)
        rarity = RARITY.get((value(body, "item_rarity") or "").lower(), 0xb0c3d9)
        rows.append((kid, label.strip(), rarity))
    rows.sort()

    lines = [
        "// Gerado por tools/gen_keychain_catalog.py a partir do jogo instalado. Nao edite a mao.",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <iterator>",
        "namespace cs2 {",
        "struct KeychainKit { std::uint32_t id; const wchar_t* name; unsigned color; };",
        "// Ordenado por id (busca binaria).",
        "inline constexpr KeychainKit KeychainCatalog[] = {",
    ]
    lines += [f'    {{{kid}, L"{wide(label)}", 0x{rarity:06x}}},' for kid, label, rarity in rows]
    lines += [
        "};",
        "inline const KeychainKit* FindKeychain(std::uint32_t id) noexcept {",
        "    std::size_t low = 0, high = std::size(KeychainCatalog);",
        "    while (low < high) {",
        "        const auto middle = low + (high - low) / 2;",
        "        if (KeychainCatalog[middle].id < id) low = middle + 1; else high = middle;",
        "    }",
        "    return low < std::size(KeychainCatalog) && KeychainCatalog[low].id == id ? &KeychainCatalog[low] : nullptr;",
        "}",
        "} // namespace cs2",
        "",
    ]
    OUTPUT.write_text("\n".join(lines), encoding="utf-8")
    print(f"{OUTPUT.relative_to(ROOT)}: {len(rows)} chaveiros")


if __name__ == "__main__":
    main()
