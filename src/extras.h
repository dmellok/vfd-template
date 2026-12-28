#pragma once
#include <stdint.h>
#include <time.h>

#include <string.h>
#include "world_data.h"

constexpr int cityCount=sizeof(cities)/sizeof(*cities);

struct Extras {
    uint32_t target=0; // Unix seconds, or zero for local New Year
    char event[29]="New Year";
    uint8_t zones[4]={0,1,2,3};
    bool valid() const {
        if (event[28] || !event[0] || (target && (target<1704067200u || target>2145916799u))) return false;
        for (const char *p=event;*p;p++) if (*p<32 || *p>126) return false;
        uint32_t seen=0;
        for (auto id:zones) {
            if (id>=18 || (seen & (1u<<id))) return false;
            seen|=1u<<id;
        }
        return true;
    }
};

static_assert(sizeof(Extras)==40,"Keep the original EEPROM layout for upgrades");

struct WorldClocks {
    static constexpr uint32_t version=0x57434c01;
    uint32_t tag=version;
    uint16_t zones[4]={0,1,2,3};
    char labels[4][13]={};  // Optional 12-cell names for towns sharing an IANA zone.

    const char *name(int i) const {
        return *labels[i]?labels[i]:cities[zones[i]].name;
    }
    bool valid() const {
        if (tag!=version) return false;
        for (int i=0;i<4;i++) {
            if (zones[i]>=cityCount || labels[i][12]) return false;
            for (auto p=labels[i];*p;p++) if (*p<32 || *p>126) return false;
            for (int j=0;j<i;j++)
                if (zones[i]==zones[j] && !strcmp(name(i),name(j))) return false;
        }
        return true;
    }
    void restore(const Extras &legacy) {
        if (valid()) return;
        *this=WorldClocks{};
        for (int i=0;i<4;i++) zones[i]=legacy.zones[i];
    }
};

// Look up the most recent transition in UTC. No changes to the Pico's local TZ.
inline int cityOffset(const City &city,uint32_t epoch) {
    uint32_t minute=epoch/60;
    int lo=city.first,hi=lo+city.count;
    while (hi-lo>1) {
        int mid=(lo+hi)/2;
        if (changes[mid].minute<=minute) lo=mid;
        else hi=mid;
    }
    return changes[lo].offset;
}

struct Stopwatch {
    uint32_t started=0, saved=0, lastSplit=0, lap=0, laps=0;
    bool running=false;
    uint32_t elapsed(uint32_t now) const { return saved+(running?now-started:0); }
    bool start(uint32_t now) {
        if (running) return false;
        started=now;
        running=true;
        return true;
    }
    bool stop(uint32_t now) {
        if (!running) return false;
        saved=elapsed(now);
        running=false;
        return true;
    }
    bool split(uint32_t now) {
        if (!running) return false;
        lap=elapsed(now)-lastSplit;
        lastSplit+=lap;
        ++laps;
        return true;
    }
};
