#pragma once
#include "apps.h"

namespace apps {
constexpr int legacyApps=9;
// Leave extra slots so future additions can be appended without moving settings.
struct RotationV1 {
    uint32_t tag;
    uint16_t disabled;
    uint8_t count, order[16], seconds[16];
};
struct RotationV2 {
    uint32_t tag, disabled;
    uint8_t count, order[32], seconds[32];
};
static_assert(sizeof(RotationV2)==76);
struct Rotation {
    static constexpr uint32_t magic=0x524f5403;
    uint32_t tag=magic;
    // Keep 4-byte alignment so the EEPROM prefix before rotation is unchanged.
    uint32_t disabled[2]={};
    uint8_t count=AppCount;
    uint8_t order[64]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,
        24,25,26,27,28,29,30,31,32,33,34,35,
        36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63};
    uint8_t seconds[64]={25,8,12,10,12,10,10,12,12,10,10,12,8,10,12,10,10,18,16,12,10,14,10,16,
        16,12,12,14,10,18,12,12,10,14,10,12,
        12,12,10,12,12,10,12,10,12,12,10,12,8,10,14,14,16,12,14,14,15,14,14,14,16,14,14,16};
    static_assert(AppCount<=64);

    bool enabled(int id) const { return !(disabled[id/32] & (1u<<(id%32))); }

    // Older dashboards used zero seconds to remove a screen.
    void duration(int id,int n) {
        if (!n) disabled[id/32]|=1u<<(id%32);
        else {
            seconds[id]=n;
            disabled[id/32]&=~(1u<<(id%32));
        }
    }

    bool valid() const {
        uint64_t seen=0;
        for (int i=0;i<AppCount;++i) {
            unsigned id=order[i];
            if (id>=AppCount || (seen & (1ULL<<id)) || seconds[i]<3 || seconds[i]>180) return false;
            seen|=1ULL<<id;
        }
        uint64_t off=disabled[0] | (uint64_t(disabled[1])<<32);
        return (seen & ~off)!=0 && !(off & ~seen);
    }

    template<class Old> void upgrade(const Old &old) {
        *this=Rotation{};
        if (old.count>sizeof(old.order) || old.count>AppCount) return;
        for (int i=0;i<old.count;i++) {
            order[i]=old.order[i];
            seconds[i]=old.seconds[i];
        }
        disabled[0]=old.disabled;
        if (!valid()) *this=Rotation{};
    }

    void restore(const uint8_t *oldOrder,const uint8_t *oldSeconds) {
        Rotation defaults;
        if (tag!=magic) {
            *this=defaults;
            for (int i=0;i<legacyApps;i++) {
                order[i]=oldOrder[i];
                duration(i,oldSeconds[i]);
            }
        } else if (count<=AppCount) {
            for (int i=count;i<AppCount;i++) {
                order[i]=i;
                duration(i,defaults.seconds[i]);
            }
            count=AppCount;
        }
        if (count!=AppCount || !valid()) *this=defaults;
    }

    template<class Ready>
    AppId next(AppId active,int direction,Ready ready,bool stayIfWaiting=false) const {
        int start=0;
        while (start<AppCount && order[start]!=active) ++start;
        int waiting=-1;
        for (int n=1;n<=AppCount;++n) {
            int id=order[(start+AppCount+direction*n)%AppCount];
            if (!enabled(id)) continue;
            if (ready(id)) return AppId(id);
            if (waiting<0) waiting=id;
        }
        // With no fresh feeds, wait on an enabled screen, even if the clock is off.
        return stayIfWaiting && enabled(active) ? active : AppId(waiting);
    }
};
}
