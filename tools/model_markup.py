"""Le StickerMarkup e KeychainMarkup dos modelos de arma (.vmdl_c) do jogo instalado.

O bloco DATA de um .vmdl_c compilado e um KV3 binario comprimido com LZ4. Dentro dele
o modelo guarda seus keyvalues como texto KV3, onde ficam:
  StickerMarkup  = [ { Index, Mesh, LegacyModel, Offset [x, y], Scale, Rotation, Polygons } ]
  KeychainMarkup = [ { LegacyModel, BoneName, Corners [12 floats: 4 cantos 3D] } ]
client.dll 14201 le exatamente esses campos (0x78C740 adesivos, 0x78B990 chaveiro).

Em vez de decodificar todo o cabecalho KV3 (o formato muda entre versoes), descomprime a
partir de cada deslocamento ate achar o texto com "Markup"; o texto e validado depois
(colchetes balanceados). So leitura.
"""
import re
import struct


def lz4_block(src):
    """Descompressor LZ4 de bloco tolerante: devolve o que conseguiu decodificar."""
    out = bytearray()
    i = 0
    try:
        while i < len(src):
            token = src[i]
            i += 1
            literal = token >> 4
            if literal == 15:
                while True:
                    extra = src[i]
                    i += 1
                    literal += extra
                    if extra != 255:
                        break
            out += src[i:i + literal]
            i += literal
            if i >= len(src):
                break
            distance = src[i] | src[i + 1] << 8
            i += 2
            if distance == 0 or distance > len(out):
                break
            length = token & 15
            if length == 15:
                while True:
                    extra = src[i]
                    i += 1
                    length += extra
                    if extra != 255:
                        break
            length += 4
            start = len(out) - distance
            for k in range(length):
                out.append(out[start + k])
    except IndexError:
        pass
    return bytes(out)


def data_block(resource):
    """Conteudo do bloco DATA de um recurso Source 2 compilado."""
    _, _, _, offset, count = struct.unpack_from("<IHHII", resource, 0)
    for index in range(count):
        entry = 8 + offset + index * 12
        kind = resource[entry:entry + 4]
        relative, size = struct.unpack_from("<II", resource, entry + 4)
        if kind == b"DATA":
            start = entry + 4 + relative
            return resource[start:start + size]
    raise ValueError("recurso sem bloco DATA")


def markup_text(resource):
    block = data_block(resource)
    if block[:4] != b"\x053VK":
        raise ValueError("DATA nao e KV3 v5")
    for start in range(20, min(len(block), 512)):
        text = lz4_block(block[start:])
        if b"Markup" in text:
            return text.decode("latin1")
    return ""


def _array(text, key):
    """Corpo (entre colchetes) do primeiro `key = [ ... ]` no nivel de chave."""
    match = re.search(r"\b" + key + r"\s*=\s*\[", text)
    if not match:
        return None
    depth, cursor = 1, match.end()
    while depth and cursor < len(text):
        depth += {"[": 1, "]": -1}.get(text[cursor], 0)
        cursor += 1
    if depth:
        raise ValueError(f"{key} truncado")
    return text[match.end():cursor - 1]


def _objects(array):
    """Objetos `{ ... }` de primeiro nivel de um array KV3."""
    result, depth, start = [], 0, 0
    for index, char in enumerate(array):
        if char == "{":
            if depth == 0:
                start = index + 1
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                result.append(array[start:index])
    return result


def _numbers(text):
    return [float(n) for n in re.findall(r"-?\d+(?:\.\d+)?(?:[eE]-?\d+)?", text)]


def _scalar(body, key, default=None):
    match = re.search(r"^\s*" + key + r"\s*=\s*([^\r\n]+)", body, re.M)
    return match.group(1).strip() if match else default


def parse(text):
    """{'stickers': [...], 'keychains': [...]} com os campos usados pelo jogo."""
    stickers, keychains = [], []
    array = _array(text, "StickerMarkup")
    for body in _objects(array or ""):
        polygons = _array(body, "Polygons") or ""
        points = _numbers(" ".join(re.findall(r"Vertices\s*=\s*\[([^\]]*)\]", polygons)))
        offset = _numbers(_array(body, "Offset") or "")
        stickers.append({
            "index": int(_scalar(body, "Index", "-1")),
            "legacy": _scalar(body, "LegacyModel", "false") == "true",
            "offset": (offset + [0.0, 0.0])[:2],
            "points": list(zip(points[0::2], points[1::2])),
        })
    array = _array(text, "KeychainMarkup")
    for body in _objects(array or ""):
        corners = _numbers(_array(body, "Corners") or "")
        if len(corners) != 12:
            raise ValueError("KeychainMarkup com Corners incompleto")
        keychains.append({
            "legacy": _scalar(body, "LegacyModel", "false") == "true",
            "corners": [tuple(corners[i:i + 3]) for i in range(0, 12, 3)],
        })
    return {"stickers": stickers, "keychains": keychains}
