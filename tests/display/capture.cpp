// Host-only renderer with the same U8g2 fork and inert GPIO.
#include "display.cpp"
extern "C" uint8_t u8x8_gpio_and_delay_arduino(u8x8_t*,uint8_t,uint8_t,void*) {return 1;}
void u8x8_SetPin_4Wire_SW_SPI(u8x8_t*,uint8_t,uint8_t,uint8_t,uint8_t,uint8_t) {}

static bool valid(const uint8_t *bytes) {
    bool ink=false;
    for(unsigned i=0;i<frameBytes;i++) {
        if(i>=6*256 && (bytes[i]&0xfc)) return false;
        ink|=bytes[i]!=0;
    }
    return ink;
}

#include "local_tests.h"

int main() {
    checkLocalApps();
    uint8_t gallery[frameBytes*ThemeCount];
    uint8_t *live=vfd.getBufferPtr();
    memset(live,0x42,frameBytes);
    for(int page=0;page<4;page++) {
        const AppId pages[]={Clock,Weather,Limits,Weather};
        AppId app=pages[page];
        themeGallery(gallery,app,page==3);
        if(vfd.getBufferPtr()!=live) return 1;
        for(unsigned i=0;i<frameBytes;i++) if(live[i]!=0x42) return 2;
        for(unsigned face=0;face<ThemeCount;face++) {
            if(!valid(gallery+face*frameBytes)) return 3;
            if(app==Clock) for(unsigned p=0;p<face;p++)
                if(!memcmp(gallery+face*frameBytes,gallery+p*frameBytes,frameBytes)) return 4;
        }
        if(fwrite(gallery,1,sizeof(gallery),stdout)!=sizeof(gallery)) return 5;
    }
    captureLocal(live);
    themeGallery(gallery,Media);
    assert(vfd.getBufferPtr()==live);
    Card track{};
    track.ttl=90000;
    strcpy(track.title,"Sample for visualisers");
    strcpy(track.detail,"SPOTIFY / Artist");
    track.second=86400;
    Screen song={Media,&track,"","","",0,Classic,0,0,false};
    for (unsigned i=0;i<VisualiserCount;i++) {
        assert(valid(gallery+i*frameBytes));
        for (unsigned j=0;j<i;j++)
            assert(memcmp(gallery+i*frameBytes,gallery+j*frameBytes,frameBytes));
        song.visualiser=i;
        for (bool moving:{true,false}) {
            track.moving=moving;
            track.level=80000;
            song.tick=song.age=0;
            renderApp(song);
            uint8_t first[frameBytes];
            memcpy(first,live,frameBytes);
            bool changed=false;
            for (song.tick=1;song.tick<60;song.tick++) {
                renderApp(song);
                assert(valid(live));
                changed|=memcmp(first,live,frameBytes)!=0;
            }
            assert(changed==(moving && i!=TextOnly));
            song.age=9000000;
            renderApp(song);
            assert(valid(live));
            if (!moving) assert(!memcmp(first,live,frameBytes));
        }
    }
    RadioTrace trace;
    trace.sample(50,-47);
    trace.sample(51,-49);
    trace.sample(54,-57);
    assert(trace.range().count==3 && trace.samples[58]==0 && trace.samples[59]==-57);
    trace.sample(54,-51);
    assert(trace.range().low==-51 && trace.range().high==-47 && trace.range().count==3);
    trace.sample(115,0);
    assert(!trace.range().count);
    themeGallery(gallery,NetworkStatus);
    assert(fwrite(gallery,1,sizeof(gallery),stdout)==sizeof(gallery));
    Card link{};
    for (unsigned face=0;face<ThemeCount;face++) {
        assert(valid(gallery+face*frameBytes));
        for (unsigned i=0;i<120;i++) {
            int v=i==0?0:i%2?-127:-1;
            trace.sample(i+116,v);
            renderApp({NetworkStatus,&link,"00:00:00","","255.255.255.255",v,face,i,0,false,false,nullptr,&trace});
            assert(valid(live));
        }
    }
    displayHotspot("VFDash-FFFF","000000000000");
    assert(valid(live));
    Card card{};
    Outlook winter={{{-10,-17,0,-1},{-10,-21,71,-1},{0,-8,45,0},{-1,-10,85,99},
                      {2,-2,96,100},{7,0,3,5}},6,-16,100,102,true};
    card.ttl=60000;
    strcpy(card.title,"Test for long place names");
    strcpy(card.value,"-11.9 C");
    strcpy(card.detail,"Clear");
    card.level=-1;
    for(unsigned face=0;face<ThemeCount;face++) {
        for(bool forecast:{false,true}) {
            card.outlook=&winter;
            renderApp({Weather,&card,"","","",0,face,11,0,false,forecast});
            if(!valid(live)) return 7;
        }
        card.outlook=nullptr;
        renderApp({Weather,&card,"","","",0,face,11,0,false,true});
        if(!valid(live)) return 8;
        for(int t=0;t<1440;t++) {
            char time[10];
            snprintf(time,sizeof(time),"%02d:%02d:%02d",t/60,t%60,(t*7)%60);
            renderApp({Clock,&card,time,"Wed 30 Sep","192.168.100.188",-100,face,unsigned(t),0,false});
            if(!valid(live)) return 6;
        }
    }
    return 0;
}
