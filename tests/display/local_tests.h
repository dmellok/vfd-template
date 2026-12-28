#include "rotation.h"
#include <cassert>

static void checkLocalApps() {
    using namespace apps;
    uint8_t order[]={2,0,1,3,4,5,6,8,7}, times[]={25,8,12,0,12,10,10,12,12};
    Rotation r;
    r.tag=0;
    r.restore(order,times);
    assert(r.valid() && !r.enabled(Home) && r.seconds[Home]==10);
    assert(r.order[0]==Weather && r.order[9]==Calendar);
    r.duration(Clock,0);
    auto ready=[](int id){return id!=NetworkStatus;};
    assert(r.next(Weather,1,ready)==Media);
    assert(r.next(Media,-1,ready)==Weather);
    assert(r.next(Media,-1,[](int){return false;})==NetworkStatus);
    assert(r.next(Media,-1,[](int){return false;},true)==Media);
    assert(r.seconds[Clock]==25);
    for (int i=0;i<AppCount;i++) r.duration(i,0);
    assert(!r.valid());
    r.disabled[0]=r.disabled[1]=0;
    r.order[0]=r.order[2];
    assert(!r.valid());

    RotationV1 prior{0x524f5401,1u<<Home,13,{2,1,0,3,4,5,6,7,8,9,10,12,11},
                     {25,8,13,11,12,10,10,12,12,10,10,12,8}};
    r.upgrade(prior);
    assert(r.valid() && r.order[0]==Weather && r.order[11]==PicoHealth);
    assert(!r.enabled(Home) && r.seconds[Home]==11 && r.seconds[Weather]==13);
    r.duration(Aquarium,0);
    assert(!r.enabled(Aquarium) && r.next(Chrono,1,ready)==VectorDrive);
    r.count=18;
    memset(r.order+18,0,14);
    memset(r.seconds+18,0,14);
    r.restore(order,times);
    assert(r.valid() && r.count==AppCount && !r.enabled(Aquarium) && !r.enabled(Home));
    assert(r.order[0]==Weather && r.seconds[Home]==11 && r.order[23]==Reactor);
    assert(r.next(Sailing,1,ready)==Weather && r.next(Weather,-1,ready)==Sailing);
    RotationV2 v2{0x524f5402,1u<<Reactor,24,{},{}};
    memcpy(v2.order,r.order,24);
    memcpy(v2.seconds,r.seconds,24);
    r.upgrade(v2);
    assert(r.valid() && !r.enabled(Reactor) && r.order[0]==Weather && r.order[24]==NightExpress);
    assert(r.seconds[Home]==11 && r.next(YearGrid,1,ready)==NightExpress);
    r.count=36;
    memset(r.order+36,0,28);
    memset(r.seconds+36,0,28);
    r.restore(order,times);
    assert(r.valid() && r.count==64 && r.order[63]==Sailing && r.order[0]==Weather);
    for (int i=36;i<64;i++) r.duration(i,0);
    assert(!r.enabled(Sailing) && !r.enabled(DeskNote) && r.enabled(Clock) && r.valid());
    r.duration(PicoPulse,0);
    r.duration(Hourglass,0);
    assert(!r.enabled(PicoPulse) && !r.enabled(Hourglass) && r.enabled(Clock) && r.enabled(Home));
    assert(r.next(SignalLab,1,ready)==StarJump && r.next(Weather,-1,ready)==BrokerTraffic);
    r.duration(PicoPulse,123);
    assert(r.valid() && r.enabled(PicoPulse) && r.seconds[PicoPulse]==123);
    r.duration(Sailing,180);
    assert(r.enabled(Sailing) && r.next(Weather,-1,ready)==Sailing);
    Desk desk{};
    desk.startRounds(0xfffff000u);
    uint32_t total=desk.timers[3].duration;
    assert(total==345000 && !desk.finish(3,0xfffff000u+total-1));
    assert(desk.finish(3,0xfffff000u+total) && !desk.finish(3,0xfffff000u+total+1));
    LoopStats stats;
    for (unsigned i=0;i<=500;i++) stats.sample(0xfffffff0u+2*i);
    assert(stats.rates[39]==500 && stats.peak==2 && stats.count==1);
    Labyrinth lab;
    for (int batch=0;batch<25;batch++) {
        lab.reset(batch);
        for (int i=0;i<540;i++) lab.advance();
        assert(!lab.depth && lab.seen==270 && lab.solution>0 && lab.route[lab.solution-1]==269);
    }
    LifePanel life;
    life.field[0][4]=7u<<6;
    life.step();
    assert(life.population==3 && life.field[1][3]==(1u<<7) && life.field[1][5]==(1u<<7));
    life.step();
    assert(life.population==3 && life.field[0][4]==(7u<<6));
    Extras ex;
    assert(ex.valid());
    ex.zones[3]=ex.zones[0];
    assert(!ex.valid());
    WorldClocks world;
    world.tag=0xffffffff;
    ex.zones[3]=17;
    world.restore(ex);
    assert(world.valid() && world.zones[3]==17);
    world.zones[3]=cityCount-1;
    assert(world.valid());
    world.zones[0]=world.zones[3];
    assert(!world.valid());
    strcpy(world.labels[0],"My city");
    assert(world.valid());
    world.zones[0]=cityCount;
    assert(!world.valid());
    assert(!strcmp(cities[18].name,"Vilnius") && !strcmp(cities[19].name,"Brussels"));
    for (int id:{0,18,19}) {
        int winter=id==0?0:id==18?120:60;
        assert(cityOffset(cities[id],1774745999)==winter);
        assert(cityOffset(cities[id],1774746000)==winter+60);
        assert(cityOffset(cities[id],1792889999)==winter+60);
        assert(cityOffset(cities[id],1792890000)==winter);
    }
    assert(cityOffset(cities[15],1774746000)==660);
    assert(cityOffset(cities[10],1774746000)==330);

    FocusTimer timer;
    uint32_t t=0xfffffe00u;
    Stopwatch watch;
    assert(watch.start(t) && !watch.start(t));
    assert(watch.split(t+1800) && watch.lap==1800);
    assert(watch.stop(t+2200) && watch.elapsed(t+3300)==2200);
    assert(watch.start(t+3600) && watch.split(t+4000));
    assert(watch.lap==800 && watch.laps==2 && watch.elapsed(t+4000)==2600);
    assert(!timer.start(0,t) && !timer.start(181,t));
    assert(timer.start(1,t) && !timer.start(2,t));
    assert(timer.pause(true,t+12000) && timer.remaining(t+72000)==48000);
    assert(!timer.finish(t+72000));
    assert(timer.pause(false,t+72000) && timer.remaining(t+119999)==1);
    assert(timer.finish(t+120000) && !timer.finish(t+120001));
    assert(timer.start(180,t+120002));
    assert(leapYear(2000) && !leapYear(2100));
}

static void captureLocal(uint8_t *live) {
    LocalReadings r{};
    r.local.tm_year=126;
    r.local.tm_mon=11;
    r.local.tm_mday=27;
    r.local.tm_wday=0;
    r.local.tm_yday=360;
    r.local.tm_hour=18;
    r.local.tm_min=15;
    r.epoch=1798355700;
    r.uptime=93743;
    r.freeHeap=163104;
    r.totalHeap=178000;
    r.broker="Connected";
    r.focusTotal=1500000;
    r.focusLeft=813100;
    Extras extras;
    r.extras=&extras;
    WorldClocks world;
    r.world=&world;
    r.target=1798722000;
    r.running=true;
    r.laps=3;
    r.lap=134600;
    r.elapsed=871550;
    Card c{};
    c.ttl=1000;
    Outlook f{};
    f.feels=23;
    f.wind=16;
    f.humidity=72;
    for (int i=0;i<6;i++) f.days[i]={int8_t(21+(i*7)%12),int8_t(12+i%3),1,12};
    LoopStats loops;
    for (int i=0;i<40;i++) loops.rates[i]=480+(i*i*7)%330;
    loops.peak=24; loops.count=40;
    TrafficStats traffic{28,526,29000,20000};
    r.traffic=&traffic; r.nowMs=30000; r.loops=&loops;
    strcpy(c.value,"21.3 C");
    strcpy(c.title,"Melbourne");
    f.sunrise=1798311447;
    f.sunset=1798364576;
    f.offset=39600;
    int codes[]={0,1,2,1,0,51,95,45,0,3};
    for(int i=0;i<10;i++)
        f.hours[i]={1798354800u+3600u*i,int8_t(26-i),int8_t(i*11),int8_t(codes[i]),i>=3};
    assert(f.upcoming(r.epoch)==1 && f.upcoming(r.epoch+4*3600)==-1);
    assert(f.rainPeak(1)==66 && f.rainPeak(-1)==-1);
    Desk tools{};
    strcpy(tools.note[0],"Bring the Pico to the lab");
    strcpy(tools.note[1],"Collect the new cable");
    strcpy(tools.note[2],"Test the display at 14:00");
    strcpy(tools.tasks[0],"Pack keyboard");
    strcpy(tools.tasks[1],"Check spare batteries");
    strcpy(tools.tasks[2],"Bring USB cable");
    tools.checks=1; tools.count=117; tools.counting=true;
    tools.playing=true; tools.score[0]=12; tools.score[1]=9;
    tools.startRounds(0);
    tools.bpm=112;
    tools.meeting=r.epoch;
    tools.timers[0]={0,180000}; tools.timers[1]={0,360000};
    strcpy(tools.source,"100 km/h"); strcpy(tools.result,"62.137 mph");
    r.desk=&tools;
    RadioTrace trace;
    for (int i=0;i<60;i++) trace.sample(i,-42-(i*31)%33);
    assert(f.dry(r.epoch)==2);
    c.outlook=&f;
    Screen s={Calendar,&c,"18:15:00","Sun 27 Dec","192.0.2.17",-46,Station,0,0,false,false,&r};
    s.radio=&trace;
    for(auto app:{Calendar,Daylight,Focus,PicoHealth,WorldClock,Hourly,Countdown,Chrono,Aquarium,VectorDrive,OrbitUTC,RainMatrix,Colony,YearGrid,Reactor,
                   NightExpress,ThermalRange,OfficeHours,Tesseract,AirDesk,Maze,BinaryClock,
                   SignalLab,PicoPulse,StarJump,BrokerTraffic,Hourglass,
                  DeskNote,Checklist,Tally,Scoreboard,Intervals,BeatGuide,Kitchen,
             UnitConvert,Meeting,DryWindow,Workday,WeekInfo,Epoch,LinkStats,
             Skyline,Dunes,Fireworks,Helix,Spiral,CodeRain,Flock,
             Ribbon,Tunnel,Orrery,Snow,Spiro,Lava,Sailing}) {
        s.app=app;
        for (unsigned face=0;face<ThemeCount;face++) {
            s.face=face;
            s.sceneMs=face*2700;
            s.tick=s.sceneMs/100;
            renderApp(s);
            assert(valid(live));
            assert(fwrite(live,1,frameBytes,stdout)==frameBytes);
        }
    }
    for (auto app:{Aquarium,VectorDrive,OrbitUTC,RainMatrix,Colony,YearGrid,Reactor}) {
        s.app=app;
        uint8_t first[frameBytes];
        bool changed=false;
        for(unsigned i=0;i<600;i++) {
            s.sceneMs=i*100;
            s.tick=i;
            renderApp(s);
            assert(valid(live));
            if (!i) memcpy(first,live,frameBytes);
            else if (memcmp(first,live,frameBytes)) changed=true;
        }
        assert(changed==(app!=YearGrid));
    }
    for (int y:{100,126,128}) for (int day=0;day<365+leapYear(1900+y);day++) {
        s.app=YearGrid;
        r.local.tm_year=y;
        r.local.tm_yday=day;
        r.local.tm_wday=(day+6)%7;
        renderApp(s);
        assert(valid(live));
    }
    for (int id=0;id<AppCount;id++) {
        s.app=AppId(id);
        s.tick=0;
        s.age=0;
        for (unsigned face=0;face<ThemeCount;face++) {
            s.face=face;
            s.pinMs=0;
            s.held=false;
            renderApp(s);
            uint8_t before[frameBytes];
            memcpy(before,live,frameBytes);
            heldOverlay(s);
            assert(!memcmp(before,live,frameBytes));
            s.held=true;
            heldOverlay(s);
            assert(valid(live) && memcmp(before,live,frameBytes));
            memcpy(live,before,frameBytes);
            if (s.app==OfficeHours) {
                int last=1000;
                for (unsigned age=3000;age<4000;age+=100) {
                    memcpy(live,before,frameBytes);
                    s.pinMs=age;
                    heldOverlay(s);
                    int count=0;
                    for (unsigned j=0;j<frameBytes;j++) count+=__builtin_popcount(live[j]^before[j]);
                    assert(count>0 && count<=last);
                    last=count;
                }
                memcpy(live,before,frameBytes);
            }
            s.pinMs=4000;
            heldOverlay(s);
            assert(!memcmp(before,live,frameBytes));
            s.pinMs=0;
            s.alert=true;
            heldOverlay(s);
            assert(!memcmp(before,live,frameBytes));
            s.alert=false;
        }
    }
    s.held=false;
    for (int id=NightExpress;id<AppCount;id++) {
        s.app=AppId(id);
        for (unsigned i=0;i<600;i++) {
            s.tick=i;
            s.sceneMs=i*100;
            r.nowMs=10000+s.sceneMs;
            renderApp(s);
            assert(valid(live));
        }
    }
    s.app=RainMatrix;
    for (auto &h:f.hours) h.rain=-1;
    assert(f.rainPeak(1)==-1);
    renderApp(s);
    assert(valid(live));
    f.hours[6].rain=100;
    renderApp(s);
    assert(valid(live) && f.rainPeak(1)==100);
    s.app=Calendar;
    // Include six-week months and all possible day-of-week alignments.
    for(int year:{100,124,126,200}) for (int month=0;month<12;month++) {
        r.local.tm_year=year;
        r.local.tm_mon=month;
        r.local.tm_mday=monthLength(r.local);
        for(int day=0;day<7;day++) {
            r.local.tm_wday=day;
            renderApp(s);
            assert(valid(live));
        }
    }
}
