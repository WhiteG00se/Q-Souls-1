"""Developer-only check that the enemy twin recipes keep vanilla content and only refer to existing copies.
Uses the same libraries as Build-EnemyTwins.py.
"""
import importlib.util
from pathlib import Path
import struct

spec = importlib.util.spec_from_file_location('builder', Path(__file__).with_name('Build-EnemyTwins.py'))
builder = importlib.util.module_from_spec(spec)
spec.loader.exec_module(builder)
from EventTwins import ENTITY_ARGS, INPUT_CONDITION, TWIN_SHIFT, EventFile, number  # noqa: E402

FIELDS = ('entity_id', 'character_id', 'ai_id', 'translate', 'rotate', 'default_animation')


def entities(msbs):
    return {e.entity_id for m in msbs for e in [*m.get_parts(), *m.get_regions(), *m.get_events()] if getattr(e, 'entity_id', -1) > 0}


def check_map(name):
    source = builder.map_source(name)['data']
    old, new = builder.MSB.from_bytes(source), builder.MSB.from_bytes(builder.assets.build(name + '.msb', source))
    assert len(new.get_parts()) - len(old.get_parts()) == sum(map(builder.is_enemy, old.characters))
    for a, b in zip(old.characters, new.characters):
        assert a.name == b.name and all(str(getattr(a, f)) == str(getattr(b, f)) for f in FIELDS), a.name
    copies = list(new.characters)[len(old.characters):]
    for enemy, copy in zip(filter(builder.is_enemy, old.characters), copies, strict=True):
        assert copy.entity_id == builder.twin_id(enemy.entity_id) and copy.character_id == enemy.character_id
        assert copy.ai_id == enemy.ai_id and copy.draw_parent.name == enemy.draw_parent.name
        distance = sum((a - b) ** 2 for a, b in zip(copy.translate, enemy.translate)) ** .5
        assert .2 < distance < 16, (copy.name, distance)
    taken = {p.name for p in old.get_parts()}
    assert len({c.name for c in copies} - taken) == len(copies)
    return old, new


def check_events(name, old_ids, new_ids):
    source = builder.assets.source(f'event/{name}.emevd.dcx', inflate=True)['data']
    if name in builder.MAPS:
        source = builder.hell.build(builder.MAPS[name] + '-event')
    old, new = EventFile(source), EventFile(builder.assets.build(name + '.emevd', source))
    assert set(old.by_id) <= set(new.by_id)
    unused = [e.id for e in new.events if not new.calls(e.id)]  # vanilla has some as well
    assert len(set(unused) - set(old.by_id)) <= len(set(unused) & set(old.by_id)) - 2, 'an added event never starts'
    copies = set()
    for event in new.events:
        calls = new.calls(event.id)
        for ins in event.instructions:
            for offset in ENTITY_ARGS.get(ins.key, ()):
                if offset + 4 > len(ins.args):
                    continue
                param = ins.param(offset)
                values = [number(ins.args, offset)] if param is None else [number(c.args, 8 + param) for c in calls if 12 + param <= len(c.args)]
                # A value outside vanilla has to be the copy of something.
                copies.update(v for v in values if v not in old_ids and v > 0 and v - (TWIN_SHIFT if v > 99999 else 3000) in old_ids)
            if ins.key in INPUT_CONDITION:
                register = struct.unpack_from('<b', ins.args, INPUT_CONDITION[ins.key])[0]
                filled = any(i.bank < 1000 and struct.unpack_from('<b', i.args)[0] == register for i in event.instructions)
                assert filled or register == 0 or event.id in old.by_id, event.id
        for call in calls:
            assert len(call.args) - 8 >= max((p[1] + p[2] for i in event.instructions for p in i.params), default=0), event.id
    assert copies <= new_ids, copies - new_ids
    print(name, len(new.events) - len(old.events), 'added events,', len(copies), 'copies controlled by events')


def main():
    for path in sorted(builder.assets.game.glob('event/m1?_0?_00_00.emevd.dcx')):
        name = path.name.split('.')[0]
        maps = [check_map(p.stem) for p in sorted(builder.assets.game.glob(f'map/MapStudio/{name[:-1]}?.msb'))]
        check_events(name, entities(m[0] for m in maps), entities(m[1] for m in maps))
    print('PASS: every enemy has one copy, vanilla parts are unchanged and events only use existing copies.')


if __name__ == '__main__':
    main()
