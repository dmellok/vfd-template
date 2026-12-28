// Extended screens. All drawing stays in the VFD's existing 256 by 50 buffer.
static void expressView(const Screen &s) {
    int tick=s.tick%24000;
    // Layers move at different speeds. The middle of the skyline stays low under the clock.
    for (int i=0;i<24;i++) {
        int x=(i*53+7)%256;
        if (x<78 || x>177) vfd.drawPixel(x,1+(i*i+5*i)%10);
    }
    for (int i=0;i<32;i++) {
        int x=(i*8+256-(tick/3)%256)%256;
        int h=4+(i*13+i*i*3)%15;
        if (x>70 && x<180) h=3+i%4;
        vfd.drawFrame(x,28-h,8,h);
        if (h>14) vfd.drawVLine(x+4,24-h,4);
        for (int j=0;j<h-3;j+=4) vfd.drawHLine(x+2+(i+j/4)%2*2,30-h+j,2);
    }
    big(94,17,s.clock);
    int engine=(tick*3+148)%360-32;
    for (int i=0;i<3;i++) {
        int x=engine-33*i;
        if (x<-32) x+=360;
        // Draw partial cars at both edges without wrapping negative coordinates.
        for (int y=0;y<12;y++) for (int j=0;j<32;j++) {
            if (x+j<0 || x+j>255) continue;
            int u=i==1 && j>15 ? 31-j : i==2 ? 31-j : j;
            if (expressBits[4*y+u/8]&(1<<(u%8))) vfd.drawPixel(x+j,y+29);
        }
    }
    vfd.drawHLine(0,41,256);
    for (int x=0;x<256;x++) {
        int u=(x+tick)%32;
        if (u<3) vfd.drawVLine(x,42,8);
        else if (u<11 || u>23) vfd.drawPixel(x,42+(u<11?10-u:u-24));
    }
}

static void thermalView(const Screen &s) {
    const Outlook *f=s.card->outlook;
    if (!s.card->ttl || !f) return drawMessage("THERMAL RANGE","Waiting for forecast","Enable automatic weather in Sources");
    int low=99,high=-99;
    for (auto &d:f->days) {
        if (d.high>high) high=d.high;
        if (d.low<low) low=d.low;
    }
    const char *days[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
    line(2,8,"6 DAY");
    line(2,19,"HIGH");
    line(2,30," / C");
    line(2,45,"LOW");
    for (int i=0;i<6;i++) {
        int x=49+37*i;
        const Daily &d=f->days[i];
        line(x-(i?7:12),8,i?days[(f->weekday+i)%7]:"TODAY");
        auto position=[&](int n){return high==low?29:38-(n-low)*18/(high-low);};
        int y=position(d.high),b=position(d.low);
        vfd.drawVLine(x,y,b-y+1);
        vfd.drawHLine(x-6,y,13);
        vfd.drawHLine(x-6,b,13);
        for (int j=y+2;j<b;j+=3) vfd.drawHLine(x-2,j,5);
        char label[8];
        snprintf(label,sizeof(label),"%d",d.high);
        line(x-int(strlen(label))*5/2,16,label);
        snprintf(label,sizeof(label),"%d",d.low);
        line(x-int(strlen(label))*5/2,48,label);
        if (i) for (int j=2;j<49;j+=4) vfd.drawPixel(x-18,j);
    }
}

static void officeView(const LocalReadings &r) {
    if (!r.epoch) return drawMessage("OFFICE HOURS","Waiting for NTP","");
    line(2,7,"09-17  M-F");
    line(72,7,"NOW");
    for (int i=1;i<=4;i++) {
        char buf[6];
        snprintf(buf,sizeof(buf),"+%dh",6*i);
        line(76+36*i-10,7,buf);
    }
    // A common UTC timeline with each city's offset recalculated across DST transitions.
    for (int j=0;j<4;j++) {
        const City &city=cities[r.world->zones[j]];
        int y=17+10*j;
        line(2,y,r.world->name(j),0,70);
        for (int i=0;i<24;i++) {
            time_t stamp=r.epoch+3600*i;
            tm civil{};
            stamp+=cityOffset(city,stamp)*60;
            gmtime_r(&stamp,&civil);
            bool open=civil.tm_wday>=1 && civil.tm_wday<=5 && civil.tm_hour>=9 && civil.tm_hour<17;
            int x=76+6*i;
            if (open) vfd.drawBox(x,y-5,5,6);
            else vfd.drawHLine(x,y-2,i%6?2:4);
            if (!i) line(227,y,open?"OPEN":"OFF");
        }
    }
    vfd.drawFrame(74,10,9,39);
}

static void tesseractView(const Screen &s) {
    int t=(s.tick/2)%60;
    int px[16],py[16];
    auto turn=[](int &x,int &y,int angle) {
        int u=hand(angle+15,x)-hand(angle,y);
        y=hand(angle,x)+hand(angle+15,y);
        x=u;
    };
    for (int i=0;i<16;i++) {
        int x=(i&1)?100:-100,y=(i&2)?100:-100,z=(i&4)?100:-100,w=(i&8)?100:-100;
        turn(x,w,t);
        turn(y,z,(t+8)%60);
        turn(x,y,5);
        int depth=600-z-w;
        px[i]=78+x*132/depth;
        py[i]=24+y*58/depth;
    }
    for (int i=0;i<16;i++) {
        for (int bit:{1,2,4,8}) if (!(i&bit)) vfd.drawLine(px[i],py[i],px[i|bit],py[i|bit]);
        vfd.drawBox(px[i]-1,py[i]-1,3,3);
    }
    for (int x:{3,153}) {
        vfd.drawVLine(x,2,46);
        for (int y=4;y<49;y+=5) vfd.drawHLine(x==3?x:x-3,y,y==24?4:2);
    }
    char text[20];
    line(164,8,"4D   /   XW + YZ");
    big(163,27,"Tesseract");
    snprintf(text,sizeof(text),"XW %03d   YZ %03d",t*6,(t+8)%60*6);
    line(164,39,text);
    for (int i=0;i<30;i++) vfd.drawVLine(164+3*i,44,i<=t/2?5:1);
}

static void airView(const Screen &s) {
    const auto *f=s.card->outlook;
    if (!s.card->ttl || !f) return drawMessage("AIR DESK","Waiting for weather","Enable automatic weather in Sources");
    // Anemometer. The blades stop at zero wind.
    int t=(s.tick%600)*(f->wind>30?30:f->wind)/10;
    for (int i=0;i<3;i++) {
        int a=t+20*i;
        vfd.drawLine(25,24,25+hand(a,17),24-hand(a+15,17));
        vfd.drawCircle(25+hand(a,17),24-hand(a+15,17),4);
    }
    vfd.drawDisc(25,24,3);
    char text[15];
    line(54,9,"WIND");
    snprintf(text,sizeof(text),"%d",f->wind);
    big(53,29,text);
    line(54,45,"km/h");
    for (int x:{93,173}) for (int y=2;y<49;y+=3) vfd.drawPixel(x,y);
    line(105,9,"HUMIDITY");
    snprintf(text,sizeof(text),"%d%%",f->humidity);
    big(104,29,text);
    meter(105,37,56,8,f->humidity,s.face);
    line(185,9,"FEELS LIKE");
    snprintf(text,sizeof(text),"%d C",f->feels);
    big(184,29,text);
    snprintf(text,sizeof(text),"AIR %.9s",s.card->value);
    line(185,45,text);
}

// Depth-first maze construction, with a bounded stack and a visible route to the exit.
struct Labyrinth {
    static constexpr int cols=30,rows=9,size=cols*rows;
    uint16_t stack[size]{},route[size]{};
    uint8_t paths[size]{};
    int depth=1,seen=0,solution=0;
    unsigned last=0,seed=0;
    void reset(unsigned n) {
        memset(paths,0,sizeof(paths));
        stack[0]=0;
        depth=seen=1;
        solution=0;
        seed=n+91;
    }
    void advance() {
        if (!depth) return;
        int p=stack[depth-1],x=p%cols,y=p/cols;
        const int step[]={1,cols,-1,-cols};
        bool inside[]={x<cols-1,y<rows-1,x>0,y>0};
        int choices[4],count=0;
        for (int i=0;i<4;i++) if (inside[i] && !paths[p+step[i]]) choices[count++]=i;
        if (!count) { --depth; return; }
        seed=1664525u*seed+1013904223u;
        int i=choices[(seed>>16)%count],next=p+step[i];
        paths[p]|=1<<i;
        paths[next]|=1<<((i+2)%4);
        stack[depth++]=next;
        ++seen;
        if (next==size-1) {
            solution=depth;
            memcpy(route,stack,depth*sizeof(stack[0]));
        }
    }
};

static void mazeView(const Screen &s) {
    static Labyrinth lab;
    unsigned tick=s.tick?(s.tick-1)%150+1:0;
    unsigned batch=s.tick?(s.tick-1)/150:0;
    if (!lab.seen || s.tick<lab.last || (!lab.last && tick) ||
        (lab.last && (lab.last-1)/150!=batch)) lab.reset(batch);
    // A completed maze is the still frame. Animated builds finish in 9 seconds.
    unsigned target=tick?tick*6:540;
    unsigned done=(lab.seen-1)*2+1-lab.depth;
    while (done++<target && lab.depth) lab.advance();
    lab.last=s.tick;
    auto x=[](int p){return 4+5*(p%Labyrinth::cols);};
    auto y=[](int p){return 4+5*(p/Labyrinth::cols);};
    vfd.drawFrame(1,1,152,47);
    for (int i=0;i<lab.size;i++) {
        int a=x(i),b=y(i);
        if (!lab.paths[i]) { vfd.drawPixel(a,b); continue; }
        if (!(lab.paths[i]&1)) vfd.drawVLine(a+3,b-2,6);
        if (!(lab.paths[i]&2)) vfd.drawHLine(a-2,b+3,6);
    }
    int pos=0;
    if (lab.depth) pos=lab.stack[lab.depth-1];
    else if (lab.solution) {
        int at=tick>=90 && tick<136?(tick-90)*(lab.solution-1)/46:lab.solution-1;
        for (int i=1;i<=at;i++)
            vfd.drawLine(x(lab.route[i-1]),y(lab.route[i-1]),x(lab.route[i]),y(lab.route[i]));
        pos=lab.route[at];
    }
    vfd.drawBox(x(pos)-1,y(pos)-1,3,3);
    line(162,8,"MAZE   /   30 x 9");
    big(161,28,lab.depth?"Carving":pos==lab.size-1?"Solved":"Tracing");
    char text[20];
    snprintf(text,sizeof(text),"%d / 270 CELLS",lab.seen);
    line(162,43,text);
}

static void binaryView(const Screen &s) {
    if (!s.local->epoch) return drawMessage("BINARY CLOCK","Waiting for NTP",s.ip);
    const char *names[]={"HOURS","MINUTES","SECONDS"};
    for (int i=0;i<3;i++) {
        int x=7+i*85;
        line(x,8,names[i]);
        for (int j=0;j<2;j++) {
            char c=s.clock[3*i+j];
            digit(x+18*j,14,c,15,27,2);
            for (int b=0;b<4;b++) {
                int a=x+41+13*j,y=13+9*(3-b);
                if ((c-'0')&(1<<b)) vfd.drawBox(a,y,10,6);
                else vfd.drawFrame(a,y,10,6);
            }
        }
        if (i<2) for (int y=4;y<47;y+=4) vfd.drawPixel(x+74,y);
    }
}

static void scopeView(const Screen &s) {
    // Two mathematical channels, projected both against time and against each other.
    int phase=s.tick%60;
    int a=2+s.tick/60%3,b=a+1;
    for (int x=4;x<=112;x+=9)
        for (int y=4;y<=46;y+=7) vfd.drawPixel(x,y);
    int oldX=0,oldY=0;
    for (int i=0;i<=60;i++) {
        int x=58+hand(i*a+phase,49),y=25+hand(i*b,21);
        if (i) vfd.drawLine(oldX,oldY,x,y);
        oldX=x; oldY=y;
    }
    vfd.drawBox(oldX-1,oldY-1,3,3);
    vfd.drawVLine(117,2,46);
    char text[26];
    snprintf(text,sizeof(text),"XY  /  %d:%d    PHASE %03d",a,b,phase*6);
    line(126,8,text);
    for (int ch=0;ch<2;ch++) {
        int y=21+18*ch;
        line(126,y+3,ch?"Y":"X");
        int last=0;
        for (int i=0;i<=59;i++) {
            int v=y+hand(i*(ch?b:a)+(ch?0:phase),7);
            if (i) vfd.drawLine(134+2*i,last,136+2*i,v);
            last=v;
        }
    }
}

static void pulseView(const LocalReadings &r) {
    const LoopStats &l=*r.loops;
    line(3,8,"PICO  /  APP LOOP");
    if (!l.count) return big(3,32,"Sampling...");
    char text[24];
    snprintf(text,sizeof(text),"%u /s",unsigned(l.rates[l.length-1]));
    big(2,28,text);
    snprintf(text,sizeof(text),"GAP %lu ms",(unsigned long)l.peak);
    line(3,44,text);
    int top=0;
    for (auto v:l.rates) if (v>top) top=v;
    snprintf(text,sizeof(text),"%u SAMPLES",l.count);
    line(94,8,text);
    snprintf(text,sizeof(text),"MAX %u/s",unsigned(top));
    line(254-5*int(strlen(text)),8,text);
    if (!top) top=1;
    for (int j=0;j<4;j++) for (int x=94;x<254;x+=4) vfd.drawPixel(x,14+10*j);
    for (int i=l.length-int(l.count);i<l.length;i++) {
        int h=30*l.rates[i]/top;
        vfd.drawBox(94+4*i,45-h,3,h+1);
    }
}

static void jumpView(const Screen &s) {
    // Pin-hole projection along the flight axis. Stars respawn at the far plane.
    int t=s.tick%120;
    for (int i=0;i<112;i++) {
        int z=130-(t+71*i)%120;
        int u=(i*163+71)%251-125, v=(i*i*11+i*13+1)%67-33;
        int x=128+50*u/z,y=24+50*v/z;
        if (x<1 || x>254 || y<1 || y>48) continue;
        int trail=z<60?5:1;
        vfd.drawLine(x,y,128+50*u/(z+trail),24+50*v/(z+trail));
    }
    vfd.setDrawColor(0);
    vfd.drawBox(97,16,62,17);
    vfd.setDrawColor(1);
    line(104,28,s.clock,0,0,true);
    for (int side:{-1,1}) {
        int x=128+side*31;
        vfd.drawVLine(x,17,15);
        for (int y:{17,31}) vfd.drawHLine(side<0?x:x-5,y,6);
        for (int i=0;i<6;i++) {
            int u=128+side*(86+7*i);
            int h=2+i*2;
            vfd.drawLine(u,24-h,u+side*4,20-h);
            vfd.drawLine(u,24+h,u+side*4,28+h);
        }
    }
    crosshair(128,9);
    crosshair(128,40);
}

static void trafficView(const Screen &s) {
    const LocalReadings &r=*s.local;
    const auto &m=*r.traffic;
    line(3,8,"MQTT  /  SESSION");
    line(254-5*int(strlen(r.broker)),8,r.broker);
    for (int i=0;i<2;i++) {
        uint32_t count=i?m.published:m.received,age=r.nowMs-(i?m.lastTx:m.lastRx);
        int y=21+19*i;
        line(3,y+3,i?"STATE TX":"ALL RX");
        char text[18];
        snprintf(text,sizeof(text),"%lu",(unsigned long)count);
        line(50,y+3,text,0,0,true);
        for (int x=115;x<198;x+=4) vfd.drawPixel(x,y);
        if (count) {
            unsigned seconds=age/1000;
            snprintf(text,sizeof(text),"%lus ago",(unsigned long)seconds);
            int pos=115+(i?1:-1)*int((s.tick*4)%79)+(i?0:78);
            if (seconds<3) {
                vfd.drawLine(pos-3,y,pos,y-5);
                vfd.drawLine(pos,y-5,pos+2,y+5);
                vfd.drawLine(pos+2,y+5,pos+5,y);
            }
        } else strcpy(text,"Waiting");
        line(254-int(strlen(text))*5,y+3,text);
    }
}

static void sandView(const Screen &s) {
    if (!s.local->epoch) return drawMessage("HOURGLASS","Waiting for NTP",s.ip);
    const tm &civil=s.local->local;
    int elapsed=civil.tm_min*60+civil.tm_sec, remaining=3600-elapsed;
    for (int y:{1,47}) vfd.drawBox(8,y,53,2);
    // Transfer dots between equal triangular chambers, ordered from the neck down.
    int grains=elapsed*210/3600;
    int n=0;
    for (int j=0;j<20;j++) {
        for (int k=0;k<=j;k++,n++) {
            int x=34-j+2*k;
            if (n<210-grains) vfd.drawPixel(x,23-j);
            if (n>=210-grains) vfd.drawPixel(x,26+j);
        }
        for (int side:{-1,1}) {
            vfd.drawPixel(34+side*(j+2),23-j);
            vfd.drawPixel(34+side*(j+2),26+j);
        }
    }
    vfd.drawVLine(34,24+s.tick%14,2);
    char text[30];
    snprintf(text,sizeof(text),"UNTIL  %02d:00",(civil.tm_hour+1)%24);
    line(76,8,text);
    line(213,8,s.clock);
    snprintf(text,sizeof(text),"%02d%02d",remaining/60,remaining%60);
    for (int i=0;i<4;i++) digit(76+23*i+(i>=2?10:0),14,text[i],19,30,3);
    for (int y:{21,34}) vfd.drawBox(122,y,3,3);
    snprintf(text,sizeof(text),"%02d%%",elapsed/36);
    big(192,29,text);
    meter(192,36,60,8,elapsed/36,s.face);
}

static void collectionView(const Screen &s) {
    switch (s.app) {
    case NightExpress: return expressView(s);
    case ThermalRange: return thermalView(s);
    case OfficeHours: return officeView(*s.local);
    case Tesseract: return tesseractView(s);
    case AirDesk: return airView(s);
    case Maze: return mazeView(s);
    case BinaryClock: return binaryView(s);
    case SignalLab: return scopeView(s);
    case PicoPulse: return pulseView(*s.local);
    case StarJump: return jumpView(s);
    case BrokerTraffic: return trafficView(s);
    case Hourglass: return sandView(s);
    default: return;
    }
}
