#include "app_state.h"
#include "settings.h"
#include "log.h"
#include <PubSubClient.h>

namespace apps {
static WiFiClient transport;
static PubSubClient mqtt(transport);
static uint32_t retryAt, published;
static char device[32];
static bool connected;
const char *brokerState="Waiting";
TrafficStats traffic;

void brokerDefaults(Settings &s) {
    s.overrideBroker=false;
    strcpy(s.host,config::MQTT_HOST);
    strcpy(s.user,config::MQTT_USER);
    strcpy(s.password,config::MQTT_PASSWORD);
    s.port=atoi(config::MQTT_PORT);
}

void brokerClose() {
    if (mqtt.connected()) {
        mqtt.publish("vfdash/availability","offline",true);
        mqtt.disconnect();
    }
    transport.stop();
    connected=false;
    retryAt=0;
    brokerState="Disconnected";
}

static void message(char *topic, uint8_t *data, unsigned size) {
    traffic.inbound(millis());
    if (size>1100 || !size) return;
    if (!strcmp(topic,"vfdash/show")) {
        if (size>20) return;
        char command[21]={};
        memcpy(command,data,size);
        select(command);
        return;
    }
    if (strncmp(topic,"vfdash/in/",10)) return;
    DynamicJsonDocument d(2048);
    if (deserializeJson(d,(const char *)data,size,DeserializationOption::NestingLimit(3)) ||
        !ingest(topic+10,d.as<JsonObjectConst>())) logEvent("MQTT  Invalid app payload");
}

static bool discovery(const char *kind, const char *id, const char *name, const char *unit=nullptr) {
    char topic[100], payload[740];
    DynamicJsonDocument config(1536);
    config["name"]=name;
    config["unique_id"]=String(device)+"_"+id;
    config["device"]["identifiers"][0]=device;
    config["device"]["name"]="VFDash";
    config["device"]["model"]="Pico W / GP1287BI";
    config["availability_topic"]="vfdash/availability";
    if (!strcmp(kind,"button")) {
        config["command_topic"]="vfdash/show";
        config["payload_press"]=id;
    } else {
        config["state_topic"]="vfdash/state";
        config["value_template"]=String("{{ value_json.")+id+" }}";
        if (unit) config["unit_of_measurement"]=unit;
    }
    snprintf(topic,sizeof(topic),"homeassistant/%s/%s/%s/config",kind,device,id);
    if (config.overflowed() || measureJson(config)>=sizeof(payload)) return false;
    serializeJson(config,payload,sizeof(payload));
    return mqtt.publish(topic,payload,true);
}

void brokerLoop(int rssi) {
    if (!*prefs.host) { brokerState="Disabled"; return; }
    if (!*prefs.user) { brokerState="Needs credentials"; return; }
    uint32_t now=millis();
    if (!mqtt.loop()) {
        if (connected) { brokerState="Disconnected"; connected=false; logEvent("MQTT  Link lost"); }
        if (retryAt && (int32_t)(now-retryAt)<0) return;
        retryAt=now+60000;
        snprintf(device,sizeof(device),"vfdash_%s",rp2040.getChipID()+8);
        transport.setTimeout(1100);
        mqtt.setBufferSize(1536);
        mqtt.setSocketTimeout(2);
        mqtt.setKeepAlive(45);
        mqtt.setServer(prefs.host,prefs.port);
        mqtt.setCallback(message);
        rp2040.wdt_reset();
        if (!mqtt.connect(device,prefs.user,prefs.password,"vfdash/availability",1,true,"offline")) {
            const int reason=mqtt.state();
            brokerState=reason==4||reason==5?"Access denied":"Broker unavailable";
            if (reason==4||reason==5) retryAt=now+600000;
            logEvent("MQTT  %s",brokerState);
            return;
        }
        if (!mqtt.subscribe("vfdash/in/+") || !mqtt.subscribe("vfdash/show") ||
            !discovery("sensor","rssi","Wi-Fi signal","dBm") ||
            !discovery("sensor","uptime","Uptime","s") ||
            !discovery("sensor","app","Active app") ||
            !discovery("button","next","Next screen") ||
            !discovery("button","dismiss","Dismiss alert") ||
            !mqtt.publish("vfdash/availability","online",true)) {
            brokerClose();
            retryAt=now+60000;
            return;
        }
        logEvent("MQTT  Online, discovery sent");
        brokerState="Connected";
        connected=true;
        published=now-10000;
        retryAt=0;
    }
    static const char *last=nullptr;
    const char *screen=notification.ttl?"notify":names[visibleApp()];
    if (screen!=last || now-published>=10000) {
        char state[128];
        snprintf(state,sizeof(state),R"({"rssi":%d,"uptime":%lu,"app":"%s","build":"%s"})",
                 rssi,(unsigned long)(time_us_64()/1000000),screen,config::BUILD);
        if (mqtt.publish("vfdash/state",state,true)) traffic.outbound(now);
        last=screen;
        published=now;
    }
}
}
