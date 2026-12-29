#pragma once
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ArmorTargetDefault = 50,
    ArmorTargetMin = 1,
    ArmorTargetMax = 100,
    ArmorTenthsMax = 999,
    ArmorStatCount = 8
};

// Defaults for Dark Souls Remastered (Base = Physical Defense at 1.0x):
// Strike, Slash, Thrust, Magic, Fire, Lightning, Poise, Status (in tenths).
// Simulated from the game's NG+ enemy attacks (bosses weighted higher) for the most effective HP:
// most enemy hits are regular physical, which only Physical Defense covers.
// Poise and Status (the average of all status resistances) are a preference, not simulated.
#define ARMOR_DEFAULT_TENTHS {3, 1, 1, 1, 2, 1, 10, 1}
static const int armorDefaultTenths[ArmorStatCount] = ARMOR_DEFAULT_TENTHS;

extern volatile LONG armorTargetPercent;
extern volatile LONG armorStatTenths[ArmorStatCount];

static inline int clampArmorTarget(int value)
{
    return value < ArmorTargetMin ? ArmorTargetMin : value > ArmorTargetMax ? ArmorTargetMax : value;
}

static inline int clampArmorTenths(int value)
{
    return value < 0 ? 0 : value > ArmorTenthsMax ? ArmorTenthsMax : value;
}

static inline int parseArmorTenths(const wchar_t *text, int fallback)
{
    if (!text) return fallback;
    while (*text == L' ' || *text == L'\t') ++text;
    if (*text < L'0' || *text > L'9') return fallback;
    int whole = 0;
    while (*text >= L'0' && *text <= L'9') {
        whole = whole * 10 + (*text++ - L'0');
        if (whole > 1000) return fallback;
    }
    int frac = 0;
    if (*text == L'.') {
        ++text;
        if (*text < L'0' || *text > L'9') return fallback;
        frac = *text++ - L'0';
        while (*text >= L'0' && *text <= L'9') ++text;
    }
    while (*text == L' ' || *text == L'\t') ++text;
    if (*text) return fallback;
    int tenths = whole * 10 + frac;
    return tenths <= ArmorTenthsMax ? tenths : fallback;
}

static inline double scoreArmorStats(float phys, const float stats[ArmorStatCount], const LONG tenths[ArmorStatCount])
{
    double total = (double)phys;
    for (int i = 0; i < ArmorStatCount; ++i)
        total += (double)stats[i] * ((double)tenths[i] * 0.1);
    return total;
}

typedef struct {
    float weight; // Negative when the piece raises max load by more than it weighs.
    double score;
    int token;
} ArmorCandidate;

typedef struct {
    double weight;
    double score;
    int first, second;
} ArmorPair;

static inline BOOL armorFitsRatio(float currentWeight, double addedWeight, float maxLoad, float maxRatio)
{
    return maxLoad > 0.0f && (float)((double)currentWeight + addedWeight) / maxLoad <= maxRatio;
}

// Raising max load by loadBonus leaves room for targetPercent of it, so it counts as that much less weight.
static inline void addArmorBonus(ArmorCandidate *c, double loadBonus, int targetPercent, double score)
{
    // The margin keeps float rounding in the game from ending up just above the target.
    if (loadBonus != 0.0) c->weight -= (float)(loadBonus * targetPercent / 100.0 - 0.0001);
    c->score += score;
}

static int compareArmorCandidate(const void *lhs, const void *rhs)
{
    const ArmorCandidate *a = (const ArmorCandidate *)lhs;
    const ArmorCandidate *b = (const ArmorCandidate *)rhs;
    if (a->weight != b->weight) return a->weight < b->weight ? -1 : 1;
    if (a->score != b->score) return a->score > b->score ? -1 : 1;
    return a->token - b->token;
}

static int compareArmorPair(const void *lhs, const void *rhs)
{
    const ArmorPair *a = (const ArmorPair *)lhs;
    const ArmorPair *b = (const ArmorPair *)rhs;
    if (a->weight != b->weight) return a->weight < b->weight ? -1 : 1;
    if (a->score != b->score) return a->score > b->score ? -1 : 1;
    return 0;
}

static int pruneArmorSlot(const ArmorCandidate *input, int count, ArmorCandidate **out)
{
    ArmorCandidate *list = (ArmorCandidate *)malloc((size_t)(count + 1) * sizeof(*list));
    if (!list) return -1;
    int n = 0;
    list[n].weight = 0.0f; list[n].score = 0.0; list[n].token = -1; ++n;
    for (int i = 0; i < count; ++i) {
        if (input[i].score <= 1e-9) continue;
        list[n++] = input[i];
    }
    qsort(list, (size_t)n, sizeof(*list), compareArmorCandidate);
    int kept = 0;
    double best = -1.0;
    for (int i = 0; i < n; ++i) {
        if (list[i].score > best + 1e-6) {
            list[kept++] = list[i];
            best = list[i].score;
        }
    }
    *out = list;
    return kept;
}

static int combineArmorHalf(const ArmorCandidate *a, int na, const ArmorCandidate *b, int nb, ArmorPair **out)
{
    size_t total = (size_t)na * (size_t)nb;
    ArmorPair *pairs = (ArmorPair *)malloc(total * sizeof(*pairs));
    if (!pairs) return -1;
    int n = 0;
    for (int i = 0; i < na; ++i) {
        for (int j = 0; j < nb; ++j) {
            pairs[n].weight = (double)a[i].weight + (double)b[j].weight;
            pairs[n].score = a[i].score + b[j].score;
            pairs[n].first = a[i].token;
            pairs[n].second = b[j].token;
            ++n;
        }
    }
    qsort(pairs, (size_t)n, sizeof(*pairs), compareArmorPair);
    int kept = 0;
    double best = -1.0;
    for (int i = 0; i < n; ++i) {
        if (pairs[i].score > best + 1e-6) {
            pairs[kept++] = pairs[i];
            best = pairs[i].score;
        }
    }
    *out = pairs;
    return kept;
}

// Finds the exact global maximum score over the four armor slots without exceeding targetPercent.
// Callers pass counts[s] == 0 for non-empty slots so already-equipped pieces are left untouched.
static inline BOOL solveArmorSlots(const ArmorCandidate *const slots[4], const int counts[4],
                                   float currentWeight, float maxLoad, int targetPercent, int chosen[4])
{
    for (int s = 0; s < 4; ++s) chosen[s] = -1;
    if (maxLoad <= 0.0f || targetPercent < ArmorTargetMin || targetPercent > ArmorTargetMax) return FALSE;
    float maxRatio = (float)targetPercent / 100.0f;

    ArmorCandidate *pruned[4] = {NULL, NULL, NULL, NULL};
    int pn[4] = {0, 0, 0, 0};
    ArmorPair *left = NULL, *right = NULL;
    BOOL changed = FALSE;
    int nl = 0, nr = 0, bestA = -1, bestB = -1, j = 0;
    double bestScore = -1.0, bestWeight = 1e30;

    for (int s = 0; s < 4; ++s) {
        pn[s] = pruneArmorSlot(slots[s], counts[s], &pruned[s]);
        if (pn[s] < 0) goto cleanup;
    }
    nl = combineArmorHalf(pruned[0], pn[0], pruned[1], pn[1], &left);
    nr = combineArmorHalf(pruned[2], pn[2], pruned[3], pn[3], &right);
    if (nl <= 0 || nr <= 0) goto cleanup;

    j = nr - 1;
    for (int i = 0; i < nl; ++i) {
        while (j >= 0 && !armorFitsRatio(currentWeight, left[i].weight + right[j].weight, maxLoad, maxRatio)) --j;
        if (j < 0) break;
        double score = left[i].score + right[j].score;
        double weight = left[i].weight + right[j].weight;
        if (score > bestScore + 1e-6 || (fabs(score - bestScore) <= 1e-6 && weight < bestWeight - 1e-6)) {
            bestScore = score;
            bestWeight = weight;
            bestA = i;
            bestB = j;
        }
    }
    if (bestA >= 0 && bestB >= 0) {
        chosen[0] = left[bestA].first;
        chosen[1] = left[bestA].second;
        chosen[2] = right[bestB].first;
        chosen[3] = right[bestB].second;
        changed = chosen[0] >= 0 || chosen[1] >= 0 || chosen[2] >= 0 || chosen[3] >= 0;
    }

cleanup:
    free(left);
    free(right);
    for (int s = 0; s < 4; ++s) free(pruned[s]);
    return changed;
}

#ifdef __cplusplus
}
#endif
