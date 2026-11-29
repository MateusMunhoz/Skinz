"""Local CS2 cosmetic collection and OfflineSkins loadout editor."""
import configparser
import json
import os
import re
import sqlite3
import tempfile
from dataclasses import dataclass
from pathlib import Path
import tkinter as tk
from tkinter import filedialog, messagebox, ttk


ROOT = Path(__file__).resolve().parents[1]
T_ONLY = {4, 30, 7, 13, 39, 11, 17, 29, 60001}
CT_ONLY = {61, 32, 3, 16, 60, 10, 8, 38, 34, 27, 60002}


@dataclass(frozen=True)
class Skin:
    name: str
    slot: int
    model: int
    paint: int
    legacy: bool
    low: float
    high: float

    @property
    def key(self):
        return f"{self.slot}/{self.model}/{self.paint}"


def load_catalog():
    def read(name):
        return json.loads((ROOT / "data" / f"{name}.json").read_text(encoding="utf-8"))

    skins = []
    for row in read("skins")["skins"]:
        weapon = row["weapon"]
        knife = weapon >= 500
        skins.append(Skin(row["name"], 42 if knife else weapon, weapon if knife else 0,
                          row["paint"], row["legacy"], row["min_wear"], row["max_wear"]))
    for row in read("gloves")["skins"]:
        skins.append(Skin(row["name"], 60000, row["definition"], row["paint"], False,
                          row["minWear"], row["maxWear"]))
    for row in read("agents")["agents"]:
        slot = 60001 if row["team"] == 2 else 60002
        skins.append(Skin(row["name"], slot, 0, row["definition"], False, 0, 0))
    return {skin.key: skin for skin in sorted(skins, key=lambda s: s.name.casefold())}


class Collection:
    def __init__(self, path):
        self.catalog = load_catalog()
        self.db = sqlite3.connect(path)
        self.db.executescript("""
            PRAGMA foreign_keys = ON;
            CREATE TABLE IF NOT EXISTS item (
                id INTEGER PRIMARY KEY, skin TEXT NOT NULL, wear REAL NOT NULL, seed INTEGER NOT NULL
            );
            CREATE TABLE IF NOT EXISTS loadout (
                team TEXT NOT NULL, slot INTEGER NOT NULL,
                item_id INTEGER NOT NULL REFERENCES item(id) ON DELETE CASCADE,
                PRIMARY KEY(team, slot)
            );
        """)

    def add(self, key, wear, seed):
        skin = self.catalog[key]
        wear, seed = float(wear), int(seed)
        if not skin.low <= wear <= skin.high:
            raise ValueError(f"Wear must be between {skin.low:g} and {skin.high:g}.")
        if not 0 <= seed <= 1000 or (skin.slot in (60001, 60002) and seed):
            raise ValueError("Seed must be 0–1000, or 0 for agents.")
        with self.db:
            return self.db.execute("INSERT INTO item(skin,wear,seed) VALUES(?,?,?)",
                                   (key, wear, seed)).lastrowid

    def equip(self, item_id, team):
        with self.db:
            row = self.db.execute("SELECT skin FROM item WHERE id=?", (item_id,)).fetchone()
            if not row:
                raise ValueError("This copy is no longer in your collection.")
            slot = self.catalog[row[0]].slot
            if slot in (T_ONLY if team == "CT" else CT_ONLY):
                raise ValueError(f"This item is unavailable for {team}.")
            self.db.execute("INSERT OR REPLACE INTO loadout VALUES(?,?,?)", (team, slot, item_id))

    def export(self, path):
        sections = {}
        for team, key, wear, seed in self.db.execute("""
                SELECT team,skin,wear,seed FROM loadout JOIN item ON item.id=loadout.item_id
                ORDER BY slot,team"""):
            skin = self.catalog[key]
            agent = skin.slot in (60001, 60002)
            section = ("T_" if team == "T" and not agent else "") + f"Weapon{skin.slot}"
            sections[section] = (f"Enabled=1\nPaint={skin.paint}\nWear={wear:.9f}\nSeed={seed}\n"
                                 f"Legacy={int(skin.legacy)}\nKnifeDefinition={skin.model}\n")
            # The native reader inherits the CT profile when the T paint key is missing.
            if team == "CT" and not agent:
                sections.setdefault(f"T_Weapon{skin.slot}", f"Enabled=0\nPaint={skin.paint}\n")
        # Stickers are edited by the weapon menu. Keep its per-team layouts
        # when replacing a loadout, including the old CT-to-T inheritance.
        if path.exists():
            raw = path.read_bytes()
            encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
            previous = configparser.ConfigParser(interpolation=None, strict=False)
            previous.read_string(raw.decode(encoding))
            layouts = {}
            for name in previous.sections():
                match = re.fullmatch(r"(T_)?Weapon([0-9]+)", name, re.IGNORECASE)
                if not match or int(match[2]) in (42, 60000, 60001, 60002):
                    continue
                slot = f"Weapon{int(match[2])}"
                key = ("T_" if match[1] else "") + slot
                fields = previous[name]
                if match[1] and "Paint" not in fields:
                    continue
                layout = "".join(f"{field}={fields[field]}\n"
                                 for field in ("Stickers", "StickerPos") if field in fields)
                layouts[key] = (fields.get("Paint", "0"), layout)
            for name, saved in list(layouts.items()):
                if not name.startswith("T_"):
                    layouts.setdefault("T_" + name, saved)
            for name, (paint, layout) in layouts.items():
                if layout:
                    sections.setdefault(name, f"Enabled=0\nPaint={paint}\n")
                    sections[name] += layout
        with tempfile.NamedTemporaryFile(mode="w", encoding="ascii", dir=path.parent,
                                         delete=False) as output:
            temp = Path(output.name)
        try:
            temp.write_text("".join(f"[{name}]\n{body}\n" for name, body in sections.items()),
                            encoding="ascii")
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)


class Editor:
    def __init__(self, window, collection):
        self.window, self.collection = window, collection
        window.title("SKinchang · Local inventory")
        frame = ttk.Frame(window, padding=14)
        frame.pack(fill="both", expand=True)
        for col in (0, 1):
            frame.columnconfigure(col, weight=1, uniform="panels")
        frame.rowconfigure(2, weight=1)
        ttk.Label(frame, text="Search catalog").grid(row=0, column=0, sticky="w")
        self.query = tk.StringVar()
        ttk.Entry(frame, textvariable=self.query).grid(row=1, column=0, sticky="ew", padx=(0, 8))
        ttk.Label(frame, text="My collection").grid(row=1, column=1, sticky="w")
        self.catalog_view = self.table(frame, 0, [("Skin", 330)])
        self.items = self.table(frame, 1, [("Skin", 230), ("Wear", 65), ("Seed", 45), ("Team", 60)])
        self.wear, self.seed = tk.StringVar(), tk.StringVar(value="0")
        edit = ttk.Frame(frame)
        edit.grid(row=3, column=0, sticky="w", pady=8)
        for label, var in (("Wear", self.wear), ("Seed", self.seed)):
            ttk.Label(edit, text=label).pack(side="left")
            ttk.Entry(edit, textvariable=var, width=9).pack(side="left", padx=(4, 8))
        ttk.Button(edit, text="Add copy", command=self.add).pack(side="left")
        actions = ttk.Frame(frame)
        actions.grid(row=3, column=1, sticky="w")
        self.team = tk.StringVar(value="CT")
        ttk.Combobox(actions, textvariable=self.team, values=("CT", "T"), state="readonly",
                     width=4).pack(side="left")
        for label in ("Equip", "Unequip", "Remove"):
            ttk.Button(actions, text=label, command=lambda action=label: self.change(action)).pack(side="left")
        ttk.Button(frame, text="Export loadout…", command=self.export).grid(row=4, column=1, sticky="e")
        self.range_text = tk.StringVar()
        ttk.Label(frame, textvariable=self.range_text).grid(row=4, column=0, sticky="w")
        self.catalog_view.bind("<<TreeviewSelect>>", self.selected_skin)
        self.query.trace_add("write", lambda *_: self.filter())
        self.filter()
        self.refresh()

    @staticmethod
    def table(parent, col, columns):
        panel = ttk.Frame(parent)
        panel.grid(row=2, column=col, sticky="nsew", padx=(0, 8))
        view = ttk.Treeview(panel, columns=[key for key, _ in columns], show="headings",
                            selectmode="browse", height=19)
        for key, width in columns:
            view.heading(key, text=key)
            view.column(key, width=width, minwidth=35, stretch=key == "Skin")
        scroll = ttk.Scrollbar(panel, command=view.yview)
        view.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        view.pack(fill="both", expand=True)
        return view

    def filter(self):
        view = self.catalog_view
        view.delete(*view.get_children())
        self.range_text.set("")
        for key, skin in self.collection.catalog.items():
            if self.query.get().casefold() in skin.name.casefold():
                view.insert("", "end", iid=key, values=(skin.name,))

    def selected_skin(self, _event):
        if self.catalog_view.selection():
            skin = self.collection.catalog[self.catalog_view.selection()[0]]
            self.wear.set(str(skin.low))
            self.seed.set("0")
            self.range_text.set(f"Wear range  {skin.low:g} – {skin.high:g}")

    def refresh(self, select=None):
        self.items.delete(*self.items.get_children())
        for number, key, wear, seed, teams in self.collection.db.execute("""
                SELECT id,skin,wear,seed,group_concat(team, '/') FROM item
                LEFT JOIN loadout ON item.id=loadout.item_id GROUP BY id ORDER BY id"""):
            self.items.insert("", "end", iid=str(number),
                              values=(self.collection.catalog[key].name, wear, seed, teams or ""))
        if select and self.items.exists(str(select)):
            self.items.selection_set(str(select))
            self.items.see(str(select))

    def add(self):
        selected = self.catalog_view.selection()
        if not selected:
            return messagebox.showinfo("Add copy", "Select a catalog item first.")
        try:
            self.refresh(self.collection.add(selected[0], self.wear.get(), self.seed.get()))
        except (ValueError, sqlite3.Error) as error:
            messagebox.showerror("Add copy", str(error))

    def change(self, action):
        selected = self.items.selection()
        if not selected:
            return messagebox.showinfo(action, "Select a copy in your collection first.")
        number, team = selected[0], self.team.get()
        try:
            with self.collection.db as db:
                if action == "Equip":
                    self.collection.equip(number, team)
                elif action == "Unequip":
                    db.execute("DELETE FROM loadout WHERE item_id=? AND team=?", (number, team))
                elif messagebox.askyesno("Remove copy", "Remove the selected copy from your collection?"):
                    db.execute("DELETE FROM item WHERE id=?", (number,))
            self.refresh(number)
        except (ValueError, sqlite3.Error) as error:
            messagebox.showerror(action, str(error))

    def export(self):
        target = filedialog.asksaveasfilename(title="Export complete loadout", initialfile="OfflineSkins.ini",
                                              defaultextension=".ini", filetypes=[("INI profile", "*.ini")])
        if target:
            try:
                self.collection.export(Path(target))
            except (OSError, sqlite3.Error, UnicodeError, configparser.Error) as error:
                messagebox.showerror("Export loadout", str(error))


if __name__ == "__main__":
    folder = Path(os.getenv("LOCALAPPDATA") or Path.home()) / "SKinchang"
    folder.mkdir(parents=True, exist_ok=True)
    collection = Collection(folder / "inventory.sqlite3")
    try:
        window = tk.Tk()
        Editor(window, collection)
        window.mainloop()
    finally:
        collection.db.close()
