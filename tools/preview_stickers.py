"""Open a saved weapon preset in the standalone sticker preview."""

import argparse
import configparser
import io
import json
import subprocess
import sys
import urllib.request
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
STICKER_INDEX = "https://raw.githubusercontent.com/ByMykel/CSGO-API/main/public/api/en/stickers.json"
ARTWORK = ROOT / "data/thumbs/stickers"
PREVIEW = ROOT / "build-local/bin/Release/ui_preview.exe"
DEFAULT_PROFILE = ROOT / "build-remote/bin/Release/OfflineSkins.ini"


def open_profile(path):
    data = path.read_bytes()
    encoding = "utf-16" if data.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
    profile = configparser.ConfigParser(interpolation=None, strict=False)
    profile.read_string(data.decode(encoding))
    return profile


def sticker_ids(section):
    return [int(value.strip() or "0") for value in section.get("Stickers", "").split(",")[:5]]


def prepare_artwork(ids):
    missing = {sticker for sticker in ids if sticker > 0 and not (ARTWORK / f"{sticker}.png").is_file()}
    if not missing:
        return True

    from PIL import Image

    with urllib.request.urlopen(STICKER_INDEX, timeout=10) as response:
        items = json.load(response)
    images = {item["id"]: item.get("image") for item in items}
    ARTWORK.mkdir(parents=True, exist_ok=True)
    complete = True
    for sticker in sorted(missing):
        url = images.get(f"sticker-{sticker}") or ""
        if not url.startswith("https://community.akamai.steamstatic.com/economy/image/"):
            print(f"No Steam artwork found for sticker {sticker}.", file=sys.stderr)
            complete = False
            continue
        try:
            with urllib.request.urlopen(url + "/128fx128f", timeout=8) as response:
                data = response.read()
            with Image.open(io.BytesIO(data)) as source:
                image = source.convert("RGBA")
                bounds = image.getbbox(alpha_only=True)
                if not bounds:
                    raise ValueError("Empty artwork")
                image = image.crop(bounds)
                image.thumbnail((128, 128), Image.Resampling.LANCZOS)
                canvas = Image.new("RGBA", (128, 128))
                canvas.paste(image, ((128 - image.width) // 2, (128 - image.height) // 2))
                canvas.save(ARTWORK / f"{sticker}.png")
        except (OSError, ValueError) as error:
            print(f"Sticker {sticker}: {error}", file=sys.stderr)
            complete = False
    return complete


def preview_args(team, weapon, section):
    args = [str(PREVIEW), "--team", team, "--weapon", str(weapon)]
    for key, flag in (("Paint", "--skin"), ("Wear", "--wear"), ("Seed", "--seed")):
        if key in section:
            args += [flag, section[key]]
    args += ["--stickers", ",".join(map(str, sticker_ids(section)))]
    for slot, placement in enumerate(section.get("StickerPos", "").split(",")[:5]):
        if placement:
            args += ["--place", f"{slot}:{placement}"]
    if section.getboolean("Enabled", fallback=False):
        args.append("--enable")
    args.append("--apply")
    return args


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ini", type=Path, default=DEFAULT_PROFILE)
    parser.add_argument("--team", choices=("CT", "T"), default="T")
    parser.add_argument("--weapon", type=int, default=7, help="weapon definition ID (default: AK-47)")
    parser.add_argument("--prepare-only", action="store_true", help="download the selected preset's art and exit")
    args = parser.parse_args()
    try:
        profile = open_profile(args.ini)
        section_name = f"Weapon{args.weapon}"
        if args.team == "T" and profile.has_section(f"T_{section_name}"):
            section_name = f"T_{section_name}"
        section = profile[section_name]
        command = preview_args(args.team, args.weapon, section)
        try:
            ready = prepare_artwork(sticker_ids(section))
        except (ImportError, OSError, ValueError) as error:
            print(f"Artwork setup failed: {error}. The preview can use numbered markers.", file=sys.stderr)
            ready = False
        return int(not ready) if args.prepare_only else subprocess.call(command)
    except (OSError, KeyError, ValueError, configparser.Error) as error:
        parser.exit(1, f"Sticker preview: {error}\n")


if __name__ == "__main__":
    sys.exit(main())
