#pragma once
#include <stdint.h>
#include <time.h>
#include "extras.h"
#include "telemetry.h"
#include "desk.h"

struct FocusTimer {
    uint32_t duration=0, left=0, started=0;
    bool paused=false;

    uint32_t remaining(uint32_t now) const {
        if (paused) return left;
        uint32_t elapsed=now-started;
        return elapsed<left ? left-elapsed : 0;
    }
    bool start(int minutes,uint32_t now) {
        if (minutes<1 || minutes>180 || left) return false;
        duration=left=minutes*60000u;
        started=now;
        return true;
    }
    bool pause(bool stop,uint32_t now) {
        if (paused==stop || !remaining(now)) return false;
        left=remaining(now);
        started=now;
        paused=stop;
        return true;
    }
    bool finish(uint32_t now) {
        if (!left || remaining(now)) return false;
        left=0;
        return true;
    }
};

struct LocalReadings {
    tm local{};
    uint32_t epoch=0, uptime=0;
    int freeHeap=0, totalHeap=0;
    const char *broker="";
    uint32_t focusTotal=0, focusLeft=0;
    bool paused=false;
    const Extras *extras=nullptr;
    const WorldClocks *world=nullptr;
    uint32_t target=0, elapsed=0, lap=0, laps=0;
    bool running=false;
    uint32_t nowMs=0;
    const Desk *desk=nullptr;
    const LoopStats *loops=nullptr;
    const TrafficStats *traffic=nullptr;
};

inline bool leapYear(int y) {
    return y%4==0 && (y%100!=0 || y%400==0);
}
inline int monthLength(const tm &date) {
    static constexpr int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return lengths[date.tm_mon]+(date.tm_mon==1 && leapYear(date.tm_year+1900));
}
