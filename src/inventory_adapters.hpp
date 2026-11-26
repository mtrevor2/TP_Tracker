#pragma once
#include <initializer_list>
#include <map>
#include <string>

namespace tracker {
template<class ReadByte>
bool persistentEventBit(ReadByte read, unsigned flag) {
    return flag <= 0xffff && (read(flag >> 8) & (flag & 0xff)) != 0;
}

// First-item flags are set by execItemGet, including starting items. Equipment
// flags can also be set by a forced equip and do not prove a reward was received.
template<class ReadFirst>
int progressiveSwordTier(ReadFirst first) {
    int result=0, tier=0;
    for(int id : {0x3f,0x28,0x29,0x49}) { ++tier; if(first(id)) result=tier; }
    return result;
}
// A full Goron big key grants only the third shard flag; it still counts as 3.
template<class ReadFirst>
int goronKeyShards(ReadFirst first, bool bigKey) {
    if(bigKey || first(0xfb)) return 3;
    return first(0xfa) ? 2 : first(0xf9) ? 1 : 0;
}
template<class ReadFirst, class ReadSlot>
void stableQuestInventory(std::map<std::string,int>& inventory, ReadFirst first, ReadSlot slot) {
    inventory["Ordon Pumpkin"]=first(0xf4);
    inventory["Ordon Cheese"]=first(0xf5);
    inventory["Ball and Chain"]=slot(6)==0x42;
    inventory["Hylian Shield"]=first(0x2c);
    inventory["Ordon Shield"]=first(0x2a);
    inventory["Hawkeye"]=first(0x3e);
}

// Barnes can replace a bag's contents without granting a new progression item.
// Read raw slots (not bow/bomb combinations) and their current ammo counts so
// selling, refilling, or emptying a bag is reflected in the next snapshot.
template<class ReadSlot, class ReadCount>
void bombInventory(std::map<std::string,int>& inventory, ReadSlot slot, ReadCount count) {
    inventory["Bomb Bag"]=0;
    inventory["Regular Bomb Ammo"]=0;
    inventory["Water Bomb Ammo"]=0;
    for(int bag=0;bag<3;++bag) {
        const int item=slot(15+bag);
        inventory["Bomb Bag"]+=item!=0xff;
        if(item!=0x70 && item!=0x71) continue;
        const int ammo=count(bag);
        if(ammo>0) inventory[item==0x71 ? "Water Bomb Ammo" : "Regular Bomb Ammo"]+=ammo;
    }
}

// Randomizer item.cpp stores the memo in slot 7 (vanilla queries slot 19).
// tools.cpp also recognizes it after Fyer consumes it via event 0x2680.
template<class ReadSlot, class ReadEvent>
bool aurusMemoOwned(ReadSlot slot, ReadEvent event) {
    return slot(7) == 0x90 || event(0x2680);
}

// D_MN05/STG_00 yodoor between rooms 1/2: angle.z low byte is 0x0B.
// dComIfGs_isStageSwitch reads live flags in Forest Temple and saved flags outside.
template<class ReadStageSwitch>
bool forestSecondMonkeyDoorUnlocked(ReadStageSwitch stageSwitch) {
    return stageSwitch(0x10, 0x0b);
}

// F_SP111/R00_00's zrARock uses parameter 0x000066ff: saved switch 0x66
// removes the pond entrance barrier independently of the Gate Keys item.
template<class ReadStageSwitch>
bool graveyardPondOpen(ReadStageSwitch stageSwitch) {
    return stageSwitch(0x03, 0x66);
}

// D_MN01: the central east-upper door (STG_00, switch 0x34) and east
// water-supply gate (R10_00, 0x24) precede the land-side alcove chest.
// Count both unopened doors, so one spare key cannot be reused for both.
// The separate underwater gate in R09_00 (0x23) is not on this route.
template<class ReadStageSwitch>
void lakebedEastWaterState(std::map<std::string,int>& inventory, int availableKeys,
                          ReadStageSwitch stageSwitch) {
    int needed = 0;
    for (int flag : {0x34, 0x24}) needed += !stageSwitch(0x12, flag);
    inventory["Lakebed Temple East Water Route Openable"] = availableKeys >= needed;
    // R10_00's lower buraA lever / wtGate and l3water actors share switch 8.
    inventory["Lakebed Temple East Water Released"] = stageSwitch(0x12, 0x08);
}
}
