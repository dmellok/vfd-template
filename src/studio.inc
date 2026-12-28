// Full-width monochrome scenes. Motion uses the display scheduler's 100 ms tick.
static void dotAt(int x,int y) {
    if (x>=0 && x<256 && y>=0 && y<50) vfd.drawPixel(x,y);
}
static void stars(int t,int height,int n) {
    for (int i=0;i<n;i++) {
        int x=(17+i*83+i*i*4)%252+2,y=2+(i*17+i*i*3)%height;
        if ((t/3+i*7)%28==1) crosshair(x,y);
        else vfd.drawPixel(x,y);
    }
}
static void skyline(int t) {
    vfd.drawCircle(191,12,10);
    for (int i=0;i<22;i++) {
        int x=i*12, h=6+(i*37+i*i*9)%21;
        vfd.setDrawColor(0); vfd.drawBox(x,36-h,11,h); vfd.setDrawColor(1);
        vfd.drawFrame(x,36-h,11,h);
        if (i%3==1) vfd.drawVLine(x+5,31-h,6);
        for (int j=0;j<h-4;j+=4) for (int k=0;k<3;k++)
            if ((i*31+j*3+k+t/18)%7<3) vfd.drawHLine(x+2+3*k,38-h+j,2);
    }
    for (int i=0;i<46;i++) {
        int x=(i*79+256-t%256)%256,y=(i*17+t*(2+i%3))%32;
        dotAt(x,y); dotAt(x-1,y+2);
    }
    for (int i=0;i<12;i++) for (int x=1;x<256;x+=7)
        if ((i*13+x)%9<3) for (int j=0;j<2+(x+i)%4;j++) dotAt(x+hand(t+3*i,3)+j,38+i);
}
static void dunes(int t) {
    stars(t,22,48);
    int cx=158+hand(t/4,18);
    for (int y=-13;y<=13;y++) {
        int w=13;
        while (y*y+w*w>169) --w;
        if (y%4 && y!=2) vfd.drawHLine(cx-w,16+y,w*2+1);
        else { dotAt(cx-w,16+y); dotAt(cx+w,16+y); }
    }
    for (int i=0;i<60;i++) {
        int x=hand(i,41),y=hand(i+15,5)-x/4;
        if (x*x+y*y<196 && i>15 && i<45) continue;
        vfd.drawHLine(cx+x,16+y,3);
    }
    for (int k=0;k<3;k++) for (int x=0;x<256;x++) {
        int y=31+k*7+hand(x/(4-k)+t*(k+1)/4+k*16,4)+hand(x/7+20*k,2);
        if (y>49) y=49;
        vfd.setDrawColor(0); vfd.drawVLine(x,y,50-y); vfd.setDrawColor(1);
        dotAt(x,y);
        if ((x+t/3)%5==0) dotAt(x,y+2);
    }
}
static void fireworks(int t) {
    for (int i=0;i<5;i++) {
        int p=(t+i*13+18)%48,x=27+i*50+hand(i*13+t/48,6),y=15+i*9%13;
        if (p<12) {
            int h=46-(46-y)*p/12;
            vfd.drawVLine(x,h,3);
            dotAt(x,h+5);
        } else {
            int q=p-12,r=1+q*(59-q)/39;
            for (int a=0;a<60;a+=3) {
                if (q>22 && (a+q)%14<q-22) continue;
                int radius=a%2?r:3*r/4;
                for (int n=0;n<(q<19?3:1);n++) {
                    int d=radius>n?radius-n:0;
                    dotAt(x+hand(a+i,d),y+hand(a+15+i,d)+q*q/55);
                }
            }
        }
    }
    for (int x=0;x<256;x+=4) vfd.drawVLine(x,46+(x/4)%3,2);
}
static void helixView(int t) {
    for (int x=1;x<255;x++) {
        int a=x/2+t,b=hand(a,19);
        if (x%6==0) {
            int h=b<0?-b:b;
            for (int y=25-h;y<=25+h;y+=2) vfd.drawPixel(x,y);
            vfd.drawDisc(x,25-b,2);
            vfd.drawCircle(x,25+b,2);
        }
        int y=hand((x-1)/2+t,19);
        vfd.drawLine(x-1,25-y,x,25-b);
        vfd.drawLine(x-1,25+y,x,25+b);
        dotAt(x,25+(a%60<30?b:-b)+1);
    }
}
static void galaxy(int t) {
    stars(t,45,63);
    for (int arm=0;arm<3;arm++) for (int j=0;j<155;j++) {
        int r=4+j*3/4,angle=t/2+arm*20+2*j/5;
        int x=128+hand(angle,r), y=24+hand(angle+15,r/6)+(x-128)/13;
        dotAt(x,y);
        dotAt(x+(j*13)%9-4,y+(j*j+arm)%7-3);
        if (j%5==0) dotAt(x+j%13-6,y+4);
    }
    vfd.drawEllipse(128,24,11,4);
    vfd.drawFilledEllipse(128,24,7,2);
}
static void codeView(int t) {
    for (int i=0;i<32;i++) {
        int head=(i*i*21+i*23+t*(1+i%3))%82;
        for (int j=0;j<6;j++) {
            int y=head-j*8;
            if (y<0 || y>49) continue;
            int seed=i*173+j*47+t/4;
            if (!j) vfd.drawBox(i*8+1,y,5,y>44?50-y:6);
            else for (int r=0;r<5;r++) for (int c=0;c<4;c++) {
                seed=(seed*109+1013)&65535;
                if ((seed>>12)>6+j) dotAt(2+i*8+c,y+r);
            }
        }
    }
}
static void flockView(int t) {
    for (int k=0;k<2;k++) for (int x=0;x<256;x++) {
        int y=36+7*k+hand(x/(2+k)+t/4,4)+hand(x/8+k*19,2);
        dotAt(x,y);
        if (x%4==0) dotAt(x,y+2);
    }
    vfd.drawCircle(210,15,11);
    for (int i=0;i<19;i++) {
        int x=(i*37+2*t)%286-15,y=15+hand(i*21+t/3,8)+hand(i*7,4);
        int span=3+i%5, flap=hand(t*5+3*i,4);
        for (int j=-span;j<=span;j++) {
            int d=j<0?-j:j;
            dotAt(x+j, y-flap*d/span-d*(span-d)/6);
        }
        dotAt(x,y+1); dotAt(x+1,y);
    }
}
static void silk(int t) {
    for (int k=0;k<10;k++) {
        int last=24;
        for (int x=0;x<256;x++) {
            int y=24+hand(x/3+t+2*k,12)+hand(x/2+60-t%60+k,7)+hand(x/5+k,3);
            if (x) vfd.drawLine(x-1,last,x,y);
            last=y;
        }
    }
}
static void tunnel(int t) {
    int cx=128+hand(t/2,26),cy=24+hand(t,5);
    int px[6],py[6];
    for (int i=0;i<8;i++) {
        int z=i*10+t%10,r=4+z*z/65;
        int xs[6],ys[6];
        for (int j=0;j<6;j++) {
            int a=j*10+z/5+t/4;
            xs[j]=cx+hand(a,r);
            ys[j]=cy+hand(a+15,1+r/6);
            if (i) vfd.drawLine(px[j],py[j],xs[j],ys[j]);
            px[j]=xs[j]; py[j]=ys[j];
        }
        for (int j=0;j<6;j++) vfd.drawLine(xs[j],ys[j],xs[(j+1)%6],ys[(j+1)%6]);
    }
}
static void orrery(int t) {
    stars(t,44,39);
    for (int i=0;i<5;i++) {
        int w=21+i*24,h=6+i*3;
        for (int a=0;a<60;a+=2) dotAt(128+hand(a,w),24+hand(a+15,h));
        int angle=t/(i+1)+13*i;
        int x=128+hand(angle,w),y=24+hand(angle+15,h);
        vfd.drawDisc(x,y,2+i%3);
        if (i==3) vfd.drawEllipse(x,y,8,2);
        if (i==4) dotAt(x+hand(t*3,7),y+hand(t*3+15,4));
    }
    for (int a=0;a<60;a+=5)
        vfd.drawLine(128+hand(a+t,7),24+hand(a+t+15,7),128+hand(a+t,10),24+hand(a+t+15,10));
    vfd.drawDisc(128,24,5);
}
static void snowView(int t) {
    for (int x=0;x<256;x++) dotAt(x,44+hand(x/5,3));
    for (int x:{9,26,47,74,93,166,181,208,231,247}) pine(x,42,14+(x*7)%19);
    vfd.drawFrame(112,27,33,16);
    for (int i=0;i<3;i++) {
        vfd.drawLine(106,28-i,128,15-i);
        vfd.drawLine(128,15-i,150,28-i);
    }
    vfd.drawFrame(124,32,7,11);
    for (int x:{115,135}) vfd.drawBox(x,31,6,5);
    vfd.drawBox(136,13,4,8);
    for (int i=0;i<10;i++) dotAt(138+i/2+hand(i*4+t,2),12-i);
    for (int i=0;i<80;i++)
        dotAt((i*71+t/4+4+hand(i+t,4))%256,(i*31+t*(1+i%2))%50);
}
static void spiroView(int t) {
    for (int k=0;k<3;k++) {
        int lastX=0,lastY=0;
        for (int i=0;i<=60;i++) {
            int a=i*(3+k)+t,b=i*2+60-t%60;
            int x=43+85*k+hand(a,24)+hand(b,15),y=24+hand(a+15,13)+hand(b+15,8);
            if (i) vfd.drawLine(lastX,lastY,x,y);
            lastX=x; lastY=y;
        }
    }
}
static void lavaView(int t) {
    // Contours of a field of moving blobs, sampled on a two-pixel lattice.
    int px[12],py[12];
    for (int i=0;i<12;i++) {
        px[i]=10+i*21+hand(t/3+i*17,15);
        py[i]=24+hand(t/(2+i%3)+i*37,23);
    }
    int above[128]={};
    for (int y=0;y<50;y+=2) {
        int prev=0;
        for (int x=0;x<256;x+=2) {
            int sum=0;
            for (int i=0;i<12;i++) {
                int dx=x-px[i],dy=y-py[i];
                int q=dx*dx+dy*dy;
                if (q<324) sum+=324-q;
            }
            int level=sum>=270?2:sum>=170?1:0;
            if (x && level!=prev) vfd.drawVLine(x,y,2);
            if (y && level!=above[x/2]) vfd.drawHLine(x,y,2);
            prev=above[x/2]=level;
        }
    }
}
static void sailView(int t) {
    stars(t,17,28);
    vfd.drawDisc(193,11,8);
    vfd.setDrawColor(0); vfd.drawDisc(196,9,7); vfd.setDrawColor(1);
    for (int i=0;i<5;i++) for (int x=0;x<256;x++) {
        int a=x/2+t*(1+i%2)+i*17;
        if ((a/10+i)%3) dotAt(x,29+4*i+hand(a,2));
    }
    int x=115+hand(t/4,101),y=16+hand(t*2,2);
    vfd.setDrawColor(0); vfd.drawBox(x,y+12,24,4); vfd.setDrawColor(1);
    vfd.drawXBMP(x,y,24,16,sloopBits);
    for (int i=0;i<6;i++) vfd.drawHLine(186+hand(t*3+i*5,6),26+i*4,13-i);
}
static void studioView(const Screen &s) {
    int t=s.tick%36000;
    switch (s.app) {
    case Skyline: return skyline(t);
    case Dunes: return dunes(t);
    case Fireworks: return fireworks(t);
    case Helix: return helixView(t);
    case Spiral: return galaxy(t);
    case CodeRain: return codeView(t);
    case Flock: return flockView(t);
    case Ribbon: return silk(t);
    case Tunnel: return tunnel(t);
    case Orrery: return orrery(t);
    case Snow: return snowView(t);
    case Spiro: return spiroView(t);
    case Lava: return lavaView(t);
    case Sailing: return sailView(t);
    default: break;
    }
}
