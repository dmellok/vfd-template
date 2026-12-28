// Included inside the apps namespace, alongside the other local dashboard routes.
static void readDesk() {
    if (!lanRequest()) return reply(403,"Use the local VFDash console.");
    doc.clear();
    uint32_t now=millis();
    for (int i=0;i<3;i++) {
        doc["note"][i]=desk.note[i];
        doc["list"][i]=desk.tasks[i];
    }
    for (int i=0;i<4;i++) doc["left"][i]=(desk.timers[i].left(now)+999)/1000;
    doc["checks"]=desk.checks;
    doc["count"]=desk.count;
    doc["home"]=desk.score[0]; doc["away"]=desk.score[1];
    doc["work"]=desk.work; doc["rest"]=desk.rest; doc["rounds"]=desk.rounds;
    doc["bpm"]=desk.bpm; doc["meeting"]=desk.meeting;
    doc["from"]=desk.from; doc["to"]=desk.to;
    doc["source"]=desk.source; doc["result"]=desk.result;
    sendDoc();
}

static bool editDesk(AppId id,JsonObjectConst d,Desk &v) {
    bool clear=d["clear"] | false;
    uint32_t now=millis();
    auto field=[&](const char *name,int &dest,int low,int high) {
        return !d[name].isUnbound() && integer(d[name],dest,low,high);
    };
    int n=0,side=0;
    switch (id) {
    case DeskNote:
    case Checklist: {
        auto lines=d["lines"].as<JsonArrayConst>();
        if (!clear && (lines.size()!=3 || !lines[0].is<const char*>() || !*lines[0].as<const char*>())) return false;
        for (int i=0;i<3;i++) {
            const char *line=clear?"":lines[i].as<const char*>();
            if (!line || strlen(line)>(id==DeskNote?40:36)) return false;
            for (auto p=line;*p;p++) if (*p<32 || *p>126) return false;
            strcpy(id==DeskNote?v.note[i]:v.tasks[i],line);
        }
        if (id==Checklist) {
            v.checks=0;
            if (!clear && !field("checks",v.checks,0,7)) return false;
        }
        return true;
    }
    case Tally:
        if (!clear && !field("delta",n,-100,100)) return false;
        v.count=clear?0:v.count+n;
        v.counting=!clear;
        return v.count>=-99999 && v.count<=999999;
    case Scoreboard:
        if (clear) { v.score[0]=v.score[1]=0; v.playing=false; return true; }
        if (!field("side",side,0,1) || !field("delta",n,-1,1)) return false;
        v.playing=true;
        v.score[side]+=n;
        return v.score[side]>=0 && v.score[side]<=999;
    case Kitchen:
        if (!field("slot",side,0,2) || (!clear && !field("seconds",n,1,86399))) return false;
        v.timers[side]={now,uint32_t(n)*1000};
        return true;
    case Intervals:
        if (clear) { v.timers[3]={}; return true; }
        if (!field("work",v.work,1,3600) || !field("rest",v.rest,0,3600) ||
            !field("rounds",v.rounds,1,99)) return false;
        v.startRounds(now);
        return true;
    case BeatGuide:
        v.bpm=0; v.beatStart=now;
        return clear || field("bpm",v.bpm,30,240);
    case UnitConvert:
        if (clear) { v.source[0]=v.result[0]=0; return true; }
        return d.containsKey("source") && d.containsKey("result") &&
               copyField(d["source"],v.source) && copyField(d["result"],v.result) && *v.source && *v.result;
    case Meeting:
        if (!clear && !field("stamp",n,1704067200,2145916799)) return false;
        v.meeting=n;
        return true;
    case Workday:
        return field("from",v.from,0,1439) && field("to",v.to,0,1439) && v.from!=v.to;
    default: return false;
    }
}

static void deskAction(const char *name) {
    int id=idFor(name);
    Desk next=desk;
    if (id<DeskNote || id>Workday || !editDesk(AppId(id),doc.as<JsonObjectConst>(),next))
        return reply(400,"Check the tool values and use printable ASCII for text.");
    desk=next;
    if (!(doc["clear"] | false)) control("hold",name,0);
    else if (visibleApp()==id && !desk.ready(AppId(id))) control("resume","",0);
    dirty=true;
    reply(200,"Tool updated.");
}
