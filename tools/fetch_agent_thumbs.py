"""Fetch verified agent catalog thumbnails; does not touch game files or index."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from urllib.request import Request, urlopen
import io
import json
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent


def fetch(row):
    slot = 60001 if row['team'] == 2 else 60002
    target = ROOT / 'data' / 'thumbs' / f'{slot}_{row["definition"]}.png'
    if target.exists():
        return True
    if not row['image'].startswith('https://community.akamai.steamstatic.com/'):
        return False
    try:
        request = Request(row['image'], headers={'User-Agent': 'CS2Cosmetics-catalog/1.0'})
        with urlopen(request, timeout=20) as response:
            content = response.read(8 * 1024 * 1024)
        with Image.open(io.BytesIO(content)) as source:
            image = source.convert('RGBA')
            image.thumbnail((256, 192), Image.Resampling.LANCZOS)
            image.save(target, format='PNG')
        return True
    except Exception as error:
        print(f'Agent {row["definition"]}: {type(error).__name__}', flush=True)
        return False


if __name__ == '__main__':
    rows = json.loads((ROOT / 'data' / 'agents.json').read_text(encoding='utf-8'))['agents']
    (ROOT / 'data' / 'thumbs').mkdir(exist_ok=True)
    with ThreadPoolExecutor(max_workers=4) as pool:
        results = list(pool.map(fetch, rows))
    print(f'Agent thumbnails ready: {sum(results)}/{len(rows)}', flush=True)
