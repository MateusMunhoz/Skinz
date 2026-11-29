"""Gera internal/ui/SkinRarity.hpp: a raridade de cada skin do catalogo.

O catalogo da DLL (data/skins.json) nao guarda raridade. Ela vem do snapshot
de pesquisa (research/skins-snapshot.json); skins ausentes nele usam as listas
de drop (client_loot_lists) do items_game.txt instalado, e facas, Covert.
A interface usa essa tabela so para mostrar o nome e a cor da raridade no
painel da skin selecionada.

Uso (na raiz do projeto):
    python tools/gen_skin_rarity.py [--vpk CAMINHO\\pak01_dir.vpk]
"""
import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CATALOG = ROOT / "data" / "skins.json"
SNAPSHOT = ROOT / "research" / "skins-snapshot.json"
OUTPUT = ROOT / "internal" / "ui" / "SkinRarity.hpp"
DEFAULT_VPK = r"C:\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\pak01_dir.vpk"
# Sufixo das listas de drop -> nome/cor exibidos (mesmos textos do snapshot).
GAME_RARITY = {
    "common": ("Consumer Grade", "b0c3d9"), "uncommon": ("Industrial Grade", "5e98d9"),
    "rare": ("Mil-Spec Grade", "4b69ff"), "mythical": ("Restricted", "8847ff"),
    "legendary": ("Classified", "d32ce6"), "ancient": ("Covert", "eb4b4b"),
    "immortal": ("Contraband", "e4ae39"),
}


def game_rarities(vpk_path):
    """(definicao, paint) -> (nome, cor) a partir das listas de drop instaladas."""
    from gen_glove_catalog import blocks, value
    from gen_skin_catalog import entries
    from vpk_reader import VPK
    text = VPK(vpk_path).read("scripts/items/items_game.txt").decode("utf-8")
    items = {value(body, "name"): definition for definition, body in entries(text, "items") if value(body, "name")}
    kits = {value(body, "name"): kid for kid, body in entries(text, "paint_kits") if value(body, "name")}
    found = {}
    for group in blocks(text, "client_loot_lists"):
        for match in re.finditer(r'"([a-z0-9_]+)_(common|uncommon|rare|mythical|legendary|ancient|immortal)"\s*\{', group):
            body = next(blocks(group[match.start():], f"{match.group(1)}_{match.group(2)}"))
            for kit, item in re.findall(r'"\[([^\]"]+)\]([a-z0-9_]+)"', body):
                if kit in kits and item in items:
                    found.setdefault((items[item], kits[kit]), GAME_RARITY[match.group(2)])
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--vpk", default=DEFAULT_VPK)
    args = parser.parse_args()
    skins = json.loads(CATALOG.read_text(encoding="utf-8"))["skins"]
    data = json.loads(SNAPSHOT.read_text(encoding="utf-8"))
    entries = data if isinstance(data, list) else data.get("skins", [])
    from_game = game_rarities(args.vpk)

    by_skin = {}
    for entry in entries:
        try:
            key = (int(entry["weapon"]["weapon_id"]), int(entry.get("paint_index") or 0))
            rarity = (entry["rarity"]["name"], entry["rarity"]["color"].lstrip("#").lower())
        except (KeyError, TypeError, ValueError):
            continue
        int(rarity[1], 16)  # falha cedo se a cor nao for hexadecimal
        by_skin.setdefault(key, rarity)

    rarities, rows = [], []
    for skin in sorted(skins, key=lambda s: (s["weapon"], s["paint"])):
        key = (skin["weapon"], skin["paint"])
        rarity = by_skin.get(key) or from_game.get(key)
        if rarity is None and (500 <= skin["weapon"] <= 526) and skin["paint"]:
            rarity = GAME_RARITY["ancient"]  # facas com acabamento aparecem como Covert
        if rarity is None:
            continue
        if rarity not in rarities:
            rarities.append(rarity)
        rows.append((skin["weapon"], skin["paint"], rarities.index(rarity)))

    lines = [
        "// Gerado por tools/gen_skin_rarity.py. Nao edite a mao.",
        "#pragma once",
        "#include <cstddef>",
        "#include <iterator>",
        "namespace ui {",
        "struct Rarity { const wchar_t* name; unsigned color; };  // color = 0xRRGGBB",
        "inline constexpr Rarity Rarities[] = {",
    ]
    lines += [f'    {{L"{name}", 0x{color}}},' for name, color in rarities]
    lines += [
        "};",
        "struct SkinRarity { unsigned weapon; int paint; unsigned char rarity; };",
        "// Ordenado por (weapon, paint), como cs2::SkinCatalog.",
        "inline constexpr SkinRarity SkinRarities[] = {",
    ]
    for start in range(0, len(rows), 6):
        lines.append("    " + " ".join(f"{{{w}, {p}, {r}}}," for w, p, r in rows[start:start + 6]))
    lines += [
        "};",
        "inline const Rarity* FindRarity(unsigned weapon, int paint) noexcept {",
        "    std::size_t low = 0, high = std::size(SkinRarities);",
        "    while (low < high) {",
        "        const auto middle = low + (high - low) / 2;",
        "        const auto& row = SkinRarities[middle];",
        "        if (row.weapon < weapon || (row.weapon == weapon && row.paint < paint)) low = middle + 1;",
        "        else high = middle;",
        "    }",
        "    if (low < std::size(SkinRarities) && SkinRarities[low].weapon == weapon && SkinRarities[low].paint == paint)",
        "        return &Rarities[SkinRarities[low].rarity];",
        "    return nullptr;",
        "}",
        "} // namespace ui",
        "",
    ]
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_text("\n".join(lines), encoding="ascii")
    print(f"{OUTPUT}: {len(rows)} skins com raridade, {len(skins) - len(rows)} sem, {len(rarities)} raridades")


if __name__ == "__main__":
    main()
