#pragma once
#include "apps.h"

// Session tools stay in RAM. Counters and beating clocks never write to flash.
struct DeskTimer {
    uint32_t start=0, duration=0;
    uint32_t left(uint32_t now) const {
        uint32_t passed=now-start;
        return passed<duration?duration-passed:0;
    }
};

struct Desk {
    char note[3][41]{}, tasks[3][37]{};
    int checks=0, count=0, score[2]{};
    bool counting=false, playing=false;
    int work=30, rest=15, rounds=8, bpm=0;
    uint32_t beatStart=0, meeting=0;
    int from=540,to=1020;
    DeskTimer timers[4]{};  // A, B, C and interval session
    char source[23]{}, result[23]{};

    bool ready(AppId app) const {
        switch(app) {
        case DeskNote: return note[0][0];
        case Checklist: return tasks[0][0];
        case Tally: return counting;
        case Scoreboard: return playing;
        case Intervals: return timers[3].duration;
        case BeatGuide: return bpm;
        case Kitchen: return timers[0].duration || timers[1].duration || timers[2].duration;
        case UnitConvert: return source[0];
        case Meeting: return meeting;
        default: return false;
        }
    }
    bool finish(int i,uint32_t now) {
        if (!timers[i].duration || timers[i].left(now)) return false;
        timers[i].duration=0;
        return true;
    }
    void startRounds(uint32_t now) {
        timers[3]={now,uint32_t((work+rest)*rounds-rest)*1000};
    }
};
