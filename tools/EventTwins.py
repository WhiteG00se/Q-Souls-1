"""Developer-only event script transformation for enemy twins (see Build-EnemyTwins.py).

Two strategies keep the scripts correct when every enemy exists twice:
- Cloned events: per-enemy behaviour (ambushes, tail cuts, phases) runs once per copy,
  with separate event IDs and separate private flags.
- Merged events: progression (victory, doors, cutscenes) runs once and treats both copies as
  one enemy: actions reach both, "dead" needs both, "attacked" or "nearby" needs either.
"""
import struct

RUN_EVENT = (2000, 0)
BOSS_BAR = (2003, 11)
IF_CONDITION = (0, 0)
RESTART_ON_REST = 1
# Byte offsets of entity arguments that can name an enemy.
ENTITY_ARGS = {
    (3, 2): [4], (3, 3): [4, 8], (3, 5): [8], (4, 0): [4], (4, 1): [4, 8], (4, 2): [4], (4, 4): [4, 8], (4, 5): [4],
    (4, 6): [4], (4, 7): [4], (4, 8): [4], (4, 9): [4],
    (2003, 1): [0], (2003, 3): [0], (2003, 5): [0, 4], (2003, 11): [4], (2003, 18): [0], (2003, 25): [4], (2003, 46): [0], (2003, 49): [0],
    (2004, 3): [0, 8], (2004, 14): [0, 4], (2004, 33): [0, 4], (2004, 40): [0, 8], (2004, 41): [0, 8],
    (2004, 42): [0, 8, 16], (2005, 11): [4], (2009, 4): [0], (2010, 2): [0],
    **{(2004, i): [0] for i in (1, 2, 4, 5, 6, 7, 8, 9, 10, 12, 13, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28,
                               29, 30, 31, 32, 34, 35, 36, 37, 39, 43, 44, 45, 48)},
}
WAITING_ANIMATIONS = {(2003, 1), (2003, 18), (2003, 46)}
SKIPS = {(1000, 1), (1000, 3), (1000, 5), (1000, 7), (1003, 1), (1003, 3), (1003, 5), (1003, 7), (1005, 1)}
FLAG_WRITES = {(2000, 1): [4], (2003, 2): [0], (2003, 8): [0], (2003, 17): [0, 4], (2003, 22): [0, 4], (2003, 31): [0], (2003, 32): [0],
               (2003, 25): [12, 16], (2004, 32): [12, 16]}
EVENT_CONTROLS = {(2000, 1): 4, (2003, 8): 0}  # offsets of the event ID (slot in the other argument)
MOVES = {(2004, 3), (2004, 40), (2004, 41), (2004, 42)}  # destination type at 4 (1 = region), destination at 8
REGION_SHIFT = TWIN_SHIFT = 6000  # vanilla maps leave these entity IDs free
INPUT_CONDITION = {(0, 0): 2, (1000, 0): 1, (1000, 1): 2, (1000, 2): 2, (1000, 7): 2, (1000, 8): 2}
FLAG_RANGES = {(3, 1): 4, (3, 10): 4, (1003, 3): 4, (1003, 4): 4, (2003, 17): 0, (2003, 22): 0, (2004, 32): 12}


def number(data, offset):
    return struct.unpack_from('<i', data, offset)[0]


class Instruction:
    def __init__(self, bank, index, args, layer=-1, params=(), origin=None):
        self.bank, self.index, self.args, self.layer = bank, index, bytearray(args), layer
        self.params = [tuple(p) for p in params]  # (target offset, event argument offset, length, unknown)
        self.origin = origin

    @property
    def key(self):
        return self.bank, self.index

    def copy(self):
        return Instruction(self.bank, self.index, self.args, self.layer, self.params)

    def put(self, offset, value):
        struct.pack_into('<i', self.args, offset, value)

    def param(self, offset):
        return next((p[1] for p in self.params if p[0] == offset), None)


SKIP_NOTHING = Instruction(1000, 3, bytes(4))


class Event:
    def __init__(self, event_id, rest, instructions):
        self.id, self.rest, self.instructions, self.changed = event_id, rest, instructions, False


class EventFile:
    def __init__(self, data):
        self.data = data
        self.header = list(struct.unpack_from('<21i', data))
        self.tables = events, event_at, _, ins_at, _, _, layers, _, params, param_at, files, _, _, args_at, _, _ = self.header[4:20]
        assert layers == files == 0 and args_at == ins_at + 24 * self.tables[2]
        self.events = []
        for k in range(events):
            event_id, count, first, param_count, first_param, rest, zero = struct.unpack_from('<7i', data, event_at + 28 * k)
            assert zero == 0
            instructions = []
            for j in range(count):
                position = ins_at + first + 24 * j
                bank, index, size, at, layer, zero = struct.unpack_from('<6i', data, position)
                assert zero == 0
                instructions.append(Instruction(bank, index, data[args_at + at:args_at + at + size] if size else b'', layer,
                                                origin=data[position:position + 24]))
            for j in range(param_count):
                line, *param = struct.unpack_from('<5i', data, param_at + first_param + 20 * j)
                instructions[line].params.append(tuple(param))
            self.events.append(Event(event_id, rest, instructions))
        self.by_id = {e.id: e for e in self.events}
        assert len(self.by_id) == len(self.events)

    def calls(self, event_id):
        return [i for e in self.events for i in e.instructions if i.key == RUN_EVENT and number(i.args, 4) == event_id]

    def write(self):
        """Append changed code behind the original tables, so unchanged game data stays in place."""
        events, event_at, count, ins_at, _, _, _, _, params, param_at, _, _, args_size, args_at, strings_size, strings_at = self.tables
        code = bytearray(self.data[ins_at:ins_at + 24 * count])
        args = bytearray(self.data[args_at:args_at + args_size])
        replacements = bytearray(self.data[param_at:param_at + 20 * params])
        table = bytearray()
        pool = {}
        for k, event in enumerate(self.events):
            if not event.changed:
                table += self.data[event_at + 28 * k:event_at + 28 * (k + 1)]
                continue
            first, first_param = len(code), len(replacements)
            for line, ins in enumerate(event.instructions):
                if ins.origin and ins.args == self._original_args(ins):
                    code += ins.origin
                else:
                    key = bytes(ins.args)
                    if key and key not in pool:
                        args += bytes(-len(args) % 4)
                        pool[key] = len(args)
                        args += key
                    code += struct.pack('<6i', ins.bank, ins.index, len(key), pool.get(key, 0), ins.layer, 0)
                for param in ins.params:
                    replacements += struct.pack('<5i', line, *param)
            total = (len(replacements) - first_param) // 20
            table += struct.pack('<7i', event.id, len(event.instructions), first, total, first_param if total else 0, event.rest, 0)
        args += bytes(-len(args) % 16)
        header = self.header[:]
        ins_at = event_at + len(table)
        args_at = ins_at + len(code)
        param_at = args_at + len(args)
        end = param_at + len(replacements)
        header[4:20] = [len(self.events), event_at, len(code) // 24, ins_at, 0, args_at, 0, args_at,
                        len(replacements) // 20, param_at, 0, end, len(args), args_at, strings_size, end]
        output = struct.pack('<21i', *header) + table + code + args + replacements + self.data[strings_at:strings_at + strings_size]
        assert header[3] in (0, len(self.data))
        return output if not header[3] else output[:12] + struct.pack('<i', len(output)) + output[16:]

    def _original_args(self, ins):
        size, at = struct.unpack_from('<2i', ins.origin, 8)
        base = self.tables[13]
        return self.data[base + at:base + at + size] if size else b''


def flag_ranges(ins):
    """Literal event flags an instruction touches, as (first, last, offset)."""
    if ins.key == RUN_EVENT:
        offsets = range(8, len(ins.args) - 3, 4)
    elif ins.key in FLAG_RANGES:
        offset = FLAG_RANGES[ins.key]
        first, last = number(ins.args, offset), number(ins.args, offset + 4)
        return [(first, last, offset)] if is_flag(first) and is_flag(last) else []
    else:
        offsets = range(0, len(ins.args) - 3, 4)
    return [(v, v, o) for o in offsets for v in [number(ins.args, o)] if is_flag(v)]


def is_flag(value):
    return 11000000 <= value < 11900000


def insert(instructions, position, new):
    """Insert code; skips across the position keep their target, skips to it reach the new code."""
    for line, ins in enumerate(instructions[:position]):
        if ins.key in SKIPS and line + 1 + ins.args[0] > position:
            ins = instructions[line] = ins.copy()
            ins.args[0] += len(new)
    instructions[position:position] = new


class Rules:
    """Per-map decisions the automatic classification cannot make."""

    def __init__(self, clone=(), merge=(), either=(), keep=(), shared=(), one_bar=(), edits=None, added=()):
        self.clone = set(clone)  # one instance per copy, although the event touches shared state
        self.merge = set(merge)  # one instance for both copies, although it could be cloned
        self.either = set(either)  # merged, and one copy meeting any condition is enough
        self.keep = set(keep)  # unchanged: concerns the original only
        self.shared = set(shared)  # flags written by cloned events that both copies share
        self.one_bar = set(one_bar)  # only the original gets a boss health bar
        self.edits = edits or {}  # event -> function(doubler, instructions, is_clone) changing the finished code
        self.added = added  # functions(doubler) returning the code of one additional event


class Doubler:
    def __init__(self, file, twins, rules, reserved):
        self.file, self.twins, self.rules = file, twins, rules
        self.reserved = set(reserved)  # flags used outside this file
        self.regions = {}  # destinations of moved enemies -> those enemies; their copies have their own destinations
        self.hits, self.targets = {}, {}
        for event in file.events:
            calls = file.calls(event.id)
            for line, ins in enumerate(event.instructions):
                offsets = [o for o in self.entity_args(ins) if any(v in twins for v in self.values(ins, o, calls))]
                if offsets and ins.bank >= 2000 and ENTITY_ARGS[ins.key][0] not in offsets:
                    self.targets.setdefault(event.id, {})[line] = offsets  # an enemy is only the target of the action
                    continue
                if offsets and ins.key in MOVES and ins.args[4] == 1:
                    offsets.append(8)
                    movers = [v for v in self.values(ins, offsets[0], calls) if v in twins]
                    for region in self.values(ins, 8, calls):
                        self.regions.setdefault(region, set()).update(movers)
                if offsets:
                    self.hits.setdefault(event.id, {})[line] = offsets
        for event_id in rules.clone:
            self.hits.setdefault(event_id, {})
        self.cloned = set()
        for event_id, lines in self.hits.items():
            instructions = file.by_id[event_id].instructions
            if event_id in (0, 50) or event_id in rules.merge | rules.either | rules.keep:
                continue
            # Event flags below x5000 are saved, e.g. for enemies that stay dead: that needs both copies dead.
            temporary = event_id % 10000 >= 5000
            independent = not any(i.bank >= 2000 and n not in lines for n, i in enumerate(instructions))
            if event_id in rules.clone or temporary and independent:
                self.cloned.add(event_id)
        self.spans = self.allocate()
        self.extended = {}  # merged event -> {argument offset of an enemy: offset of the added argument for its copy}
        for event_id, lines in self.hits.items():
            if event_id in self.cloned or event_id in rules.keep:
                continue
            width = max([len(c.args) - 8 for c in file.calls(event_id)], default=0) + 3 & ~3
            self.extended[event_id] = {source: width + 4 * k for k, source in enumerate(self.sources(event_id))}

    @staticmethod
    def values(ins, offset, calls):
        param = ins.param(offset)
        if param is None:
            return [number(ins.args, offset)]
        return [number(c.args, 8 + param) for c in calls if 12 + param <= len(c.args)]

    @staticmethod
    def entity_args(ins):
        return [o for o in ENTITY_ARGS.get(ins.key, ()) if o + 4 <= len(ins.args)]

    def sources(self, event_id):
        """Offsets of the event arguments that name an enemy or its destination."""
        instructions = self.file.by_id[event_id].instructions
        return sorted({instructions[n].param(o) for n, offsets in self.hits[event_id].items() for o in offsets} - {None})

    def slots(self, event_id):
        return max([number(c.args, 0) for c in self.file.calls(event_id)], default=0) + 1

    def allocate(self):
        """Give every cloned event and its private flags unused numbers with the same persistence."""
        needed = [(e, e + self.slots(e) - 1) for e in self.cloned]
        self.used = used = set(self.reserved)
        for event in self.file.events:
            used.update(range(event.id, event.id + self.slots(event.id)))
            calls = self.file.calls(event.id)
            for ins in event.instructions:
                for first, last, _ in flag_ranges(ins):
                    used.update(range(first, last + 1))
                if event.id in self.cloned and ins.key in FLAG_WRITES:
                    offsets = FLAG_WRITES[ins.key]
                    needed += zip(*(self.values(ins, o, calls) for o in (offsets[0], offsets[-1])))
        needed = [(a, b) for a, b in needed if is_flag(a) and a not in self.rules.shared]
        merged = []
        for first, last in sorted(needed):
            if merged and first <= merged[-1][1]:
                merged[-1][1] = max(merged[-1][1], last)
            else:
                merged.append([first, last])
        spans = []
        for first, last in merged:
            spans.append((first, last, self.unused(first // 1000 * 1000, last - first + 1) - first))
        return spans

    def unused(self, thousand, size=1):
        start = next(s for s in range(thousand + 1000 - size, thousand, -1) if self.used.isdisjoint(range(s, s + size)))
        self.used.update(range(start, start + size))
        return start

    def flag(self, value):
        return next((value + shift for first, last, shift in self.spans if first <= value <= last), value)

    def twin(self, value):
        return self.twins.get(value, value + REGION_SHIFT if value in self.regions else value)

    def run(self):
        events = []
        for event in list(self.file.events):
            events.append((event, self.merge(event)))
            if event.id in self.cloned:
                offsets = self.targets.get(event.id, {}) | self.hits[event.id]
                clone = [self.clone(i, offsets.get(n, ())) for n, i in enumerate(event.instructions)]
                if event.id in self.rules.one_bar:
                    clone = [SKIP_NOTHING.copy() if i.key == BOSS_BAR else i for i in clone]
                events.append((Event(self.flag(event.id), event.rest, []), clone))
        for event_id, edit in self.rules.edits.items():
            for k, (event, instructions) in enumerate(events):
                if event.id in (event_id, self.flag(event_id)):
                    instructions = list(event.instructions) if instructions is None else instructions
                    edit(self, instructions, event.id != event_id)
                    events[k] = event, instructions
        constructor = next(k for k, (e, _) in enumerate(events) if e.id == 0)
        for code in self.rules.added:
            event_id = self.unused(max(self.file.by_id) // 10000 * 10000 + 5000)
            events.append((Event(event_id, RESTART_ON_REST, []), code(self)))
            event, start = events[constructor]
            start = list(event.instructions) if start is None else start
            events[constructor] = event, [*start, Instruction(*RUN_EVENT, struct.pack('<3i', 0, event_id, 0))]
        added = [e for e, _ in events if e.id not in self.file.by_id]
        for event, instructions in events:
            if instructions is not None:
                event.instructions, event.changed = instructions, True
                assert max((i.args[0] for i in instructions if i.key in SKIPS), default=0) < 256
        self.file.events += added
        self.file.by_id.update({e.id: e for e in added})

    def clone(self, ins, offsets=()):
        """The same instruction for the other copy, within a cloned event or a call to one."""
        copy = ins.copy()
        for first, last, offset in flag_ranges(ins):
            copy.put(offset, self.flag(first))
            if last != first:
                copy.put(offset + 4, self.flag(last))
        if ins.key == RUN_EVENT:
            copy.put(4, self.flag(number(ins.args, 4)))
            for source in self.sources(number(ins.args, 4)):
                copy.put(8 + source, self.twin(number(ins.args, 8 + source)))
        for offset in offsets:
            if ins.param(offset) is None:
                copy.put(offset, self.twin(number(ins.args, offset)))
        if ins.key == BOSS_BAR and copy.param(8) is None:
            copy.args[8] ^= 1
        return copy

    def merge(self, event):
        """The original event, extended to both copies unless it is cloned; None if unchanged."""
        merged = event.id not in self.cloned and event.id not in self.rules.keep
        lines = self.hits.get(event.id, {}) if merged else {}
        params = self.extended.get(event.id, {})
        temporary = self.unused_conditions(event)
        groups = []
        for line, ins in enumerate(event.instructions):
            if ins.key == RUN_EVENT:
                groups.append(self.call(ins, event))
            elif line in lines:
                copy = ins.copy()
                for offset in lines[line]:
                    source = ins.param(offset)
                    if source is None:
                        copy.put(offset, self.twin(number(ins.args, offset)))
                    else:
                        copy.params = [(t, params[s] if t == offset else s, n, z) for t, s, n, z in copy.params]
                one_bar = ins.key == BOSS_BAR and event.id in self.rules.one_bar
                groups.append([ins] if one_bar else self.pair(ins, copy, temporary, event.id in self.rules.either))
            elif merged and (ins.key in EVENT_CONTROLS or ins.key in {(2003, 2), (2003, 22)}):
                groups.append([ins, *self.controls(ins)])
            else:
                groups.append([ins])
        if all(len(g) == 1 and g[0] is i for g, i in zip(groups, event.instructions)):
            return None
        starts = [0]
        for group in groups:
            starts.append(starts[-1] + len(group))
        for line, ins in enumerate(event.instructions):
            if ins.key in SKIPS:
                assert len(groups[line]) == 1 and ins.param(0) is None
                target = line + 1 + ins.args[0]
                past_end = max(0, target - len(groups))  # vanilla quirk: some skips leave the event
                count = starts[min(target, len(groups))] + past_end - starts[line + 1]
                if count != ins.args[0]:
                    assert count < 256
                    groups[line] = [ins.copy()]
                    groups[line][0].args[0] = count
        return [i for g in groups for i in g]

    def call(self, ins, event):
        target = number(ins.args, 4)
        if target in self.cloned:
            assert not ins.params
            if event.id in self.cloned:
                return [ins]  # the clone starts its own
            copy = self.clone(ins)
            return [ins, copy]
        params = self.extended.get(target)
        if not params:
            return [ins]
        assert event.id not in self.cloned and not ins.params, event.id
        copy = ins.copy()
        for source, added in params.items():
            copy.args += bytes(8 + added - len(copy.args))
            copy.args += struct.pack('<i', self.twin(number(ins.args, 8 + source)))
        return [copy]

    def controls(self, ins):
        """Repeat resets of cloned events and of their private flags."""
        copies = []
        if ins.key in EVENT_CONTROLS:
            offset = EVENT_CONTROLS[ins.key]
            if number(ins.args, offset) in self.cloned:
                copies.append(ins.copy())
                copies[0].put(offset, self.flag(number(ins.args, offset)))
        else:
            first = number(ins.args, 0)
            last = number(ins.args, 4) if ins.key == (2003, 22) else first
            for a, b, shift in self.spans:
                a, b = max(a, first), min(b, last)
                if a <= b and not (ins.key == (2003, 2) and a in self.cloned):
                    copies.append(ins.copy())
                    copies[-1].put(0, a + shift)
                    if ins.key == (2003, 22):
                        copies[-1].put(4, b + shift)
        return copies

    @staticmethod
    def unused_conditions(event):
        used = set()
        for ins in event.instructions:
            offset = INPUT_CONDITION.get(ins.key)
            if offset is not None:
                used.add(struct.unpack_from('<b', ins.args, offset)[0])
            if ins.bank < 1000:
                used.add(struct.unpack_from('<b', ins.args, 0)[0])
        # The game keeps past results for +-1..7 only; higher registers would alias them.
        keeps_results = any(i.key in {(1000, 7), (1000, 8)} for i in event.instructions)
        limit = 8 if keeps_results else 32
        return {sign: [n * sign for n in range(1, limit) if n * sign not in used] for sign in (1, -1)}

    def pair(self, ins, copy, temporary, either):
        if ins.bank >= 1000:
            return self.pair_action(ins, copy)
        both = needs_both(ins) and not either
        register = struct.unpack_from('<b', ins.args, 0)[0]
        if register == 0 and both or register > 0 and both or register < 0 and not both:
            return [ins, copy]
        spare = temporary[1 if both else -1].pop(0)
        first, second = ins.copy(), copy
        for part in (first, second):
            struct.pack_into('<b', part.args, 0, spare)
        return [first, second, Instruction(*IF_CONDITION, struct.pack('<bBbx', register, 1, spare))]

    @staticmethod
    def pair_action(ins, copy):
        if ins.key == BOSS_BAR:
            if not ins.args[0]:
                return [ins]  # hiding clears both bars
            copy.args[8] ^= 1
            return [ins, copy]
        if ins.key in MOVES and ins.args[4] == 0:
            return [ins]  # an enemy placed on an object: its copy already stands next to it
        if ins.key in WAITING_ANIMATIONS:
            assert copy.param(9) is None
            if copy.args[9]:
                copy.args[9] = 0
                return [copy, ins]
        return [ins, copy]


def needs_both(ins):
    """Whether a condition about "the enemy" holds only once it holds for both copies."""
    a = ins.args
    if ins.key == (4, 0):
        return a[8] == 1  # dead
    if ins.key == (4, 2):
        return a[8] in (0, 3, 5)  # HP at or below a threshold: the healthier copy counts
    if ins.key in {(3, 2), (3, 3)}:
        return a[1] == 0  # everyone outside
    if ins.key in {(4, 1), (4, 9), (3, 5), (4, 6)}:
        return False
    state = {(4, 4): 12, (4, 5): 12, (4, 7): 8, (4, 8): 12}[ins.key]
    return a[state] == (1 if ins.key == (4, 7) else 0)
