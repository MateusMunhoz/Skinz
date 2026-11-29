"""Completa o catalogo de skins (data/skins.json e internal/cs2/SkinCatalog.hpp)
com o que existe nos arquivos instalados do jogo.

Fonte de verdade: o pak01_dir.vpk instalado.
  - Combinacoes arma+pintura: uma miniatura gerada por par em
    panorama/images/econ/default_generated/<item>_<paintkit>_light_png.vtex_c
    (o jogo nao lista facas/acabamentos em items_game.txt de outra forma).
  - Nome: item_name / description_tag traduzidos por resource/csgo_english.txt.
  - Faixa de desgaste: wear_remap_min/max do paint kit (padrao do kit "0").
  - Modelo antigo: use_legacy_model do paint kit.
Conferido em 2026-11-18 contra o catalogo anterior: desgaste 904/904 iguais;
modelo antigo 100% igual nas armas. Nas facas, 7 acabamentos antigos (Slaughter,
Tiger Tooth...) divergem do snapshot; entradas existentes sao preservadas.

Entradas ja presentes nunca sao alteradas: so pares ausentes sao acrescentados.
Facas: so os modelos de KnifeModels.hpp. Armas: toda arma com acabamentos.

Uso (na raiz do projeto):
    python tools/gen_skin_catalog.py            # grava os arquivos
    python tools/gen_skin_catalog.py --dry-run  # so mostra o que mudaria
"""
import argparse
import json
import re
from pathlib import Path

from gen_glove_catalog import blocks, value
from vpk_reader import VPK

ROOT = Path(__file__).resolve().parent.parent
CATALOG_JSON = ROOT / "data" / "skins.json"
CATALOG_HPP = ROOT / "internal" / "cs2" / "SkinCatalog.hpp"
KNIVES_HPP = ROOT / "internal" / "cs2" / "KnifeModels.hpp"
DEFAULT_VPK = r"C:\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\pak01_dir.vpk"
# Itens "weapon_*" que nao sao armas de fogo com acabamento proprio no menu.
NOT_GUNS = re.compile(r"^weapon_(knife|bayonet|c4|hegrenade|flashbang|smokegrenade|molotov|incgrenade|decoy|"
                      r"tagrenade|firebomb|diversion|frag_grenade|snowball|breachcharge|bumpmine|healthshot|"
                      r"tablet|fists|axe|hammer|spanner|shield|melee)")
DOPPLER = {"ruby": "Ruby", "sapphire": "Sapphire", "blackpearl": "Black Pearl", "emerald": "Emerald"}


def is_knife(definition):
    return definition in (42, 59) or 500 <= definition <= 526


def entries(text, section):
    """(id, corpo) de cada filho numerico de todas as secoes `section`."""
    for group in blocks(text, section):
        depth, cursor = 0, 0
        for match in re.finditer(r'"(\d+)"\s*\{|\{|\}', group):
            if match.group(1) and depth == 0:
                body = next(blocks(group[match.start():], match.group(1)))
                yield int(match.group(1)), body
            if match.group(0).endswith("{"):
                depth += 1
            else:
                depth -= 1


def finish_suffix(kit_name, finish):
    """Fases Doppler compartilham o mesmo nome traduzido; o kit diz qual e."""
    if "Doppler" not in finish:
        return ""
    phase = re.search(r"phase(\d)", kit_name)
    if phase:
        return f" - Phase {phase.group(1)}"
    for token, label in DOPPLER.items():
        if token in kit_name:
            return f" - {label}"
    return ""


def wide(text):
    return "".join(c if 32 <= ord(c) < 127 and c not in '"\\' else f"\\u{ord(c):04x}" for c in text)


def load_game(vpk_path):
    pak = VPK(vpk_path)
    items_game = pak.read("scripts/items/items_game.txt").decode("utf-8")
    english = {}
    text = pak.read("resource/csgo_english.txt").decode("utf-8-sig", "replace")
    for key, val in re.findall(r'^\s*"([^"]+)"\s+"((?:[^"\\]|\\.)*)"', text, re.M):
        english.setdefault(key.lower(), val.replace('\\"', '"'))

    def tr(token):
        return english.get((token or "").lstrip("#").lower())

    prefabs = {}
    for group in blocks(items_game, "prefabs"):
        for match in re.finditer(r'\n\t\t"([a-z0-9_]+)"\s*\{', group):
            prefabs.setdefault(match.group(1), next(blocks(group[match.start():], match.group(1))))

    def item_label(body, depth=0):
        name = value(body, "item_name")
        if name or depth > 6:
            return tr(name)
        prefab = (value(body, "prefab") or "").split(" ")[0]
        return item_label(prefabs[prefab], depth + 1) if prefab in prefabs else None

    items = {}
    for definition, body in entries(items_game, "items"):
        name = value(body, "name")
        if name:
            items[name] = (definition, item_label(body) or name)
    kits = dict(entries(items_game, "paint_kits"))
    kit_ids = {value(body, "name"): kid for kid, body in kits.items() if value(body, "name")}
    icons = set()
    for entry in pak.entries:
        match = re.search(r"econ/default_generated/([a-z0-9_]+)_light_png\.vtex_c$", entry)
        if match:
            icons.add(match.group(1))
    return items, kits, kit_ids, icons, tr


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--vpk", default=DEFAULT_VPK)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

    catalog = json.loads(CATALOG_JSON.read_text(encoding="utf-8"))
    existing = {(s["weapon"], s["paint"]): s for s in catalog["skins"]}
    knives = {int(d) for d in re.findall(r"\{(\d+), \d+u, L\"", KNIVES_HPP.read_text(encoding="utf-8"))}

    items, kits, kit_ids, icons, tr = load_game(args.vpk)
    default_kit = kits[0]
    names_longest_first = sorted(items, key=len, reverse=True)
    found = set()
    for stem in icons:
        for item in names_longest_first:
            kit = stem[len(item) + 1:]
            if stem.startswith(item + "_") and kit in kit_ids:
                found.add((items[item][0], kit_ids[kit], item))
                break

    added, guns = [], {}
    for definition, paint, item in sorted(found):
        if is_knife(definition):
            if definition not in knives:
                continue
        elif NOT_GUNS.match(item) or not item.startswith("weapon_"):
            continue
        else:
            guns[definition] = items[item][1]
        if (definition, paint) in existing:
            continue
        kit = kits[paint]
        kit_name = value(kit, "name")
        finish = tr(value(kit, "description_tag")) or kit_name
        label = items[item][1]
        name = f"{'\u2605 ' if is_knife(definition) else ''}{label} | {finish}{finish_suffix(kit_name, finish)}"
        lo = float(value(kit, "wear_remap_min") or value(default_kit, "wear_remap_min"))
        hi = float(value(kit, "wear_remap_max") or value(default_kit, "wear_remap_max"))
        added.append({"weapon": definition, "paint": paint, "name": name,
                      "legacy": value(kit, "use_legacy_model") == "1",
                      "min_wear": round(lo, 6), "max_wear": round(hi, 6)})

    # Nomes repetidos na mesma arma confundiriam a busca e a grade.
    merged = list(existing.values()) + added
    seen = {}
    for skin in merged:
        seen.setdefault((skin["weapon"], skin["name"]), []).append(skin)
    for group in seen.values():
        if len(group) > 1:
            # Ex.: facas "Forest DDPAT" 5 (modelo antigo) e 1478 (versao nova do jogo).
            legacy_differs = len({skin["legacy"] for skin in group}) > 1
            for skin in group:
                if skin in added:
                    skin["name"] += " (modelo novo)" if legacy_differs and not skin["legacy"] else f" (#{skin['paint']})"

    print(f"{len(existing)} existentes, {len(added)} novas ({len(merged)} no total)")
    print("armas com acabamentos:", ", ".join(f"{d} {n}" for d, n in sorted(guns.items())))
    for skin in added[:20]:
        print("  +", skin["weapon"], skin["paint"], skin["name"], skin["legacy"], skin["min_wear"], skin["max_wear"])
    if args.dry_run:
        return

    merged.sort(key=lambda s: (s["weapon"], s["paint"]))
    catalog["skins"] = merged
    catalog["generated_by"] = ("tools/gen_skin_catalog.py: entradas do snapshot original preservadas; "
                               "pares ausentes acrescentados a partir do pak01_dir.vpk instalado")
    CATALOG_JSON.write_text(json.dumps(catalog, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    source = CATALOG_HPP.read_text(encoding="utf-8")
    start = source.index("inline constexpr CatalogSkin SkinCatalog[] = {\n") + len("inline constexpr CatalogSkin SkinCatalog[] = {\n")
    end = source.index("};\n", start)

    def number(value):
        text = repr(float(value))
        return text + "f"

    rows = "".join(f'    {{{s["weapon"]}, {s["paint"]}, L"{wide(s["name"])}", {"true" if s["legacy"] else "false"}, '
                   f'{number(s["min_wear"])}, {number(s["max_wear"])}}},\n' for s in merged)
    CATALOG_HPP.write_text(source[:start] + rows + source[end:], encoding="utf-8")
    print(f"gravado: {CATALOG_JSON.relative_to(ROOT)} e {CATALOG_HPP.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
