"""Read-only VPK v1/v2 directory reader for installed asset verification."""
from pathlib import Path
import struct


class VPK:
    def __init__(self, path):
        self.path = Path(path)
        with self.path.open('rb') as stream:
            magic, version, tree_size = struct.unpack('<III', stream.read(12))
            if magic != 0x55AA1234 or version not in (1, 2) or tree_size > 128 * 1024 * 1024:
                raise ValueError('Unsupported VPK header')
            self.header_size = 12 if version == 1 else 28
            if version == 2:
                stream.read(16)
            tree = stream.read(tree_size)
        if len(tree) != tree_size:
            raise ValueError('Truncated VPK tree')
        self.data_start = self.header_size + tree_size
        self.entries = {}
        cursor = 0

        def string():
            nonlocal cursor
            end = tree.index(b'\0', cursor)
            value = tree[cursor:end].decode('utf-8')
            cursor = end + 1
            return value

        while (extension := string()):
            while (directory := string()):
                while (name := string()):
                    crc, preload, archive, offset, length, terminator = struct.unpack_from('<IHHIIH', tree, cursor)
                    cursor += 18
                    if terminator != 0xFFFF or cursor + preload > len(tree):
                        raise ValueError('Invalid VPK entry')
                    prefix = '' if directory == ' ' else directory + '/'
                    suffix = '' if extension == ' ' else '.' + extension
                    self.entries[prefix + name + suffix] = (archive, offset, length, tree[cursor:cursor + preload])
                    cursor += preload

    def read(self, name):
        archive, offset, length, preload = self.entries[name]
        if archive == 0x7FFF:
            path, offset = self.path, self.data_start + offset
        else:
            path = self.path.with_name(self.path.name.removesuffix('_dir.vpk') + f'_{archive:03d}.vpk')
        with path.open('rb') as stream:
            stream.seek(offset)
            body = stream.read(length)
        if len(body) != length:
            raise ValueError('Truncated VPK payload')
        return preload + body


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('path')
    parser.add_argument('--match', default='scripts/items/items_game.txt')
    args = parser.parse_args()
    package = VPK(args.path)
    matches = [name for name in package.entries if args.match in name]
    print(f'{len(package.entries)} entries; {len(matches)} matches')
    print('\n'.join(matches[:30]))
