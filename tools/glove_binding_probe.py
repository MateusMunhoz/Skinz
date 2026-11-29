"""Read-only PE/schema evidence for the installed 14198 glove binding."""
from pathlib import Path
import hashlib
import json
import struct
import sys

ROOT = Path(__file__).resolve().parent.parent
PATH = Path(r'C:\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\bin\win64\client.dll')
data = PATH.read_bytes()
pe = struct.unpack_from('<I', data, 0x3C)[0]
optional = pe + 24
base = struct.unpack_from('<Q', data, optional + 24)[0]
sections = []
for index in range(struct.unpack_from('<H', data, pe + 6)[0]):
    offset = optional + struct.unpack_from('<H', data, pe + 20)[0] + 40 * index
    virtual_size, rva, raw_size, raw = struct.unpack_from('<IIII', data, offset + 8)
    sections.append((rva, raw_size, raw))


def raw(rva):
    for start, size, offset in sections:
        if start <= rva < start + size:
            return offset + rva - start
    raise ValueError(hex(rva))


def rva(offset):
    for start, size, file_offset in sections:
        if file_offset <= offset < file_offset + size:
            return start + offset - file_offset
    raise ValueError(hex(offset))


def occurrences(needle):
    cursor = 0
    while (offset := data.find(needle, cursor)) >= 0:
        yield rva(offset)
        cursor = offset + 1


fields = {}
for name in ('m_EconGloves', 'm_bNeedToReApplyGloves', 'm_flLastSpawnTimeIndex',
             'm_iHealth', 'm_iTeamNum', 'm_bInitialized', 'm_iEntityQuality'):
    observations = []
    for address in occurrences(name.encode() + b'\0'):
        for metadata in occurrences(struct.pack('<Q', base + address)):
            observations.append({'metadata_rva': hex(metadata),
                                 'field_offset': hex(struct.unpack_from('<I', data, raw(metadata) + 16)[0])})
    fields[name] = observations

sites = {'reapply_test': 0xC5BC87, 'embedded_item': 0xC5BD5A, 'reapply_clear': 0xC5BD39,
         'native_inventory_copy': 0xE4C12C, 'native_inventory_flag': 0xE4C138}
instructions = {}
sys.path.insert(0, str(ROOT / '.tools/python'))
try:
    import capstone
    decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    for name, address in sites.items():
        payload = data[raw(address):raw(address) + 32]
        instructions[name] = {'rva': hex(address), 'bytes20': payload[:20].hex(' '),
                              'instructions': [f'{instruction.address - base:#x}: {instruction.mnemonic} {instruction.op_str}'
                                               for instruction in decoder.disasm(payload, base + address)]}
except ImportError:
    for name, address in sites.items():
        instructions[name] = {'rva': hex(address), 'bytes20': data[raw(address):raw(address) + 20].hex(' ')}

vtable = 0x1C83850
locator = struct.unpack_from('<Q', data, raw(vtable - 8))[0] - base
type_rva = struct.unpack_from('<I', data, raw(locator) + 12)[0]
type_name = data[raw(type_rva) + 16:].split(b'\0', 1)[0].decode('ascii')
result = {'source': str(PATH), 'sha256': hashlib.sha256(data).hexdigest(),
          'authority': 'Local PE bytes/schema metadata and Capstone; not REA disassembly Evidence',
          'fields': fields, 'sites': instructions,
          'embedded_item_vtable': {'rva': hex(vtable), 'locator_rva': hex(locator), 'type_name': type_name},
          'runtime_validation': 'Not performed by this probe. Caller must hold the verified local update phase.'}
destination = ROOT / 'data/gloves-binding-evidence.json'
destination.write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
print(f'Wrote {destination.name}: {len(fields)} schema fields and {len(sites)} instruction sites.')
