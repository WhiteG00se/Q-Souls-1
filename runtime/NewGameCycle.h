#pragma once
// Included inside QualitySettings.cpp's namespace. The game counts from 0 (NG)
// and stops scaling enemies at 6 (NG+6).
constexpr int lastCycle=6;
uintptr_t gameDataGlobal, sessionGlobal;
bool resolveCycle(BYTE *image)
{
    gameDataGlobal=(uintptr_t)(image+0x1c8a530); sessionGlobal=(uintptr_t)(image+0x1c74e08);
    // Native clear count getter and the check for playing in another player's world.
    return !memcmp(image+0x48d9d0,"\x48\x8b\x05\x59\xcb\x7f\x01\x8b\x40\x78\xc3",11) &&
        !memcmp(image+0x2cb280,"\x48\x8b\x05\x81\x9b\x9a\x01\x0f\xb6\x80\x88\x0b\x00\x00\xc3",15);
}
// Returns -1 while no character is loaded. In another player's world, the game
// keeps the host's count here and restores ours afterwards.
int readCycle(uintptr_t data)
{
    int count;
    return data && readMemory(data+0x78,&count,sizeof(count)) && count>=0 ? count : -1;
}
bool ownWorld()
{
    BYTE visiting; uintptr_t session=pointer(sessionGlobal);
    return session && readMemory(session+0xb88,&visiting,1) && !visiting;
}
void moveCycle(int direction)
{
    uintptr_t data=pointer(gameDataGlobal);
    int current=readCycle(data), next=current+direction;
    if (!ownWorld() || current<0 || next<0 || (direction>0 && current>=lastCycle)) return;
    InterlockedExchange((volatile LONG *)(data+0x78),next);
}
void cycleLabel(char *text,size_t capacity)
{
    int cycle=readCycle(pointer(gameDataGlobal));
    if (cycle>0) snprintf(text,capacity,"NG+%d",cycle);
    else snprintf(text,capacity,"%s",cycle ? "-" : "NG");
}
