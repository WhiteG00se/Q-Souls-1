"""Developer-only helpers that describe generated assets as copies from the installed game plus mod-authored changes."""
import base64
import hashlib
from pathlib import Path
import re
import xml.etree.ElementTree as ET
import zlib


def unpack(b):
    return zlib.decompress(b[76:]) if b[:4] == b'DCX\0' else b


def rebuild(root, sources):
    result = bytearray()
    for e in root:
        if e.tag == 'copy':
            b = sources[int(e.attrib['source'])]; off = int(e.attrib['offset'])
            result.extend(b[off:off + int(e.attrib['length'])])
        elif e.tag == 'bytes':
            result.extend(base64.b64decode(e.text))
    return bytes(result)


class Recipes:
    def __init__(self, game, recipes, temporary):
        self.game, self.recipes, self.temporary = (Path(p).resolve() for p in (game, recipes, temporary))
        for output in (self.temporary, self.recipes):
            if output == self.game or self.game in output.parents:
                raise ValueError('Generated files must stay outside the game directory.')
            output.mkdir(parents=True, exist_ok=True)

    def source(self, path, offset=0, length=0, inflate=False):
        raw = (self.game / path).read_bytes()
        data = raw[offset:offset + length] if length else raw
        if inflate:
            data = unpack(data)
        return dict(path=path, offset=offset, length=length, inflate=inflate, data=data)

    def recipe(self, name, sources, data, compression=-1):
        """Only copy references into installed assets plus mod-authored changes.
        Never store compressed game files or complete extracted assets in Git.
        """
        root = ET.Element('hell', version='1', size=str(len(data)), sha256=hashlib.sha256(data).hexdigest(), compression=str(compression))
        for item in sources:
            ET.SubElement(root, 'source', path=item['path'], offset=str(item['offset']), length=str(item['length']),
                          inflate=str(item['inflate']).lower(), sha256=hashlib.sha256(item['data']).hexdigest())
        # Index overlapping 16-byte runs. Limit duplicate candidates to bound work on padding.
        index = {}
        for si, item in enumerate(sources):
            b = item['data']
            for p in range(0, len(b) - 15, 16 if len(b) > 1024 * 1024 else 1):
                key = b[p:p + 16]
                candidates = index.setdefault(key, [])
                if len(candidates) < 4:
                    candidates.append((si, p))
        position, pending = 0, bytearray()
        def flush():
            if pending:
                ET.SubElement(root, 'bytes').text = base64.b64encode(pending).decode('ascii')
                pending.clear()
        while position < len(data):
            best = (0, 0, 0)
            for si, start in index.get(data[position:position + 16], []):
                b = sources[si]['data']
                limit = min(len(b) - start, len(data) - position)
                n = 16
                while n + 64 <= limit and b[start + n:start + n + 64] == data[position + n:position + n + 64]:
                    n += 64
                while n < limit and b[start + n] == data[position + n]:
                    n += 1
                if n > best[0]:
                    best = (n, si, start)
            if best[0] >= 16:
                flush()
                n, si, start = best
                ET.SubElement(root, 'copy', source=str(si), offset=str(start), length=str(n))
                position += n
            else:
                pending.append(data[position]); position += 1
        flush()
        ET.indent(root)
        ET.ElementTree(root).write(self.recipes / (name + '.xml'), encoding='utf-8', xml_declaration=True)
        (self.temporary / (name + '.generated')).write_bytes(data)
        # Independent reconstruction catches builder indexing errors.
        assert rebuild(root, [item['data'] for item in sources]) == data
        print(name, len(data), 'bytes;', (self.recipes / (name + '.xml')).stat().st_size, 'recipe bytes')

    def build(self, name, generated=None):
        """The asset an existing recipe describes; generated replaces its only source, for assets that change twice."""
        root = ET.parse(self.recipes / (name + '.xml')).getroot()
        sources = [generated] if generated else [self.source(e.attrib['path'], int(e.attrib['offset']), int(e.attrib['length']), e.attrib['inflate'] == 'true')['data']
                   for e in root.iter('source')]
        data = rebuild(root, sources)
        assert hashlib.sha256(data).hexdigest() == root.attrib['sha256']
        return data


def next_instance_name(seq, model):
    # Stay within the native sequence instead of introducing a sparse instance ID.
    ids = [int(e.name[-4:]) for e in seq if re.fullmatch(model + r'_\d{4}', e.name)]
    return f'{model}_{max(ids, default=-1) + 1:04d}'


def append_clone(seq, original, **values):
    entry = original.copy()
    for key, value in values.items():
        setattr(entry, key, value)
    assert entry.name not in [e.name for e in seq]
    if getattr(entry, 'entity_id', -1) > 0:
        assert entry.entity_id not in [getattr(e, 'entity_id', -1) for e in seq]
    seq.append(entry)
    return entry
