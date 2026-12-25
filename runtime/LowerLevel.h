#pragma once
#include "RespecRuntime.h"

// Used by the Q Souls menu when its Level Cap is below the character's level.
static uintptr_t playerData(void) { return respecPointer(respecPointer(respecDataGlobal) + 0x10); }

int playerLevel(void)
{
    int stats[RESPEC_STATS], level;
    uintptr_t owner = playerData();
    return owner && respecBase(owner, stats, &level) ? level : 0;
}

// Returns the souls refunded for all levels above the cap, or -1 when lowering is not possible.
int lowerLevel(int cap, BOOL apply)
{
    enum { MaxSouls = 999999999 };
    int stats[RESPEC_STATS + 1], level, souls, humanity, otherHumanity;
    uintptr_t owner = playerData();
    if (!owner || cap < 1 || !respecBase(owner, stats, &level) || level <= cap || level > RESPEC_MAX_LEVEL ||
        !respecRead(owner + 0x94, &souls, 4) || souls < 0 || souls > MaxSouls || !respecRead(owner + 0x84, &humanity, 4) ||
        !respecRead(owner + 0x80, &otherHumanity, 4) || !respecWritable(owner, 0xd0)) return -1;
    int64_t refund = 0;
    for (int i = cap + 1; i <= level; ++i) refund += respecNativePrice(i);
    refund = min(refund, MaxSouls - souls);
    if (!apply) return (int)refund;
    for (int left = level - cap; left; --left) {
        int highest = 0;
        for (int i = 1; i < RESPEC_STATS; ++i) if (stats[i] > stats[highest]) highest = i;
        --stats[highest];
    }
    // The native routine only reads the level, held souls and cost (zero) from the Level Up screen.
    BYTE context[0x2a8] = {0};
    souls += (int)refund;
    memcpy(context + 0x294, &cap, 4); memcpy(context + 0x2a0, &souls, 4);
    stats[RESPEC_STATS] = humanity;
    respecNativeCommit(context, stats);
    memcpy((void *)(owner + 0x80), &otherHumanity, 4);
    logMessage("Soul Level lowered to the Level Cap; souls refunded.");
    return (int)refund;
}
