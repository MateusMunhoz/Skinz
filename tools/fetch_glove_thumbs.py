"""Fetch glove UI assets from the existing Steam CDN snapshot; never edit index.json."""
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
import argparse
import io
import json
import time
import urllib.error
import urllib.parse
import urllib.request
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
HOST = 'community.akamai.steamstatic.com'


def fetch_one(entry, url, output, timeout):
    key = f'{entry["definition"]}_{entry["paint"]}'
    path = output / f'{key}.png'
    if path.exists():
        try:
            with Image.open(path) as image:
                image.verify()
            return key, 'existing', None
        except OSError as error:
            return key, 'failed', f'Existing file is invalid: {error}'
    if not url or urllib.parse.urlparse(url).netloc != HOST:
        return key, 'failed', 'Missing Steam CDN source URL'
    body = None
    for attempt in range(3):
        try:
            request = urllib.request.Request(url, headers={'User-Agent': 'CS2GloveThumbs/1.0'})
            with urllib.request.urlopen(request, timeout=timeout) as response:
                if urllib.parse.urlparse(response.url).netloc != HOST:
                    return key, 'failed', 'Unexpected redirect destination'
                body = response.read(12 * 1024 * 1024 + 1)
                if len(body) > 12 * 1024 * 1024:
                    return key, 'failed', 'Source image exceeded 12 MiB'
            break
        except urllib.error.HTTPError as error:
            if error.code not in (408, 429, 500, 502, 503, 504) or attempt == 2:
                return key, 'failed', f'HTTP {error.code}'
        except (urllib.error.URLError, OSError, TimeoutError) as error:
            if attempt == 2:
                return key, 'failed', str(error)
        time.sleep(0.5 * (2 ** attempt))
    try:
        with Image.open(io.BytesIO(body)) as image:
            image = image.convert('RGBA')
            image.thumbnail((256, 192), Image.Resampling.LANCZOS)
            canvas = Image.new('RGBA', (256, 192), (0, 0, 0, 0))
            canvas.alpha_composite(image, ((256 - image.width) // 2, (192 - image.height) // 2))
            temporary = path.with_suffix('.png.part')
            canvas.save(temporary, format='PNG', optimize=True)
            temporary.replace(path)
        return key, 'downloaded', None
    except (OSError, ValueError) as error:
        return key, 'failed', str(error)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=ROOT / 'data/thumbs')
    parser.add_argument('--workers', type=int, default=4)
    parser.add_argument('--timeout', type=float, default=25)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    rows = json.loads((ROOT / 'research/skins-snapshot.json').read_text(encoding='utf-8'))
    urls = {(int(row['weapon']['weapon_id']), int(row['paint_index'])): row.get('image')
            for row in rows if row.get('category', {}).get('name') == 'Gloves'}
    gloves = json.loads((ROOT / 'data/gloves.json').read_text(encoding='utf-8'))['skins']
    results = []
    with ThreadPoolExecutor(max_workers=max(1, min(args.workers, 4))) as pool:
        pending = [pool.submit(fetch_one, row, urls.get((row['definition'], row['paint'])), args.out, args.timeout)
                   for row in gloves]
        for future in as_completed(pending):
            results.append(future.result())
            if len(results) % 20 == 0:
                print(f'{len(results)}/{len(gloves)} glove assets processed', flush=True)
    counts = {state: sum(row[1] == state for row in results) for state in ('downloaded', 'existing', 'failed')}
    invalid = []
    for row in gloves:
        path = args.out / f'{row["definition"]}_{row["paint"]}.png'
        if not path.exists():
            invalid.append(path.name)
            continue
        with Image.open(path) as image:
            if image.size != (256, 192) or image.mode != 'RGBA':
                invalid.append(path.name)
    print(json.dumps({'expected': len(gloves), **counts, 'invalid_size_or_mode_or_missing': invalid,
                      'errors': {key: error for key, state, error in results if state == 'failed'}}, indent=2))
    return int(counts['failed'] != 0 or bool(invalid))


if __name__ == '__main__':
    raise SystemExit(main())
