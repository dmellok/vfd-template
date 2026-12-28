#include "app_state.h"
#include "display.h"
#include "settings.h"
#include <EEPROM.h>
#include <math.h>
#include <memory>
#include <new>

namespace apps {
void changed(bool weather);
static WebServer *http;
static bool (*lanRequest)();
static DynamicJsonDocument doc(6144);

static void reply(int code, const char *msg) {
    http->send(code,"text/plain",msg);
}

static void sendDoc() {
    String body;
    serializeJson(doc,body);
    http->sendHeader("Cache-Control","no-store");
    http->send(200,"application/json",body);
}

static void status() {
    deviceState(doc.to<JsonObject>());
    if (lanRequest()) {
        auto signal=doc.createNestedArray("signal");
        for (int v:wifiTrace.samples) {
            if (v) signal.add(v);
            else signal.add(nullptr);
        }
        doc["quality"]=signalRating(wifiTrace.samples[RadioTrace::length-1]);
    }
    doc["active"]=notification.ttl?"notify":names[visibleApp()];
    doc["mqtt"]=brokerState;
    doc["weather"]=forecastState;
    auto items=doc.createNestedObject("apps");
    for (int i=0;i<AppCount;++i) items[names[i]]=fresh(i);
    sendDoc();
}

static void configRead() {
    if (!lanRequest()) return reply(403,"Use the local VFDash console.");
    doc.clear();
    auto order=doc.createNestedArray("order");
    auto seconds=doc.createNestedObject("seconds");
    auto disabled=doc.createNestedArray("disabled");
    for (int i=0;i<AppCount;++i) {
        order.add(names[prefs.rotation.order[i]]);
        if (!prefs.rotation.enabled(i)) disabled.add(names[i]);
        seconds[names[i]]=prefs.rotation.seconds[i];
    }
    doc["zone"]=prefs.zone; doc["ntp"]=prefs.ntp; doc["fallback"]=prefs.fallback;
    doc["face"]=prefs.face; doc["bright"]=prefs.bright; doc["dim"]=prefs.dim;
    doc["from"]=prefs.from; doc["to"]=prefs.to; doc["minPriority"]=prefs.minPriority;
    doc["animate"]=prefs.animate; doc["alerts"]=prefs.alerts;
    auto zones=doc.createNestedArray("zones");
    for (auto id:prefs.world.zones) zones.add(id);
    auto labels=doc.createNestedArray("zoneLabels");
    for (const auto &name:prefs.world.labels) labels.add(name);
    // Already encoded in flash. Avoid hundreds of ArduinoJson nodes in RAM.
    doc["cities"]=serialized(cityNames);
    doc["event"]=prefs.extras.event;
    doc["target"]=prefs.extras.target;
    doc["weatherView"]=prefs.weatherView;
    doc["visualiser"]=prefs.visualiser;
    doc["autoWeather"]=prefs.autoWeather; doc["place"]=prefs.place;
    doc["lat"]=prefs.lat; doc["lon"]=prefs.lon;
    doc["host"]=prefs.host; doc["port"]=prefs.port; doc["user"]=prefs.user;
    doc["hasPassword"]=prefs.password[0]!=0;
    doc["overrideBroker"]=prefs.overrideBroker;
    sendDoc();
}

template<typename T> static bool integer(JsonVariantConst v, T &out, int lo, int hi) {
    if (v.isUnbound()) return true;
    if (!v.is<int>() || v.as<int>()<lo || v.as<int>()>hi) return false;
    out=v.as<int>();
    return true;
}

template<size_t N> static bool copyField(JsonVariantConst v, char (&out)[N]) {
    if (v.isUnbound()) return true;
    if (!v.is<const char*>() || strlen(v.as<const char*>())>=N) return false;
    memset(out,0,N);
    strcpy(out,v.as<const char*>());
    return true;
}

static bool update(Settings &s, JsonObjectConst d) {
    if (d.containsKey("zones")) {
        auto zones=d["zones"].as<JsonArrayConst>();
        if (zones.size()!=4) return false;
        auto labels=d["zoneLabels"].as<JsonArrayConst>();
        if (d.containsKey("zoneLabels") && labels.size()!=4) return false;
        for (int i=0;i<4;i++) {
            if (!integer(zones[i],s.world.zones[i],0,cityCount-1)) return false;
            s.world.labels[i][0]=0;
            if (labels.size() && !copyField(labels[i],s.world.labels[i])) return false;
        }
        if (!s.world.valid()) return false;
    } else if (d.containsKey("zoneLabels")) return false;
    if (!integer(d["target"],s.extras.target,0,2145916799) ||
        !copyField(d["event"],s.extras.event) || !s.extras.valid()) return false;
    if (!integer(d["weatherView"],s.weatherView,0,2) ||
        !integer(d["visualiser"],s.visualiser,0,VisualiserCount-1) ||
        !integer(d["bright"],s.bright,1,255) || !integer(d["dim"],s.dim,1,255) ||
        !integer(d["face"],s.face,0,ThemeCount-1) || !integer(d["from"],s.from,0,23) ||
        !integer(d["to"],s.to,0,23) || !integer(d["minPriority"],s.minPriority,0,3)) return false;
    if (d.containsKey("order")) {
        if (!d["order"].is<JsonArrayConst>() || d["order"].size()!=AppCount) return false;
        uint64_t seen=0;
        for (unsigned i=0;i<AppCount;++i) {
            int id=idFor(d["order"][i]);
            if (id<0 || (seen&(1ULL<<id))) return false;
            s.rotation.order[i]=id;
            seen|=1ULL<<id;
        }
    }
    if (d.containsKey("seconds") && !d["seconds"].is<JsonObjectConst>()) return false;
    for (JsonPairConst pair : d["seconds"].as<JsonObjectConst>()) {
        int i=idFor(pair.key().c_str()), n;
        if (i<0 || !integer(pair.value(),n,0,180) || (n && n<3)) return false;
        s.rotation.duration(i,n);
    }
    if (d.containsKey("disabled")) {
        if (!d["disabled"].is<JsonArrayConst>()) return false;
        s.rotation.disabled[0]=s.rotation.disabled[1]=0;
        for (JsonVariantConst name:d["disabled"].as<JsonArrayConst>()) {
            int i=idFor(name.as<const char*>());
            if (i<0 || !s.rotation.enabled(i)) return false;
            s.rotation.duration(i,0);
        }
    }
    if (!s.rotation.valid()) return false;
    for (auto field:{"animate","alerts","autoWeather"}) {
        if (d.containsKey(field) && !d[field].is<bool>()) return false;
    }
    s.animate=d["animate"] | s.animate;
    s.alerts=d["alerts"] | s.alerts;
    s.autoWeather=d["autoWeather"] | s.autoWeather;
    if (d.containsKey("lat") && !d["lat"].is<float>()) return false;
    if (d.containsKey("lon") && !d["lon"].is<float>()) return false;
    s.lat=d["lat"] | s.lat; s.lon=d["lon"] | s.lon;
    if (!isfinite(s.lat) || !isfinite(s.lon) || fabs(s.lat)>90 || fabs(s.lon)>180 ||
        !copyField(d["place"],s.place) || !*s.place) return false;
    if (d["timeDefaults"] | false) timeDefaults(s);
    else if (d.containsKey("zone") || d.containsKey("ntp") || d.containsKey("fallback")) {
        if (!copyField(d["zone"],s.zone) || !copyField(d["ntp"],s.ntp) ||
            !copyField(d["fallback"],s.fallback) || !*s.zone || !*s.ntp || !*s.fallback) return false;
        for (auto host:{s.ntp,s.fallback})
            for (const char *p=host; *p; ++p) if (!isalnum(*p) && *p!='.' && *p!='-') return false;
        for (const char *p=s.zone; *p; ++p) if (!isgraph(*p)) return false;
        s.timeTag=version;
    }
    if (d["defaults"] | false) brokerDefaults(s);
    else if (d.containsKey("host") || d.containsKey("port") || d.containsKey("user") || d.containsKey("password")) {
        if (!integer(d["port"],s.port,1,65535) || !copyField(d["host"],s.host) ||
            !copyField(d["user"],s.user) || !copyField(d["password"],s.password)) return false;
        for (const char *p=s.host; *p; ++p) if (!isalnum(*p) && *p!='.' && *p!='-') return false;
        // Do not forward an existing secret to a different destination.
        if ((strcmp(prefs.host,s.host) || prefs.port!=s.port || strcmp(prefs.user,s.user)) &&
            !d.containsKey("password")) s.password[0]=0;
        s.overrideBroker=true;
    }
    return true;
}

static void writeConfig() {
    Settings next=prefs;
    if (!update(next,doc.as<JsonObjectConst>())) return reply(400,"Check app order, durations, location and broker details.");
    bool broker=strcmp(prefs.host,next.host)||prefs.port!=next.port||
                strcmp(prefs.user,next.user)||strcmp(prefs.password,next.password);
    bool weather=prefs.lat!=next.lat || prefs.lon!=next.lon ||
                 prefs.autoWeather!=next.autoWeather || strcmp(prefs.place,next.place);
    bool timeChanged=strcmp(next.zone,prefs.zone)||strcmp(next.ntp,prefs.ntp)||strcmp(next.fallback,prefs.fallback);
    Settings saved=next;
    if (!saved.overrideBroker) {
        memset(saved.host,0,sizeof(saved.host));
        memset(saved.user,0,sizeof(saved.user));
        memset(saved.password,0,sizeof(saved.password));
    }
    EEPROM.put(256,saved);
    if (!EEPROM.commit()) return reply(500,"Could not save settings.");
    if (broker) brokerClose();
    prefs=next;
    if (doc.containsKey("face") || doc.containsKey("visualiser")) control("endTrial","",0);
    if (timeChanged) syncTime();
    if (doc.containsKey("bright") || doc.containsKey("dim")) control("brightness","",0);
    changed(weather);
    reply(200,"Settings saved.");
}

#include "desk_api.inc"

static void post() {
    const String uri=http->uri();
    const bool feed=uri=="/api/feed" || uri=="/api/notify";
    if (!lanRequest()) return reply(403,"Use the local VFDash console.");
    // The same-origin dashboard can post directly. Keep the separate webhook
    // credential for automation clients, without putting it in the page.
    if (feed && !http->header("Origin").length() && http->header("X-VFDash-Feed")!=config::FEED_KEY)
        return reply(403,"Check your feed key.");
    String body=http->arg("plain");
    if (body.length()>4096 || deserializeJson(doc,body,DeserializationOption::NestingLimit(4)) ||
        !doc.is<JsonObject>()) return reply(400,"Expected a JSON object up to 4096 bytes.");
    if (uri=="/api/config") return writeConfig();
    const char *name=doc["app"] | "";
    if (uri=="/api/desk") return deskAction(name);
    if (uri=="/api/control") {
        const char *action=doc["action"] | "";
        if (!control(action,name,doc["value"] | -1)) return reply(400,"Action unavailable. Check settings.");
        return reply(200,"Command accepted.");
    }
    if (uri=="/api/show") {
        if (!select(name)) return reply(400,"Unknown app.");
        return reply(200,"Display changed.");
    }
    if (!ingest(uri=="/api/notify"?"notify":name,doc.as<JsonObjectConst>()))
        return reply(400,"Invalid feed or full notification queue.");
    reply(200,"Accepted.");
}

void routes(WebServer &server, bool (*onLan)()) {
    http=&server; lanRequest=onLan;
    server.on("/api/apps",HTTP_GET,status);
    server.on("/api/config",HTTP_GET,configRead);
    server.on("/api/locations",HTTP_GET,[] {
        if (!lanRequest()) return reply(403,"Use the local VFDash console.");
        http->sendHeader("Cache-Control","no-store");
        http->send(200,"application/json",cityLocations,sizeof(cityLocations)-1);
    });
    server.on("/api/desk",HTTP_GET,readDesk);
    server.on("/api/themes",HTTP_GET,[] {
        if (!lanRequest()) return reply(403,"Use the local VFDash console.");
        String name=http->arg("app");
        bool forecast=name=="forecast";
        int app=forecast?int(Weather):idFor(name.c_str());
        if (app!=Clock && app!=NetworkStatus && app!=Weather && app!=Limits && app!=Media) return reply(400,"Unknown sample.");
        constexpr size_t size=frameBytes*ThemeCount;
        std::unique_ptr<uint8_t[]> frames(new(std::nothrow) uint8_t[size]);
        if (!frames) return reply(503,"Preview unavailable.");
        themeGallery(frames.get(),AppId(app),forecast);
        http->sendHeader("Cache-Control","no-store");
        http->send(200,"application/octet-stream",(const char *)frames.get(),size);
    });
    server.on("/api/frame",HTTP_GET,[] {
        if (!lanRequest()) return reply(403,"Use the local VFDash console.");
        http->sendHeader("Cache-Control","no-store");
        http->send(200,"application/octet-stream",(const char *)displayPixels(),frameBytes);
    });
    for (auto path:{"/api/desk","/api/config","/api/show","/api/control","/api/feed","/api/notify"}) server.on(path,HTTP_POST,post);
}
}
