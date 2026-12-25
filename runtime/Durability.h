#pragma once
// The fractional wear accumulator is separate from integer changes made by
// effects and weapon skills. Death rings use neither of these inventory paths.
std::atomic<bool> durabilityRework{false};
NativeCalls wearCalls{}, durabilityCalls{};
thread_local bool payingSkillCost=false;

BYTE accumulateWear(void *bag,int index,int amount,int threshold)
{
    if (durabilityRework.load()) return 1;
    using Wear=BYTE (*)(void *,int,int,int);
    return ((Wear)wearCalls.target)(bag,index,amount,threshold);
}

BYTE setDurability(BYTE *bag,int index,int value)
{
    // Match the native setter's two inventory arrays. Never revive broken gear.
    if (!value && !payingSkillCost && durabilityRework.load() &&
        index>=0 && index<=*(int *)(bag+0x60)) {
        BYTE *entries=*(BYTE **)(bag+(index<*(int *)(bag+0x20) ? 0x30 : 0x38));
        if (*(int *)(entries+index*0x1c+0x14)>0) value=1;
    }
    using Set=BYTE (*)(BYTE *,int,int);
    return ((Set)durabilityCalls.target)(bag,index,value);
}

// Mark only the behavior cost dispatch. The same setter is also used by acid.
void paySkillCost(void *player,int slot,int delta)
{
    using Change=void (*)(void *,int,int);
    bool previous=payingSkillCost;
    payingSkillCost=true;
    (*(Change **)player)[0x3b0/8](player,slot,delta);
    payingSkillCost=previous;
}

DWORD installDurability(BYTE *image)
{
    BYTE *skill=image+0x31cb97;
    if (memcmp(skill,"\x41\xff\x91\xb0\x03\x00\x00\x90",8)) return ERROR_REVISION_MISMATCH;
    wearCalls.target=image+0x74e760;
    wearCalls.callback=(void *)accumulateWear;
    wearCalls.sites[0]=image+0x749bd4;
    wearCalls.sites[1]=image+0x749c85;
    wearCalls.count=2;
    durabilityCalls.target=image+0x74e6e0;
    durabilityCalls.callback=(void *)setDurability;
    durabilityCalls.sites[0]=image+0x749de0;
    durabilityCalls.sites[1]=image+0x749f70;
    durabilityCalls.count=2;
    DWORD error=nativePrepareSites(&wearCalls);
    if (!error) error=nativePrepareSites(&durabilityCalls);
    if (error) return error;
    void **slot=allocatePresentationSlot(skill);
    if (!slot) return ERROR_NOT_ENOUGH_MEMORY;
    *slot=(void *)paySkillCost;
    DWORD old;
    if (!VirtualProtect(slot,4096,PAGE_READONLY,&old)) return GetLastError();
    BYTE dispatch[]={0xff,0x15,0,0,0,0,0x90,0x90};
    int32_t offset=(int32_t)((BYTE *)slot-(skill+6));
    memcpy(dispatch+2,&offset,4);
    error=qualityCameraWrite(skill,dispatch);
    if (!error) error=nativeApplyCalls(&wearCalls);
    if (!error) error=nativeApplyCalls(&durabilityCalls);
    return error;
}
