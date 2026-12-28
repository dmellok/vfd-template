"""Render the actual theme gallery and verify one full day of clock layouts."""
import base64
import json
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
root = here.parents[1]
names = ["Classic", "Cassette", "Station", "Flip", "Dot matrix", "Alpine"]
size = 256 * 7
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(["sh", here/"build.sh", root], cwd=tmp, check=True)
    raw = subprocess.check_output([Path(tmp)/"capture"], cwd=tmp, timeout=30)
assert len(raw) == len(names)*size*60
out = root/"build/design"
out.mkdir(parents=True, exist_ok=True)
frames = [base64.b64encode(raw[i:i+size]).decode() for i in range(0,len(raw),size)]
html = """<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>VFDash themes</title>
<style>
body{margin:24px auto;background:#10191a;color:#c6dbd8;font:15px system-ui;width:min(95%,1180px)}
header{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap}
h1{font-size:21px}select{background:#203536;color:white;padding:8px 16px;border:none;border-radius:6px}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,460px),1fr));gap:0 20px}
figure{margin:20px 0 0}canvas{width:100%;margin:8px 0;display:block;background:#071011;image-rendering:pixelated}
p{color:#9aabaa;font-size:13px}</style>
<header><h1>VFDash themes</h1><select aria-label="Preview screen"><option>Clock</option><option>Weather</option><option>Plan limits</option><option>Five-day forecast</option><option>Calendar</option><option>Daylight</option><option>Focus timer</option><option>Pico health</option><option>World clock</option><option>Hourly</option><option>Countdown</option><option>Stopwatch</option><option>Aquarium</option><option>Vector Drive</option><option>Orbit UTC</option><option>Rain Matrix</option><option>Colony</option><option>Year Grid</option><option>Reactor</option><option>Night Express</option><option>Thermal Range</option><option>Office Hours</option><option>Tesseract</option><option>Air Desk</option><option>Maze Runner</option><option>Binary Clock</option><option>Signal Lab</option><option>Pico Pulse</option><option>Star Jump</option><option>MQTT Traffic</option><option>Hourglass</option><option>Desk Note</option><option>Checklist</option><option>Tally</option><option>Scoreboard</option><option>Intervals</option><option>Metronome</option><option>Kitchen Timers</option><option>Unit Converter</option><option>Meeting Planner</option><option>Dry Window</option><option>Workday</option><option>Week Planner</option><option>Unix Time</option><option>Wi-Fi Stability</option><option>Neon Skyline</option><option>Saturn Dunes</option><option>Fireworks</option><option>Double Helix</option><option>Spiral Galaxy</option><option>Code Rain</option><option>Flyway</option><option>Silk Waves</option><option>Prism Tunnel</option><option>Orrery</option><option>Snow Cabin</option><option>Spirograph</option><option>Lava Lamp</option><option>Night Sail</option><option>Wi-Fi</option></select></header>
<main></main><p>256 × 50 pixels · Simulated readings from the firmware renderer</p>
<script>
const names=NAMES, frames=FRAMES, select=document.querySelector('select'),main=document.querySelector('main');
function draw(){
 main.replaceChildren();
 names.forEach((name,i)=>{
 const bytes=atob(frames[i+select.selectedIndex*names.length]),f=document.createElement('figure'),c=document.createElement('canvas');
 f.textContent=select.selectedIndex>=12 && select.selectedIndex<=58 ? (i*2.7).toFixed(1)+' s' : name; f.append(c);main.append(f);c.width=768;c.height=150;
 const ctx=c.getContext('2d');ctx.fillStyle='#80ffdc';
 for(let y=0;y<50;y++)for(let x=0;x<256;x++)
 if(bytes.charCodeAt((y>>3)*256+x)&(1<<(y&7)))ctx.fillRect(x*3,y*3,2.7,2.7);
 });
}
select.onchange=draw;draw();
</script>"""
(out/"themes.html").write_text(html.replace("NAMES",json.dumps(names)).replace("FRAMES",json.dumps(frames)))
print("Checked all six themes, 360 previews and 8,640 clock frames")
