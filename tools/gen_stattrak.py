"""Gera internal/cs2/StatTrakAvailability.hpp: skins sabidamente SEM versao StatTrak.

O jogo so mostra o contador de StatTrak em skins que existem como StatTrak (as que
saem de caixas). A informacao vem do snapshot de pesquisa (research/skins-snapshot.json,
campo `stattrak`). Skins que nao estao no snapshot (as mais novas, acrescentadas a
partir dos arquivos do jogo) ficam como "desconhecido" e o menu as deixa livres.

Uso (na raiz do projeto):
    python tools/gen_stattrak.py
"""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CATALOG = ROOT / "data" / "skins.json"
SNAPSHOT = ROOT / "research" / "skins-snapshot.json"
OUTPUT = ROOT / "internal" / "cs2" / "StatTrakAvailability.hpp"


def main():
    catalog = {(s["weapon"], s["paint"]) for s in json.loads(CATALOG.read_text(encoding="utf-8"))["skins"]}
    data = json.loads(SNAPSHOT.read_text(encoding="utf-8"))
    entries = data if isinstance(data, list) else data.get("skins", [])
    known = {}
    for entry in entries:
        try:
            key = (int(entry["weapon"]["weapon_id"]), int(entry.get("paint_index") or 0))
        except (KeyError, TypeError, ValueError):
            continue
        if isinstance(entry.get("stattrak"), bool):
            known[key] = known.get(key, False) or entry["stattrak"]
    without = sorted(key for key, has in known.items() if not has and key in catalog)

    lines = [
        "// Gerado por tools/gen_stattrak.py. Nao edite a mao.",
        "#pragma once",
        "#include <cstddef>",
        "#include <iterator>",
        "namespace cs2 {",
        "struct SkinKey { unsigned weapon; int paint; };",
        "// Skins do catalogo sem versao StatTrak no jogo, ordenadas por (weapon, paint).",
        "inline constexpr SkinKey SkinsWithoutStatTrak[] = {",
    ]
    for start in range(0, len(without), 8):
        lines.append("    " + " ".join(f"{{{w}, {p}}}," for w, p in without[start:start + 8]))
    lines += [
        "};",
        "// false so quando se sabe que a skin nao existe como StatTrak; desconhecidas valem true.",
        "inline bool HasStatTrakVersion(unsigned weapon, int paint) noexcept {",
        "    std::size_t low = 0, high = std::size(SkinsWithoutStatTrak);",
        "    while (low < high) {",
        "        const auto middle = low + (high - low) / 2;",
        "        const auto& key = SkinsWithoutStatTrak[middle];",
        "        if (key.weapon < weapon || (key.weapon == weapon && key.paint < paint)) low = middle + 1;",
        "        else high = middle;",
        "    }",
        "    return !(low < std::size(SkinsWithoutStatTrak) && SkinsWithoutStatTrak[low].weapon == weapon &&",
        "             SkinsWithoutStatTrak[low].paint == paint);",
        "}",
        "} // namespace cs2",
        "",
    ]
    OUTPUT.write_text("\n".join(lines), encoding="ascii")
    print(f"{OUTPUT.relative_to(ROOT)}: {len(without)} skins sem StatTrak, "
          f"{sum(known.get(k, False) for k in catalog)} com, {len(catalog) - sum(k in known for k in catalog)} desconhecidas")


if __name__ == "__main__":
    main()
