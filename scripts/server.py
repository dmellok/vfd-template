# /// script
# requires-python = ">=3.9"
# dependencies = ["psutil>=5.9,<8"]
# ///
"""Send local measurements to the VFDash server screen once or periodically."""
import argparse
import http.client
import json
import os
from pathlib import Path
import socket
import subprocess
import time

import psutil


def sample(name, disk, docker):
    data = dict(app="server", name=name, cpu=psutil.cpu_percent(interval=1),
                ram=psutil.virtual_memory().percent, disk=psutil.disk_usage(disk).percent)
    sensors = getattr(psutil, "sensors_temperatures", lambda: {})()
    for chip in ("coretemp", "k10temp", "cpu_thermal", "zenpower"):
        readings = [s.current for s in sensors.get(chip, []) if s.current is not None and 0 <= s.current <= 200]
        if readings:
            data["temperature"] = round(max(readings))
            break
    if docker:
        try:
            lines = subprocess.check_output(
                ["docker", "ps", "-a", "--format", "{{.Status}}"],
                timeout=4, text=True, stderr=subprocess.DEVNULL).splitlines()
            up = sum(s.startswith("Up") for s in lines)
            bad = sum("(unhealthy)" in s for s in lines)
            data["docker"] = f"{bad} unhealthy" if bad else f"Docker {up}/{len(lines)}"
        except (OSError, subprocess.SubprocessError):
            data["docker"] = "Docker offline"
    return data


def main():
    env = Path(__file__).resolve().parents[1] / ".env"
    settings = {}
    if env.is_file():
        settings = dict(s.split("=", 1) for s in env.read_text().splitlines()
                        if s.startswith(("FEED_KEY=", "OTA_HOST=")))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default=settings.get("OTA_HOST") or "vfdash.local")
    parser.add_argument("--name", default=socket.gethostname().split(".")[0])
    parser.add_argument("--disk", default="/")
    parser.add_argument("--docker", action="store_true")
    parser.add_argument("--interval", type=int, default=0, help="Seconds between samples, 0 sends once")
    args = parser.parse_args()
    key = os.environ.get("VFDASH_FEED_KEY") or settings.get("FEED_KEY")
    if not key:
        parser.error("Set VFDASH_FEED_KEY or use the project's .env file")
    if args.interval and not 5 <= args.interval <= 3600:
        parser.error("Use 5 to 3600 seconds or 0")
    while True:
        conn = http.client.HTTPConnection(args.host, timeout=10)
        try:
            data = sample(args.name, args.disk, args.docker)
            data["ttl"] = max(90, args.interval * 3)
            conn.request("POST", "/api/feed", json.dumps(data),
                         {"Content-Type": "application/json", "X-VFDash-Feed": key})
            response = conn.getresponse()
            response.read()
            if response.status != 200:
                raise OSError(f"HTTP {response.status}")
            print("Updated VFDash server screen", flush=True)
        except (OSError, http.client.HTTPException) as error:
            print(f"Server update failed: {error}", flush=True)
            if not args.interval:
                raise SystemExit(1)
        finally:
            conn.close()
        if not args.interval:
            break
        time.sleep(args.interval)


if __name__ == "__main__":
    main()
