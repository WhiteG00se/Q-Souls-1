#pragma once
#include "ArmorOptimizer.h"
#include "SellDuplicates.h"

// Equipment overview screen SELECT hook: optimizes empty armor slots without exceeding target equip weight %.
enum {
    ArmorEquipSlotStart = 8,
    ArmorSelectButton = 0x9c,
    ArmorCrownOfDuskBase = 3300,
    ArmorSymbolOfAvariceBase = 5700,
    ArmorMaskOfFatherBase = 5900,
    ArmorMaskOfMotherBase = 6000,
    ArmorMaskOfChildBase = 6100,
    ArmorHpPercentScore = 13, // Simulated for NG+: 1% max HP is worth as much as 13 defense points.
    ArmorRefreshMessage = 0x3ef
};

static BYTE *armorImageBase;
static BYTE (*armorOriginalEquipInput)(BYTE *);
static BYTE (*armorMenuButton)(BYTE *, int);
static int (*armorGetEquipped)(BYTE *, int);
static int (*armorNakedId)(int);
static float (*armorEquipWeight)(BYTE *, BYTE);
static void (*armorProtectorParam)(SellParam *, int);
static void (*armorEquipItem)(BYTE *, int, int);
static BYTE *(*armorFindDialog)(BYTE *, const wchar_t *);

static double ds1ArmorScore(const BYTE *row, const BYTE *upgradeRow, const LONG tenths[ArmorStatCount])
{
    float pRate = upgradeRow ? *(const float *)(upgradeRow + 0x00) : 1.0f;
    float mRate = upgradeRow ? *(const float *)(upgradeRow + 0x04) : 1.0f;
    float fRate = upgradeRow ? *(const float *)(upgradeRow + 0x08) : 1.0f;
    float tRate = upgradeRow ? *(const float *)(upgradeRow + 0x0c) : 1.0f;
    float poiRate = upgradeRow ? *(const float *)(upgradeRow + 0x1c) : 1.0f;
    float bldRate = upgradeRow ? *(const float *)(upgradeRow + 0x24) : 1.0f;
    float curRate = upgradeRow ? *(const float *)(upgradeRow + 0x28) : 1.0f;

    float phys = (float)*(const uint16_t *)(row + 0xb2) * pRate;
    float slash = phys * (float)(100 + *(const int16_t *)(row + 0xba)) * 0.01f;
    float strike = phys * (float)(100 + *(const int16_t *)(row + 0xbc)) * 0.01f;
    float thrust = phys * (float)(100 + *(const int16_t *)(row + 0xbe)) * 0.01f;

    float stats[ArmorStatCount] = {
        strike,
        slash,
        thrust,
        (float)*(const uint16_t *)(row + 0xb4) * mRate,
        (float)*(const uint16_t *)(row + 0xb6) * fRate,
        (float)*(const uint16_t *)(row + 0xb8) * tRate,
        (float)*(const uint16_t *)(row + 0xae),
        ((float)*(const uint16_t *)(row + 0xc4) * bldRate +
         (float)*(const uint16_t *)(row + 0xc0) * poiRate +
         (float)*(const uint16_t *)(row + 0xc6) * curRate) / 3.0f
    };
    return scoreArmorStats(phys, stats, tenths);
}

static void addDs1ArmorEffect(ArmorCandidate *c, int id, float maxLoad, int targetPercent)
{
    switch (id / 100) {
    case ArmorMaskOfFatherBase: addArmorBonus(c, maxLoad * 0.05, targetPercent, 0.0); break;
    case ArmorMaskOfMotherBase: addArmorBonus(c, 0.0, targetPercent, 10 * ArmorHpPercentScore); break;
    case ArmorMaskOfChildBase: addArmorBonus(c, 0.0, targetPercent, 5 * ArmorHpPercentScore); break; // Stamina recovery, valued like 5% HP.
    }
}

static void refreshEquipWidgets(BYTE *dlg)
{
    static const DWORD widgetNames[3] = {0x13a1370, 0x13a1388, 0x13a13a0};
    typedef BYTE *(*GetRoot)(BYTE *);
    typedef void (*SendMsg)(BYTE *, int, int *);
    int payload[4] = {0, 0, 2, 0};
    for (int i = 0; i < 3; ++i) {
        BYTE *root = ((GetRoot)(*(void ***)dlg)[0x78 / 8])(dlg);
        BYTE *widget = root ? armorFindDialog(root, (const wchar_t *)(armorImageBase + widgetNames[i])) : NULL;
        if (widget) ((SendMsg)(*(void ***)widget)[0xd8 / 8])(widget, ArmorRefreshMessage, payload);
    }
}

static BOOL optimizeEquippedArmor(BYTE *dlg)
{
    BYTE *owner = (BYTE *)respecPointer(respecPointer(respecDataGlobal) + 0x10);
    if (!owner) return FALSE;
    BYTE *equip = owner + 0x280;
    BOOL empty[4] = {FALSE, FALSE, FALSE, FALSE};
    BOOL anyEmpty = FALSE;
    for (int s = 0; s < 4; ++s) {
        int current = armorGetEquipped(equip, ArmorEquipSlotStart + s);
        empty[s] = current == -1 || current == armorNakedId(s);
        if (empty[s]) anyEmpty = TRUE;
    }
    if (!anyEmpty) return FALSE;

    float maxLoad = *(float *)(owner + 0x594);
    float currentWeight = armorEquipWeight(equip, 0);
    int targetPercent = InterlockedCompareExchange(&armorTargetPercent, 0, 0);
    LONG tenths[ArmorStatCount];
    for (int i = 0; i < ArmorStatCount; ++i)
        tenths[i] = InterlockedCompareExchange(&armorStatTenths[i], 0, 0);

    int totalEntries = *(int *)(equip + 0x130);
    if (totalEntries <= 0 || totalEntries > 4096) return FALSE;

    ArmorCandidate *lists[4] = {NULL, NULL, NULL, NULL};
    int counts[4] = {0, 0, 0, 0};
    BOOL equippedAny = FALSE;
    for (int s = 0; s < 4; ++s) {
        if (!empty[s]) continue;
        lists[s] = (ArmorCandidate *)malloc((size_t)totalEntries * sizeof(ArmorCandidate));
        if (!lists[s]) goto cleanup;
    }

    for (int i = 0; i < totalEntries; ++i) {
        const SellEntry *entry = sellEntry(equip, i);
        if (!entry || entry->category != SellArmor ||
            entry->id / 100 == ArmorSymbolOfAvariceBase || entry->id / 100 == ArmorCrownOfDuskBase) continue;
        SellParam param = {.id = -1};
        armorProtectorParam(&param, entry->id);
        if (!param.row) continue;
        // Skip broken pieces (durability is stored at +0x14 inside EquipInventoryData entries).
        int durability = 0;
        memcpy(&durability, (const BYTE *)entry + 0x14, 4);
        if (*(const uint16_t *)(param.row + 0xac) > 0 && durability <= 0) continue;
        BYTE slot = param.row[0xd2];
        if (slot > 3 || !empty[slot]) continue;
        ArmorCandidate c;
        c.weight = *(const float *)(param.row + 0x20);
        c.score = ds1ArmorScore(param.row, param.upgradeRow, tenths);
        c.token = i;
        addDs1ArmorEffect(&c, entry->id, maxLoad, targetPercent);
        lists[slot][counts[slot]++] = c;
    }

    const ArmorCandidate *const constLists[4] = {lists[0], lists[1], lists[2], lists[3]};
    int chosen[4];
    if (solveArmorSlots(constLists, counts, currentWeight, maxLoad, targetPercent, chosen)) {
        for (int s = 0; s < 4; ++s) {
            if (chosen[s] >= 0) {
                armorEquipItem(dlg, ArmorEquipSlotStart + s, chosen[s]);
                equippedAny = TRUE;
            }
        }
        if (equippedAny) refreshEquipWidgets(dlg);
    }

cleanup:
    for (int s = 0; s < 4; ++s) free(lists[s]);
    return equippedAny;
}

static BYTE onEquipInput(BYTE *dlg)
{
    if (dlg && !dlg[0x230] && armorMenuButton(dlg, ArmorSelectButton)) {
        BOOL changed = optimizeEquippedArmor(dlg);
        respecSound(changed ? 0 : 200);
        return 1;
    }
    return armorOriginalEquipInput(dlg);
}

static BOOL armorLayoutValid(BYTE *image, uintptr_t base)
{
    return *(uintptr_t *)(image + 0x13a1228) == base + 0x630b60 &&
           !memcmp(image + 0x630b60, "\x48\x89\x5c\x24\x18\x55\x57\x41\x56\x48\x83\xec\x20\x0f\xb6\xb9", 16) &&
           !memcmp(image + 0x630bba, "\xe8\x91\x5b\x8a\x00", 5) &&
           !memcmp(image + 0x638000, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x30\x48\x8b\x05\x1f\x25\x65", 16) &&
           !memcmp(image + 0x631697, "\x48\x8b\x06\x48\x8b\xce\xff\x50\x78\x48\x8b\xc8\x48\x8d\x15\xc6", 16) &&
           !memcmp(image + 0x52eb90, "\x48\x89\x5c\x24\x08\x48\x89\x6c\x24\x10\x48\x89", 12) &&
           !memcmp(image + 0x52eef0, "\x85\xc9\x74\x25\x83\xe9\x01\x74\x1a\x83\xe9\x01", 12) &&
           !memcmp(image + 0x746ba0, "\x48\x83\xe9\x80\xe9\xa7\x4b\xbd\xff\x6a\x18\xe9", 12) &&
           !memcmp(image + 0x747470, "\x4c\x8b\xdc\x49\x89\x73\x18\x55\x41\x54\x41\x55", 12) &&
           !memcmp(image + 0xeddfe0, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x48\x8b", 12);
}

static DWORD initializeOptimizeArmor(void)
{
    BYTE *image = (BYTE *)GetModuleHandleW(NULL);
    if (!armorLayoutValid(image, (uintptr_t)image)) return ERROR_REVISION_MISMATCH;
    armorImageBase = image;
    armorMenuButton = (void *)(image + 0xed6750);
    armorGetEquipped = (void *)(image + 0x746ba0);
    armorNakedId = (void *)(image + 0x52eef0);
    armorEquipWeight = (void *)(image + 0x747470);
    armorProtectorParam = (void *)(image + 0x52eb90);
    armorEquipItem = (void *)(image + 0x638000);
    armorFindDialog = (void *)(image + 0xeddfe0);
    void **slot = (void **)(image + 0x13a1228);
    armorOriginalEquipInput = (void *)*slot;
    return replaceImport(slot, (void *)onEquipInput) ? ERROR_SUCCESS : ERROR_WRITE_FAULT;
}
