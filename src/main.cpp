#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LEAmDNS.h>
#include <DNSServer.h>
#include <EEPROM.h>
#include <Bootsel.h>
#include "settings.h"
#include "page.h"
#include "display.h"
#include "log.h"
#include "ota.h"
#include "app_state.h"

namespace {
constexpr char hostname[] = "vfdash";
constexpr uint32_t savedTag = 0x56464431;
struct Network {
    uint32_t tag;
    char ssid[33];
    char password[64];
};
Network network;
WebServer web(80);
DNSServer dns;
const IPAddress portalIP(192, 168, 4, 1);
enum class Mode { Joining, Online, Portal };
Mode mode = Mode::Joining;
bool mdns, synced, openPortal, restarting;
uint32_t modeStart, restartAt, lastDraw;
String address;
char clockText[12] = "--:--:--", dateText[24] = "Waiting for NTP";
int signalDbm;
char bootId[9];
BootRows checks;
bool savedWifi;
uint32_t lastJoinSecond, readyAt;
bool showingReady;

void bootStatus(const char *current) {
    displayBoot(config::BUILD, checks, current);
}

void checked(const char *line) {
    memmove(checks, checks + 1, sizeof(checks) - sizeof(checks[0]));
    snprintf(checks[3], sizeof(checks[3]), "%s", line);
}

void joiningStatus() {
    uint32_t elapsed = (millis() - modeStart) / 1000;
    if (elapsed == lastJoinSecond) return;
    lastJoinSecond = elapsed;
    char line[48];
    snprintf(line, sizeof(line), "Wi-Fi + DHCP  %lus   BOOTSEL 3s: setup", (unsigned long)elapsed);
    bootStatus(line);
}

void loadNetwork() {
    EEPROM.begin(4096);
    EEPROM.get(0, network);
    if (network.tag != savedTag || !network.ssid[0] || network.ssid[32] || network.password[63]) {
        network = {savedTag, "", ""};
        strcpy(network.ssid, config::WIFI_SSID);
        strcpy(network.password, config::WIFI_PASSWORD);
        logEvent("WiFi  Using build defaults");
    } else {
        savedWifi = true;
        logEvent("WiFi  Using saved settings");
    }
}

void rebootSoon() {
    restarting = true;
    restartAt = millis() + 1200;
}

// Keep setup mode separate from LAN controls. Browser requests must originate
// on this console. Local API clients and the firmware uploader omit Origin.
bool lanRequest() {
    if (mode!=Mode::Online) return false;
    const String origin=web.header("Origin");
    return !origin.length() || origin.equalsIgnoreCase(String("http://")+web.hostHeader());
}

void saveNetwork() {
    if (!lanRequest() && (mode != Mode::Portal || web.header("X-VFDash") != "setup"))
        return web.send(403, "text/plain", "Join the setup hotspot first.");
    Network candidate{};
    if (web.arg("defaults") != "1") {
        String ssid = web.arg("ssid"), password = web.arg("password");
        if (!ssid.length() || ssid.length() > 32 || password.length() > 63 ||
            (password.length() && password.length() < 8) ||
            strlen(ssid.c_str()) != ssid.length() || strlen(password.c_str()) != password.length())
            return web.send(400, "text/plain", "Use a 1-32 byte network name and an 8-63 byte password, or leave the password empty for an open network.");
        candidate.tag = savedTag;
        ssid.toCharArray(candidate.ssid, sizeof(candidate.ssid));
        password.toCharArray(candidate.password, sizeof(candidate.password));
    }
    EEPROM.put(0, candidate);
    if (!EEPROM.commit()) return web.send(500, "text/plain", "Could not save settings.");
    logEvent("WiFi  Settings saved, rebooting");
    web.send(200, "text/plain", "Saved. Rejoin your Wi-Fi and open the address on the display.");
    rebootSoon();
}

void stopStation() {
    if (mode == Mode::Online) {
        appsPause();
        web.stop();
        sntp_stop();
        if (mdns) MDNS.end();
        mdns = false;
    }
    WiFi.disconnect();
}

void startPortal() {
    stopStation();
    mode = Mode::Portal;
    char name[24], pass[16];
    snprintf(name, sizeof(name), "VFDash-%s", rp2040.getChipID() + 12);
    snprintf(pass, sizeof(pass), "%08lx%04lx", (unsigned long)rp2040.hwrand32(),
             (unsigned long)(rp2040.hwrand32() & 0xffff));
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(portalIP, portalIP, IPAddress(255, 255, 255, 0));
    if (!WiFi.softAP(name, pass) || !dns.start(53, "*", portalIP)) {
        logEvent("WiFi  Setup hotspot failed, restarting");
        rebootSoon();
        return;
    }
    address = portalIP.toString();
    web.begin();
    modeStart = millis();
    logEvent("WiFi  Setup hotspot %s at %s", name, address.c_str());
    displayHotspot(name,pass);
}

void join() {
    if (!network.ssid[0]) return startPortal();
    mode = Mode::Joining;
    checked(savedWifi ? "[OK] Wi-Fi profile   Saved" : "[OK] Wi-Fi profile   Build defaults");
    bootStatus("Starting Wi-Fi radio");
    showingReady = false;
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(hostname);
    WiFi.beginNoBlock(network.ssid, network.password[0] ? network.password : nullptr);
    modeStart = millis();
    logEvent("WiFi  Connecting");
    lastJoinSecond = UINT32_MAX;
    joiningStatus();
}

void online() {
    apps::wifiTrace={};
    mode = Mode::Online;
    address = WiFi.localIP().toString();
    checked((String("[OK] Wi-Fi  ") + address).c_str());
    bootStatus("Starting HTTP and mDNS");
    web.begin();
    logEvent("WiFi  Online at http://%s/", address.c_str());
    mdns = MDNS.begin(hostname);
    if (mdns) MDNS.addService("http", "tcp", 80);
    logEvent("mDNS  %s", mdns ? "http://vfdash.local/" : "Unavailable, use IP address");
    checked(mdns ? "[OK] HTTP   vfdash.local" : "[!]  HTTP ready   mDNS unavailable");
    bootStatus("Starting NTP");
    apps::syncTime();
    lastDraw = millis() - 1000;
}

void refreshClock() {
    time_t now = time(nullptr);
    bool valid = now >= 1704067200;
    signalDbm = WiFi.RSSI();
    apps::wifiTrace.sample(time_us_64()/1000000,signalDbm);
    if (!valid) {
        if (millis() - modeStart < 30000) bootStatus("Waiting for NTP");
        return;
    }
    struct tm local;
    localtime_r(&now, &local);
    strftime(clockText, sizeof(clockText), "%H:%M:%S", &local);
    strftime(dateText, sizeof(dateText), "%a %d %b", &local);
    if (!synced) {
        synced = true;
        logEvent("NTP  Synced at %s %s", dateText, clockText);
        checked((String("[OK] NTP    ") + clockText + "  " + dateText).c_str());
        bootStatus("Ready");
        readyAt = millis();
        showingReady = true;
        return;
    }
    if (showingReady && millis() - readyAt < 1800) return;
    showingReady = false;

}

void statusResponse() {
    char body[512];
    snprintf(body, sizeof(body),
        R"({"build":"%s","boot":"%s","otaResult":"%s","portal":%s,"ip":"%s","rssi":%d,"uptime":%lu,"heap":%d,"ota":%u,"synced":%s,"clock":"%s","date":"%s","mdns":%s})",
        config::BUILD, bootId, otaBootResult(), mode == Mode::Portal ? "true" : "false", address.c_str(), signalDbm,
        (unsigned long)(time_us_64() / 1000000), rp2040.getFreeHeap(), (unsigned)otaSpace(),
        synced ? "true" : "false", clockText, dateText, mdns ? "true" : "false");
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "application/json", body);
}

void routes() {
    web.collectHeaders("Origin", "X-VFDash", "X-VFDash-Size", "X-VFDash-Feed");
    web.on("/", HTTP_GET, [] {
        web.sendHeader("Cache-Control", "no-store");
        web.sendHeader("X-Frame-Options", "DENY");
        web.send_P(200, "text/html; charset=utf-8", page, sizeof(page) - 1);
    });
    web.on("/api/status", HTTP_GET, statusResponse);
    web.on("/api/logs", HTTP_GET, [] {
        web.sendHeader("Cache-Control", "no-store");
        web.send(200, "text/plain", recentLogs());
    });
    web.on("/api/wifi", HTTP_POST, saveNetwork);
    web.on("/api/restart", HTTP_POST, [] {
        if (!lanRequest()) return web.send(403,"text/plain","Use the local VFDash console.");
        web.send(200,"text/plain","Restarting VFDash.");
        rebootSoon();
    });
    web.on("/api/setup", HTTP_POST, [] {
        if (!lanRequest()) return web.send(403, "text/plain", "Use the local VFDash console.");
        web.send(200, "text/plain", "Join the hotspot shown on the VFD to change Wi-Fi.");
        openPortal = true;
    });
    web.on("/api/update", HTTP_POST, [] {
        if (!lanRequest()) return web.send(403, "text/plain", "Use the local VFDash console.");
        if (const char *error = finishOTA()) {
            return web.send(400, "text/plain", error);
        }
        web.send(200, "text/plain", "Signature verified. Installing now. Keep power connected.");
        displayOTA("SIGNATURE VERIFIED", "Installing update", -1, "Auto restart   /   Keep power on");
        rebootSoon();
    }, [] {
        rp2040.wdt_reset();
        if (lanRequest()) {
            auto &part = web.upload();
            size_t size = part.status == UPLOAD_FILE_START ? web.header("X-VFDash-Size").toInt() : 0;
            receiveOTA(part, size);
        }
    });
    web.onNotFound([] {
        if (mode == Mode::Portal) {
            web.sendHeader("Location", "http://192.168.4.1/");
            web.send(302, "text/plain", "Open Wi-Fi setup");
        } else web.send(404, "text/plain", "Not found");
    });
}

bool setupHeld() {
    static uint32_t checked, pressed;
    if (millis() - checked < 100) return false;
    checked = millis();
    if (!BOOTSEL) pressed = 0;
    else if (!pressed) pressed = checked;
    return pressed && checked - pressed >= 3000;
}
}

void setup() {
    Serial.begin(115200);
    rp2040.wdt_begin(8000);
    logEvent("Boot  VFDash %s", config::BUILD);
    displayBegin();
    snprintf(bootId, sizeof(bootId), "%08lx", (unsigned long)rp2040.hwrand32());
    logEvent("VFD  GP1287BI 256x50 initialized");
    checked("[OK] VFD    GP1287BI  256x50");
    bootStatus("Mounting LittleFS");
    initOTA();
    if (!strcmp(otaBootResult(), "verified")) checked("[OK] OTA    Flash CRC32 verified");
    else if (!strcmp(otaBootResult(), "mismatch")) checked("[!]  OTA    Flash CRC32 mismatch");
    char storageLine[42];
    unsigned freeKB = otaSpace() / 1024;
    if (freeKB) snprintf(storageLine, sizeof(storageLine), "[OK] OTA    %u KiB free", freeKB);
    else strcpy(storageLine, "[!]  OTA    No staging space");
    checked(storageLine);
    bootStatus("Loading Wi-Fi settings");
    loadNetwork();
    routes();
    appsBegin(web, lanRequest);
    join();
}

void loop() {
    rp2040.wdt_reset();
    pollSerial();
    if (restarting) {
        if ((int32_t)(millis() - restartAt) >= 0) rp2040.restart();
        delay(1);
        return;
    }
    if (mode != Mode::Portal && (openPortal || setupHeld())) {
        if (openPortal) delay(250);
        startPortal();
    }
    switch (mode) {
    case Mode::Joining:
        if (WiFi.connected()) online();
        else if (millis() - modeStart >= 25000) {
            logEvent("WiFi  Connection timed out");
            bootStatus("Wi-Fi timeout. Starting setup AP");
            startPortal();
        } else joiningStatus();
        break;
    case Mode::Online:
        if (!WiFi.connected()) {
            logEvent("WiFi  Link lost, reconnecting");
            checked("[!]  Wi-Fi link lost. Retrying");
            stopStation();
            join();
            break;
        }
        if (mdns) MDNS.update();
        if (!otaMessageVisible() && millis() - lastDraw >= 1000) {
            lastDraw = millis();
            refreshClock();
        }
        web.handleClient();
        if (!openPortal && !restarting && !otaMessageVisible()) {
            bool draw = !showingReady && (synced || millis() - modeStart >= 30000);
            appsLoop(clockText, dateText, address.c_str(), signalDbm, synced, draw);
        }
        break;
    case Mode::Portal:
        dns.processNextRequest();
        web.handleClient();
        if (network.ssid[0] && millis() - modeStart > 300000 && !WiFi.softAPgetStationNum()) rebootSoon();
        break;
    }
    delay(1);
}
