"""Developer-only recipe builder that doubles every enemy in the maps and their event scripts.
Game-derived output stays in --temporary. Requires soulstruct 2.3.2 under --libraries.
Players use the launcher; Python and these libraries are not distributed.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
import math
import os
from pathlib import Path
import re
import sys

REPOSITORY = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--game', default=r'D:/Games/Steam/steamapps/common/DARK SOULS REMASTERED')
parser.add_argument('--libraries', default=r'D:/AI/Tools/Python/qs1-map')
parser.add_argument('--temporary', default=f'D:/AI/Temp/Q-Souls-1/twins-{REPOSITORY.name}')
args = parser.parse_args()
sys.path.insert(0, args.libraries)
sys.dont_write_bytecode = True
os.environ['PYTHONDONTWRITEBYTECODE'] = '1'
import soulstruct.logging_utils as _logging
_setup_log = _logging.setup
_logging.setup = lambda **kw: _setup_log(**(kw | {"log_path": Path(args.temporary) / "soulstruct-build.log"}))
import numpy as np
from soulstruct.base.maps.navmesh.nvm import NVM
from soulstruct.containers import Binder
from soulstruct.darksouls1r.maps import MSB
from soulstruct.darksouls1r.params import GameParamBND
from soulstruct.utilities.maths import Vector3
from AssetRecipes import Recipes, append_clone, next_instance_name, unpack
from EnemyTwinRules import RULES
from EventTwins import REGION_SHIFT, TWIN_SHIFT, Doubler, EventFile, Rules, is_flag

ENEMY_TEAMS = (0, 1)
# Gwyndolin, Seath's tail / vagrants (online only), Firelink's crow
ALSO_ENEMIES, NOT_ENEMIES = ('c5320', 'c5291'), ('c3490', 'c3491', 'c3510')
# Invisible owners of trap projectiles, and the bats and demon that only carry the player.
NOT_ENEMY_IDS = (1200090, 1500200, 1510100, 1500201)
MAPS = {'m10_02_00_00': 'firelink', 'm14_01_00_00': 'izalith'}  # already changed by the Cursed Arena
UNWALKABLE = 0b1000_1100_0001_1101  # disabled, obstacle, wall, degenerate, ladder, hole, inside wall
MIN_DISTANCE, FALLBACK_DISTANCE, LARGE = .9, .4, 2
# Copies the navigation mesh would put into the air or behind a wall: distance to the right, upwards and forwards.
OFFSETS = {
    **{e: (-10, 0, 0) for e in (*range(1200010, 1200018), *range(1320700, 1320708), *range(1322700, 1322712))},  # Hydras
    1210402: (15, 0, 0),  # Kalameet flying
    'm10_00_00_00 c1200_0002': (-1, 0, 0), 'm10_00_00_00 c1201_0013': (1, 0, 0), 1000090: (0, 0, .3),
    'm10_01_00_00 c2500_0000': (0, 0, -1), 'm10_01_00_00 c2500_0046': (-1, 0, 0), 1010350: (-1, 0, 0),
    1100300: (-.3, 0, 0), 'm11_00_00_00 c2840_0003': (0, 0, 1), 1300205: (0, 0, -1), 1300207: (-1, 0, 0), 1300355: (-1, 0, 0),
    1320203: (-1, 0, 0), 'm14_00_00_00 c3341_0004': (0, 0, -1), 'm14_01_00_00 c2240_0000': (-1, 0, 0),
    'm14_01_00_00 c3240_0008': (1, 0, 0), 1410302: (1, 0, 0), 1410722: (-1, 0, 0), 'm15_00_00_00 c2690_0003': (0, 0, -1),
    1600207: (-1, 0, 0), 1600208: (0, 0, -1), 1600251: (-1, 0, 0), 1600209: (0, 0, 1),
    1700350: (0, 0, -1), 1700351: (.5, 0, 0), 1700352: (-1, 0, 0),  # crystal butterflies
}
FLYING = {'c3230': 2, 'c3430': 2.8}  # radius of the Moonlight Butterfly and the Hellkite

hell = Recipes(args.game, REPOSITORY / 'assets/hell', args.temporary)
assets = Recipes(args.game, REPOSITORY / 'assets/twins', args.temporary)
npc_params = GameParamBND.from_path(assets.game / 'param/GameParam/GameParam.parambnd.dcx').get_param('NpcParam').rows


def twin_id(entity_id):
    return -1 if entity_id <= 0 else entity_id + (TWIN_SHIFT if entity_id > 9999 else 3000)


def is_enemy(character):
    row, model = npc_params.get(character.character_id), character.model.name
    return (row and row.TeamType in ENEMY_TEAMS or model in ALSO_ENEMIES) and model not in NOT_ENEMIES \
        and character.entity_id not in NOT_ENEMY_IDS


def radius(character):
    if character.model.name in FLYING:
        return FLYING[character.model.name]
    row = npc_params.get(character.character_id)
    return row.HitRadius if row else 0


class Ground:
    """Walkable surface of a map, from its navigation meshes."""

    def __init__(self, name, msb):
        binder = Binder.from_path(assets.game / f'map/{name}/{name}.nvmbnd.dcx')
        meshes = {Path(e.name).stem: e for e in binder.entries}
        triangles = [np.empty((0, 3, 3))]
        for part in msb.navmeshes:
            entry = meshes.get(f'{part.model.name}A{name[1:3]}')
            if entry is None:
                continue  # the arena, which has no enemies
            mesh = NVM.from_bytes(entry.data)
            assert abs(part.rotate.x) + abs(part.rotate.z) < .001
            turn = math.radians(part.rotate.y)
            points = np.asarray(mesh.vertices, dtype=float) @ np.array([[math.cos(turn), 0, -math.sin(turn)], [0, 1, 0],
                                                                       [math.sin(turn), 0, math.cos(turn)]])
            faces = [t.vertex_indices for t in mesh.triangles if not t.flags & UNWALKABLE]
            if faces:
                triangles.append((points + np.array(tuple(part.translate)))[np.array(faces)])
        self.triangles = np.concatenate(triangles)
        self.low, self.high = self.triangles.min(1), self.triangles.max(1)

    def height(self, point, reach):
        """Height of the surface nearest to a point, or None."""
        x, y, z = point
        near = ((self.low[:, 0] <= x) & (self.high[:, 0] >= x) & (self.low[:, 2] <= z) & (self.high[:, 2] >= z)
                & (self.low[:, 1] <= y + reach) & (self.high[:, 1] >= y - reach))
        a, b, c = (self.triangles[near][:, k] for k in range(3))
        area = (b[:, 0] - a[:, 0]) * (c[:, 2] - a[:, 2]) - (c[:, 0] - a[:, 0]) * (b[:, 2] - a[:, 2])
        with np.errstate(divide='ignore', invalid='ignore'):
            u = ((x - a[:, 0]) * (c[:, 2] - a[:, 2]) - (c[:, 0] - a[:, 0]) * (z - a[:, 2])) / area
            v = ((b[:, 0] - a[:, 0]) * (z - a[:, 2]) - (x - a[:, 0]) * (b[:, 2] - a[:, 2])) / area
        inside = (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6)
        heights = (a[:, 1] + u * (b[:, 1] - a[:, 1]) + v * (c[:, 1] - a[:, 1]))[inside]
        heights = heights[abs(heights - y) <= reach]
        return heights[abs(heights - y).argmin()] if len(heights) else None

    def beside(self, position, facing, distance, occupied):
        """A walkable position next to an enemy that is connected to it; None if there is none."""
        start = self.height(position, 1.5 if distance < LARGE else 40)  # bosses can start in the air
        if start is None:
            return None
        for scale, clearance in ((1, .7), (.7, .7), (1, 0), (.7, 0), (.45, 0)):
            for side in (90, -90, 135, -135, 180, 45, -45, 0):
                angle, height = math.radians(facing + side), start
                direction = np.array([math.sin(angle), 0, math.cos(angle)])
                steps = max(1, math.ceil(distance * scale / .4))
                for k in range(1, steps + 1):
                    point = np.array(position) + direction * distance * scale * k / steps
                    height = self.height((point[0], height, point[2]), .5)
                    if height is None:
                        break
                else:
                    point[1] = position[1] + height - start
                    if all(np.linalg.norm(point - other) >= clearance * distance * scale for other in occupied):
                        return point
        return None


def shifted(position, facing, offset):
    angle, (right, up, forward) = math.radians(facing), offset
    return np.array(position) + [right * math.cos(angle) + forward * math.sin(angle), up,
                                 forward * math.cos(angle) - right * math.sin(angle)]


def double_map(name, msb, movers):
    """Add the copies, what spawns them, and the places events move them to."""
    ground = Ground(name, msb)
    occupied = [np.array(tuple(c.translate)) for c in msb.characters]
    entity_ids = {e.entity_id for e in [*msb.get_parts(), *msb.get_regions(), *msb.get_events()] if getattr(e, 'entity_id', -1) > 0}

    def place(entry, size):
        position, facing = tuple(entry.translate), entry.rotate.y
        distance = max(MIN_DISTANCE, 2.1 * size)
        offset = OFFSETS.get(entry.entity_id) or OFFSETS.get(f'{name} {entry.name}')
        if offset:
            return shifted(position, facing, offset)
        point = ground.beside(position, facing, distance, occupied)
        if point is None:
            point = shifted(position, facing, (distance if size in FLYING.values() else FALLBACK_DISTANCE, 0, 0))
            print(f'{name} {entry.entity_id} {entry.name}: no walkable place {distance:.1f} m away')
        return point

    def own_id(entity_id):
        copy = twin_id(entity_id)
        assert copy not in entity_ids, copy
        entity_ids.update({copy} - {-1})
        return copy

    copies = {}
    sizes = {c.entity_id: radius(c) for c in msb.characters}
    for original in [c for c in msb.characters if is_enemy(c)]:
        point = place(original, radius(original))
        occupied.append(point)
        copies[original.name] = append_clone(msb.characters, original, name=next_instance_name(msb.get_parts(), original.model.name),
                                             entity_id=own_id(original.entity_id), translate=Vector3(point), talk_id=0)
    regions = {}

    def region_copy(region, size):
        if id(region) not in regions:
            regions[id(region)] = append_clone(msb.regions, region, name=f'{region.name} 2 {region.entity_id}',
                                               entity_id=own_id(region.entity_id), translate=Vector3(place(region, size)))
        return regions[id(region)]

    for spawner in list(msb.spawners):
        parts = [copies.get(p.name) if p else None for p in spawner.spawn_parts]
        size = max(radius(p) for p in parts if p)
        assert [bool(p) for p in parts] == [bool(p) for p in spawner.spawn_parts]
        append_clone(msb.spawners, spawner, name=spawner.name + ' 2', entity_id=own_id(spawner.entity_id), spawn_parts=parts,
                     spawn_regions=[region_copy(r, size) if r else None for r in spawner.spawn_regions])
    for region in list(msb.get_regions()):
        if region.entity_id in movers:
            region_copy(region, max(sizes.get(e, 0) for e in movers[region.entity_id]))
    return entity_ids


def used_flags():
    """Event flags of other scripts, parameters and this mod: never private to a copy."""
    flags = set()
    paths = [*assets.game.glob('script/talk/*.talkesdbnd.dcx'), *assets.game.glob('script/*.luabnd.dcx'),
             assets.game / 'param/GameParam/GameParam.parambnd.dcx']
    blobs = [e.data for p in paths for e in Binder.from_path(p).entries]
    for path in assets.game.glob('event/*.emevd.dcx'):
        blobs.append(unpack(path.read_bytes()))
    for blob in blobs:
        for kind in ('<i4', '<f4', '<f8'):
            for start in range(int(kind[2])):
                values = np.frombuffer(blob, kind, (len(blob) - start) // int(kind[2]), start)
                with np.errstate(invalid='ignore'):
                    flags.update(int(v) for v in values[(values >= 11000000) & (values < 11900000)])
    for folder in ('launcher', 'runtime'):
        for path in (REPOSITORY / folder).glob('*.*'):
            if path.suffix in ('.cs', '.ps1', '.h', '.c', '.cpp'):
                flags.update(int(v) for v in re.findall(r'\b11\d{6}\b', path.read_text('utf-8', 'replace')) if is_flag(int(v)))
    return flags


def map_source(name):
    path = f'map/MapStudio/{name}.msb'
    source = assets.source(path)
    if name in MAPS:
        source['data'] = hell.build(MAPS[name] + '-map')
    return source


def build(name, reserved):
    maps = sorted(p.stem for p in assets.game.glob(f'map/MapStudio/{name[:-1]}?.msb'))
    sources = {m: map_source(m) for m in maps}
    msbs = {m: MSB.from_bytes(s['data']) for m, s in sources.items()}
    twins = {c.entity_id: twin_id(c.entity_id) for m in msbs.values() for c in m.characters if c.entity_id > 0 and is_enemy(c)}
    twins |= {s.entity_id: twin_id(s.entity_id) for m in msbs.values() for s in m.spawners if s.entity_id > 0}
    events = assets.source(f'event/{name}.emevd.dcx', inflate=True)
    if name in MAPS:
        events['data'] = hell.build(MAPS[name] + '-event')
    doubler = Doubler(EventFile(events['data']), twins, RULES.get(name[:6], Rules()), reserved)
    doubler.run()
    for map_name, msb in msbs.items():
        entity_ids = double_map(map_name, msb, doubler.regions)
        missing = [e for e in doubler.regions if e in entity_ids and e + REGION_SHIFT not in entity_ids]
        assert not missing, missing
        data = bytes(msb)
        assert len(MSB.from_bytes(data).characters) == len(msb.characters)
        assets.recipe(map_name + '.msb', [sources[map_name]], data)
    assets.recipe(name + '.emevd', [events], doubler.file.write(), 0)


def main():
    reserved = used_flags()
    print(len(reserved), 'event flags are in use')
    names = sorted(p.name.split('.')[0] for p in assets.game.glob('event/m1?_0?_00_00.emevd.dcx'))
    with ProcessPoolExecutor(8) as pool:
        list(pool.map(build, names, [reserved] * len(names)))


if __name__ == '__main__':
    main()
