// Playback art in the left 70 columns. Home Assistant supplies timing, not PCM.
static void playbackArt(unsigned style,int t) {
    switch (style) {
    case SpectrumBars:
        for (int i=0;i<14;i++) {
            int x=2+i*5;
            int n=7+hand(t*3+i*5,3)+hand(i*i+2*t,2)+hand(8*t+i*19,1);
            for (int j=0;j<n;j++) vfd.drawBox(x,44-3*j,4,2);
            vfd.drawHLine(x,41-3*n,4);
        }
        break;
    case PulseWave:
        for (int i=0;i<35;i++) {
            int a=hand(i*2+t*3,10)+hand(i*5+t,6)+hand(i*13+t*4,4);
            int h=a<0?-a:a;
            vfd.drawVLine(2+2*i,24-h,1+2*h);
        }
        break;
    case TraceScope:
        for (int y=4;y<=44;y+=10) for (int x=3;x<=69;x+=6) vfd.drawPixel(x,y);
        for (int i=0;i<70;i++) {
            int x=2+i;
            auto trace=[&](int j){return 24+hand(2*j+t*3,13)+hand(5*j+t*2,6);};
            if (i) vfd.drawLine(x-1,trace(i-1),x,trace(i));
        }
        break;
    case HaloRing:
        for (int i=0;i<60;i+=2) {
            int r=16+hand(i*3+t*2,4)+hand(5*i+t*3,3);
            vfd.drawLine(36+hand(i,10),24+hand(i+15,10),36+hand(i,r),24+hand(i+15,r));
        }
        vfd.drawCircle(36,24,7);
        vfd.drawDisc(36+hand(t*3,4),24+hand(15+t*3,4),1);
        break;
    case Ridgelines:
        for (int row=0;row<8;row++) {
            int previous=0;
            for (int i=0;i<66;i++) {
                int h=(11+hand(i*2+row*5+t,6)+hand(i*5+row*3+t*2,4));
                int y=18+4*row-h*(i<32?i:65-i)/38;
                int x=2+i+row/2;
                vfd.setDrawColor(0);
                vfd.drawVLine(x,y,48-y);
                vfd.setDrawColor(1);
                if (i) vfd.drawLine(x-1,previous,x,y);
                previous=y;
            }
        }
        break;
    }
}

static void nowPlaying(const Screen &s) {
    const Card &c=*s.card;
    int pos=c.level+(c.moving?s.age/1000:0);
    if (c.second && pos>c.second) pos=c.second;
    bool ended=c.second && pos==c.second;
    bool play=c.moving && !ended;
    int x=s.visualiser==TextOnly?3:79;
    playbackArt(s.visualiser,play?s.tick%60:0);
    unsigned scroll=s.tick*2/5; // 100 ms animation, 250 ms per character
    line(x,11,c.title,scroll,254-x,true);
    line(x,23,c.detail,scroll,254-x);
    if (play) {
        for (int i=0;i<5;i++) vfd.drawVLine(x+i,39+i,9-2*i);
    } else if (ended) vfd.drawBox(x,40,7,7);
    else for (int i:{0,4}) vfd.drawBox(x+i,40,2,7);
    line(x+11,46,play?(c.second?"PLAY":"LIVE"):ended?"END":"PAUSED");
    if (c.second) {
        int w=250-x;
        int p=x+2+(w*pos+c.second/2)/c.second;
        for (int i=x+2;i<=x+2+w;i+=3) vfd.drawPixel(i,31);
        if (p>x+2) vfd.drawBox(x+2,30,p-x-2,3);
        vfd.drawDisc(p,31,3);
        char times[32];
        snprintf(times,sizeof(times),"%02d:%02d / %02d:%02d",pos/60,pos%60,c.second/60,c.second%60);
        line(254-5*int(strlen(times)),46,times);
    }
}
