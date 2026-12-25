#pragma once
// Level Cap steps for the Q Souls menu. Keep this file identical in Q-Souls-1 and Q-Souls-2.
enum { LevelCapNone = 0, LevelCapDefault = 100, LevelCapStep = 5, LevelCapPage = 100 };

// Moves along 1, 5, 10, ... up to the highest possible level, and then to no cap.
static inline int nextLevelCap(int cap, int change, int highest)
{
    int none = (highest / LevelCapStep + 1) * LevelCapStep;
    int next = (cap ? cap / LevelCapStep * LevelCapStep : none) + change;
    return next >= none ? LevelCapNone : next < 1 ? 1 : next;
}
