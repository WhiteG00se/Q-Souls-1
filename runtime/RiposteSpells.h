#pragma once
#include "RespecRuntime.h"

// The local player's ripostes restore one use of every attuned spell, or two if it is attuned more than once.
enum { SpellSlots = 12, SpellUse = 3, SpellMaxUses = 2 }; // The game counts a normal cast as three units.
enum { ThrowRiposte = 8, ThrowRiposteHornet = 12 };       // ThrowParam types; backstabs are 0 and 11.
typedef struct { int id, charges; } SpellSlot;
typedef struct { int id; BYTE *row; } SpellParam;
static void (*spellParam)(SpellParam *, int);
static int (*originalThrow)(BYTE *, BYTE *, int, BYTE);

static int spellLimit(int id)
{
    SpellParam param = {-1, NULL};
    int16_t uses;
    spellParam(&param, id);
    if (!param.row) return 0;
    memcpy(&uses, param.row + 0x18, sizeof(uses));
    return uses > 0 ? uses * SpellUse : 0; // -1: unlimited
}

static void restoreSpells(SpellSlot *slots)
{
    for (int i = 0; i < SpellSlots; ++i) {
        int id = slots[i].id, copies = 0;
        for (int j = 0; j < SpellSlots; ++j) if (slots[j].id == id) {
            if (j < i) break; // Handled with its first copy.
            ++copies;
        }
        if (id < 0 || !copies) continue;
        int limit = spellLimit(id), units = min(copies, SpellMaxUses) * SpellUse;
        // A full copy leaves its share to the next one.
        for (int j = i; limit && j < SpellSlots && units; ++j) {
            if (slots[j].id != id || slots[j].charges >= limit) continue;
            int added = min(units, limit - slots[j].charges);
            slots[j].charges += added;
            units -= added;
        }
    }
}

static int riposteThrow(BYTE *attacker, BYTE *victim, int index, BYTE flag)
{
    int started = originalThrow(attacker, victim, index, flag);
    uintptr_t player = respecPointer(respecPointer(respecWorldGlobal) + 0x68);
    if (started == -1 || !player || (uintptr_t)attacker != respecPointer(player + 0x448)) return started;
    BYTE type;
    if (!respecRead(respecPointer((uintptr_t)attacker + 0x10) + 0x38, &type, 1) ||
        (type != ThrowRiposte && type != ThrowRiposteHornet)) return started;
    uintptr_t magic = respecPointer(respecPointer(respecPointer(respecDataGlobal) + 0x10) + 0x418);
    if (magic) restoreSpells((SpellSlot *)(magic + 0x18));
    return started;
}

static DWORD prepareRiposteSpells(BYTE *image, NativeCalls *hook)
{
    const BYTE match[] = {0x48,0x83,0x7c,0x24,0x58,0,0x48,0x8b,0xcb,0x48,0x8b,0x54,0x24,0x70,0x44,0x0f,0x45,0x7c,0x24,0x60,
        0x45,0x33,0xc9,0x45,0x8b,0xc7,0xe8,0,0,0,0,0x44,0x8b,0xf8};
    // Bonfire refill: looks up every attuned spell and stores three units per use.
    const BYTE refill[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30,0x48,0x8d,0x59,0x18,
        0xbf,0x0c,0,0,0,0x33,0xf6,0x66,0x0f,0x1f,0x44,0,0,0x8b,0x13,0x48,0x8d,0x4c,0x24,0x20,0xc7,0x44,0x24,0x20,0xff,0xff,0xff,0xff,
        0x48,0x89,0x74,0x24,0x28,0xe8,0,0,0,0,0x48,0x8b,0x44,0x24,0x28,0x48,0x85,0xc0,0x74,0x0f,0x0f,0xbf,0x40,0x18,
        0x83,0xf8,0xff,0x74,0x03,0x8d,0x04,0x40,0x89,0x43,0x04};
    BYTE *site = respecFind(image, match, "xxxxxxxxxxxxxxxxxxxxxxxxxxx????xxx", sizeof(match));
    BYTE *bonfire = respecFind(image, refill,
        "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxxxxxxxxxxxxxxxxxx", sizeof(refill));
    if (!site || !bonfire) return ERROR_REVISION_MISMATCH;
    int32_t relative;
    memcpy(&relative, bonfire + 0x35, 4); spellParam = (void *)(bonfire + 0x39 + relative);
    memcpy(&relative, site + 0x1b, 4); hook->target = site + 0x1f + relative;
    originalThrow = (void *)hook->target;
    hook->callback = (void *)riposteThrow;
    return nativePrepareCalls(image, hook, 1);
}

// Uses the player addresses resolved by initializeRespec.
static DWORD initializeRiposteSpells(void)
{
    static NativeCalls hook;
    DWORD error = prepareRiposteSpells((BYTE *)GetModuleHandleW(NULL), &hook);
    return error ? error : nativeApplyCalls(&hook);
}
