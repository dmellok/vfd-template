#pragma once
#include "apps.h"
struct Daily {
    int8_t high, low, code, rain;
};

struct Hour {
    uint32_t at;
    int8_t temp, rain, code;
    bool night;
};
struct Outlook {
    Daily days[6];  // Today and the following five local calendar days
    uint8_t weekday; // Sunday = 0
    int feels, humidity, wind;
    bool night;
    uint32_t sunrise=0, sunset=0, nextRise=0, nextSet=0;
    int offset=0;
    Hour hours[10]{};
    int rainPeak(int start) const {
        if (start<0 || start>4) return -1;
        int peak=-1;
        for (int i=start;i<start+6;i++) if (hours[i].rain>peak) peak=hours[i].rain;
        return peak;
    }
    // Pick the pair with the smallest worst hourly risk, breaking ties by sum then time.
    int dry(uint32_t now) const {
        int start=upcoming(now+3599),best=-1,score=30000;
        if (start<0) return -1;
        for (int i=start;i<start+5;i++) {
            int a=hours[i].rain,b=hours[i+1].rain;
            if (a<0 || b<0) continue;
            int risk=(a>b?a:b)*201+a+b;
            if (risk<score) { score=risk; best=i; }
        }
        return best;
    }
    int upcoming(uint32_t now) const {
        for (int i=0;i<=4;i++)
            if (hours[i].at>now && hours[i+5].at==hours[i].at+5*3600) return i;
        return -1;
    }
};

bool fetchWeather(float latitude, float longitude, const char *place, Card &out);

void setTemperature(Card &card, float temperature);
