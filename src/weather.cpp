#include <memory>
#include <WiFi.h>
#include <ArduinoJson.h>
#include "weather.h"
#include "weather_ca.h"
#include "log.h"

static const char *condition(int code) {
    if (code == 0) return "Clear";
    if (code < 3) return "Partly cloudy";
    if (code == 3) return "Overcast";
    if (code < 50) return "Fog";
    if (code < 60) return "Drizzle";
    if (code < 70) return "Rain";
    if (code < 80 || code == 85 || code == 86) return "Snow";
    if (code < 90) return "Showers";
    return "Thunderstorms";
}

// The Pico's compact printf lacks floating-point conversion.
void setTemperature(Card &card, float temperature) {
    int n=int(fabsf(temperature)*10+0.5f);
    snprintf(card.value,sizeof(card.value),"%s%d.%d C",temperature<0?"-":"",n/10,n%10);
}

static void coordinate(char *dest,float value) {
    int n=int(fabsf(value)*10000+0.5f);
    snprintf(dest,16,"%s%d.%04d",value<0?"-":"",n/10000,n%10000);
}

static int whole(float n) {
    return int(n<0?n-0.5f:n+0.5f);
}

static bool readOutlook(JsonObjectConst root, JsonObjectConst current, JsonObjectConst daily, Outlook &f) {
    if (!daily["time"][0].is<uint32_t>() || !root["utc_offset_seconds"].is<int>() ||
        !current["apparent_temperature"].is<float>() || !current["relative_humidity_2m"].is<int>() ||
        !current["wind_speed_10m"].is<float>() ||
        fabsf(current["apparent_temperature"].as<float>())>150 ||
        current["wind_speed_10m"].as<float>()<0 || current["wind_speed_10m"].as<float>()>999 ||
        current["relative_humidity_2m"].as<int>()<0 || current["relative_humidity_2m"].as<int>()>100) return false;
    // Convert the first midnight using the forecast location, independent of the clock's TZ.
    f.offset=root["utc_offset_seconds"].as<int>();
    f.sunrise=daily["sunrise"][0] | 0u;
    f.sunset=daily["sunset"][0] | 0u;
    f.nextRise=daily["sunrise"][1] | 0u;
    f.nextSet=daily["sunset"][1] | 0u;
    uint32_t local=daily["time"][0].as<uint32_t>()+f.offset;
    f.weekday=(local/86400+4)%7;
    f.feels=whole(current["apparent_temperature"]);
    f.humidity=current["relative_humidity_2m"];
    f.wind=whole(current["wind_speed_10m"]);
    f.night=(current["is_day"] | 1)==0;
    for (unsigned i=0;i<6;i++) {
        JsonVariantConst hi=daily["temperature_2m_max"][i], lo=daily["temperature_2m_min"][i];
        JsonVariantConst code=daily["weather_code"][i], rain=daily["precipitation_probability_max"][i];
        if (!hi.is<float>() || !lo.is<float>() || !code.is<int>() ||
            hi.as<float>()>99 || lo.as<float>()<-99 || hi.as<float>()<lo.as<float>() ||
            code.as<int>()>99 || code.as<int>()<0) return false;
        int pct=rain | -1;
        if (pct>100 || pct<0) pct=-1;
        f.days[i]={int8_t(whole(hi)),int8_t(whole(lo)),code.as<int8_t>(),int8_t(pct)};
    }
    // An incomplete hourly block must not suppress the existing daily forecast.
    JsonObjectConst hourly=root["hourly"];
    for (unsigned i=0;i<10;i++) {
        auto at=hourly["time"][i], temp=hourly["temperature_2m"][i], code=hourly["weather_code"][i];
        int rain=hourly["precipitation_probability"][i] | -1;
        if (!at.is<uint32_t>() || (i && at.as<uint32_t>()!=f.hours[i-1].at+3600) ||
            !temp.is<float>() || fabsf(temp.as<float>())>99 ||
            !code.is<int>() || code.as<int>()<0 || code.as<int>()>99) break;
        f.hours[i]={at.as<uint32_t>(),int8_t(whole(temp)),int8_t(rain<0 || rain>100?-1:rain),
                    code.as<int8_t>(),(hourly["is_day"][i] | 1)==0};
    }
    return true;
}

bool fetchWeather(float latitude, float longitude, const char *place, Card &out) {
    constexpr char host[] = "api.open-meteo.com";
    IPAddress ip;
    if (!WiFi.hostByName(host, ip, 1800)) { logEvent("Weather  DNS failed"); return false; }
    BearSSL::X509List ca(weatherRoot);
    BearSSL::WiFiClientSecure client;
    client.setTrustAnchors(&ca);
    client.setX509Time(time(nullptr));
    client.setTLSConnectTimeout(5800);
    client.setTimeout(1400);
    rp2040.wdt_reset();
    uint32_t connectStart=millis();
    if (!client.connect(host, 443, 1)) {
        rp2040.wdt_reset();
        logEvent("Weather  HTTPS error %d after %lu ms",client.getLastSSLError(),millis()-connectStart);
        return false;
    }
    rp2040.wdt_reset();
    char request[640],lat[16],lon[16];
    coordinate(lat,latitude);
    coordinate(lon,longitude);
    int len=snprintf(request,sizeof(request),
                  "GET /v1/forecast?latitude=%s&longitude=%s&current=temperature_2m,weather_code"
                  ",apparent_temperature,relative_humidity_2m,wind_speed_10m,is_day"
                  "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset"
                  "&hourly=temperature_2m,precipitation_probability,weather_code,is_day&forecast_hours=10"
                  "&forecast_days=6&timezone=auto&timeformat=unixtime HTTP/1.0\r\n"
                  "Host: %s\r\nUser-Agent: VFDash/1\r\nConnection: close\r\n\r\n", lat, lon, host);
    if (len<=0 || len>=(int)sizeof(request) || client.write((const uint8_t*)request,len)!=(size_t)len) {
        logEvent("Weather  Request failed");
        return false;
    }
    // Buffer the small HTTP/1.0 response in blocks. Stop at the deadline even on a slow peer.
    std::unique_ptr<char[]> response(new char[4096]);
    uint32_t started=millis();
    size_t used=0;
    while (millis()-started<4500 && used<4095) {
        if (client.available()) {
            int n=client.read((uint8_t*)response.get()+used,4095-used);
            if (n<=0) break;
            used+=n;
            if (used>=3 && !memcmp(response.get()+used-3,"]}}",3)) break;
            if (used>=4 && !memcmp(response.get()+used-4,"]}}\n",4)) break;
        } else if (!client.connected()) break;
        else delay(2);
    }
    rp2040.wdt_reset();
    response[used]=0;
    char *body=strstr(response.get(),"\r\n\r\n");
    int status=used>=12?atoi(response.get()+9):0;
    if (!body || status!=200) {
        logEvent("Weather  HTTP %d, received %u bytes",status,(unsigned)used);
        return false;
    }
    DynamicJsonDocument doc(6144);
    auto error=deserializeJson(doc,body+4);
    if (error) {
        logEvent("Weather  JSON %s",error.c_str());
        return false;
    }
    JsonObjectConst current=doc["current"], daily=doc["daily"];
    JsonVariantConst temp=current["temperature_2m"], code=current["weather_code"];
    if (!temp.is<float>() || fabsf(temp.as<float>())>150 || !code.is<int>() ||
        code.as<int>()<0 || code.as<int>()>99) {
        logEvent("Weather  Missing current conditions");
        return false;
    }
    // Publish a complete sample at once. A failed request keeps the last good data.
    static Outlook saved;
    Outlook forecast{};
    if (!readOutlook(doc.as<JsonObjectConst>(),current,daily,forecast)) {
        logEvent("Weather  Incomplete forecast");
        return false;
    }
    saved=forecast;
    out = {};
    snprintf(out.title, sizeof(out.title), "%s", place);
    setTemperature(out,temp.as<float>());
    snprintf(out.detail, sizeof(out.detail), "%s", condition(code.as<int>()));
    out.outlook = &saved;
    out.level = saved.days[0].rain;
    out.second = code.as<int>();
    out.received = millis();
    out.ttl = 90 * 60 * 1000;
    return true;
}
