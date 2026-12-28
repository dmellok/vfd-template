// Single-bit instruments share the display's digit cells, dial samples and text helpers.
static void crosshair(int x,int y) {
    vfd.drawHLine(x-1,y,3);
    vfd.drawVLine(x,y-1,3);
}

static void driveView(const Screen &s) {
    int t=s.tick%3600;
    // The perspective grid and sun move at different rates.
    int van=128+hand(t/3,14);
    for (int i=0;i<32;i++) {
        int x=62+(i*73)%132, y=1+(i*i*3+i*7)%17;
        if (x<110 || x>146) {
            if ((t/4+i)%19==0) crosshair(x,y);
            else vfd.drawPixel(x,y);
        }
    }
    for (int y=-12;y<=12;y++) {
        if (y>=-3 && (y+3)%3==0) continue;
        int w=12;
        while (w*w+y*y>144) --w;
        vfd.drawHLine(128-w,14+y,2*w+1);
    }
    // Triangulated ridges on either side of the road.
    for (int side:{-1,1}) {
        auto px=[&](int u){return side<0?u:255-u;};
        int x=0, y=20;
        for (int i=0;i<9;i++) {
            int a=10+12*i;
            int h= i==8 ? 27 : 13+(i*13+(side<0?0:4))%10+i/2;
            vfd.drawLine(px(x),y,px(a),h);
            vfd.drawLine(px(a),h,px(a+(i%2?10:-7)),27);
            if (h<18) vfd.drawLine(px(a),h,px(a+2),24);
            x=a; y=h;
        }
    }
    vfd.drawHLine(0,27,256);
    for (int side:{-1,1}) {
        for (int w:{43,80,119,168,236,350}) {
            int edge=side>0?255-van:van;
            int z=w>edge?21*edge/w:21;
            vfd.drawLine(van+side*w*2/21,29,van+side*w*z/21,27+z);
        }
        vfd.drawLine(van+side*2,28,van+side*38,49);
    }
    for (int i=0;i<4;i++) {
        int p=(t+9*i)%36, y=2+p*(p+20)/96;
        for (int x=0;x<van-2*y;x+=3) vfd.drawHLine(x,27+y,2);
        for (int x=254;x>van+2*y;x-=3) vfd.drawHLine(x,27+y,2);
        int h=1+y/6;
        if (y+h>23) h=23-y;
        vfd.drawBox(van-y/11,27+y,1+2*(y/11),h);
    }
    line(3,9,s.clock,0,0,true);
    line(253-5*int(strlen(s.date)),8,s.date);
}

static void orbitView(const Screen &s) {
    if (!s.local->epoch) return drawMessage("ORBIT UTC","Waiting for NTP",s.ip);
    time_t epoch=s.local->epoch;
    tm utc{};
    gmtime_r(&epoch,&utc);
    char text[32];
    int t=s.tick%120;
    for (int i=1;i<=34;i++) {
        int x=(i*67)%95+1,y=(i*i+7*i)%46+2;
        if ((x-48)*(x-48)+(y-24)*(y-24)>520) {
            if (i%7==0) crosshair(x,y);
            else vfd.drawPixel(x,y);
        }
    }
    // Rotate lines of longitude across the visible hemisphere.
    vfd.drawCircle(48,24,20);
    for (int y:{-15,-8,0,8,15}) {
        int w=y==0?20:(y==8 || y==-8)?18:13;
        vfd.drawHLine(48-w,24+y,2*w+1);
    }
    for (int i=0;i<5;i++) {
        int longitude=(i*12+t)%60/2+45;
        int x=48;
        for (int y=-19;y<=20;y++) {
            int r=20;
            while (y*y+r*r>400) --r;
            int next=48+hand(longitude,r);
            vfd.drawLine(x,23+y,next,24+y);
            x=next;
        }
    }
    // An inclined orbital track passes behind the globe on its far side.
    auto point=[](int a,int &x,int &y) {
        x=48+hand(a,41);
        y=24+hand(a+15,10)-hand(a,13);
    };
    for (int i=0;i<60;i++) {
        int x,y;
        point(i,x,y);
        if (i>15 && i<45 && (x-48)*(x-48)+(y-24)*(y-24)<490) continue;
        vfd.drawPixel(x,y);
    }
    int x,y;
    point(t%60,x,y);
    vfd.setDrawColor(0);
    vfd.drawDisc(x,y,4);
    vfd.setDrawColor(1);
    vfd.drawBox(x-1,y-1,3,3);
    vfd.drawVLine(x-3,y-2,5);
    vfd.drawVLine(x+3,y-2,5);
    vfd.drawHLine(x-3,y,7);
    snprintf(text,sizeof(text),"UTC   /   %04d-%02d-%02d",utc.tm_year+1900,utc.tm_mon+1,utc.tm_mday);
    line(103,8,text);
    snprintf(text,sizeof(text),"D%03d",utc.tm_yday+1);
    line(230,8,text);
    strftime(text,sizeof(text),"%H:%M:%S",&utc);
    x=104;
    for (char *p=text;*p;++p) {
        if (*p==':') {
            for (int j:{19,29}) vfd.drawBox(x+1,j,3,3);
            x+=9;
        } else {
            digit(x,13,*p,17,23,2);
            x+=22;
        }
    }
    for (int i=0;i<60;i++) {
        int h=i%5?2:5;
        int px=103+i*5/2;
        if (i<=utc.tm_sec) vfd.drawBox(px,47-h,1+(i%2),h);
        else vfd.drawVLine(px,46-(i%5==0),1+(i%5==0));
    }
}

static void rainView(const Screen &s) {
    const auto *f=s.card->outlook;
    int start=f && s.card->ttl?f->upcoming(s.local->epoch):-1;
    int peak=f?f->rainPeak(start):-1;
    if (peak<0) return drawMessage("RAIN MATRIX","Waiting for hourly rain","Enable automatic weather in Sources");
    line(3,8,"RAIN  /  6H PEAK");
    vfd.drawXBMP(3,15,24,13,stratusBits);
    if (peak) for (int i=0;i<4;i++) {
        int y=30+(s.tick+3*i)%8;
        vfd.drawLine(8+5*i,y,6+5*i,y+3);
    }
    char text[14];
    snprintf(text,sizeof(text),"%d",peak);
    int x=78-15*int(strlen(text));
    for (char *p=text;*p;p++,x+=15) digit(x,15,*p,13,23,2);
    line(80,37,"%",0,0,true);
    for (int i=0;i<18;i++) {
        if (i*100<peak*18) vfd.drawBox(3+5*i,45,4,3);
        else vfd.drawHLine(3+5*i,47,3);
    }
    for (int y=2;y<49;y+=3) vfd.drawPixel(97,y);
    for (int i=0;i<6;i++) {
        const Hour &h=f->hours[start+i];
        int mid=112+26*i;
        if (h.rain>=0) snprintf(text,sizeof(text),"%d%%",h.rain);
        else strcpy(text,"--");
        line(mid-int(strlen(text))*5/2,8,text);
        for (int n=0;n<9;n++) {
            int y=36-3*n;
            if (h.rain*9>n*100) vfd.drawBox(mid-8,y,17,2);
            else if (h.rain>=0) {
                vfd.drawPixel(mid-8,y+1);
                vfd.drawPixel(mid+8,y+1);
            }
        }
        if (h.rain>=0) vfd.drawHLine(mid-8,38,17);
        unsigned mins=((h.at+f->offset)%86400)/60;
        if (mins%60) snprintf(text,sizeof(text),"%02u%02u",mins/60,mins%60);
        else snprintf(text,sizeof(text),"%02uh",mins/60);
        line(mid-int(strlen(text))*5/2,48,text);
    }
}

// Conway's Life. Each column packs 22 cells, so two generations use 704 bytes.
struct LifePanel {
    static constexpr int width=88, height=22;
    uint32_t field[2][width]{};
    unsigned generation=0, lastTick=0;
    int population=0;

    void seed(unsigned batch) {
        uint32_t state=0x8e5a37b1u+batch;
        generation=population=0;
        for (int x=0;x<width/2;x++) {
            uint32_t column=0;
            for (int y=0;y<height;y++) {
                state=1664525u*state+1013904223u;
                if ((state>>24)<78) {
                    column|=1u<<y;
                    population+=2;
                }
            }
            field[0][x]=field[0][width-1-x]=column;
        }
    }

    void step() {
        const auto *a=field[generation%2];
        auto *b=field[(++generation)%2];
        population=0;
        for (int x=0;x<width;x++) {
            uint32_t left=a[x?x-1:width-1],mid=a[x],right=a[(x+1)%width];
            b[x]=0;
            auto count=[&](int y){return ((left>>y)&1)+((mid>>y)&1)+((right>>y)&1);};
            for (int y=0;y<height;y++) {
                unsigned alive=(mid>>y)&1;
                unsigned n=count(y?y-1:height-1)+count(y)+count((y+1)%height)-alive;
                if (n==3 || (alive && n==2)) {
                    b[x]|=1u<<y;
                    ++population;
                }
            }
        }
    }
};

static void colonyView(const Screen &s) {
    static LifePanel panel;
    unsigned tick=s.tick/2;
    if (!tick || tick<panel.lastTick || tick/125!=panel.lastTick/125 || !panel.population)
        panel.seed(tick/125);
    else if (tick!=panel.lastTick) panel.step();
    panel.lastTick=tick;
    for (int x=0;x<panel.width;x++) {
        uint32_t cells=panel.field[panel.generation%2][x];
        for (int y=0;y<panel.height;y++) if (cells&(1u<<y)) {
            vfd.drawHLine(4+2*x,3+2*y,2);
            vfd.drawPixel(4+2*x,4+2*y);
        }
    }
    for (int i=0;i<=176;i+=8) {
        vfd.drawPixel(4+i,0);
        vfd.drawPixel(4+i,49);
    }
    for (int x:{1,182}) {
        vfd.drawVLine(x,0,5);
        vfd.drawVLine(x,45,5);
    }
    char buf[16];
    line(190,8,"COLONY");
    for (int i=0;i<3;i++) vfd.drawLine(236+6*i,8,240+6*i,2);
    snprintf(buf,sizeof(buf),"%04d",panel.population);
    big(189,26,buf);
    line(230,26,"LIVE");
    snprintf(buf,sizeof(buf),"GEN   %04u",panel.generation);
    line(190,37,buf);
    for (int i=0;i<16;i++) {
        int h=i*int(panel.width*panel.height)<panel.population*16?6:1;
        vfd.drawBox(190+4*i,48-h,3,h);
    }
}

static void yearView(const Screen &s) {
    const auto &r=*s.local;
    if (!r.epoch) return drawMessage("YEAR GRID","Waiting for NTP",s.ip);
    const auto &d=r.local;
    int year=1900+d.tm_year, total=365+leapYear(year);
    int start=(d.tm_wday+6+371-d.tm_yday)%7; // Jan 1, Monday first
    int minutes=d.tm_hour*60+d.tm_min;
    int units=(d.tm_yday*1440+minutes)*1000/(total*1440);
    char text[20];
    snprintf(text,sizeof(text),"YEAR   /   %04d",year);
    line(3,8,text);
    digit(3,13,'0'+units/100,16,22,2);
    digit(23,13,'0'+units/10%10,16,22,2);
    vfd.drawBox(42,32,3,3);
    digit(49,13,'0'+units%10,16,22,2);
    big(68,34,"%");
    snprintf(text,sizeof(text),"DAY %03d / %03d",d.tm_yday+1,total);
    line(3,47,text);
    int day=start;
    tm m=d;
    for (m.tm_mon=0;m.tm_mon<12;m.tm_mon++) {
        int days=monthLength(m);
        int x=92+3*((day+days/2)/7);
        char name[]={"JFMAMJJASOND"[m.tm_mon],0};
        line(x,8,name);
        if (m.tm_mon==d.tm_mon) vfd.drawHLine(x-2,10,8);
        day+=days;
    }
    // Each column is a week. Filled cells are complete days, a cross marks today.
    for (int i=0;i<total;i++) {
        int x=93+3*((start+i)/7),y=13+5*((start+i)%7);
        if (i<d.tm_yday) vfd.drawBox(x,y,2,3);
        else if (i==d.tm_yday) {
            vfd.drawVLine(x,y-1,5);
            vfd.drawHLine(x-1,y+1,3);
        } else vfd.drawPixel(x,y+1);
    }
}

static void reactorView(const Screen &s) {
    // Real time drives the guide even when decorative motion is disabled.
    unsigned cycle=s.sceneMs%16000;
    int phase=cycle/4000, progress=cycle%4000;
    int amount=phase==0?progress:phase==1?4000:phase==2?4000-progress:0;
    int radius=7+amount*10/4000;
    auto spoke=[](int a,int r,int b,int end) {
        vfd.drawLine(48+hand(a,r),24-hand(a+15,r),48+hand(b,end),24-hand(b+15,end));
    };
    for (int i=0;i<60;i+=3) spoke(i,21,i,i%15?22:24);
    for (int i=0;i<60;i+=10) {
        int a=i+s.tick%60;
        spoke(a,radius,a+10,radius);
        spoke(a,radius,a+5,5);
        spoke(a+5,5,a+15,5);
    }
    vfd.drawDisc(48,24,1+amount/2000);
    for (int i=0;i<6;i++) {
        int n=1+amount*13/4000;
        for (int y:{21-i*3,27+i*3}) {
            vfd.drawHLine(19-n,y,n);
            vfd.drawHLine(77,y,n);
        }
    }
    const char *labels[]={"INHALE","HOLD","EXHALE","HOLD"};
    line(99,8,"REACTOR  /  4 x 4");
    big(98,29,labels[phase]);
    digit(226,3,'4'-progress/1000,20,27,3);
    line(249,30,"s");
    for (int i=0;i<4;i++) {
        int x=99+i*39;
        for (int j=0;j<9;j++) {
            int h=i<phase || (i==phase && j*4000<=progress*9)?7:1;
            vfd.drawBox(x+4*j,44-h,3,h);
        }
        if (phase==i) vfd.drawHLine(x,47,35);
    }
}
