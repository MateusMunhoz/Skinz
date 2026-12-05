"""Baixa uma miniatura 2D de cada skin do catalogo para data/thumbs/.

Le data/skins.json (o catalogo que a DLL usa) e research/skins-snapshot.json
(que traz a URL `image` de cada skin) e salva um arquivo por skin:

    data/thumbs/<arma>_<paint>.<ext>     ex.: data/thumbs/7_801.png
    data/thumbs/index.json               {"7_801": "7_801.png", ...}

Cada imagem e reduzida para caber em 256x192 (--max-size) e salva como PNG,
o que exige a biblioteca Pillow:  python -m pip install pillow
Use --no-resize para guardar o arquivo original, sem Pillow.

Pode ser interrompido e executado de novo: arquivos que ja existem sao
pulados. Nao toca no jogo nem na DLL.

Uso (na raiz do projeto):
    python tools/fetch_skin_thumbs.py
    python tools/fetch_skin_thumbs.py --only 7 --limit 5     # teste rapido
    python tools/fetch_skin_thumbs.py --max-size 160x120     # ainda menor
"""
import argparse
import io
import json
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CATALOG = ROOT / "data" / "skins.json"
SNAPSHOT = ROOT / "research" / "skins-snapshot.json"
SNAPSHOT_URL = "https://raw.githubusercontent.com/ByMykel/CSGO-API/main/public/api/en/skins.json"
ALLOWED_HOST = "https://community.akamai.steamstatic.com/"
MAGIC = {b"\x89PNG": "png", b"\xff\xd8\xff": "jpg", b"RIFF": "webp"}


def retry_delay(attempt, status):
    """Decide se um download que falhou deve ser tentado de novo.

    attempt: numero da tentativa que acabou de falhar (1, 2, 3, ...)
    status:  codigo HTTP (404, 429, 503, ...) ou None para erro de rede/timeout
    Retorna: segundos a esperar antes da proxima tentativa, ou None para desistir.

    Ate 3 tentativas, com espera crescente, so para falhas que costumam passar
    (rede, timeout, 408, 429 e 5xx). 404 e afins desistem na hora.
    """
    transient = status is None or status in (408, 429, 500, 502, 503, 504)
    if attempt >= 3 or not transient:
        return None
    return 1.5 * attempt


def load_snapshot(timeout=60):
    """Le o snapshot local; se nao existir, baixa o indice publico do CSGO-API e o guarda."""
    if not SNAPSHOT.exists():
        print(f"{SNAPSHOT.name} nao existe; baixando {SNAPSHOT_URL}", flush=True)
        body, status = download(SNAPSHOT_URL, timeout)
        if body is None:
            sys.exit(f"Nao consegui baixar o indice de skins (HTTP {status}).")
        SNAPSHOT.parent.mkdir(parents=True, exist_ok=True)
        SNAPSHOT.write_bytes(body)
    return json.loads(SNAPSHOT.read_text(encoding="utf-8"))


def image_urls():
    """(arma, paint) -> URL, a partir do snapshot de pesquisa."""
    data = load_snapshot()
    entries = data if isinstance(data, list) else data.get("skins", [])
    urls = {}
    for entry in entries:
        try:
            weapon = int(entry["weapon"]["weapon_id"])
            paint = int(entry.get("paint_index") or 0)  # facas Vanilla nao tem paint
        except (KeyError, TypeError, ValueError):
            continue
        url = entry.get("image")
        if isinstance(url, str) and url.startswith(ALLOWED_HOST):
            urls.setdefault((weapon, paint), url)
    return urls


def download(url, timeout):
    """Retorna (bytes, None) em caso de sucesso ou (None, status) em caso de falha."""
    request = urllib.request.Request(url, headers={"User-Agent": "OfflineSkinChanger-thumbs/1.0"})
    try:
        with urllib.request.urlopen(request, timeout=timeout) as response:
            return response.read(), None
    except urllib.error.HTTPError as error:
        return None, error.code
    except (urllib.error.URLError, TimeoutError, OSError):
        return None, None


def parse_size(text):
    try:
        width, height = (int(part) for part in text.lower().split("x"))
    except ValueError:
        raise argparse.ArgumentTypeError("use LARGURAxALTURA, ex.: 256x192")
    if width < 16 or height < 16:
        raise argparse.ArgumentTypeError("tamanho minimo: 16x16")
    return width, height


def shrink(body, max_size):
    """Reduz a imagem para caber em max_size, mantendo proporcao e transparencia."""
    from PIL import Image
    with Image.open(io.BytesIO(body)) as image:
        image = image.convert("RGBA")
        image.thumbnail(max_size, Image.LANCZOS)  # nunca amplia
        out = io.BytesIO()
        image.save(out, format="PNG", optimize=True)
        return out.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, default=ROOT / "data" / "thumbs")
    parser.add_argument("--only", type=int, help="baixar so esta arma (ex.: 7 = AK-47)")
    parser.add_argument("--limit", type=int, help="parar depois de N downloads novos")
    parser.add_argument("--pause", type=float, default=0.15, help="segundos entre downloads")
    parser.add_argument("--timeout", type=float, default=20)
    parser.add_argument("--max-size", type=parse_size, default=(256, 192), metavar="LxA",
                        help="tamanho maximo da miniatura (padrao 256x192)")
    parser.add_argument("--no-resize", action="store_true", help="guardar a imagem original")
    args = parser.parse_args()
    if not args.no_resize:
        try:
            import PIL  # noqa: F401
        except ImportError:
            sys.exit("Pillow nao encontrado. Rode: python -m pip install pillow\n"
                     "(ou use --no-resize para guardar as imagens originais)")

    skins = json.loads(CATALOG.read_text(encoding="utf-8"))["skins"]
    urls = image_urls()
    args.out.mkdir(parents=True, exist_ok=True)
    index_path = args.out / "index.json"
    index = json.loads(index_path.read_text(encoding="utf-8")) if index_path.exists() else {}

    done = skipped = 0
    no_url, failed = [], []
    for skin in skins:
        weapon, paint = int(skin["weapon"]), int(skin["paint"])
        if args.only is not None and weapon != args.only:
            continue
        key = f"{weapon}_{paint}"
        if key in index and (args.out / index[key]).exists():
            skipped += 1
            continue
        url = urls.get((weapon, paint))
        if not url:
            no_url.append(skin["name"])
            continue
        if args.limit is not None and done >= args.limit:
            break

        attempt, body, status = 0, None, None
        while body is None:
            attempt += 1
            body, status = download(url, args.timeout)
            if body is None:
                wait = retry_delay(attempt, status)
                if wait is None:
                    break
                time.sleep(wait)
        extension = next((ext for magic, ext in MAGIC.items() if body and body.startswith(magic)), None)
        if extension is None:
            failed.append(f"{skin['name']} (HTTP {status})" if body is None else f"{skin['name']} (nao e imagem)")
            continue

        if not args.no_resize:
            try:
                body, extension = shrink(body, args.max_size), "png"
            except Exception as error:  # imagem corrompida ou formato inesperado
                failed.append(f"{skin['name']} (nao foi possivel reduzir: {error})")
                continue
        (args.out / f"{key}.{extension}").write_bytes(body)
        index[key] = f"{key}.{extension}"
        done += 1
        if done % 25 == 0:
            index_path.write_text(json.dumps(index, indent=0, sort_keys=True), encoding="utf-8")
            print(f"  {done} baixadas...", flush=True)
        time.sleep(args.pause)

    index_path.write_text(json.dumps(index, indent=0, sort_keys=True), encoding="utf-8")
    print(f"Novas: {done} | ja existiam: {skipped} | sem URL no snapshot: {len(no_url)} | falhas: {len(failed)}")
    for name in no_url:
        print(f"  sem URL: {name}")
    for name in failed:
        print(f"  falhou:  {name}")
    print(f"Pasta: {args.out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
