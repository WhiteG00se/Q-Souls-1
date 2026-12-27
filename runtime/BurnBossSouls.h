#pragma once
#include <stdint.h>

// Boss soul burn recipes for Dark Souls Remastered (consume souls + every trade/ascension/covenant reward).
enum { BossSoulWeapon = 0, BossSoulGoods = 0x40000000, BossSoulMaxRewards = 3 };

typedef struct {
    int category;
    int id;
    const char *name;
} BossSoulReward;

typedef struct {
    int goodsId;
    int souls;
    const char *name;
    int rewardCount;
    BossSoulReward rewards[BossSoulMaxRewards];
} BossSoulRecipe;

#ifdef __cplusplus
extern "C" {
#endif
int listHeldBossSouls(int *recipeIndices, int *counts, int capacity);
const BossSoulRecipe *bossSoulRecipe(int recipeIndex);
BOOL burnBossSoul(int recipeIndex);
#ifdef __cplusplus
}
#endif

#ifdef BURN_BOSS_SOULS_RUNTIME
#include "SellDuplicates.h"

static const BossSoulRecipe bossSoulRecipes[] = {
    {705, 1200, "Soul of the Moonlight Butterfly", 2, {
        {BossSoulWeapon, 1052000, "Moonlight Butterfly Horn"},
        {BossSoulWeapon, 1411000, "Crystal Ring Shield"}}},
    {700, 8000, "Soul of Quelaag", 2, {
        {BossSoulWeapon, 406000, "Quelaag's Furysword"},
        {BossSoulWeapon, 503000, "Chaos Blade"}}},
    {703, 12000, "Core of an Iron Golem", 2, {
        {BossSoulWeapon, 903000, "Dragon Bone Fist"},
        {BossSoulWeapon, 704000, "Golem Axe"}}},
    {704, 12000, "Soul of Ornstein", 1, {
        {BossSoulWeapon, 1051000, "Dragonslayer Spear"}}},
    {706, 12000, "Soul of Smough", 1, {
        {BossSoulWeapon, 856000, "Smough's Hammer"}}},
    {707, 12000, "Soul of Priscilla", 1, {
        {BossSoulWeapon, 1151000, "Lifehunt Scythe"}}},
    {708, 16000, "Soul of Gwyndolin", 2, {
        {BossSoulWeapon, 1304000, "Tin Darkmoon Catalyst"},
        {BossSoulWeapon, 1205000, "Darkmoon Bow"}}},
    {701, 16000, "Soul of Sif", 3, {
        {BossSoulWeapon, 307000, "Greatsword of Artorias (True)"},
        {BossSoulWeapon, 311000, "Greatsword of Artorias (Cursed)"},
        {BossSoulWeapon, 1507000, "Greatshield of Artorias"}}},
    {702, 20000, "Soul of Gwyn, Lord of Cinder", 2, {
        {BossSoulWeapon, 314000, "Great Lord Greatsword"},
        {BossSoulGoods, 5520, "Sunlight Spear"}}},
    {709, 12000, "Guardian Soul", 0, {{0, 0, NULL}}},
    {710, 16000, "Soul of Artorias", 3, {
        {BossSoulWeapon, 9012000, "Abyss Greatsword"},
        {BossSoulWeapon, 9010000, "Gold Tracer"},
        {BossSoulWeapon, 9011000, "Dark Silver Tracer"}}},
    {711, 18000, "Soul of Manus", 2, {
        {BossSoulWeapon, 9017000, "Manus Catalyst"},
        {BossSoulGoods, 3740, "Pursuers"}}}
};

static int (*bossSoulAddItem)(BYTE *, int, int, int, BYTE, BYTE, BYTE, BYTE);

static DWORD prepareBurnBossSouls(BYTE *image)
{
    // EquipGameData::AddItem prologue (also called by native shops and item lots).
    const BYTE addSig[] = {
        0x48,0x89,0x5c,0x24,0x18,0x89,0x54,0x24,0x10,0x55,0x56,0x57,0x41,0x54,0x41,0x55,
        0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0xf9,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,
        0x44,0x0f,0xb6,0x6d};
    BYTE *add = respecFind(image, addSig, "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", sizeof(addSig));
    if (!add) return ERROR_REVISION_MISMATCH;
    bossSoulAddItem = (int (*)(BYTE *, int, int, int, BYTE, BYTE, BYTE, BYTE))add;
    return ERROR_SUCCESS;
}

static DWORD initializeBurnBossSouls(void)
{
    return prepareBurnBossSouls((BYTE *)GetModuleHandleW(NULL));
}

const BossSoulRecipe *bossSoulRecipe(int recipeIndex)
{
    if (recipeIndex < 0 || recipeIndex >= (int)ARRAYSIZE(bossSoulRecipes)) return NULL;
    return &bossSoulRecipes[recipeIndex];
}

int listHeldBossSouls(int *recipeIndices, int *counts, int capacity)
{
    BYTE *owner = (BYTE *)respecPointer(respecPointer(respecDataGlobal) + 0x10);
    if (!owner || !recipeIndices || !counts || capacity <= 0) return 0;
    BYTE *equip = owner + 0x280;
    int total[ARRAYSIZE(bossSoulRecipes)] = {0};
    int slots = *(int *)(equip + 0x130);
    for (int i = 0; i < slots; ++i) {
        const SellEntry *entry = sellEntry(equip, i);
        if (!entry || entry->category != BossSoulGoods || entry->count <= 0) continue;
        for (int r = 0; r < (int)ARRAYSIZE(bossSoulRecipes); ++r) {
            if (bossSoulRecipes[r].goodsId == entry->id) {
                total[r] += entry->count;
                break;
            }
        }
    }
    int found = 0;
    for (int r = 0; r < (int)ARRAYSIZE(bossSoulRecipes) && found < capacity; ++r) {
        if (total[r] <= 0) continue;
        recipeIndices[found] = r;
        counts[found] = total[r];
        ++found;
    }
    return found;
}

// Verifies every reward fits in the normal inventory (weapons need 1 free slot; spells stack up to 99).
static BOOL canFitBossSoulRewards(BYTE *equip, const BossSoulRecipe *recipe)
{
    if (!recipe->rewardCount) return TRUE;
    int slots = *(int *)(equip + 0x130), normalStart = *(int *)(equip + 0x140);
    SellEntry *normal = *(SellEntry **)(equip + 0x158);
    if (!normal || normalStart < 0 || slots < normalStart) return FALSE;
    int freeSlots = 0, neededSlots = 0;
    for (int i = normalStart; i < slots; ++i)
        if (!normal[i].valid) ++freeSlots;
    for (int i = 0; i < recipe->rewardCount; ++i) {
        const BossSoulReward *reward = &recipe->rewards[i];
        if (reward->category == BossSoulWeapon) {
            ++neededSlots;
            continue;
        }
        BOOL stacked = FALSE;
        for (int s = 0; s < slots; ++s) {
            const SellEntry *entry = sellEntry(equip, s);
            if (!entry || entry->category != reward->category || entry->id != reward->id) continue;
            if (entry->count >= 99) return FALSE;
            stacked = TRUE;
            break;
        }
        if (!stacked) ++neededSlots;
    }
    return freeSlots >= neededSlots;
}

BOOL burnBossSoul(int recipeIndex)
{
    const BossSoulRecipe *recipe = bossSoulRecipe(recipeIndex);
    BYTE *owner = (BYTE *)respecPointer(respecPointer(respecDataGlobal) + 0x10);
    if (!recipe || !owner || !sellRemove || !bossSoulAddItem || !respecWritable((uintptr_t)owner, 0xa0)) return FALSE;
    BYTE *equip = owner + 0x280;
    int slot = -1, before = 0;
    int slots = *(int *)(equip + 0x130);
    for (int i = 0; i < slots; ++i) {
        const SellEntry *entry = sellEntry(equip, i);
        if (entry && entry->category == BossSoulGoods && entry->id == recipe->goodsId && entry->count > 0) {
            slot = i;
            before = entry->count;
            break;
        }
    }
    if (slot < 0 || !canFitBossSoulRewards(equip, recipe)) return FALSE;
    if (sellRemove(equip, slot, -1, 0, 0, 1) >= before) return FALSE;
    int addedSlots[BossSoulMaxRewards];
    for (int i = 0; i < recipe->rewardCount; ++i) {
        const BossSoulReward *reward = &recipe->rewards[i];
        int addedSlot = bossSoulAddItem(equip, reward->category, reward->id, 1, 1, 1, 0, 1);
        if (addedSlot < 0) {
            for (int j = i - 1; j >= 0; --j) sellRemove(equip, addedSlots[j], -1, 0, 0, 1);
            bossSoulAddItem(equip, BossSoulGoods, recipe->goodsId, 1, 0, 0, 0, 0);
            return FALSE;
        }
        addedSlots[i] = addedSlot;
    }
    sellAddSouls(owner, recipe->souls);
    return TRUE;
}
#endif
