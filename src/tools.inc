static void toolTitle(const char *name,const char *detail) {
    line(3,8,name);
    line(252-int(strlen(detail))*5,8,detail);
    for (int x=3;x<253;x+=4) vfd.drawHLine(x,11,2);
}
static void toolTime(char *out,uint32_t seconds) {
    snprintf(out,16,"%02u:%02u:%02u",unsigned(seconds/3600),unsigned(seconds/60%60),unsigned(seconds%60));
}

static void toolView(const Screen &s) {
    const auto &r=*s.local;
    const Desk &d=*r.desk;
    const tm &t=r.local;
    uint32_t now=r.nowMs;
    char a[52],b[52];
    if (s.app<=Meeting && !d.ready(s.app))
        return drawMessage("DESK TOOLS",s.app==Intervals || s.app==Kitchen?"Timer idle":"Ready for input","Open Tools on the dashboard");
    if ((s.app==Epoch || s.app==WeekInfo || s.app==Workday) && !r.epoch)
        return drawMessage("CLOCK SYNC","Waiting for NTP",s.ip);
    switch (s.app) {
    case DeskNote:
        toolTitle("PINBOARD",s.clock);
        for (int i=0;i<3;i++) line(4,23+i*12,d.note[i],0,0,true);
        break;
    case Checklist: {
        int count=0,done=0;
        for (int i=0;i<3;i++) if (*d.tasks[i]) {
            int y=15+12*i;
            vfd.drawFrame(4,y,9,9);
            if (d.checks&(1<<i)) {
                vfd.drawLine(5,y+4,7,y+6);
                vfd.drawLine(7,y+6,11,y+2);
                ++done;
            }
            ++count;
            line(20,y+7,d.tasks[i],0,0,true);
        }
        snprintf(a,sizeof(a),"%d / %d DONE",done,count);
        toolTitle("CHECKLIST",a);
        break;
    }
    case Tally:
        toolTitle("TALLY",s.clock);
        snprintf(a,sizeof(a),"%06d",d.count<0?-d.count:d.count);
        if (d.count<0) vfd.drawBox(12,30,18,3);
        for (int i=0;i<6;i++) digit(38+i*32,15,a[i],25,33,3);
        break;
    case Scoreboard:
        for (int i=0;i<2;i++) {
            int x=15+i*138;
            line(x+36,8,i?"AWAY":"HOME");
            snprintf(a,sizeof(a),"%03d",d.score[i]);
            for (int j=0;j<3;j++) digit(x+j*30,12,a[j],25,36,3);
        }
        for (int y:{18,32}) vfd.drawBox(125,y,5,5);
        break;
    case Intervals: {
        unsigned sec=(now-d.timers[3].start)/1000;
        int period=d.work+d.rest,round=sec/period+1,offset=sec%period;
        bool work=offset<d.work;
        int left=(work?d.work:period)-offset;
        snprintf(a,sizeof(a),"ROUND %02d / %02d",round,d.rounds);
        toolTitle("INTERVALS",a);
        big(4,32,work?"WORK":"REST");
        snprintf(a,sizeof(a),"%02d:%02d",left/60,left%60);
        big(198,32,a);
        rail(4,40,248,left*100/(work?d.work:d.rest),s.face);
        break;
    }
    case BeatGuide: {
        unsigned beat=unsigned(uint64_t(now-d.beatStart)*d.bpm/60000%4);
        snprintf(a,sizeof(a),"%d BPM",d.bpm);
        toolTitle("VISUAL METRONOME","4 / 4");
        big(3,36,a);
        for (unsigned i=0;i<4;i++) {
            int x=96+40*i;
            if (i==beat) vfd.drawBox(x,18,33,26);
            else vfd.drawFrame(x,18,33,26);
            vfd.setDrawColor(i==beat?0:1);
            snprintf(a,sizeof(a),"%u",i+1);
            big(x+12,37,a);
            vfd.setDrawColor(1);
        }
        break;
    }
    case Kitchen:
        for (int i=0;i<3;i++) {
            int x=4+85*i;
            uint32_t ms=d.timers[i].left(now);
            snprintf(a,sizeof(a),"TIMER %c",'A'+i);
            line(x+18,9,a);
            if (ms) toolTime(a,(ms+999)/1000);
            else strcpy(a,"--:--:--");
            big(x+3,30,a);
            rail(x,39,76,ms?int(uint64_t(ms)*100/d.timers[i].duration):-1,s.face);
        }
        break;
    case UnitConvert:
        toolTitle("UNIT CONVERTER",s.clock);
        line(4,26,d.source,0,0,true);
        vfd.drawLine(4,34,4,42); vfd.drawHLine(4,42,12);
        vfd.drawLine(12,38,16,42); vfd.drawLine(12,46,16,42);
        big(25,46,d.result);
        break;
    case Meeting: {
        time_t stamp=d.meeting;
        for (int i=0;i<4;i++) {
            auto &city=cities[r.world->zones[i]];
            time_t at=stamp+cityOffset(city,stamp)*60;
            tm civil{};
            gmtime_r(&at,&civil);
            int x=64*i;
            line(x+2,8,r.world->name(i),0,60);
            strftime(a,sizeof(a),"%H:%M",&civil);
            big(x+2,28,a);
            strftime(a,sizeof(a),"%d %b",&civil);
            line(x+2,43,a);
            if (i) vfd.drawVLine(x-2,2,44);
        }
        break;
    }
    case DryWindow: {
        auto *f=s.card->outlook;
        int i=f && s.card->ttl?f->dry(r.epoch):-1;
        if (i<0) return drawMessage("DRY WINDOW","Waiting for rain data","Enable automatic weather in Sources");
        toolTitle("LOWEST RAIN CHANCE","NEXT 6 HOURS");
        int start=(f->hours[i].at+f->offset)%86400/60;
        // Precipitation probabilities refer to the hour ending at the given time.
        start=(start+1380)%1440;
        int end=(start+120)%1440;
        snprintf(a,sizeof(a),"%02d:%02d - %02d:%02d",start/60,start%60,end/60,end%60);
        big(3,34,a);
        line(3,46,"TWO-HOUR WINDOW");
        for (int j=0;j<2;j++) {
            int p=f->hours[i+j].rain;
            snprintf(a,sizeof(a),"H%d %3d%%",j+1,p);
            line(145,24+j*18,a);
            rail(186,17+j*18,66,p,s.face);
        }
        break;
    }
    case Workday: {
        int duration=(d.to-d.from+1440)%1440;
        int n=(t.tm_hour*60+t.tm_min-d.from+1440)%1440;
        int remain=n<duration?duration-n:1440-n;
        snprintf(a,sizeof(a),"%02d:%02d - %02d:%02d",d.from/60,d.from%60,d.to/60,d.to%60);
        toolTitle("DAILY SHIFT",a);
        snprintf(a,sizeof(a),"%dh %02dm",remain/60,remain%60);
        big(4,32,a);
        line(149,30,n<duration?"UNTIL FINISH":"UNTIL START",0,0,true);
        rail(4,40,248,n<duration?n*100/duration:0,s.face);
        break;
    }
    case WeekInfo: {
        int dow=(t.tm_wday+6)%7;
        int thursday=t.tm_yday-dow+3, year=t.tm_year+1900;
        if (thursday<0) { --year; thursday+=365+leapYear(year); }
        else if (thursday>=365+leapYear(year)) { thursday-=365+leapYear(year); ++year; }
        snprintf(a,sizeof(a),"ISO WEEK  %02d  /  %d",1+thursday/7,year);
        toolTitle(a,s.date);
        for (int i=0;i<7;i++) {
            int day=t.tm_mday+i-dow;
            tm m=t;
            if (day<1) { if (--m.tm_mon<0) {m.tm_mon=11;--m.tm_year;} day+=monthLength(m); }
            else if (day>monthLength(m)) day-=monthLength(m);
            int x=4+i*36;
            if (i==dow) vfd.drawBox(x,14,31,35);
            vfd.setDrawColor(i==dow?0:1);
            const char *labels[]={"MON","TUE","WED","THU","FRI","SAT","SUN"};
            line(x+8,23,labels[i]);
            snprintf(a,sizeof(a),"%02d",day);
            big(x+6,43,a);
            vfd.setDrawColor(1);
        }
        break;
    }
    case Epoch: {
        time_t at=r.epoch;
        tm utc{};
        gmtime_r(&at,&utc);
        strftime(a,sizeof(a),"%Y-%m-%d %H:%M:%SZ",&utc);
        toolTitle("UNIX SECONDS",a);
        snprintf(a,sizeof(a),"%lu",(unsigned long)r.epoch);
        big(3,35,a);
        snprintf(b,sizeof(b),"0x%08lX",(unsigned long)r.epoch);
        line(163,32,b,0,0,true);
        for (int i=0;i<32;i++) {
            int x=3+i*8;
            if ((r.epoch>>(31-i))&1) vfd.drawBox(x,41,5,7);
            else vfd.drawHLine(x,47,5);
        }
        break;
    }
    case LinkStats: {
        const auto &trace=*s.radio;
        auto range=trace.range();
        if (!range.count) return drawMessage("WI-FI STABILITY","Sampling...",s.ip);
        int sum=0,counts[6]={};
        for (int v:trace.samples) if (v) {
            sum+=v;
            int bucket=(-v-40)/10;
            counts[bucket<0?0:bucket>5?5:bucket]++;
        }
        snprintf(a,sizeof(a),"%d / 60 SAMPLES",range.count);
        toolTitle("WI-FI  /  LAST MINUTE",a);
        snprintf(a,sizeof(a),"%d dBm",(sum-range.count/2)/range.count);
        big(3,31,a);
        snprintf(a,sizeof(a),"SPAN %d dB",range.high-range.low);
        line(3,45,a);
        for (int i=0;i<6;i++) {
            int x=108+24*i,h=counts[i]*21/range.count;
            vfd.drawBox(x,36-h,17,h+1);
            snprintf(a,sizeof(a),"-%d",40+i*10);
            line(x,47,a);
        }
        break;
    }
    default: break;
    }
}
