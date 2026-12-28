"""Generate private build inputs and a signed, compressed Pico OTA package."""
import gzip
import hashlib
import json
from pathlib import Path
import secrets
import subprocess

Import("env")
root = Path(env.subst("$PROJECT_DIR"))
build = Path(env.subst("$BUILD_DIR")) / "generated"
build.mkdir(parents=True, exist_ok=True)
# Object files and binaries also contain provisioned credentials.
build.parent.chmod(0o700)
env.Append(CPPPATH=[str(build)])

def write_changed(path, content):
    if not path.exists() or path.read_text() != content:
        path.write_text(content)
        path.chmod(0o600)


def read_settings(path):
    settings = {}
    for n, line in enumerate(path.read_text().splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, eq, value = line.partition("=")
        if not eq or name in settings or not name.isidentifier():
            raise ValueError(f"Invalid or duplicate setting in {path.name} line {n}")
        settings[name] = value
    return settings


defaults = read_settings(root / ".env.example")
config = root / ".env"
if not config.exists():
    write_changed(config, (root / ".env.example").read_text())
settings = {**defaults, **read_settings(config)}
for name,limit in (("MQTT_HOST",63),("MQTT_USER",63),("MQTT_PASSWORD",95)):
    if len(settings[name].encode()) > limit:
        raise ValueError(f"{name} exceeds {limit} bytes")
if not 1 <= int(settings["MQTT_PORT"]) <= 65535:
    raise ValueError("Invalid MQTT_PORT")
if not 1 <= len(settings["WEATHER_PLACE"].encode()) <= 26:
    raise ValueError("WEATHER_PLACE must be 1 to 26 bytes")
for name, limit in (("WEATHER_LAT",90), ("WEATHER_LON",180)):
    if not -limit <= float(settings[name]) <= limit:
        raise ValueError(f"Invalid {name}")
    settings[name] = str(float(settings[name]))
if not settings["FEED_KEY"]:
    settings["FEED_KEY"] = secrets.token_urlsafe(24)
    lines = [line for line in config.read_text().splitlines() if not line.startswith("FEED_KEY=")]
    write_changed(config, "\n".join(lines + ["FEED_KEY=" + settings["FEED_KEY"]]) + "\n")
if not 16 <= len(settings["FEED_KEY"]) <= 64 or not all(33 <= ord(c) <= 126 for c in settings["FEED_KEY"]):
    raise ValueError("FEED_KEY must be 16 to 64 visible ASCII characters")
if len(settings["WIFI_SSID"].encode()) > 32:
    raise ValueError("WIFI_SSID exceeds 32 bytes")
if settings["WIFI_PASSWORD"] and not 8 <= len(settings["WIFI_PASSWORD"].encode()) <= 63:
    raise ValueError("WIFI_PASSWORD must be empty or 8 to 63 bytes")
for name in ("NTP_SERVER", "NTP_FALLBACK", "TZ"):
    if not 1 <= len(settings[name]) <= 100:
        raise ValueError(f"Invalid {name}")

key = root / ".keys" / "ota.pem"
if not key.exists():
    key.parent.mkdir(mode=0o700, exist_ok=True)
    print("Generating local OTA signing key. Keep .keys/ota.pem private and backed up.")
    subprocess.run(["openssl", "genrsa", "-out", str(key), "2048"], check=True)
    key.chmod(0o600)
modulus = subprocess.check_output(["openssl", "rsa", "-in", str(key), "-noout", "-modulus"])
public = bytes.fromhex(modulus.decode().strip().split("=")[1])
if len(public) != 256:
    raise ValueError("Expected an RSA-2048 OTA key")

# The build ID identifies source changes without hashing credentials.
digest = hashlib.sha256()
for path in sorted((root / "src").glob("*")) + [root / "platformio.ini", root / "web/index.html", root / "scripts/prepare.py"]:
    if path.is_file():
        digest.update(path.read_bytes())
header = "#pragma once\nnamespace config {\n"
for name in defaults:
    if name in ("OTA_HOST", "KNOB_HOST"):
        continue  # Upload destination belongs only to the development machine.
    # Octal escapes preserve literal UTF-8 bytes in the two Wi-Fi fields.
    value = settings[name]
    literal = json.dumps(value) if value.isascii() else '"' + ''.join('\\%03o' % b for b in value.encode()) + '"'
    header += f'inline constexpr char {name}[] = {literal};\n'
header += f'inline constexpr char BUILD[] = "{digest.hexdigest()[:8]}";\n}}\n'
write_changed(build / "settings.h", header)
write_changed(build / "public_key.h", "static unsigned char modulus[] = {" + ",".join(map(str, public)) + "};\n")
page = (root / "web/index.html").read_text()
write_changed(build / "page.h", 'static const char page[] = R"VFDHTML(' + page + ')VFDHTML";\n')


def package(source, target, env):
    binary = Path(str(target[0]))
    image = binary.read_bytes()
    if not 0x3100 <= len(image) <= 1020 * 1024:
        raise ValueError("Image outside Pico W application partition")
    # Same gzip stream and signing format, with a denser encoder for tight LittleFS volumes.
    optimizer = root / ".venv-ota/bin/python"
    if optimizer.exists():
        encode = "import sys,zopfli.gzip; sys.stdout.buffer.write(zopfli.gzip.compress(sys.stdin.buffer.read(),numiterations=10))"
        payload = subprocess.check_output([str(optimizer), "-I", "-c", encode], input=image)
    else:
        payload = gzip.compress(image, compresslevel=9, mtime=0)
    if gzip.decompress(payload) != image:
        raise ValueError("OTA compression failed verification")
    signature = subprocess.check_output(["openssl", "dgst", "-sha256", "-sign", str(key)], input=payload)
    output = binary.with_suffix(".ota")
    output.write_bytes(signature + payload)
    output.chmod(0o600)
    print(f"Signed {output.name} ({output.stat().st_size} bytes)")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", package)
