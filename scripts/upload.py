"""PlatformIO custom uploader. Send one signed image, then check the reboot."""
import http.client
import json
import os
from pathlib import Path
import re
import secrets
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]


def status(host):
    connection = http.client.HTTPConnection(host, timeout=4)
    try:
        connection.request("GET", "/api/status")
        response = connection.getresponse()
        if response.status != 200:
            raise RuntimeError(f"Status endpoint returned HTTP {response.status}")
        data = json.loads(response.read(4096))
        if not isinstance(data, dict) or not {"build", "portal", "ota", "uptime", "synced"} <= data.keys():
            raise RuntimeError("Expected VFDash status")
        return data
    finally:
        connection.close()


def send(host, image):
    boundary = "VFDash" + secrets.token_hex(12)
    prefix = (f"--{boundary}\r\n"
              'Content-Disposition: form-data; name="package"; filename="firmware.ota"\r\n'
              'Content-Type: application/octet-stream\r\n\r\n').encode()
    suffix = f"\r\n--{boundary}--\r\n".encode()
    connection = http.client.HTTPConnection(host, timeout=90)
    try:
        connection.putrequest("POST", "/api/update")
        connection.putheader("Content-Type", f"multipart/form-data; boundary={boundary}")
        connection.putheader("Content-Length", str(len(prefix) + len(image) + len(suffix)))
        connection.putheader("X-VFDash-Size", str(len(image)))
        connection.endheaders(prefix)
        for start in range(0, len(image), 32768):
            chunk = image[start:start + 32768]
            connection.send(chunk)
            print(f"Sent {(start + len(chunk)) * 100 // len(image):3}% to HTTP stream", flush=True)
        connection.send(suffix)
        print("Waiting for device signature verification...", flush=True)
        response = connection.getresponse()
        if response.status != 200:
            raise RuntimeError(f"Update rejected (HTTP {response.status}). Check the device log.")
    finally:
        connection.close()


def confirm(host, previous, expected):
    deadline = time.monotonic() + 90
    while time.monotonic() < deadline:
        time.sleep(3)
        try:
            current = status(host)
        except (OSError, http.client.HTTPException, ValueError, RuntimeError):
            continue
        if not current.get("boot") or current["boot"] == previous.get("boot"):
            continue
        if current["build"] != expected or current.get("otaResult") != "verified":
            raise RuntimeError(f"Unexpected build or flash check after reboot: {current['build']} / {current.get('otaResult')}")
        print(f"Online at {host} with build {expected}. Installed flash CRC32 verified.")
        return
    raise RuntimeError("Could not confirm the new boot. Check the VFD and device logs before retrying.")


def main(build):
    if build.resolve() != ROOT / ".pio/build/pico_w":
        raise RuntimeError("Expected the pico_w build directory")
    subprocess.run([sys.executable, ROOT / "scripts/check.py"], check=True)
    settings = dict(line.split("=", 1) for line in (ROOT / ".env").read_text().splitlines()
                    if "=" in line and not line.lstrip().startswith("#"))
    host = os.getenv("VFDASH_HOST") or settings.get("OTA_HOST") or "vfdash.local"
    if not re.fullmatch(r"[A-Za-z0-9.-]+", host):
        raise RuntimeError("Set OTA_HOST to a bare local hostname or IPv4 address")
    image = (build / "firmware.ota").read_bytes()
    header = (build / "generated/settings.h").read_text()
    expected = re.search(r'char BUILD\[\] = "([0-9a-f]{8})"', header)[1]
    previous = status(host)
    if previous["portal"] or previous["ota"] < len(image):
        raise RuntimeError("Setup mode active or insufficient OTA space")
    print(f"VFDash at {host}  {previous['build']} -> {expected}  ({len(image)} bytes)", flush=True)
    send(host, image)
    print("Signature accepted. Keep power connected while PicoOTA installs.", flush=True)
    confirm(host, previous, expected)


if __name__ == "__main__":
    try:
        main(Path(sys.argv[1]))
    except (OSError, ValueError, RuntimeError, http.client.HTTPException) as error:
        sys.exit(f"OTA stopped. {error}")
