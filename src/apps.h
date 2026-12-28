#pragma once
#include <stdint.h>
#include "radio.h"

// Values are stored in EEPROM. Keep Classic and Cassette at their original indices.
enum Theme { Classic, Cassette, Station, Flip, Matrix, Alpine, ThemeCount };
enum Visualiser { SpectrumBars, PulseWave, TraceScope, HaloRing, Ridgelines, TextOnly, VisualiserCount };
constexpr unsigned frameBytes=256*7;
enum AppId { Clock, NetworkStatus, Weather, Home, Media, Energy, ServerStats, Usage, Limits, Calendar, Daylight, Focus, PicoHealth, WorldClock, Hourly, Countdown, Chrono, Aquarium,
             VectorDrive, OrbitUTC, RainMatrix, Colony, YearGrid, Reactor,
             NightExpress, ThermalRange, OfficeHours, Tesseract, AirDesk, Maze, BinaryClock,
             SignalLab, PicoPulse, StarJump, BrokerTraffic, Hourglass,
             DeskNote,Checklist,Tally,Scoreboard,Intervals,BeatGuide,Kitchen,
             UnitConvert,Meeting,DryWindow,Workday,WeekInfo,Epoch,LinkStats,
             Skyline,Dunes,Fireworks,Helix,Spiral,CodeRain,Flock,
             Ribbon,Tunnel,Orrery,Snow,Spiro,Lava,Sailing, AppCount };
void themeGallery(uint8_t *frames, AppId app, bool forecast=false);
struct Outlook;
struct Card {
    char title[64], value[80], detail[80];
    int level, second, third;
    uint32_t received, ttl;
    bool moving;
    int8_t bars[3], shortBars[3];  // -1 for unreported readings
    const Outlook *outlook;
};
struct LocalReadings;
struct Screen {
    AppId app;
    const Card *card;
    const char *clock, *date, *ip;
    int rssi;
    unsigned face, tick, age;
    bool alert;
    bool forecast = false;
    const LocalReadings *local = nullptr;
    const RadioTrace *radio = nullptr;
    uint32_t sceneMs = 0;
    bool held = false;
    uint32_t pinMs = 0;
    unsigned visualiser = SpectrumBars;
};
void displayApp(const Screen &screen);
void appBrightness(int level);
const uint8_t *displayPixels();

#ifdef ARDUINO
#include <WebServer.h>
void appsBegin(WebServer &server, bool (*onLan)());
void appsPause();
void appsLoop(const char *clock, const char *date, const char *ip, int rssi, bool synced, bool draw);
#endif
