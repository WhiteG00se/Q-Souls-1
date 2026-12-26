#pragma once

// Raises every carried weapon, shield and armor piece to the highest upgrade level
// among carried equipment that uses the same upgrade material family.
// Included by SellDuplicates.h so both bonfire actions share the native shop hook.
enum {
    UpgradeRequest = -4, UpgradePreviewRequest = -5, UpgradeConfirmText = 15000998, UpgradeDigits = 10,
    UpgradeRegular = 0, UpgradeCrystal, UpgradeLightning, UpgradeRaw, UpgradeMagic, UpgradeEnchanted,
    UpgradeDivine, UpgradeOccult, UpgradeFire, UpgradeChaos, UpgradeDragon, UpgradeTwinkling, UpgradeDemon,
    UpgradePoolCount
};

static void (*upgradeProtectorParam)(SellParam *, int);
static void (*upgradeChangeId)(BYTE *, int, int);
static void (*upgradeSyncCharacter)(void *);

static int upgradeWeaponPool(int materialSet)
{
    switch (materialSet) {
    case 0: return UpgradeRegular;
    case 100: return UpgradeCrystal;
    case 200: return UpgradeLightning;
    case 300: return UpgradeRaw;
    case 400: return UpgradeMagic;
    case 500: return UpgradeEnchanted;
    case 600: return UpgradeDivine;
    case 700: return UpgradeOccult;
    case 800: return UpgradeFire;
    case 900: return UpgradeChaos;
    case 1100: case 2200: return UpgradeDragon;
    case 1200: return UpgradeTwinkling;
    default:
        // Boss weapon material sets 1300..2500 (except 2200, Dragon Scale) all use Demon Titanite.
        return materialSet >= 1300 && materialSet <= 2500 && materialSet % 100 == 0 ? UpgradeDemon : -1;
    }
}

static BOOL upgradeClassify(const SellEntry *item, int *pool, int *level, int *maxLevel, int *baseId)
{
    if (!item || (item->category != SellWeapon && item->category != SellArmor)) return FALSE;
    SellParam param = {.id = -1};
    if (item->category == SellWeapon) {
        sellWeaponParam(&param, item->id);
        if (!param.row) return FALSE;
        BYTE type = param.row[0xe2];
        if (type == SellArrow || type == SellBolt) return FALSE;
        int base = (int)param.baseId, lv = item->id - base;
        if (base < 0 || lv < 0 || lv > 15) return FALSE;
        int maxLv = 0;
        for (int k = 1; k <= 15; ++k) {
            int origin = -1;
            memcpy(&origin, param.row + 0x5c + k * 4, 4);
            if (origin < 0) break;
            maxLv = k;
        }
        int mset = -1;
        memcpy(&mset, param.row + 0x58, 4);
        int group = upgradeWeaponPool(mset);
        if (group < 0 || !maxLv || lv > maxLv) return FALSE;
        *pool = group; *level = lv; *maxLevel = maxLv; *baseId = base;
        return TRUE;
    }
    upgradeProtectorParam(&param, item->id);
    if (!param.row) return FALSE;
    int base = (int)param.baseId, lv = item->id - base, mset = -1;
    short reinforceType = -1;
    memcpy(&mset, param.row + 0x30, 4);
    memcpy(&reinforceType, param.row + 0xc8, 2);
    int group = -1, maxLv = 0;
    if ((mset == 7000 || mset == 7200) && reinforceType == 0) { group = UpgradeRegular; maxLv = 10; }
    else if (mset == 7100 && reinforceType == 100) { group = UpgradeTwinkling; maxLv = 5; }
    if (group < 0 || base < 0 || lv < 0 || lv > maxLv) return FALSE;
    *pool = group; *level = lv; *maxLevel = maxLv; *baseId = base;
    return TRUE;
}

// Returns the number of carried items that can be upgraded, and upgrades them when apply is TRUE.
static int upgradeEquipment(BOOL apply)
{
    BYTE *owner = (BYTE *)respecPointer(respecPointer(respecDataGlobal) + 0x10);
    if (!owner) return 0;
    BYTE *equip = owner + 0x280;
    int total = *(int *)(equip + 0x130);
    int best[UpgradePoolCount] = {0};
    for (int i = 0; i < total; ++i) {
        int pool, level, maxLevel, baseId;
        if (upgradeClassify(sellEntry(equip, i), &pool, &level, &maxLevel, &baseId) && level > best[pool])
            best[pool] = level;
    }
    int upgraded = 0;
    for (int i = 0; i < total; ++i) {
        int pool, level, maxLevel, baseId;
        if (!upgradeClassify(sellEntry(equip, i), &pool, &level, &maxLevel, &baseId)) continue;
        int target = min(best[pool], maxLevel);
        if (target <= level) continue;
        ++upgraded;
        if (apply) upgradeChangeId(equip, i, baseId + target);
    }
    if (apply && upgraded) {
        // Same derived-stat refresh flag and co-op equipment sync the native blacksmith runs after ChangeItemId.
        uintptr_t character = respecPointer(respecPointer(respecWorldGlobal) + 0x68);
        if (character && respecWritable(character + 0x949, 1)) {
            *(BYTE *)(character + 0x949) |= 8;
            if (upgradeSyncCharacter) upgradeSyncCharacter((void *)character);
        }
    }
    return upgraded;
}

// Writes the count over the zeros after the last colon, in both loaded copies of the event texts.
static void upgradeShowPreview(int count)
{
    static const size_t tables[] = {0x330, 0xf8};
    uintptr_t messages = respecPointer(sellMessagesGlobal);
    for (int i = 0; messages && i < 2; ++i) {
        uintptr_t table = respecPointer(messages + tables[i]);
        wchar_t *text = table ? sellFindText(table, UpgradeConfirmText) : NULL;
        wchar_t *colon = text ? wcsrchr(text, L':') : NULL;
        if (colon && colon[1] == L' ' && respecWritable((uintptr_t)(colon + 2), (UpgradeDigits + 1) * sizeof(*colon)))
            swprintf(colon + 2, UpgradeDigits + 1, L"%d", count);
    }
}

static DWORD prepareUpgradeEquipment(BYTE *image)
{
    // EquipParamProtector lookup (same structure as EquipParamWeapon, param index 1).
    const BYTE protector[] = {0x33,0xdb,0x41,0x83,0xce,0xff,0x8b,0xea,0x48,0x8b,0xf1,0x85,0xd2,0x78,0x16,0xb8,0x1f,0x85,0xeb,0x51,
        0xf7,0xed,0xc1,0xfa,5,0x8b,0xc2,0xc1,0xe8,0x1f,3,0xd0,0x6b,0xfa,0x64,0xeb,3,0x41,0x8b,0xfe,0x85,0xed,0x78,0x76,0x33,0xd2,0x8d,0x4a,0x01,0xe8};
    // EquipGameData::ChangeItemId: updates equipped slots, inventory ID, durability and weapon level.
    const BYTE changeId[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x55,
        0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48,0x81,0xec,0x80,0,0,0,0x45,0x33,0xed,0x48,0x63,0xda,0x45,0x8b,0xf8,0x48,0x8b,0xf9,0x41,0x8b};
    // Native blacksmith post-upgrade refresh: sets character+0x949 |= 8 then syncs equipment to co-op peers.
    const BYTE smith[] = {0x8b,0x53,0x04,0x44,0x8b,0xc7,0x48,0x8b,0xce,0xe8,0,0,0,0,0xeb,0x25,
        0x48,0x8b,0x05,0,0,0,0,0x48,0x8b,0x48,0x10,0x48,0x8b,0x89,0x60,0x05,0,0,0x48,0x85,0xc9,0x74,0x0e,
        0x8b,0x53,0x04,0x41,0xb1,0x01,0x44,0x8b,0xc7,0xe8,0,0,0,0,
        0x48,0x8b,0x05,0,0,0,0,0x48,0x8b,0x48,0x68,0x48,0x85,0xc9,0x74,0x0c,0x80,0x89,0x49,0x09,0,0,0x08,0xe8};
    const char smithMask[] = "xxxxxxxxxx????xxxxx????xxxxxxxxxxxxxxxxxxxxxxxxxx????xxx????xxxxxxxxxxxxxxxxx";
    _Static_assert(sizeof(smithMask) == sizeof(smith) + 1, "Blacksmith refresh mask");
    BYTE *pro = respecFind(image, protector, "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", sizeof(protector));
    BYTE *chg = respecFind(image, changeId, "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", sizeof(changeId));
    BYTE *refresh = respecFind(image, smith, smithMask, sizeof(smith));
    if (!pro || !chg || !refresh || sellCallTarget(refresh + 9) != chg) return ERROR_REVISION_MISMATCH;
    BYTE *sync = sellCallTarget(refresh + 0x4c);
    if (!sync) return ERROR_REVISION_MISMATCH;
    upgradeProtectorParam = (void *)(pro - 0x1a);
    upgradeChangeId = (void *)chg;
    upgradeSyncCharacter = (void *)sync;
    return ERROR_SUCCESS;
}
