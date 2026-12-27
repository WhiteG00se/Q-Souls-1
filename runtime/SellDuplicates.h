#pragma once
#include "RespecRuntime.h"

// The bonfire script asks for this through the native "open sell shop" command (launcher/SellAssets.cs).
// Keeps the best copy of every armor piece and shield, and the best two of every other weapon.
enum { SellRequest = -2, SellPreviewRequest = -3, SellConfirmText = 15000996, SellDigits = 10,
     SellWeapon = 0, SellArmor = 0x10000000, SellShield = 12, SellArrow = 13, SellBolt = 14 };
typedef struct { int category, id, count, unknown; BYTE valid, padding[11]; } SellEntry;
_Static_assert(sizeof(SellEntry) == 0x1c, "inventory entry size");
// The native lookup fills all of this, including the row of the current upgrade.
typedef struct { int id; BYTE *row; int64_t baseId; int upgradeId; BYTE *upgradeRow; } SellParam;
_Static_assert(sizeof(SellParam) == 0x28, "native weapon lookup size");
static uintptr_t sellMenuGlobal;
static void (*sellOpenMenu)(void);
static void (*sellWeaponParam)(SellParam *, int);
static int (*sellPrice)(SellEntry *);
static int (*sellEquipped)(BYTE *, int, int, int);
static uintptr_t sellMessagesGlobal;
static wchar_t *(*sellFindText)(uintptr_t, int);
static int (*sellRemove)(BYTE *, int, int, BYTE, BYTE, BYTE);

static SellEntry *sellEntry(BYTE *equip, int index)
{
    if (index < 0 || index >= *(int *)(equip + 0x130)) return NULL;
    SellEntry *list = *(SellEntry **)(equip + (index < *(int *)(equip + 0x140) ? 0x150 : 0x158));
    return list && list[index].valid ? list + index : NULL;
}

static BYTE *sellCallTarget(BYTE *site)
{
    int32_t relative; memcpy(&relative, site + 1, 4);
    return *site == 0xe8 ? site + 5 + relative : NULL;
}

#include "UpgradeEquipment.h"

// Copies to keep, or 0 for items that are never sold here.
static int sellKeep(const SellEntry *item)
{
    if (item->category == SellArmor) return 1;
    if (item->category != SellWeapon) return 0;
    SellParam param = {.id = -1};
    sellWeaponParam(&param, item->id);
    if (!param.row) return 0;
    BYTE type = param.row[0xe2];
    return type == SellArrow || type == SellBolt ? 0 : type == SellShield ? 1 : 2;
}

static BOOL sellIsEquipped(BYTE *equip, const SellEntry *item, int index)
{
    return sellEquipped(equip, item->category, item->id, index) != -1;
}

static BOOL sellSurplus(BYTE *equip, int index)
{
    const SellEntry *item = sellEntry(equip, index);
    int keep = item ? sellKeep(item) : 0, better = 0;
    if (!keep || sellIsEquipped(equip, item, index)) return FALSE;
    for (int i = 0; i < *(int *)(equip + 0x130) && better < keep; ++i) {
        const SellEntry *other = sellEntry(equip, i);
        // The last two digits are the upgrade level, the rest is the item and its infusion.
        if (i == index || !other || other->category != item->category || other->id / 100 != item->id / 100) continue;
        better += other->id > item->id || (other->id == item->id && (i < index || sellIsEquipped(equip, other, i)));
    }
    return better >= keep;
}

static void sellAddSouls(BYTE *owner, int64_t earned)
{
    // Same limit and fields as a native sale: held souls and total souls.
    int held, total;
    memcpy(&held, owner + 0x94, 4); memcpy(&total, owner + 0x98, 4);
    held = (int)min(held + earned, 999999999);
    int64_t sum = min(total + earned, 999999999);
    memcpy(owner + 0x94, &held, 4); memcpy(owner + 0x98, &sum, 8);
}

// Returns the souls for all surplus copies, and sells them when asked to.
static int64_t sellDuplicates(BOOL sellThem)
{
    BYTE *owner = (BYTE *)respecPointer(respecPointer(respecDataGlobal) + 0x10);
    if (!owner) return 0;
    BYTE *equip = owner + 0x280;
    int64_t earned = 0;
    for (int i = *(int *)(equip + 0x130) - 1; i >= 0; --i) {
        if (!sellSurplus(equip, i)) continue;
        SellEntry *item = sellEntry(equip, i);
        int count = item->count, price = sellPrice(item);
        if (price <= 0 || (sellThem && sellRemove(equip, i, -count, 0, 0, 1) == count)) continue;
        earned += (int64_t)price * count;
    }
    if (!sellThem) return min(earned, 999999999);
    sellAddSouls(owner, earned);
    return earned;
}

// Writes the amount over the zeros after the last plus sign, in both loaded copies of the event texts.
static void sellShowPreview(int64_t souls)
{
    static const size_t tables[] = {0x330, 0xf8};
    uintptr_t messages = respecPointer(sellMessagesGlobal);
    for (int i = 0; messages && i < 2; ++i) {
        uintptr_t table = respecPointer(messages + tables[i]);
        wchar_t *text = table ? sellFindText(table, SellConfirmText) : NULL, *plus = text ? wcsrchr(text, L'+') : NULL;
        if (plus && respecWritable((uintptr_t)plus, (SellDigits + 2) * sizeof(*plus)))
            swprintf(plus + 1, SellDigits + 1, L"%lld", souls);
    }
}

static void sellShopOpened(void)
{
    int request = 0;
    respecRead(respecPointer(sellMenuGlobal) + 0xdd8, &request, 4);
    if (request == SellRequest) sellDuplicates(TRUE);
    else if (request == SellPreviewRequest) sellShowPreview(sellDuplicates(FALSE));
    else if (request == UpgradeRequest) upgradeEquipment(TRUE);
    else if (request == UpgradePreviewRequest) upgradeShowPreview(upgradeEquipment(FALSE));
    else sellOpenMenu();
}

static DWORD prepareSellDuplicates(BYTE *image, NativeCalls *hook)
{
    // Talk script command: store both arguments in the menu manager, then open menu 64.
    const BYTE command[] = {0x8b,0xd7,0x41,0x8b,0xcf,0xe8,0,0,0,0,0xe8,0,0,0,0,0x48,0x8b,0x4e,0x10,0xe8};
    const BYTE store[] = {0x89,0x88,0xd8,0x0d,0,0,0x89,0x90,0xdc,0x0d,0,0,0xc3};
    const BYTE menu[] = {0xba,1,0,0,0,0x8d,0x4a,0x3f,0xe9};
    // Native sale of an inventory entry: the price lookup is 0x73 bytes before the removal.
    const BYTE sale[] = {0x41,0xf7,0xd8,0xc6,0x44,0x24,0x28,1,0x45,0x33,0xc9,0xc6,0x44,0x24,0x20,0,0x48,0x8b,0xcf,0xe8};
    const BYTE equipped[] = {0x40,0x56,0x41,0x54,0x41,0x57,0x48,0x83,0xec,0x30,0x45,0x8b,0xf9,0x45,0x8b,0xe0,0x48,0x8b,0xf1};
    // EquipParamWeapon lookup from its register setup to the parameter table call.
    const BYTE weapon[] = {0x33,0xdb,0x41,0x83,0xce,0xff,0x8b,0xea,0x48,0x8b,0xf1,0x85,0xd2,0x78,0x16,0xb8,0x1f,0x85,0xeb,0x51,
        0xf7,0xed,0xc1,0xfa,5,0x8b,0xc2,0xc1,0xe8,0x1f,3,0xd0,0x6b,0xfa,0x64,0xeb,3,0x41,0x8b,0xfe,0x85,0xed,0x78,0x76,0x33,0xd2,0x33,0xc9,0xe8};
    // Event text getter: message manager, table at +0x330, text lookup by ID. The fallback table is at +0xf8.
    const BYTE texts[] = {0x48,0x8b,5,0,0,0,0,0x48,0x8b,0x88,0x30,3,0,0,0x33,0xff,0x8b,0xdf,0x48,0x85,0xc9,0x74,0x0a,0x8b,0xd6,0xe8};
    BYTE *message = respecFind(image, texts, "xxx????xxxxxxxxxxxxxxxxxxx", sizeof(texts));
    BYTE *site = respecFind(image, command, "xxxxxx????x????xxxxx", sizeof(command));
    BYTE *sold = respecFind(image, sale, "xxxxxxxxxxxxxxxxxxxx", sizeof(sale));
    BYTE *worn = respecFind(image, equipped, "xxxxxxxxxxxxxxxxxxx", sizeof(equipped));
    BYTE *param = respecFind(image, weapon, "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", sizeof(weapon));
    if (!message || !site || !sold || !worn || !param) return ERROR_REVISION_MISMATCH;
    BYTE *arguments = sellCallTarget(site + 5), *price = sellCallTarget(sold + 19 - 0x73);
    hook->target = sellCallTarget(site + 10);
    if (!price || memcmp(arguments, "\x48\x8b\x05", 3) || memcmp(arguments + 7, store, sizeof(store)) ||
        memcmp(hook->target, menu, sizeof(menu))) return ERROR_REVISION_MISMATCH;
    if (memcmp(message + 0xb9, "\x48\x8b\x88\xf8\0\0\0", 7)) return ERROR_REVISION_MISMATCH;
    sellMessagesGlobal = respecRelative(message); sellFindText = (void *)sellCallTarget(message + 25);
    sellMenuGlobal = respecRelative(arguments);
    sellOpenMenu = (void *)hook->target; sellPrice = (void *)price; sellRemove = (void *)sellCallTarget(sold + 19);
    sellEquipped = (void *)worn; sellWeaponParam = (void *)(param - 0x1a);
    DWORD upgradeError = prepareUpgradeEquipment(image);
    if (upgradeError) return upgradeError;
    hook->sites[0] = site + 10; hook->count = 1; hook->callback = (void *)sellShopOpened;
    return nativePrepareSites(hook);
}

// Uses the player addresses resolved by initializeRespec.
static DWORD initializeSellDuplicates(void)
{
    static NativeCalls hook;
    DWORD error = prepareSellDuplicates((BYTE *)GetModuleHandleW(NULL), &hook);
    return error ? error : nativeApplyCalls(&hook);
}
