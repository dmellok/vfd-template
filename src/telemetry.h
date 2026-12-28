#pragma once
#include <stdint.h>

// Only counts are retained. No topic strings or message bodies.
struct TrafficStats {
    uint32_t received=0, published=0, lastRx=0, lastTx=0;
    void inbound(uint32_t now) { ++received; lastRx=now; }
    void outbound(uint32_t now) { ++published; lastTx=now; }
};

struct LoopStats {
    static constexpr int length=40;
    uint16_t rates[length]{};
    uint32_t start=0, last=0, gap=0, peak=0;
    unsigned calls=0, count=0;
    bool started=false;
    void sample(uint32_t now) {
        if (!started) {
            started=true;
            last=start=now;
            return;
        }
        if (now-last>gap) gap=now-last;
        last=now;
        ++calls;
        if (now-start<1000) return;
        for (int i=1;i<length;i++) rates[i-1]=rates[i];
        rates[length-1]=calls*1000u/(now-start);
        if (count<length) ++count;
        peak=gap;
        start=now;
        gap=calls=0;
    }
};
