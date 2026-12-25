"""Developer-only per-map decisions for Build-EnemyTwins.py. Everything else follows the defaults in EventTwins.py."""
import struct

from EventTwins import BOSS_BAR, IF_CONDITION, Instruction, Rules, insert

ALL, ANY = 7, -7  # condition registers the edited events leave unused
AT_MOST, ABOVE = 5, 2


def if_flag(register, flag, on):
    return Instruction(3, 0, struct.pack('<bBxxi', register, on, flag))


def if_health(register, entity, comparison):
    return Instruction(4, 2, struct.pack('<bxxxiif', register, entity, comparison, 0))


def if_dead(register, entity, dead=True):
    return Instruction(4, 0, struct.pack('<bxxxiBxxx', register, entity, dead))


def wait_for(register):
    return Instruction(*IF_CONDITION, struct.pack('<bBbx', 0, 1, register))


def skip_if(count, register):
    return Instruction(1000, 1, struct.pack('<BBbx', count, 1, register))


def boss_bar(entity, slot, name):
    return Instruction(*BOSS_BAR, struct.pack('<Bxxxihh', 1, entity, slot, name))


def kill(entity, award_souls):
    return Instruction(2004, 4, struct.pack('<iBxxx', entity, award_souls))


def bar_takeover(entity, slot, name, defeated, arrival=None):
    """Four bosses share two health bars: a copy gets the bar of its original once that is dead."""
    def code(doubler):
        copy = doubler.twin(entity)
        arrived = [if_flag(ALL, doubler.flag(arrival), True)] if arrival else []
        return [if_flag(ALL, defeated, False), if_health(ALL, entity, AT_MOST), if_health(ALL, copy, ABOVE), *arrived,
                wait_for(ALL), boss_bar(copy, slot, name)]
    return code


def hydra_heads(copy):
    """Losing all heads kills that Hydra. Event 11200801 only covers both Hydras losing theirs."""
    def code(doubler):
        body, *heads = [doubler.twin(e) if copy else e for e in range(1200010, 1200018)]
        return [if_flag(ALL, 11200801, False), *(if_dead(ALL, head) for head in heads), wait_for(ALL), kill(body, True)]
    return code


def four_kings(copy):
    """Kings stop spawning once the health they share is used up."""
    def code(doubler):
        spawner, pool, *kings = [doubler.twin(e) if copy else e for e in (1603000, *range(1600800, 1600805))]
        return [if_flag(ALL, 13, False), if_flag(ALL, 11605392, True), if_health(ALL, pool, AT_MOST), wait_for(ALL),
                Instruction(2003, 3, struct.pack('<iBxxx', spawner, 0)), *(kill(king, False) for king in kings)]
    return code


def priscilla_vanishes(doubler, instructions, is_clone):
    """Hiding a health bar hides both, so bring back the one of a Priscilla who is still visible."""
    line = next(n for n, i in enumerate(instructions) if i.key == BOSS_BAR)
    other = 1100160 if is_clone else doubler.twin(1100160)
    invisible = 11105381 if is_clone else doubler.flag(11105381)
    insert(instructions, line + 1, [if_health(ANY, other, AT_MOST), if_flag(ANY, invisible, True), skip_if(1, ANY),
                                    boss_bar(other, 0 if is_clone else 1, 2730)])


def wall_hugger_dies(doubler, instructions, is_clone):
    """Wall huggers stay dead once both are."""
    line = next(n for n, i in enumerate(instructions) if i.key == (2003, 2))
    insert(instructions, line, [if_dead(ALL, 1400000 if is_clone else doubler.twin(1400000), False), skip_if(1, ALL)])


# Cloned events include the invasions (x5030 to x5039): each invader is retried until it could join.
RULES = {
    'm10_00': Rules(clone=[11005039, 11005396, 11005398]),
    'm10_01': Rules(clone=[11015397, 11015301], merge=[11015372, 11015392], one_bar=[11015392, 11015396],
                    added=[bar_takeover(1010800, 0, 5350, 3), bar_takeover(1010801, 1, 5350, 3, arrival=11015396)]),
    'm11_00': Rules(clone=[11105030, 11105396, 11105397, 11105398], merge=[11105190, 11105195, 11105220], edits={11105397: priscilla_vanishes}),
    'm12_00': Rules(either=[11205060], merge=[11205382, 11205392], added=[hydra_heads(False), hydra_heads(True)]),
    'm12_01': Rules(clone=[11215006, 11215140, 11215051, 11215052, 11215160], merge=[11215003, 11215023]),
    'm13_00': Rules(clone=[11300882, 11305396, 11305397, 11305398, 11305350, 11305370, 11305330, 11305250]),
    'm13_01': Rules(clone=[11315030, 11315370, 11315398, 11315396], shared=[11313398, 11313399]),
    'm13_02': Rules(clone=[11325100, 11325121, 11320110, 11325110, 11320101]),
    'm14_00': Rules(clone=[11400900, 11405035], shared=[11400902], edits={11400900: wall_hugger_dies}),
    'm14_01': Rules(clone=[11415035, 11415038], either=[11415386], merge=[11415372]),
    'm15_00': Rules(clone=[11505351, 11505352, 11505353, 11505070, 11505010]),
    'm15_01': Rules(clone=[11515080, 11515200, 11510450, 11515110], merge=[11515397], one_bar=[11515392],
                    added=[bar_takeover(1510810, 0, 2360, 12), bar_takeover(1510800, 1, 5270, 12)]),
    'm16_00': Rules(clone=[11605250], added=[four_kings(False), four_kings(True)]),
    'm17_00': Rules(clone=[11705396, 11705397, 11705010], merge=[11705383, 11705392]),
    'm18_00': Rules(merge=[11805392]),
    'm18_01': Rules(merge=[11815392]),
}
