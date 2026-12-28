#include "app_state.h"
#include "weather.h"
#include "local_apps.h"
#include "settings.h"
#include "display.h"
#include "log.h"
#include <EEPROM.h>

namespace apps {
Settings prefs;
RadioTrace wifiTrace;
// Only the original nine apps receive cards. Local screens share a blank one.
Card cards[Calendar], notification;
static Card blank;
Desk desk;
static uint32_t pinStart;
static bool pinVisible;
static AppId active = Clock, trialApp = Clock;
static int trial = -1;
static bool trialForecast;
static uint32_t trialStart;
AppId visibleApp() { return trial>=0?trialApp:active; }
bool dirty = true;
const char *forecastState = "Waiting for clock";
static uint32_t switchedAt, manualUntil, nextWeather, nextFrame;
static bool manual,held,standby;
static int overrideLevel;
static uint32_t animationStart;
static int contrast = -1;
static FocusTimer focus;
static Stopwatch watch;
static bool clockReady;
static Card queue[notificationSlots];

int idFor(const char *name) {
    if (name) for (int i=0; i<AppCount; ++i) if (!strcmp(name, names[i])) return i;
    return -1;
}

static bool live(Card &c) {
    if (c.ttl && millis() - c.received >= c.ttl) c.ttl = 0;
    return c.ttl != 0;
}

bool fresh(int id) {
    if (id==Calendar || id==Countdown || id==WorldClock || id==OrbitUTC || id==YearGrid) return clockReady;
    if (id==Aquarium || id==VectorDrive || id==Colony || id==Reactor) return true;
    if (id==OfficeHours || id==BinaryClock || id==Hourglass) return clockReady;
    if (id==ThermalRange || id==AirDesk) return cards[Weather].outlook && live(cards[Weather]);
    if (id>=DeskNote && id<=Meeting) return desk.ready(AppId(id));
    if (id==Workday || id==WeekInfo || id==Epoch) return clockReady;
    if (id==DryWindow) {
        auto &c=cards[Weather];
        return clockReady && c.outlook && live(c) && c.outlook->dry(time(nullptr))>=0;
    }
    if (id>=NightExpress && id<AppCount) return true;
    if (id==Chrono) return watch.running || watch.saved;
    if (id==Hourly || id==RainMatrix) {
        auto &c=cards[Weather];
        if (!clockReady || !c.outlook || !live(c)) return false;
        int start=c.outlook->upcoming(time(nullptr));
        return start>=0 && (id==Hourly || c.outlook->rainPeak(start)>=0);
    }
    if (id==Focus) return focus.left!=0;
    if (id==Daylight) {
        const auto *f=cards[Weather].outlook;
        return f && live(cards[Weather]) && f->sunrise && f->sunset>f->sunrise;
    }
    return id==Clock || id==NetworkStatus || id==PicoHealth || (id>=0 && id<Calendar && live(cards[id]));
}

static void nextApp(int direction=1,bool stayIfWaiting=false) {
    AppId next=prefs.rotation.next(active,direction,fresh,stayIfWaiting);
    if (stayIfWaiting && next==active) return;
    active=next;
    switchedAt=animationStart=millis();
    dirty=true;
}

bool select(const char *name) {
    if (!strcmp(name,"dismiss")) {
        notification={};
        dirty=true;
    } else if (!strcmp(name,"next") || !strcmp(name,"previous")) {
        trial=-1;
        manual=held=false;
        nextApp(*name=='n'?1:-1);
    } else {
        int id=idFor(name);
        if (id<0) return false;
        trial=-1;
        held=false;
        active=AppId(id);
        animationStart=millis();
        switchedAt=millis();
        manualUntil=switchedAt+20000;
        dirty=manual=true;
    }
    return true;
}

void timeDefaults(Settings &s) {
    s.timeTag=0;
    strcpy(s.ntp,config::NTP_SERVER);
    strcpy(s.fallback,config::NTP_FALLBACK);
    strcpy(s.zone,config::TZ);
}

void syncTime() {
    setenv("TZ",prefs.zone,1);
    tzset();
    sntp_stop();
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0,prefs.ntp);
    sntp_setservername(1,prefs.fallback);
    sntp_init();
    logEvent("NTP  Sync via %s or %s",prefs.ntp,prefs.fallback);
}

void deviceState(JsonObject out) {
    out["screen"]=names[visibleApp()];
    out["watchMs"]=watch.elapsed(millis());
    out["watchRunning"]=watch.running;
    out["lapMs"]=watch.lap;
    out["laps"]=watch.laps;
    out["focusMs"]=focus.remaining(millis());
    out["focusPaused"]=focus.paused;
    auto timers=out.createNestedArray("timerMs");
    for (const auto &timer:desk.timers) timers.add(timer.left(millis()));
    out["face"]=prefs.face;
    out["visualiser"]=prefs.visualiser;
    out["trial"]=trial;
    out["outlook"]=cards[Weather].outlook!=nullptr && fresh(Weather);
    out["trialForecast"]=trial>=0 && trialForecast;
    out["standby"]=standby;
    out["held"]=held && trial<0;
    out["preview"]=manual || trial>=0;
    out["brightness"]=contrast<0?int(prefs.bright):contrast;
    out["override"]=overrideLevel;
    unsigned waiting=0;
    for (auto &entry:queue) if (live(entry)) ++waiting;
    out["queued"]=waiting;
    uint32_t duration=manual?20000u:prefs.rotation.seconds[active]*1000u;
    uint32_t elapsed=millis()-switchedAt;
    if (notification.ttl) {
        duration=notification.ttl;
        elapsed=millis()-notification.received;
    } else if (trial>=0) {
        duration=20000;
        elapsed=millis()-trialStart;
    } else if (held) duration=0;
    out["duration"]=duration;
    out["remaining"]=duration>elapsed?duration-elapsed:0;
}

bool control(const char *action,const char *app,int value) {
    if (!strcmp(action,"watchStart") || !strcmp(action,"focusStart")) {
        AppId timer=action[0]=='w'?Chrono:Focus;
        bool started=timer==Chrono ? watch.start(millis()) : focus.start(value,millis());
        if (!started) return false;
        if (!held && !manual && trial<0 && prefs.rotation.enabled(timer)) {
            active=timer;
            switchedAt=animationStart=millis();
        }
    } else if (!strcmp(action,"watchStop")) {
        if (!watch.stop(millis())) return false;
    } else if (!strcmp(action,"watchLap")) {
        if (!watch.split(millis())) return false;
    } else if (!strcmp(action,"watchReset")) {
        if (watch.running) return false;
        watch={};
    } else if (!strcmp(action,"focusPause") || !strcmp(action,"focusResume")) {
        if (!focus.pause(!strcmp(action,"focusPause"),millis())) return false;
    } else if (!strcmp(action,"focusCancel")) {
        focus={};
    } else if (!strcmp(action,"tryTheme")) {
        bool forecast=!strcmp(app,"forecast");
        int id=forecast?int(Weather):idFor(app);
        if (forecast && !cards[Weather].outlook) return false;
        if (standby || value<0 || value>=(id==Media?int(VisualiserCount):int(ThemeCount)) ||
            (id!=Clock && id!=NetworkStatus && id!=Weather && id!=Limits && id!=Media) || !fresh(id)) return false;
        trialForecast=forecast;
        trial=value;
        trialApp=AppId(id);
        trialStart=millis();
    } else if (!strcmp(action,"endTrial")) trial=-1;
    else if (!strcmp(action,"hold")) {
        if (*app && (idFor(app)<0 || !select(app))) return false;
        if (trial>=0) { active=trialApp; trial=-1; }
        pinStart=millis();
        pinVisible=true;
        held=true;
        manual=false;
    } else if (!strcmp(action,"resume")) {
        trial=-1;
        held=manual=false;
        switchedAt=animationStart=millis();
    } else if (!strcmp(action,"standby")) { standby=true; trial=-1; }
    else if (!strcmp(action,"wake")) standby=false;
    else if (!strcmp(action,"brightness")) {
        if (value<0 || value>255) return false;
        overrideLevel=value;
    } else if (!strcmp(action,"clearAlerts")) {
        notification={};
        for (auto &c:queue) c.ttl=0;
    } else if (!strcmp(action,"refresh")) {
        if (!prefs.autoWeather) return false;
        nextWeather=millis();
        forecastState="Refreshing";
    } else if (!strcmp(action,"reconnect")) brokerClose();
    else if (!strcmp(action,"sync")) syncTime();
    else return false;
    dirty=true;
    return true;
}

template<size_t N> static bool textField(char (&out)[N], const char *value) {
    if (!value || !*value) return false;
    size_t k=0;
    for (auto p=(const unsigned char*)value; *p && k<N-1; ++p) {
        if (*p>=128 && *p<192) continue;
        out[k++]=*p>=32 && *p<=126 ? *p : '?';
    }
    out[k]=0;
    return k!=0;
}

static bool number(JsonVariantConst field, int limit=100) {
    return field.is<float>() && field.as<float>()>=0 && field.as<float>()<=limit;
}

static void usageLabel(char *dest,JsonVariantConst v) {
    constexpr size_t size=10;
    if (v.is<float>() && v.as<float>()>=1e9f && v.as<float>()<1e12f) {
        unsigned long h=(unsigned long)(v.as<float>()/1e7f+0.5f);
        snprintf(dest,size,"%lu.%02luB",h/100,h%100);
        return;
    }
    if (!v.is<unsigned long>()) { strcpy(dest,"--"); return; }
    unsigned long tokens=v.as<unsigned long>();
    if (tokens<10000) { snprintf(dest,size,"%lu",tokens); return; }
    const unsigned long divisor=tokens>=1000000?1000000:1000;
    const char suffix=divisor==1000?'k':'M';
    const unsigned long unit=divisor/100;
    unsigned long hundredths=tokens/unit + (tokens%unit>=unit/2);
    snprintf(dest,size,"%lu.%02lu%c",hundredths/100,hundredths%100,suffix);
}

static void percent(char *dest,JsonVariantConst n) {
    if (number(n,999)) snprintf(dest,10,"%d%%",n.as<int>());
    else strcpy(dest,"--");
}

// Format each column once when the minute update arrives.
static bool usageCard(Card &c, JsonObjectConst d, bool quota) {
    const char *keys[]={"claude","fable","codex"};
    char *rows[]={c.title,c.value,c.detail};
    bool any=false;
    for (int i=0;i<3;++i) {
        auto key=keys[i];
        char a[10],b[10],z[10];
        if (quota) {
            auto scale=[](JsonVariantConst n) { return number(n,999)?std::min(100,n.as<int>()):-1; };
            c.bars[i]=scale(d[key]["week"]);
            c.shortBars[i]=scale(d[key]["h5"]);
            percent(a,d[key]["h5"]);
            percent(b,d[key]["week"]);
            if (!textField(z,d[key]["reset"])) strcpy(z,"--");
        } else {
            auto week=d["d7"][key];
            c.bars[i]=-1;
            if (week.is<float>() && week.as<float>()>0 && d[key].is<float>()) {
                float ratio=100.0f*d[key].as<float>()/week.as<float>();
                if (ratio>=0 && ratio<=100.01f) c.bars[i]=ratio>0?std::max(1,int(ratio+0.5f)):0;
            }
            usageLabel(a,d["h5"][key]);
            usageLabel(b,d[key]);
            usageLabel(z,d["d7"][key]);
        }
        if (a[0]!='-' || b[0]!='-' || z[0]!='-') any=true;
        snprintf(rows[i],40,"%9s%9s%10s",a,b,z);
    }
    return any;
}

static bool enqueue(Card c) {
    if (!prefs.alerts || c.level<prefs.minPriority) return true;
    // Priority pre-empts lower messages. Queue entries expire even while waiting.
    dirty=true;
    if (!live(notification)) { notification=c; return true; }
    if (c.level>notification.level) std::swap(c, notification);
    Card *lowest=&queue[0];
    for (auto &entry:queue) {
        if (!live(entry)) { entry=c; return true; }
        if (entry.level<lowest->level) lowest=&entry;
    }
    if (lowest->level>=c.level) return false;
    *lowest=c;
    return true;
}

static void pollAlerts() {
    if (!prefs.alerts) {
        notification={};
        for (auto &c:queue) c.ttl=0;
        return;
    }
    if (live(notification) && notification.level>=prefs.minPriority) return;
    if (notification.title[0]) { notification={}; dirty=true; }
    Card *best=nullptr;
    for (auto &c:queue) {
        if (!live(c) || c.level<prefs.minPriority) continue;
        if (!best || c.level>best->level ||
            (c.level==best->level && millis()-c.received>millis()-best->received)) best=&c;
    }
    if (best) { notification=*best; best->ttl=0; dirty=true; }
}

bool ingest(const char *topic, JsonObjectConst d) {
    if (!topic || d.isNull()) return false;
    Card c{};
    c.received=millis();
    int id=idFor(topic);
    if (!strcmp(topic,"notify")) {
        if (!textField(c.value,d["message"])) return false;
        textField(c.title,d["title"] | "Notification");
        textField(c.detail,d["detail"] | "");
        int duration=d["duration"] | 10;
        c.level=d["priority"] | 1;
        if (duration<2 || duration>300 || c.level<0 || c.level>3) return false;
        c.ttl=duration*1000;
        return enqueue(c);
    }
    if (id<=Clock || id>=Calendar) return false;
    if (d["clear"] | false) { cards[id]={}; dirty=true; return true; }
    int ttl=d["ttl"] | (id==Weather?3600:180);
    if (ttl<5 || ttl>86400) return false;
    c.ttl=ttl*1000;
    switch(id) {
    case Home:
        if (!textField(c.title,d["title"]) || !textField(c.value,d["value"])) return false;
        textField(c.detail,d["detail"] | "Home Assistant");
        break;
    case NetworkStatus:
        if (!number(d["clients"],99999) || !d["online"].is<bool>()) return false;
        c.level=d["clients"].as<int>();
        c.second=d["online"].as<bool>();
        textField(c.detail,d["traffic"] | "");
        break;
    case Weather:
        if (!d["temperature"].is<float>() || fabs(d["temperature"].as<float>())>150 ||
            !textField(c.detail,d["condition"]) || !number(d["rain"])) return false;
        textField(c.title,d["place"] | prefs.place);
        setTemperature(c,d["temperature"].as<float>());
        c.level=d["rain"].as<int>();
        c.second=d["code"] | 3;
        break;
    case Media:
        if (!textField(c.title,d["title"]) || !number(d["duration"],86400) ||
            !number(d["position"],86400)) return false;
        textField(c.detail,d["artist"] | "Unknown artist");
        c.level=d["position"].as<int>();
        c.second=d["duration"].as<int>();
        c.moving=d["playing"] | true;
        if (c.second && c.level>c.second) return false;
        break;
    case Energy:
        if (!number(d["solar"],999999) || !number(d["load"],999999) || !number(d["battery"])) return false;
        c.level=d["solar"].as<int>(); c.second=d["load"].as<int>(); c.third=d["battery"].as<int>();
        break;
    case Usage:
    case Limits:
        if (!usageCard(c,d,id==Limits)) return false;
        break;
    case ServerStats:
        if (!number(d["cpu"]) || !number(d["ram"]) || !number(d["disk"])) return false;
        c.level=d["cpu"].as<int>(); c.second=d["ram"].as<int>(); c.third=d["disk"].as<int>();
        textField(c.title,d["name"] | "Server");
        textField(c.detail,d["docker"] | "");
        if (d.containsKey("temperature")) {
            if (!number(d["temperature"],200)) return false;
            snprintf(c.value,sizeof(c.value),"%dC",d["temperature"].as<int>());
        }
        break;
    default: return false;
    }
    cards[id]=c;
    dirty=true;
    return true;
}

void tick(const char *clock, const char *date, const char *ip, int rssi, bool synced, bool draw) {
    using namespace std;
    if (!draw) return;
    static LoopStats loops;
    loops.sample(millis());
    clockReady=synced;
    uint32_t now=millis();
    if (watch.running && watch.elapsed(now)>=3600000000u) {
        watch.stop(now);
        watch.saved=3599999999u;
    }
    if (focus.finish(now)) {
        Card done{};
        strcpy(done.title,"FOCUS TIMER");
        strcpy(done.value,"Session complete");
        strcpy(done.detail,"Time for a break");
        done.received=now;
        done.ttl=10000;
        done.level=1;
        enqueue(done);
        dirty=true;
    }
    for (int i=0;i<4;i++) if (desk.finish(i,now)) {
        Card done{};
        strcpy(done.title,i==3?"INTERVALS":"KITCHEN");
        if (i==3) strcpy(done.value,"All rounds complete");
        else snprintf(done.value,sizeof(done.value),"Timer %c finished",'A'+i);
        done.received=now; done.ttl=10000; done.level=1;
        enqueue(done);
        dirty=true;
    }
    pollAlerts();
    // Trials overlay the regular rotation and never overwrite a pinned selection.
    if (trial>=0 && now-trialStart>=20000) { trial=-1; dirty=true; }
    if (manual && int32_t(now-manualUntil)>=0) { manual=false; nextApp(); now=millis(); }
    if (!manual && !held) {
        if (!prefs.rotation.enabled(active) || now-switchedAt>=prefs.rotation.seconds[active]*1000u) nextApp();
        else if ((dirty || int32_t(now-nextFrame)>=0) && !fresh(active)) nextApp(1,true);
    }
    bool alert=notification.ttl!=0;
    if (dirty || int32_t(now-nextFrame)>=0) {
        int hour=atoi(clock);
        bool night=synced && (prefs.from<prefs.to ? hour>=prefs.from && hour<prefs.to :
                              prefs.from>prefs.to && (hour>=prefs.from || hour<prefs.to));
        int level=overrideLevel?overrideLevel:(night?prefs.dim:prefs.bright);
        displayStandby(standby);
        if (!standby && level!=contrast) { appBrightness(level); contrast=level; }
        AppId visible=visibleApp();
        unsigned face=trial>=0 && visible!=Media?trial:prefs.face;
        bool forecastApp=visible==Daylight || visible==Hourly || visible==RainMatrix ||
                         visible==AirDesk || visible==ThermalRange || visible==DryWindow;
        auto &c=alert?notification:forecastApp?cards[Weather]:visible<Calendar?cards[visible]:blank;
        live(c);
        now=millis();
        bool motion=visible==Aquarium || visible==VectorDrive || visible==OrbitUTC ||
                    visible==RainMatrix || visible==Colony || visible==Reactor ||
                    visible==NightExpress || visible==Tesseract || visible==AirDesk ||
                    visible==Maze || visible==SignalLab || visible==StarJump || visible==Hourglass || visible==BrokerTraffic ||
                    visible>=Skyline;
        bool animate=prefs.animate && (visible==NetworkStatus || visible==Media || visible==Weather || alert ||
                                        visible==Home || motion || (visible==Clock && face==Alpine));
        uint32_t start=alert?c.received:(trial>=0?trialStart:animationStart);
        Screen frame={visible,&c,clock,date,ip,rssi,face,animate?(now-start)/250:0,now-c.received,alert};
        if (visible==NetworkStatus || visible==LinkStats) frame.radio=&wifiTrace;
        frame.sceneMs=now-start;
        frame.visualiser=trial>=0 && visible==Media?trial:prefs.visualiser;
        if (!held || now-pinStart>=4000) pinVisible=false;
        frame.held=pinVisible && trial<0 && !alert;
        frame.pinMs=now-pinStart;
        if (!alert && (motion || visible==Media) && animate) frame.tick=(visible==Aquarium?now:frame.sceneMs)/100;
        if (visible==Maze && animate) ++frame.tick;
        if (visible==Weather && !alert && c.outlook) {
            // Split each rotation equally. While held, cycle independently of icon animation.
            uint32_t half=(held || manual)?6000u:prefs.rotation.seconds[Weather]*500u;
            frame.forecast=trial>=0 ? trialForecast :
                prefs.weatherView==2 || (prefs.weatherView==0 && half && ((now-start)/half)%2);
        }
        LocalReadings local;
        if (!alert && visible>=Calendar) {
            time_t epoch=time(nullptr);
            if (synced) {
                local.epoch=epoch;
                localtime_r(&epoch,&local.local);
            }
            local.uptime=time_us_64()/1000000;
            local.freeHeap=rp2040.getFreeHeap();
            local.totalHeap=rp2040.getTotalHeap();
            local.broker=brokerState;
            local.nowMs=now;
            local.desk=&desk;
            local.loops=&loops;
            local.traffic=&traffic;
            local.focusTotal=focus.duration;
            local.focusLeft=focus.remaining(now);
            local.paused=focus.paused;
            local.extras=&prefs.extras;
            local.world=&prefs.world;
            local.target=prefs.extras.target;
            if (visible==Countdown && synced && !local.target) {
                tm first{};
                first.tm_year=local.local.tm_year+1;
                first.tm_mday=1;
                first.tm_isdst=-1;
                local.target=mktime(&first);
            }
            local.elapsed=watch.elapsed(now);
            local.running=watch.running;
            local.laps=watch.laps;
            local.lap=watch.lap;
            frame.local=&local;
        }
        if (!standby) displayApp(frame);
        bool visualising=visible==Media && c.ttl && c.moving && frame.visualiser!=TextOnly;
        bool fast=!alert && (((motion || visualising) && animate) || (visible==Chrono && watch.running));
        bool fading=frame.held && frame.pinMs>=2800;
        nextFrame=now+(!alert && visible==BeatGuide && desk.bpm?40:fast || fading?100:animate?250:500);
        dirty=false;
    }
    brokerLoop(rssi);
    if (prefs.autoWeather && synced && !alert &&
        now>15000 && int32_t(now-nextWeather)>=0) {
        bool ok=fetchWeather(prefs.lat,prefs.lon,prefs.place,cards[Weather]);
        nextWeather=millis()+(ok?900000:180000);
        forecastState=ok?"Open-Meteo updated":"Weather unavailable. Retrying";
        logEvent("Weather  %s",forecastState);
        dirty=true;
    }
}

void changed(bool weather) {
    if (weather) {
        cards[Weather]={};
        nextWeather=millis();
        forecastState=prefs.autoWeather?"Waiting for refresh":"External feed";
    }
    dirty=true;
}
}

void appsBegin(WebServer &server, bool (*onLan)()) {
    using namespace apps;
    static_assert(sizeof(prefs)+256<=4096);
    prefs.lat=atof(config::WEATHER_LAT);
    prefs.lon=atof(config::WEATHER_LON);
    static_assert(sizeof(config::WEATHER_PLACE)<=sizeof(prefs.place));
    strcpy(prefs.place,config::WEATHER_PLACE);
    Settings stored;
    EEPROM.get(256,stored);
    // The first nine slots keep their original layout for upgrades from v3.
    if (stored.tag==version && !stored.host[63] && !stored.user[63] &&
        !stored.password[95] && !stored.place[26]) {
        if (stored.rotation.tag!=Rotation::magic) stored.extras=Extras{};
        if (stored.rotation.tag==0x524f5402) {
            constexpr int offset=256+offsetof(Settings,rotation);
            static_assert(alignof(Rotation)==alignof(RotationV2));
            RotationV2 old;
            EEPROM.get(offset,old);
            EEPROM.get(offset+sizeof(old),stored.extras);
            stored.rotation.upgrade(old);
        } else if (stored.rotation.tag==0x524f5401) {
            RotationV1 old;
            EEPROM.get(256+offsetof(Settings,rotation),old);
            stored.rotation.upgrade(old);
        } else stored.rotation.restore(stored.oldOrder,stored.oldSeconds);
        if (!stored.extras.valid()) stored.extras=Extras{};
        stored.world.restore(stored.extras);
        prefs=stored;
    }
    if (prefs.weatherView>2) prefs.weatherView=0;
    if (prefs.mediaTag!=Settings::mediaVersion || prefs.visualiser>=VisualiserCount) {
        prefs.mediaTag=Settings::mediaVersion;
        prefs.visualiser=SpectrumBars;
    }
    if (prefs.face>=ThemeCount) prefs.face=Classic;
    if (!prefs.overrideBroker) brokerDefaults(prefs);
    if (prefs.timeTag!=version || prefs.zone[100] || prefs.ntp[100] || prefs.fallback[100])
        timeDefaults(prefs);
    if (!prefs.autoWeather) forecastState="External feed";
    active=AppId(prefs.rotation.order[0]);
    routes(server, onLan);
    logEvent("Apps  Rotation ready");
}

void appsPause() { displayStandby(false); apps::brokerClose(); }

void appsLoop(const char *clock, const char *date, const char *ip, int rssi, bool synced, bool draw) {
    apps::tick(clock,date,ip,rssi,synced,draw);
}
