"""Baixa uma miniatura de cada adesivo do catalogo para data/thumbs/stickers/.

Le os ids de internal/cs2/StickerCatalog.hpp (o catalogo que a DLL usa) e a
URL da arte de cada um no indice publico do CSGO-API, e salva:

    data/thumbs/stickers/<id>.png      ex.: data/thumbs/stickers/945.png

E exatamente o caminho que MenuView.cpp (StickerImage) procura: assim que o
arquivo existe, o menu mostra a arte no lugar do nome do adesivo.

A arte e recortada nas bordas transparentes, reduzida e centralizada num
quadrado (--size, padrao 96), o que exige Pillow:  python -m pip install pillow

Pode ser interrompido e executado de novo: arquivos que ja existem sao
pulados. Nao toca no jogo nem na DLL.

Uso (na raiz do projeto):
    python tools/fetch_sticker_thumbs.py --limit 20      # teste rapido
    python tools/fetch_sticker_thumbs.py                 # catalogo inteiro
    python tools/fetch_sticker_thumbs.py --ids 945,4772  # so estes
"""
import argparse
import io
import json
import re
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

from fetch_skin_thumbs import download, retry_delay

ROOT = Path(__file__).resolve().parent.parent
CATALOG = ROOT / "internal" / "cs2" / "StickerCatalog.hpp"
STICKER_INDEX = "https://raw.githubusercontent.com/ByMykel/CSGO-API/main/public/api/en/stickers.json"
ALLOWED_HOST = "https://community.akamai.steamstatic.com/economy/image/"
ENTRY = re.compile(r'\{(\d+), L"((?:[^"\\]|\\.)*)"')


def catalog():
    """id -> nome, na ordem do catalogo gerado."""
    return {int(i): name for i, name in ENTRY.findall(CATALOG.read_text(encoding="utf-8"))}


def image_urls(timeout):
    body, status = download(STICKER_INDEX, timeout)
    if body is None:
        sys.exit(f"Nao consegui baixar o indice de adesivos (HTTP {status}).")
    urls = {}
    for item in json.loads(body):
        match = re.fullmatch(r"sticker-(\d+)", str(item.get("id", "")))
        url = item.get("image")
        if match and isinstance(url, str) and url.startswith(ALLOWED_HOST):
            urls[int(match.group(1))] = url
    return urls


def square_thumbnail(body, size):
    """Recorta a transparencia, reduz e centraliza num quadrado size x size (PNG)."""
    from PIL import Image
    with Image.open(io.BytesIO(body)) as source:
        image = source.convert("RGBA")
    bounds = image.getbbox(alpha_only=True)
    if not bounds:
        raise ValueError("arte vazia")
    image = image.crop(bounds)
    image.thumbnail((size, size), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (size, size))
    canvas.paste(image, ((size - image.width) // 2, (size - image.height) // 2))
    out = io.BytesIO()
    canvas.save(out, format="PNG", optimize=True)
    return out.getvalue()


def fetch_one(url, size, timeout):
    """Retorna (png, None) ou (None, motivo)."""
    # A CDN da Steam entrega a imagem ja reduzida: pedir 2x o alvo poupa banda.
    source = f"{url}/{size * 2}fx{size * 2}f"
    attempt = 0
    while True:
        attempt += 1
        body, status = download(source, timeout)
        if body is not None:
            break
        wait = retry_delay(attempt, status)
        if wait is None:
            return None, f"HTTP {status}" if status else "erro de rede"
        time.sleep(wait)
    try:
        return square_thumbnail(body, size), None
    except Exception as error:  # imagem corrompida ou formato inesperado
        return None, f"nao foi possivel reduzir: {error}"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, default=ROOT / "data" / "thumbs" / "stickers")
    parser.add_argument("--ids", help="lista de ids separados por virgula")
    parser.add_argument("--limit", type=int, help="parar depois de N downloads novos")
    parser.add_argument("--size", type=int, default=96, help="lado do quadrado em pixels (padrao 96)")
    parser.add_argument("--workers", type=int, default=4, help="downloads em paralelo (padrao 4)")
    parser.add_argument("--timeout", type=float, default=20)
    args = parser.parse_args()
    try:
        import PIL  # noqa: F401
    except ImportError:
        sys.exit("Pillow nao encontrado. Rode: python -m pip install pillow")

    names = catalog()
    wanted = [int(i) for i in args.ids.split(",")] if args.ids else list(names)
    args.out.mkdir(parents=True, exist_ok=True)
    pending = [i for i in wanted if not (args.out / f"{i}.png").is_file()]
    skipped = len(wanted) - len(pending)

    urls = image_urls(args.timeout)
    no_url = [i for i in pending if i not in urls]
    jobs = [i for i in pending if i in urls][: args.limit]
    print(f"{len(jobs)} para baixar ({skipped} ja existem, {len(no_url)} sem arte no indice)", flush=True)

    done, failed = 0, []
    with ThreadPoolExecutor(max_workers=max(1, args.workers)) as pool:
        futures = {pool.submit(fetch_one, urls[i], args.size, args.timeout): i for i in jobs}
        for future in as_completed(futures):
            sticker = futures[future]
            png, reason = future.result()
            if png is None:
                failed.append(f"{sticker} {names.get(sticker, '?')} ({reason})")
                continue
            (args.out / f"{sticker}.png").write_bytes(png)
            done += 1
            if done % 100 == 0:
                print(f"  {done}/{len(jobs)} baixadas...", flush=True)

    print(f"Novas: {done} | ja existiam: {skipped} | sem arte: {len(no_url)} | falhas: {len(failed)}")
    for line in failed[:50]:
        print(f"  falhou:  {line}")
    if len(failed) > 50:
        print(f"  ... e mais {len(failed) - 50}")
    print(f"Pasta: {args.out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
