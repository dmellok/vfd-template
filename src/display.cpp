#include <Arduino.h>
#include <U8g2lib.h>
#include "display.h"
#include "apps.h"
#include "weather.h"
#include "local_apps.h"
#include "reef.h"
#include "fry.h"
#include "mooncloud.h"
#include "stratus.h"
#include "express.h"
#include "pin.h"
#include "sloop.h"
#include <initializer_list>

// ============================================================================
//  Pin map — adjust to your wiring. Defaults match the INBN0BV1287UD carrier
//  connected to a Pico W at:
//      FILMENT_EN -> GP2
//      RESET      -> GP6
//      DATA       -> GP7
//      CS         -> GP8
//      CLOCK      -> GP9
//  Also: share GND between the Pico and the carrier, and power the carrier
//  separately (USB-C or DC005, 4.5-20V, >=2A). The VFD can draw ~1.5A.
// ============================================================================
static constexpr uint8_t PIN_VFD_FIL_EN = 2;
static constexpr uint8_t PIN_VFD_RESET  = 6;
static constexpr uint8_t PIN_VFD_DATA   = 7;
static constexpr uint8_t PIN_VFD_CS     = 8;
static constexpr uint8_t PIN_VFD_CLK    = 9;

// ============================================================================
//  LSB-first software SPI byte driver.
//  GP1287BI uses 8-bit SPI, LSB first (per datasheet). The stock u8g2
//  software SPI byte drivers are hardcoded MSB-first, and none of the
//  hardware-SPI pin options on the RP2040 line up with GP9 as SCK, so we
//  bit-bang it ourselves. A minimal callback is all that's needed: u8g2
//  handles the rest of the protocol (reset, command sequences, frame data).
// ============================================================================
extern "C" uint8_t vfd_byte_sw_spi_lsb(u8x8_t *u8x8, uint8_t msg,
                                       uint8_t arg_int, void *arg_ptr) {
    switch (msg) {
    case U8X8_MSG_BYTE_INIT:
        pinMode(PIN_VFD_CS,   OUTPUT);
        pinMode(PIN_VFD_CLK,  OUTPUT);
        pinMode(PIN_VFD_DATA, OUTPUT);
        digitalWrite(PIN_VFD_CS,  HIGH);
        digitalWrite(PIN_VFD_CLK, HIGH);   // SPI mode 3: clock idles high
        break;

    case U8X8_MSG_BYTE_SEND: {
        uint8_t *data = (uint8_t *)arg_ptr;
        while (arg_int-- > 0) {
            uint8_t b = *data++;
            for (uint8_t i = 0; i < 8; ++i) {
                digitalWrite(PIN_VFD_CLK,  LOW);
                digitalWrite(PIN_VFD_DATA, b & 1);
                b >>= 1;
                digitalWrite(PIN_VFD_CLK,  HIGH);
            }
        }
        break;
    }

    case U8X8_MSG_BYTE_START_TRANSFER: digitalWrite(PIN_VFD_CS, LOW);  break;
    case U8X8_MSG_BYTE_END_TRANSFER:   digitalWrite(PIN_VFD_CS, HIGH); break;
    default: return 0;
    }
    return 1;
}

// ============================================================================
//  VFD class. The library ships the GP1287AI driver — same command set as
//  the GP1287BI — but no pre-built constructor for software SPI, so we call
//  the setup function directly.
// ============================================================================
class VFD : public U8G2 {
public:
    VFD() {
        u8g2_Setup_futaba_vfd_gp1287ai_256x50_f(
            &u8g2, U8G2_R0,
            vfd_byte_sw_spi_lsb,
            u8x8_gpio_and_delay_arduino);
        u8x8_SetPin_4Wire_SW_SPI(getU8x8(),
            PIN_VFD_CLK, PIN_VFD_DATA, PIN_VFD_CS,
            U8X8_PIN_NONE,                   // no DC pin on this chip
            PIN_VFD_RESET);
    }

    // The vendor C++ setter is only available in dynamic allocation builds.
    void target(uint8_t *pixels) { u8g2.tile_buf_ptr=pixels; }

    void powerOnInit() {
        pinMode(PIN_VFD_FIL_EN, OUTPUT);
        pinMode(PIN_VFD_RESET,  OUTPUT);
        digitalWrite(PIN_VFD_RESET,  LOW);
        digitalWrite(PIN_VFD_FIL_EN, HIGH);  // active-HIGH per datasheet
        delay(500);                          // filament warm-up
        digitalWrite(PIN_VFD_RESET,  HIGH);
        delay(50);
        begin();
        setContrast(128);                    // 0..255 — dim or brighten to taste
    }
};

static VFD vfd;

void displayStandby(bool sleep) {
    static bool sleeping;
    if (sleeping==sleep) return;
    if (sleep) vfd.clearBuffer();
    vfd.setPowerSave(sleep);
    sleeping=sleep;
}

void displayBegin() {
    vfd.powerOnInit();
}

static void drawMessage(const char *title, const char *line, const char *detail) {
    vfd.clearBuffer();
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(3, 11, title);
    vfd.setFont(u8g2_font_helvB12_tr);
    vfd.drawStr(3, 31, line);
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(3, 47, detail);
}

void displayMessage(const char *title, const char *line, const char *detail) {
    displayStandby(false);
    drawMessage(title,line,detail);
    vfd.sendBuffer();
}

static void classicClock(const char *clock, const char *date, const char *ip, int rssi) {
    vfd.clearBuffer();
    vfd.setFont(u8g2_font_logisoso28_tn);
    vfd.drawStr((134 - vfd.getStrWidth(clock)) / 2, 38, clock);
    vfd.drawVLine(134, 5, 40);
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(143, 14, date);
    vfd.drawStr(143, 30, ip);
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(143, 45, "VFDASH");
    for (int i = 0; i < 4; ++i) {
        int h = 3 + 3 * i;
        if (i == 0 || rssi >= -85 + 10 * i) vfd.drawBox(231 + 6 * i, 45 - h, 4, h);
    }
}

void displayClock(const char *clock, const char *date, const char *ip, int rssi) {
    classicClock(clock,date,ip,rssi);
    vfd.sendBuffer();
}

namespace {
void statusHeader(const char *badge, const char *title, unsigned face=Classic) {
    vfd.clearBuffer();
    vfd.setFont(u8g2_font_6x10_tr);
    int width = vfd.getStrWidth(badge) + 9;
    if (face==Station) vfd.drawRFrame(1,0,width,10,3);
    else if (face==Matrix) {
        for(int x=2;x<width;x+=2) vfd.drawPixel(x,9);
    } else if (face==Alpine) {
        vfd.drawLine(1,8,4,1);
        vfd.drawLine(width-2,8,width+1,1);
    } else {
        vfd.drawBox(1,0,width,10);
        vfd.setDrawColor(0);
        if (face==Flip) {
            vfd.drawHLine(1,5,3);
            vfd.drawHLine(width-2,5,3);
        }
    }
    vfd.drawStr(5, 8, badge);
    vfd.setDrawColor(1);
    vfd.drawStr(width + 7, 8, title);
}
}

void displayBoot(const char *build, const BootRows &rows, const char *current) {
    displayStandby(false);
    vfd.clearBuffer();
    vfd.setFont(u8g2_font_5x7_tr);
    vfd.drawBox(1, 0, 26, 8);
    vfd.setDrawColor(0);
    vfd.drawStr(4, 6, "BOOT");
    vfd.setDrawColor(1);
    vfd.drawStr(33, 6, "VFDASH  /  PICO W");
    vfd.drawStr(214, 6, build);
    for (int i = 0; i < 4; ++i) vfd.drawStr(3, 15 + 8 * i, rows[i]);
    vfd.drawStr(3, 47, ">");
    vfd.drawStr(13, 47, current);
    vfd.sendBuffer();
}

// Negative percent means a phase without a measurable byte count.
void displayOTA(const char *phase, const char *detail, int percent, const char *footer) {
    displayStandby(false);
    statusHeader("OTA", phase);
    if (percent >= 0) {
        char label[8];
        snprintf(label, sizeof(label), "%d%%", percent);
        vfd.setFont(u8g2_font_helvB12_tr);
        vfd.drawStr(254 - vfd.getStrWidth(label), 17, label);
        vfd.setFont(u8g2_font_6x10_tr);
        vfd.drawStr(3, 22, detail);
        for (int i = 0; i < 50; ++i) {
            if (i * 2 + 2 <= percent) vfd.drawBox(3 + i * 5, 27, 4, 8);
            else vfd.drawHLine(3 + i * 5, 34, 4);
        }
    } else {
        vfd.setFont(u8g2_font_helvB12_tr);
        vfd.drawStr(3, 30, detail);
        vfd.setFont(u8g2_font_6x10_tr);
    }
    vfd.drawStr(3, 47, footer);
    vfd.sendBuffer();
}

#include "tape.h"
void appBrightness(int level) { vfd.setContrast(level); }
const uint8_t *displayPixels() { return vfd.getBufferPtr(); }
// Seven segments in fixed cells keep every pair aligned while the time changes.
static void digit(int x, int y, char c, int w, int h, int t) {
    static const uint8_t masks[] = {0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    if (c < '0' || c > '9') return;
    int m=masks[c-'0'], mid=(h-t)/2;
    if (m&1)  vfd.drawBox(x+2, y, w-4, t);
    if (m&2)  vfd.drawBox(x+w-t, y+2, t, mid-2);
    if (m&4)  vfd.drawBox(x+w-t, y+mid+t, t, h-mid-t-2);
    if (m&8)  vfd.drawBox(x+2, y+h-t, w-4, t);
    if (m&16) vfd.drawBox(x, y+mid+t, t, h-mid-t-2);
    if (m&32) vfd.drawBox(x, y+2, t, mid-2);
    if (m&64) vfd.drawBox(x+2, y+mid, w-4, t);
}

static void retroClock(const char *clock, const char *date, const char *ip, int rssi) {
    vfd.clearBuffer();
    digit(2,3,clock[0],22,35,3);
    digit(28,3,clock[1],22,35,3);
    vfd.drawBox(55,12,4,4);
    vfd.drawBox(55,25,4,4);
    digit(64,3,clock[3],22,35,3);
    digit(90,3,clock[4],22,35,3);
    vfd.drawXBMP(121,2,20,12,tape);
    digit(119,18,clock[6],11,20,2);
    digit(132,18,clock[7],11,20,2);
    const int seconds = (clock[6]-'0')*10 + clock[7]-'0';
    for(int i=0;i<60;i++) {
        int x = 2 + i*2 + (i/5)*2;
        int h = i < seconds ? 5 : (i%5 == 0 ? 3 : 1);
        vfd.drawVLine(x,47-h,h);
    }
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(152,13,date);
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(152,28,ip);
    char dbm[16];
    snprintf(dbm,sizeof(dbm),"%d dBm",rssi);
    vfd.drawStr(152,45,dbm);
    for(int i=0;i<10;i++) {
        int h = i+2;
        if (i == 0 || rssi >= -90 + i*5) vfd.drawBox(204+5*i,46-h,3,h);
        else vfd.drawHLine(204+5*i,45,3);
    }
}

namespace {
int pairValue(const char *p) { return 10*(p[0]-'0')+p[1]-'0'; }

// Quarter-wave samples for a 60-position dial. No floating point or trig library.
int hand(int tick,int radius) {
    static const uint8_t quarter[]={0,10,21,31,41,50,59,67,74,81,87,91,95,98,99,100};
    tick%=60;
    int i=tick%30;
    int length=(quarter[i>15?30-i:i]*radius+50)/100;
    return tick>=30?-length:length;
}

void station(const Screen &s) {
    auto dial=[](int t,int start,int end) {
        vfd.drawLine(25+hand(t,start),24-hand(t+15,start),25+hand(t,end),24-hand(t+15,end));
    };
    int sec=pairValue(s.clock+6),minute=pairValue(s.clock+3);
    vfd.drawCircle(25,24,23);
    for(int i=0;i<60;i+=5) dial(i,i%15?19:17,21);
    dial((pairValue(s.clock)%12)*5+minute/12,0,11);
    dial(minute,0,16);
    vfd.drawDisc(25,24,2);
    vfd.drawDisc(25+hand(sec,20),24-hand(sec+15,20),1);
    vfd.setFont(u8g2_font_logisoso28_tn);
    vfd.drawStr(122-vfd.getStrWidth(s.clock)/2,32,s.clock);
    for (int i=0;i<60;i++) {
        int x=56+2*i+2*(i/10);
        vfd.drawVLine(x,41,i%10?2:5);
    }
    vfd.drawBox(55+2*sec+2*(sec/10),37,3,3);
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(194,12,s.date);
    vfd.drawHLine(194,17,59);
    vfd.setFont(u8g2_font_5x7_tr);
    vfd.drawStr(194,29,"LOCAL TIME");
    char signal[12];
    snprintf(signal,sizeof(signal),"%d dBm",s.rssi);
    vfd.drawStr(194,44,signal);
    for(int i=0;i<4;i++) {
        int h=s.rssi>=-90+i*10?3+i*2:1;
        vfd.drawBox(238+i*4,45-h,3,h);
    }
}

void flipClock(const Screen &s) {
    for(int i=0;i<4;i++) {
        int x=2+i*40+(i>=2?8:0);
        vfd.drawRFrame(x,2,36,46,4);
        vfd.drawRFrame(x+2,4,32,42,2);
        digit(x+7,8,s.clock[i+i/2],22,34,4);
        vfd.setDrawColor(0);
        vfd.drawBox(x,24,36,1);
        vfd.setDrawColor(1);
        vfd.drawBox(x,23,3,3);
        vfd.drawBox(x+33,23,3,3);
    }
    vfd.drawBox(82,17,4,4);
    vfd.drawBox(82,29,4,4);
    digit(196,4,s.clock[6],15,24,2);
    digit(216,4,s.clock[7],15,24,2);
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(184,44,s.date);
    for(int i=0;i<12;i++) {
        if (pairValue(s.clock+6)>i*5) vfd.drawBox(179+i*6,32,4,2);
        else vfd.drawHLine(179+i*6,33,4);
    }
}

void matrixClock(const Screen &s) {
    static const uint8_t glyphs[][7]={
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14}
    };
    int x=8;
    for (int i=0;i<8;i++) {
        char c=s.clock[i];
        if (c==':') {
            vfd.drawBox(x+3,11,4,4);
            vfd.drawBox(x+3,26,4,4);
            x+=15;
        } else {
            for(int y=0;y<7;y++) for(int col=0;col<5;col++)
                if (glyphs[c-'0'][y]&(16>>col)) vfd.drawBox(x+6*col,1+5*y,4,4);
            x+=36;
        }
    }
    vfd.setFont(u8g2_font_5x7_tr);
    vfd.drawStr(8,47,s.date);
    vfd.drawStr(248-vfd.getStrWidth(s.ip),47,s.ip);
    int n=pairValue(s.clock+6)*24/60;
    for(int i=0;i<24;i++) {
        if(i<n) vfd.drawBox(67+4*i,42,3,4);
        else vfd.drawPixel(68+4*i,45);
    }
}

void pine(int x,int base,int height) {
    for(int y=0;y<height-2;y++) {
        int r=y/4;
        if (y==height/2 || y==height*3/4) r/=2;
        vfd.drawHLine(x-r,base-height+y,r*2+1);
    }
    vfd.drawVLine(x,base-3,4);
}

void alpine(const Screen &s) {
    char hm[6]={};
    strncpy(hm,s.clock,5);
    vfd.setFont(u8g2_font_logisoso28_tn);
    vfd.drawStr(44-vfd.getStrWidth(hm)/2,32,hm);
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(88,32,s.clock+6);
    vfd.drawStr(14,46,s.date);
    // A ridgeline, broken snow caps and a foreground of firs.
    static const uint8_t peaks[][2]={{100,46},{126,23},{134,30},{157,9},{181,32},
                                      {191,23},{197,28},{212,15},{246,46}};
    for(unsigned i=1;i<sizeof(peaks)/sizeof(peaks[0]);i++)
        vfd.drawLine(peaks[i-1][0],peaks[i-1][1],peaks[i][0],peaks[i][1]);
    for (int x:{126,157,212}) {
        int y=x==157?9:x==126?23:15;
        for(int j=1;j<7;j++) vfd.drawHLine(x-j+1,y+j,2*j-1);
        vfd.drawLine(x-4,y+5,x-8,y+11);
        vfd.drawLine(x,y+5,x+1,y+9);
        vfd.drawLine(x+4,y+5,x+10,y+12);
    }
    int hour=pairValue(s.clock);
    if (hour>=6 && hour<18) {
        vfd.drawCircle(235,12,6);
        for(int t=0;t<60;t+=5)
            vfd.drawLine(235+hand(t,9),12-hand(t+15,9),235+hand(t,11),12-hand(t+15,11));
        // A small bank of clouds drifts without obscuring the numerals or peaks.
        int drift=hand((s.tick/3)%60,6);
        for(int x:{109+drift,181-drift}) {
            int y=x<150?11:7;
            vfd.drawHLine(x-8,y,19);
            vfd.drawHLine(x-5,y-2,13);
            vfd.drawHLine(x-1,y-4,6);
        }
    } else {
        vfd.drawDisc(235,11,8);
        vfd.setDrawColor(0);
        vfd.drawDisc(239,8,7);
        vfd.setDrawColor(1);
        for(int i=0;i<20;i++) {
            int x=97+(i*47)%125,y=2+(i*13)%14;
            if (x>145 && x<170) continue;
            if ((i+s.tick/4)%9==0) {
                vfd.drawHLine(x-1,y,3);
                vfd.drawVLine(x,y-1,3);
            } else vfd.drawPixel(x,y);
        }
    }
    for(int i=0;i<13;i++) pine(112+i*10,47,11+(i*7)%10);
    pine(243,47,28);
    vfd.drawHLine(96,48,159);
}

void clockFace(const Screen &s) {
    vfd.clearBuffer();
    switch(s.face) {
        case Cassette: retroClock(s.clock,s.date,s.ip,s.rssi); break;
        case Station: station(s); break;
        case Flip: flipClock(s); break;
        case Matrix: matrixClock(s); break;
        case Alpine: alpine(s); break;
        default: classicClock(s.clock,s.date,s.ip,s.rssi); break;
    }
}
}

namespace {
// Fixed-width readouts have a short pause before long names start scrolling.
void line(int x, int y, const char *text, unsigned tick=0, int width=0, bool primary=false) {
    int cells=(width?width:256-x)/(primary?6:5);
    size_t n=strlen(text);
    char buf[53]={};
    unsigned pos=0;
    if ((int)n>cells && tick) {
        unsigned phase=tick%(n-cells+10);
        if (phase>5) pos=phase-5;
        if (pos>n-cells) pos=n-cells;
    }
    strncpy(buf,text+pos,cells);
    vfd.setFont(primary?u8g2_font_6x10_tr:u8g2_font_5x7_tr);
    vfd.drawStr(x,y,buf);
}

void big(int x,int y,const char *text) {
    vfd.setFont(u8g2_font_helvB12_tr);
    vfd.drawStr(x,y,text);
}

void meter(int x,int y,int w,int h,int pct,unsigned face) {
    if (face==Cassette) {
        int n=((w-4)*pct+50)/100;
        if (pct>0 && n==0) n=1;
        vfd.drawFrame(x,y,w,h);
        for(int i=0;i<n;i+=4) vfd.drawBox(x+2+i,y+2,n-i<3?n-i:3,h-4);
        return;
    }
    if (face==Matrix || face==Flip || face==Station) {
        int step=face==Flip?6:face==Station?3:4;
        int n=w/step, filled=(n*pct+50)/100;
        if (pct>0 && !filled) filled=1;
        for(int i=0;i<n;i++) {
            int a=x+i*step;
            if (face==Matrix) {
                if (i<filled) {
                    vfd.drawBox(a,y,3,3);
                    vfd.drawBox(a,y+h-3,3,3);
                } else vfd.drawPixel(a+1,y+h/2);
            } else if (face==Flip) {
                if (i<filled) vfd.drawBox(a,y,5,h);
                else vfd.drawFrame(a,y,5,h);
            } else {
                int length=i<filled?h:(i%5==0?3:1);
                vfd.drawVLine(a,y+h-length,length);
            }
        }
        return;
    }
    if (face==Alpine) {
        vfd.drawHLine(x,y+h/2,w);
        int n=(w-5)*pct/100;
        if(n) vfd.drawBox(x,y+h/2-1,n,3);
        vfd.drawDisc(x+2+n,y+h/2,2);
        return;
    }
    vfd.drawFrame(x,y,w,h);
    int inside=(w-4)*pct/100;
    if (inside>0) vfd.drawBox(x+2,y+2,inside,h-4);
}

// A zero has an empty rail. A missing sample only gets a dash.
static void rail(int x,int y,int width,int percent,unsigned face) {
    if (percent<0) {
        vfd.drawHLine(x+width/2-2,y+3,5);
        return;
    }
    if (face!=Classic) return meter(x,y,width,7,percent,face);
    vfd.drawFrame(x,y,width,7);
    int n=((width-4)*percent+50)/100;
    if (percent) vfd.drawBox(x+2,y+2,n?n:1,3);
}

static void column(int right,int y,const char *field,int count) {
    char text[12]={};
    strncpy(text,field,count);
    const char *p=text;
    while (*p==' ') ++p;
    vfd.setFont(u8g2_font_6x10_tr);
    vfd.drawStr(right-vfd.getStrWidth(p),y,p);
}

static void usageTable(const Card &c,bool plan,unsigned face) {
    const char *labels[]={"Claude","Fable","Codex"};
    const char *rows[]={c.title,c.value,c.detail};
    vfd.setFont(u8g2_font_5x7_tr);
    vfd.drawStr(2,6,plan?"USED":"TOKENS");
    if (plan) {
        vfd.drawStr(43,6,"5H");
        vfd.drawStr(110,6,"WEEK");
        vfd.drawStr(203,6,"WEEK RESET");
    } else {
        vfd.drawStr(79,6,"5H");
        vfd.drawStr(115,6,"TODAY");
        vfd.drawStr(156,6,"LAST 7D");
        vfd.drawStr(205,6,"TODAY / 7D");
    }
    if (face==Station) vfd.drawHLine(2,9,252);
    else if (face==Alpine) {
        for (int x=2;x<252;x+=6) {
            vfd.drawLine(x,10,x+2,8);
            vfd.drawLine(x+2,8,x+4,10);
        }
    } else if (face==Flip) {
        for (int x=2;x<252;x+=10) vfd.drawHLine(x,9,7);
    } else for (int x=2;x<254;x+=(face==Matrix?2:3)) vfd.drawPixel(x,9);
    for(int i=0;i<3;++i) {
        int y=20+i*13;
        vfd.setFont(u8g2_font_6x10_tr);
        vfd.drawStr(2,y,labels[i]);
        if (plan) {
            if (c.shortBars[i]>=0) {
                column(68,y,rows[i],9);
                rail(72,y-7,31,c.shortBars[i],face);
            } else vfd.drawHLine(60,y-3,9);
            column(134,y,rows[i]+9,9);
            rail(138,y-7,55,c.bars[i],face);
            column(254,y,rows[i]+18,10);
        } else {
            column(89,y,rows[i],9);
            column(140,y,rows[i]+9,9);
            column(191,y,rows[i]+18,10);
            rail(200,y-7,54,c.bars[i],face);
        }
    }
}

// 16 x 13 pixel symbols, packed least significant bit first for XBM.
static constexpr uint8_t symbols[][26]={
    {0x80,0x00,0x88,0x08,0x10,0x04,0xc0,0x01,0x20,0x02,0x10,0x04,0x16,0x34,0x10,0x04,0x20,0x02,0xc0,0x01,0x10,0x04,0x88,0x08,0x80,0x00}, // Clear
    {0x20,0x00,0x04,0x01,0x70,0x00,0x88,0x00,0x8a,0x1e,0xc8,0x21,0x30,0x40,0x08,0x40,0x04,0x80,0x04,0x80,0x08,0x40,0xf0,0x3f,0x00,0x00}, // Partly cloudy
    {0x00,0x00,0x00,0x00,0xc0,0x03,0x20,0x04,0x10,0x08,0x0c,0x38,0x02,0x40,0x02,0x40,0x04,0x20,0xf8,0x1f}, // Overcast
    {0xc0,0x03,0x20,0x04,0x10,0x08,0x0c,0x38,0x02,0x40,0x02,0x40,0x04,0x20,0xf8,0x1f,0x00,0x00,0xfe,0x73,0x00,0x00,0x98,0x3f}, // Fog
    {0xc0,0x03,0x20,0x04,0x10,0x08,0x0c,0x38,0x02,0x40,0x02,0x40,0x04,0x20,0xf8,0x1f,0x00,0x00,0x20,0x22,0x10,0x11,0x88,0x08}, // Rain
    {0xc0,0x03,0x20,0x04,0x10,0x08,0x0c,0x38,0x02,0x40,0x02,0x40,0x04,0x20,0xf8,0x1f,0x88,0x08,0xdc,0x1d,0x88,0x08}, // Snow
    {0xc0,0x03,0x20,0x04,0x10,0x08,0x0c,0x38,0x02,0x40,0x02,0x40,0x04,0x20,0x78,0x1e,0x80,0x01,0xc0,0x00,0xe0,0x03,0x80,0x01,0x40,0x00}, // Storm
};

static int weatherSymbol(int code) {
    return code==0?0:code<=2?1:code==3?2:code<50?3:code>=95?6:
                 ((code>=70 && code<80) || code==85 || code==86)?5:4;
}

static void fiveDays(const Outlook &f,unsigned face) {
    static const char *days[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
    line(2,8,"NEXT");
    line(2,20,"5 DAYS");
    line(2,33,"H/L C");
    line(2,46,"RAIN");
    char text[16];
    for (int i=1;i<=5;i++) {
        const Daily &d=f.days[i];
        int x=53+(i-1)*45, code=d.code;
        int icon=weatherSymbol(code);
        line(x-9,8,days[(f.weekday+i)%7],0,0,true);
        vfd.drawXBMP(x-8,11,16,13,symbols[icon]);
        snprintf(text,sizeof(text),"%d/%d",d.high,d.low);
        line(x-3*int(strlen(text)),34,text,0,0,true);
        if (d.rain<0) strcpy(text,"--");
        else snprintf(text,sizeof(text),"%d%%",d.rain);
        line(x-int(strlen(text))*5,46,text);
        rail(x+2,40,18,d.rain,face);
    }
}

void weatherIcon(int code,unsigned tick,bool night=false) {
    int x=24,y=21;
    if (night && code<=2) {
        vfd.drawDisc(x,y,15);
        vfd.setDrawColor(0);
        vfd.drawDisc(x+6,y-5,14);
        vfd.setDrawColor(1);
        vfd.drawHLine(29,16,5);
        vfd.drawVLine(31,14,5);
        vfd.drawPixel(38,8);
        vfd.drawPixel(26,10);
        if (!code) return;
    } else if (code<=2) {
        vfd.drawCircle(x,y,9);
        vfd.drawCircle(x,y,8);
        int radius=16+(tick/3)%2;
        for(int d:{-1,1}) {
            vfd.drawVLine(x,d<0?y-radius:y+12,radius-11);
            vfd.drawHLine(d<0?x-radius:x+12,y,radius-11);
            for(int side:{-1,1}) vfd.drawLine(x+d*9,y+side*9,x+d*12,y+side*12);
        }
        if (!code) return;
    }
    // Overlapping discs form a pixel cloud with a clear outline.
    for(int k=0;k<2;k++) {
        vfd.setDrawColor(1-k);
        vfd.drawDisc(12,25,8-k*2);
        vfd.drawDisc(23,20,11-k*2);
        vfd.drawDisc(35,24,9-k*2);
        vfd.drawBox(12,24,24,10-k*2);
    }
    vfd.setDrawColor(1);
    if (code>=95) {
        vfd.drawLine(27,30,20,39); vfd.drawHLine(20,39,7); vfd.drawLine(27,39,20,47);
    } else if (code>=50) {
        for(int i=0;i<4;i++) {
            int a=10+9*i,b=36+(tick+2*i)%8;
            if ((code>=70 && code<80)||code==85||code==86) {
                vfd.drawHLine(a-1,b+1,3); vfd.drawVLine(a,b,3);
            } else vfd.drawLine(a,b,a-2,b+4);
        }
    } else if (code>=40) {
        vfd.drawHLine(8,39,28); vfd.drawHLine(13,44,26);
    }
}

static void monthView(const Screen &s) {
    if (!s.local->epoch) return drawMessage("CALENDAR","Waiting for NTP",s.ip);
    const tm &d=s.local->local;
    char buf[32];
    strftime(buf,sizeof(buf),"%B %Y",&d);
    line(3,8,buf,0,0,true);
    strftime(buf,sizeof(buf),"%a %d",&d);
    big(3,27,buf);
    int days=365+leapYear(d.tm_year+1900);
    snprintf(buf,sizeof(buf),"Day %d of %d",d.tm_yday+1,days);
    line(3,37,buf);
    rail(3,41,89,(d.tm_yday+1)*100/days,s.face);
    vfd.drawVLine(99,1,48);
    // Six full weeks fit under the Monday-first heading at a seven-pixel pitch.
    int start=(d.tm_wday+7-d.tm_mday%7)%7;
    const char *week[]={"MO","TU","WE","TH","FR","SA","SU"};
    for (int i=0;i<7;i++) line(108+21*i,6,week[i]);
    int pitch=start+monthLength(d)>35?7:8;
    for (int n=1;n<=monthLength(d);n++) {
        int cell=start+n-1,x=108+21*(cell%7),y=14+pitch*(cell/7);
        if (n==d.tm_mday) {
            vfd.drawBox(x-3,y-6,15,7);
            vfd.setDrawColor(0);
        }
        snprintf(buf,sizeof(buf),"%2d",n);
        line(x,y,buf);
        vfd.setDrawColor(1);
    }
}

static void sunTime(int x,const char *label,uint32_t stamp,int offset) {
    int minutes=((stamp+offset)%86400)/60;
    char time[8];
    snprintf(time,sizeof(time),"%02d:%02d",minutes/60,minutes%60);
    line(x,8,label);
    big(x,27,time);
}

static void sunView(const Screen &s) {
    const auto *f=s.card->outlook;
    if (!s.card->ttl || !f || !f->sunrise || f->sunset<=f->sunrise)
        return drawMessage("DAYLIGHT","Waiting for sun times","Enable automatic weather in Sources");
    uint32_t now=s.local->epoch,rise=f->sunrise,set=f->sunset;
    if (f->nextRise && f->nextSet>f->nextRise &&
        (now+f->offset)/86400==(f->nextRise+f->offset)/86400) {
        rise=f->nextRise;
        set=f->nextSet;
    }
    int pct=now<=rise?0:now>=set?100:int((now-rise)*100/(set-rise));
    sunTime(3,"SUNRISE",rise,f->offset);
    sunTime(201,"SUNSET",set,f->offset);
    // The arc plots elapsed daylight, not astronomical elevation.
    auto arc=[](int x) { return 9+(x-50)*(x-50)*18/2500; };
    for (int i=0;i<=100;i+=2) vfd.drawPixel(77+i,arc(i));
    vfd.drawHLine(70,28,115);
    if (now>=rise && now<set) {
        int x=77+pct,y=arc(pct);
        vfd.drawDisc(x,y,3);
        for (int side:{-1,1}) {
            vfd.drawPixel(x+side*5,y);
            vfd.drawPixel(x,y+side*5);
        }
    }
    char buf[44];
    int daylight=(set-rise)/60;
    snprintf(buf,sizeof(buf),"%dh %02dm of light",daylight/60,daylight%60);
    line(3,45,buf);
    uint32_t next=now<rise?rise:now<set?set:f->nextRise;
    if (next<=now) strcpy(buf,"Sun has set");
    else {
        int remaining=(next-now+59)/60;
        snprintf(buf,sizeof(buf),"%dh %02dm to %s",remaining/60,remaining%60,next==set?"sunset":"sunrise");
    }
    line(253-5*int(strlen(buf)),45,buf);
    rail(89,39,72,pct,s.face);
}

static void focusView(const Screen &s) {
    const auto &r=*s.local;
    if (!r.focusTotal) return drawMessage("FOCUS TIMER","Ready to focus","Start a session in Screens");
    int seconds=(r.focusLeft+999)/1000;
    int pct=(r.focusTotal-r.focusLeft)*100/r.focusTotal;
    char buf[32];
    statusHeader("FOCUS",!seconds?"COMPLETE":r.paused?"PAUSED":"IN SESSION",s.face);
    line(204,8,s.clock);
    snprintf(buf,sizeof(buf),"%02d:%02d",seconds/60,seconds%60);
    big(3,34,buf);
    snprintf(buf,sizeof(buf),"%u min session",unsigned(r.focusTotal/60000));
    line(3,47,buf);
    snprintf(buf,sizeof(buf),"%d%% complete",pct);
    line(96,26,buf,0,0,true);
    meter(96,33,156,12,pct,s.face);
}

static void radioTower(unsigned tick) {
    // A lattice mast on a ridge. The carrier pulse is decorative, the trace is measured.
    constexpr int x=22;
    vfd.drawDisc(x,13,2);
    vfd.drawVLine(x,16,6);
    for (int side:{-1,1}) {
        vfd.drawLine(x,18,x+side*8,42);
        vfd.drawLine(x+side*2,25,x-side*4,32);
        vfd.drawLine(x+side*4,32,x-side*7,40);
        for (int i=0;i<3;i++) {
            int r=6+5*i;
            // Side arcs, with a second stroke on the crest as it travels out.
            for (int y=0;y<=4+3*i;y++) {
                int dx=r;
                while (dx*dx+y*y>r*r+r) --dx;
                for (int sign:{-1,1}) {
                    vfd.drawPixel(x+side*dx,13+sign*y);
                    if ((tick/2)%5==unsigned(i)) vfd.drawPixel(x+side*(dx+1),13+sign*y);
                }
            }
        }
        vfd.drawLine(x+side*8,42,x+side*20,47);
        for (int n=0;n<2;n++) {
            int a=x+side*(14+5*n),base=44+2*n;
            vfd.drawVLine(a,base-10-4*n,11+4*n);
            for (int k=0;k<3;k++) {
                int w=k+1;
                vfd.drawHLine(a-w,base-3-4*n-(2-k)*2,2*w+1);
            }
        }
    }
    vfd.drawHLine(19,25,7);
    vfd.drawHLine(17,32,11);
    vfd.drawHLine(14,42,17);
    vfd.drawHLine(17,45,10);
}

static void networkView(const Screen &s) {
    const Card &c=*s.card;
    char text[60];
    radioTower(s.tick);
    snprintf(text,sizeof(text),"Wi-Fi  %s",signalRating(s.rssi));
    line(49,8,text,0,0,true);
    line(255-6*int(strlen(s.ip)),8,s.ip,0,0,true);
    const auto *trace=s.radio;
    auto range=trace?trace->range():RadioTrace::Range{};
    bool valid=s.rssi<0 && s.rssi>=-127;
    if (valid) snprintf(text,sizeof(text),"%d dBm",s.rssi);
    else strcpy(text,"-- dBm");
    big(49,26,text);
    int pct=s.rssi>=-35?100:s.rssi<=-95?0:(s.rssi+95)*100/60;
    rail(49,30,76,valid?pct:-1,s.face);

    // One column pair per second. Keep a 16 dB minimum span on a quiet link.
    int span=range.high-range.low;
    if (span<16) span=16;
    int top=range.high+(span-(range.high-range.low))/2;
    for (int x=134;x<=254;x+=6) {
        vfd.drawPixel(x,13);
        vfd.drawPixel(x,36);
    }
    for (int x=134;x<=254;x+=30)
        for (int y=17;y<36;y+=4) vfd.drawPixel(x,y);
    int lastY=0;
    if (trace) for (int i=0;i<RadioTrace::length;i++) {
        int value=trace->samples[i];
        if (!value) { lastY=0; continue; }
        int x=134+2*i, y=15+(top-value)*19/span;
        if (lastY) vfd.drawLine(x-2,lastY,x,y);
        else vfd.drawPixel(x,y);
        if (i==RadioTrace::length-1) vfd.drawBox(x-1,y-1,3,3);
        lastY=y;
    }
    if (!range.count) line(152,28,"Sampling signal");
    if (c.ttl) snprintf(text,sizeof(text),"WAN %s  %d clients  %.18s",c.second?"up":"down",c.level,c.detail);
    else if (range.count) snprintf(text,sizeof(text),"2.4 GHz    60s  Low %d   High %d dBm",range.low,range.high);
    else strcpy(text,"2.4 GHz    Waiting for signal");
    line(49,47,text);
}

static void healthView(const Screen &s) {
    const auto &r=*s.local;
    statusHeader("PICO W","UPTIME",s.face);
    line(164,8,r.epoch?"NTP SYNCED":"NTP WAITING");
    char buf[48];
    snprintf(buf,sizeof(buf),"%ud %02u:%02u:%02u",unsigned(r.uptime/86400),
        unsigned(r.uptime/3600%24),unsigned(r.uptime/60%60),unsigned(r.uptime%60));
    big(3,31,buf);
    snprintf(buf,sizeof(buf),"%d KiB free",r.freeHeap/1024);
    line(163,21,buf);
    rail(163,26,89,r.totalHeap?r.freeHeap*100/r.totalHeap:0,s.face);
    snprintf(buf,sizeof(buf),"MQTT  %.20s",r.broker);
    line(3,46,buf);
    snprintf(buf,sizeof(buf),"Wi-Fi  %d dBm",s.rssi);
    line(163,46,buf);
}

static void worldView(const LocalReadings &r) {
    if (!r.epoch) return drawMessage("WORLD CLOCK","Waiting for NTP","");
    for (int i=0;i<4;i++) {
        const City &city=cities[r.world->zones[i]];
        time_t stamp=time_t(r.epoch)+cityOffset(city,r.epoch)*60;
        tm civil;
        gmtime_r(&stamp,&civil);
        char text[16];
        int x=64*i;
        if (i) for (int y=2;y<49;y+=3) vfd.drawPixel(x-1,y);
        const char *name=r.world->name(i);
        int cells=strlen(name);
        line(x+(cells>12?2:(64-cells*5)/2),8,name,0,60);
        strftime(text,sizeof(text),"%H:%M",&civil);
        vfd.setFont(u8g2_font_helvB12_tr);
        vfd.drawStr(x+(64-vfd.getStrWidth(text))/2,29,text);
        strftime(text,sizeof(text),"%a %d",&civil);
        line(x+14,45,text,0,0,true);
    }
}

static void hourlyView(const Screen &s) {
    const Outlook *f=s.card->outlook;
    int start=f && s.card->ttl?f->upcoming(s.local->epoch):-1;
    if (start<0) return drawMessage("HOURLY FORECAST","Waiting for weather","Enable automatic weather in Sources");
    line(2,8,"NEXT");
    line(2,21,"6 HR");
    line(2,34,"TEMP");
    line(2,46,"RAIN");
    for (int i=0;i<6;i++) {
        auto &h=f->hours[start+i];
        int x=44+38*i;
        char text[12];
        unsigned mins=((h.at+f->offset)%86400)/60;
        snprintf(text,sizeof(text),"%02u:%02u",mins/60,mins%60);
        line(x-15,8,text,0,0,true);
        if (h.night && h.code==0) {
            vfd.drawDisc(x-1,17,6);
            vfd.setDrawColor(0);
            vfd.drawDisc(x+2,15,5);
            vfd.setDrawColor(1);
            vfd.drawPixel(x+5,11);
            vfd.drawPixel(x+7,16);
        } else {
            const auto *icon=h.night && h.code<=2?moonCloud:symbols[weatherSymbol(h.code)];
            vfd.drawXBMP(x-8,11,16,13,icon);
        }
        snprintf(text,sizeof(text),"%dC",h.temp);
        line(x-int(strlen(text))*3,34,text,0,0,true);
        if (h.rain<0) strcpy(text,"--");
        else snprintf(text,sizeof(text),"%d%%",h.rain);
        line(x+2-int(strlen(text))*5,46,text);
        rail(x+3,40,14,h.rain,s.face);
    }
}

static void countdownView(const Screen &s) {
    const auto &r=*s.local;
    if (!r.epoch) return drawMessage("COUNTDOWN","Waiting for NTP","");
    bool past=r.epoch>r.target;
    unsigned delta=past?r.epoch-r.target:r.target-r.epoch;
    statusHeader(past?"SINCE":"UNTIL",r.extras->target?r.extras->event:"New Year",s.face);
    char buf[40];
    snprintf(buf,sizeof(buf),"%u %s",delta/86400,delta/86400==1?"day":"days");
    big(3,31,buf);
    snprintf(buf,sizeof(buf),"%02u:%02u:%02u",delta/3600%24,delta/60%60,delta%60);
    big(154,31,buf);
    time_t t=r.target;
    tm local;
    localtime_r(&t,&local);
    strftime(buf,sizeof(buf),"%a %d %b %Y  %H:%M",&local);
    line(3,46,buf);
    rail(154,40,98,(delta%86400)*100/86400,s.face);
}

static void watchTime(char *buf,uint32_t ms) {
    unsigned t=ms/100;
    snprintf(buf,16,"%02u:%02u:%02u.%u",t/36000,t/600%60,t/10%60,t%10);
}

static void chronoView(const Screen &s) {
    const auto &r=*s.local;
    char buf[16];
    statusHeader("STOPWATCH",r.running?"RUNNING":r.elapsed?"STOPPED":"READY",s.face);
    line(208,8,s.clock);
    watchTime(buf,r.elapsed);
    big(3,33,buf);
    if (r.laps) {
        snprintf(buf,sizeof(buf),"LAP %u",unsigned(r.laps));
        line(153,22,buf);
        watchTime(buf,r.lap);
        line(153,34,buf,0,0,true);
    } else line(153,30,"No laps yet");
    if (!r.elapsed && !r.running) line(3,47,"Start the stopwatch in Screens");
    else rail(3,41,250,(r.elapsed%60000)/600,s.face);
}

// Tail narrows on alternating beats. Clip individual pixels at the glass edges.
static void reef(int x,int y,bool right,unsigned tick,bool small=false) {
    const uint8_t *bits=small?reefFry:reefFish;
    int w=small?13:24, h=small?7:14, stride=(w+7)/8, tail=small?9:18;
    for (int j=0;j<h;j++) for (int i=0;i<w;i++) {
        if (!(bits[j*stride+i/8] & (1u<<(i%8)))) continue;
        int u=i;
        if ((tick/3)%2 && u>tail) u=tail+(u-tail)*2/3;
        int px=x+(right?w-1-u:u);
        if (px>=0 && px<256) vfd.drawPixel(px,y+j);
    }
}

static void aquariumView(const Screen &s) {
    unsigned t=s.tick;
    static const int8_t wave[]={0,1,2,2,1,0,-1,-2,-2,-1};
    // Gently swaying fronds, a gravel bed and two columns of bubbles.
    for (int x=0;x<256;x+=3) vfd.drawPixel(x,46+(x*x/11+x)%4);
    for (int x:{9,20,68,186,229,244}) {
        int height=9+(x*13)%14;
        for (int k=0;k<height;k++) {
            int offset=wave[(t/5+x+k/4)%10]*k/height;
            int a=x+offset;
            vfd.drawPixel(a,46-k);
            if (k%5==1) {
                int dir=k%10==1?1:-1;
                vfd.drawLine(a,46-k,a+dir*3,43-k);
                vfd.drawLine(a+dir,46-k,a+dir*3,44-k);
            }
        }
    }
    for (int i=0;i<6;i++) {
        int x=(i%2?218:36)+wave[(t/3+i*2)%10];
        int y=42-(t/2+7*i)%40;
        if (i%3==0) vfd.drawCircle(x,y,2);
        else if (i%3==1) vfd.drawCircle(x,y,1);
        else vfd.drawPixel(x,y);
    }
    reef(256-int((t+202)%282),18+wave[t/4%10],false,t);
    reef(int((t+161)%282)-25,34+wave[(t/5+3)%10],true,t+2);
    for (int i=0;i<3;i++) {
        int y=i==1?11:3;
        reef(256-int((t+70+17*i)%275),y+wave[(t/4+6+i)%10],false,t+i,true);
        reef(int((t+68+16*i)%275)-22,y+wave[(t/5+2+i)%10],true,t+i,true);
    }
    vfd.setDrawColor(0);
    vfd.drawBox(61,0,134,34);
    vfd.setDrawColor(1);
    if (s.clock[0]=='-') return big(79,23,"Time sync");
    for (int i=0;i<4;i++) digit(65+21*i+(i>=2?8:0),2,s.clock[i+(i>=2)],18,30,3);
    for (int y:{10,21}) vfd.drawBox(108,y,4,4);
    for (int i=0;i<2;i++) digit(163+15*i,12,s.clock[6+i],12,20,2);
    for (int i=0;i<10;i++) {
        if (i<=pairValue(s.clock+6)/6) vfd.drawBox(162+3*i,4,2,3);
        else vfd.drawPixel(162+3*i,6);
    }
}

#include "instruments.inc"
#include "collection.inc"
#include "tools.inc"
#include "studio.inc"

#include "media.inc"
}

static void renderApp(const Screen &s) {
    const Card &c=*s.card;
    char buf[60];
    if (!s.alert && s.app==Clock) {
        if (s.clock[0]=='-') return drawMessage("TIME SYNC",s.ip,"Waiting for NTP");
        clockFace(s);
        return;
    }
    vfd.clearBuffer();
    if (s.alert) {
        snprintf(buf,sizeof(buf),"P%d",c.level);
        statusHeader(buf,"NOTIFICATION",s.face);
        line(112,8,c.title,s.tick);
        line(3,27,c.value,s.tick,0,true);
        line(3,40,c.detail,s.tick);
        unsigned w=c.ttl?(250ul*(c.ttl-s.age))/c.ttl:0;
        if (w) vfd.drawHLine(3,46,w);
    } else if (s.app==Calendar) monthView(s);
    else if (s.app==Daylight) sunView(s);
    else if (s.app==Focus) focusView(s);
    else if (s.app==PicoHealth) healthView(s);
    else if (s.app==WorldClock) worldView(*s.local);
    else if (s.app==Hourly) hourlyView(s);
    else if (s.app==Countdown) countdownView(s);
    else if (s.app==Chrono) chronoView(s);
    else if (s.app==Aquarium) aquariumView(s);
    else if (s.app==VectorDrive) driveView(s);
    else if (s.app==OrbitUTC) orbitView(s);
    else if (s.app==RainMatrix) rainView(s);
    else if (s.app==Colony) colonyView(s);
    else if (s.app==YearGrid) yearView(s);
    else if (s.app==Reactor) reactorView(s);
    else if (s.app>=Skyline) studioView(s);
    else if (s.app>=DeskNote) toolView(s);
    else if (s.app>=NightExpress && s.app<AppCount) collectionView(s);
    else if (!c.ttl && s.app!=NetworkStatus) {
        const char *names[]={"Clock","Network","Weather","Home Assistant","Now playing","Energy","Server","Local tokens","Plan limits"};
        drawMessage("WAITING FOR DATA",names[s.app],"Check sources in the dashboard");
        return;
    } else switch(s.app) {
    case NetworkStatus:
        networkView(s);
        break;
    case Weather:
        if (c.outlook) {
            const Outlook &f=*c.outlook;
            if (s.forecast) {
                fiveDays(f,s.face);
                break;
            }
            weatherIcon(c.second,s.tick,f.night);
            line(54,8,c.title,s.tick,114,true);
            big(54,26,c.value);
            line(54,36,c.detail);
            snprintf(buf,sizeof(buf),"H %d  L %dC",f.days[0].high,f.days[0].low);
            line(173,8,buf,0,0,true);
            if (c.level<0) strcpy(buf,"Rain --");
            else snprintf(buf,sizeof(buf),"Rain %d%%",c.level);
            line(173,21,buf);
            rail(173,26,78,c.level,s.face);
            snprintf(buf,sizeof(buf),"Feels %dC  Hum %d%%  Wind %d km/h",f.feels,f.humidity,f.wind);
            line(54,47,buf);
            break;
        }
        weatherIcon(c.second,s.tick);
        line(56,10,c.title,0,0,true);
        big(56,33,c.value);
        snprintf(buf,sizeof(buf),"Rain %d%%",c.level);
        line(179,25,buf);
        rail(179,29,72,c.level,s.face);
        line(56,47,c.detail);
        break;
    case Home:
        statusHeader("HA","HOME ASSISTANT",s.face);
        line(3,24,c.title,s.tick,0,true);
        line(3,36,c.value,s.tick);
        line(3,47,c.detail,s.tick);
        break;
    case Media: nowPlaying(s); break;
    case Energy: {
        int net=c.level-c.second;
        statusHeader("POWER",net<0?"LOAD > SOLAR":"SOLAR >= LOAD",s.face);
        snprintf(buf,sizeof(buf),"%d W",net<0?-net:net);
        big(3,33,buf);
        snprintf(buf,sizeof(buf),"BAT %d%%",c.third);
        line(159,20,buf);
        meter(158,24,94,10,c.third,s.face);
        snprintf(buf,sizeof(buf),"Solar %d W     Load %d W",c.level,c.second);
        line(3,47,buf);
        break;
    }
    case Usage:
    case Limits:
        usageTable(c,s.app==Limits,s.face);
        break;
    case ServerStats: {
        statusHeader("HOST","",s.face);
        line(42,8,c.title,0,72);
        line(116,8,c.value,0,31);
        line(150,8,c.detail,0);
        int stats[]={c.level,c.second,c.third};
        const char *labels[]={"CPU","RAM","DISK"};
        for (int i=0;i<3;i++) {
            snprintf(buf,sizeof(buf),"%-4s %3d%%",labels[i],stats[i]);
            line(3,22+12*i,buf);
            meter(66,15+12*i,186,8,stats[i],s.face);
        }
        break;
    }
    default: break;
    }
}

void displayHotspot(const char *name,const char *password) {
    displayStandby(false);
    vfd.clearBuffer();
    radioTower(4);
    line(51,8,"WI-FI SETUP",0,0,true);
    line(185,8,"192.168.4.1",0,0,true);
    big(51,28,name);
    line(51,45,"Password",0,0,true);
    line(111,45,password,0,0,true);
    vfd.sendBuffer();
}

// Choose a clear edge once when pinning. Keep the pin steady during animation.
static void heldOverlay(const Screen &s) {
    static int previous=-1,x=0,y=0;
    if (!s.held || s.alert || s.pinMs>=4000) { previous=-1; return; }
    int key=(s.app*ThemeCount+s.face)*4+2*s.forecast+(s.card->ttl!=0);
    if (previous!=key) {
        previous=key;
        int best=91;
        const uint8_t *pixels=displayPixels();
        auto consider=[&](int a,int b) {
            int ink=0;
            for (int j=b;j<b+10;j++) for (int i=a;i<a+9;i++)
                if (pixels[i+(j/8)*256]&(1<<(j%8))) ++ink;
            if (ink<best) { x=a; y=b; best=ink; }
        };
        // The quota tables can fill their entire rightmost column on the next update.
        if ((s.app==Usage || s.app==Limits) && s.card->ttl) {
            x=s.app==Usage?51:79;
            y=0;
            best=0;
        }
        for (int j=0;j<=40 && best;j++) consider(247,j);
        for (int j=0;j<=40 && best;j++) consider(0,j);
        for (int i=246;i>0 && best;i--) {
            consider(i,0);
            if (best) consider(i,40);
        }
    }
    // Ordered pixel fade also restores the image underneath the pin.
    unsigned step=s.pinMs<=3000?0:(s.pinMs-3000)/100;
    for (int j=0;j<10;j++) for (int i=0;i<9;i++) {
        if (unsigned((i*7+j*3)%10)<step) continue;
        bool ink=i>0 && i<8 && j>0 && j<9 && (pinBits[j-1]&(1<<(i-1)));
        vfd.setDrawColor(ink?1:0);
        vfd.drawPixel(x+i,y+j);
    }
    vfd.setDrawColor(1);
}

void displayApp(const Screen &s) {
    renderApp(s);
    heldOverlay(s);
    vfd.sendBuffer();
}

// Use the same drawing functions on scratch buffers, without sending to the VFD.
// All examples are fixed, so previews do not contain private readings.
void themeGallery(uint8_t *frames, AppId app, bool forecast) {
    Card sample{};
    sample.ttl=60000;
    RadioTrace radio;
    if (app==NetworkStatus) {
        sample.ttl=0;
        constexpr int8_t readings[]={-50,-51,-52,-51,-49,-47,-46,-52,-53,-52,-50,-48,
            -51,-51,-50,-53,-58,-62,-67,-65,-60,-54,-54,-52,-49,-47,-48,-49,-50,-52,
            -51,-51,-49,-48,-47,-50,-52,-51,-57,-55,-58,-59,-56,-50,-47,-48,-46,-47,
            -47,-46,-50,-49,-45,-48,-52,-51,-53,-50,-50,-49};
        for (unsigned i=0;i<sizeof(readings);i++) radio.sample(i,readings[i]);
    } else if (app==Weather) {
        strcpy(sample.title,"Melbourne");
        strcpy(sample.value,"18.2 C");
        strcpy(sample.detail,"Light rain");
        static const Outlook weather={{{22,14,61,64},{25,13,2,21},{28,16,0,0},{30,17,3,10},
                                        {19,12,95,100},{18,9,80,72}},5,17,71,14,false};
        sample.outlook=&weather;
        sample.level=64;
        sample.second=61;
    } else if (app==Media) {
        strcpy(sample.title,"Signals in the Dark");
        strcpy(sample.detail,"SPOTIFY / Harbour Lights");
        sample.level=94;
        sample.second=233;
        sample.moving=true;
    } else if (app==Limits) {
        char *rows[]={sample.title,sample.value,sample.detail};
        for(int i=0;i<3;i++) {
            sample.shortBars[i]=i==1?-1:15+i*23;
            sample.bars[i]=26+i*27;
            snprintf(rows[i],40,"%9s%9s%10s",i==1?"--":i?"61%":"15%",
                     i==0?"26%":i==1?"53%":"80%",i==2?"Sun 09:00":"Fri 03:00");
        }
    }
    uint8_t *live=vfd.getBufferPtr();
    for(unsigned i=0;i<ThemeCount;i++) {
        vfd.target(frames+i*frameBytes);
        Screen view={app,&sample,"18:42:36","Fri 24 Jul","192.0.2.17",-49,i,2,0,false,forecast,nullptr,&radio};
        static_assert(int(VisualiserCount)==int(ThemeCount),"Gallery uses six tiles");
        if (app==Media) view.visualiser=i;
        renderApp(view);
    }
    vfd.target(live);
}
