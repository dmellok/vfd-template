#pragma once
#include <ArduinoJson.h>
#include "rotation.h"
#include "extras.h"
#include "telemetry.h"
#include "desk.h"


namespace apps {
constexpr int notificationSlots = 5;
constexpr uint32_t version = 0x56464103;
constexpr char base[] = "vfdash";
constexpr const char *names[] = {"clock","network","weather","home","media","energy","server","usage","limits","calendar","daylight","focus","pico","world","hourly","countdown","stopwatch","aquarium",
                                 "drive","orbit","rain","colony","year","reactor",
                                 "express","thermal","office","tesseract","air","maze","binary","scope","pulse","jump","traffic","sand",
             "note","list","tally","score","rounds","beat","kitchen",
             "convert","meeting","dry","shift","week","epoch","link",
             "skyline","dunes","sparks","helix","spiral","code","flock",
             "ribbon","tunnel","orrery","snow","spiro","lava","sail"};
static_assert(sizeof(names)/sizeof(*names)==AppCount);
struct Settings {
    uint32_t tag = version;
    uint8_t oldOrder[legacyApps] = {0,1,2,3,4,5,6,7,8};
    uint8_t oldSeconds[legacyApps] = {25,8,12,10,12,10,10,12,12};
    uint8_t face = 1, bright = 128, dim = 38, from = 22, to = 7, minPriority = 0;
    bool animate = true, autoWeather = true, alerts = true;
    float lat = 0, lon = 0;
    char place[27] = {};
    bool overrideBroker = false;
    uint16_t port = 1883;
    char host[64] = {}, user[64] = {}, password[96] = {};
    // Appended to the original settings so previous rotation and credentials survive OTA.
    uint32_t timeTag = 0;
    char zone[101] = {}, ntp[101] = {}, fallback[101] = {};
    uint8_t weatherView = 0; // Both pages, current only, or forecast only
    Rotation rotation;
    Extras extras;
    // Append only. A missing tag in earlier EEPROM images selects the default.
    static constexpr uint32_t mediaVersion=0x56495301;
    uint32_t mediaTag=mediaVersion;
    uint8_t visualiser=SpectrumBars;
    WorldClocks world;
};
extern Settings prefs;
extern RadioTrace wifiTrace;
extern TrafficStats traffic;
extern Desk desk;
extern Card cards[Calendar];
extern Card notification;
AppId visibleApp();
extern bool dirty;
extern const char *brokerState;
extern const char *forecastState;
int idFor(const char *name);
bool fresh(int id);
bool ingest(const char *topic, JsonObjectConst data);
bool select(const char *name);
void deviceState(JsonObject out);
bool control(const char *action, const char *app, int value);
void timeDefaults(Settings &s);
void syncTime();
void brokerLoop(int rssi);
void brokerClose();
void brokerDefaults(Settings &s);
void routes(WebServer &server, bool (*onLan)());
}
