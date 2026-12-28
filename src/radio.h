#pragma once
#include <stdint.h>

// One slot per second, oldest first. Zero is a gap, never a 0 dBm reading.
struct RadioTrace {
    static constexpr int length=60;
    int8_t samples[length]{};
    uint32_t last=0;
    bool started=false;

    void sample(uint32_t second,int rssi) {
        uint32_t elapsed=started?second-last:length;
        int shift=elapsed>=length?length:int(elapsed);
        for (int i=0;i<length-shift;i++) samples[i]=samples[i+shift];
        for (int i=length-shift;i<length;i++) samples[i]=0;
        samples[length-1]=(rssi<0 && rssi>=-127)?int8_t(rssi):0;
        last=second;
        started=true;
    }

    struct Range { int low=0, high=0, count=0; };
    Range range() const {
        Range r;
        for (int v:samples) if (v) {
            if (!r.count || v<r.low) r.low=v;
            if (!r.count || v>r.high) r.high=v;
            ++r.count;
        }
        return r;
    }
};

inline const char *signalRating(int rssi) {
    if (rssi>=0 || rssi<-127) return "Waiting";
    return rssi>=-55?"Strong":rssi>=-67?"Good":rssi>=-75?"Fair":"Weak";
}
