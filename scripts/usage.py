"""Publish local Claude Code and Codex token counts to VFDash via MQTT."""
import argparse
from datetime import datetime
import json
import os
from pathlib import Path
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
TOPIC = "vfdash/in/usage"
LIMITS_TOPIC = "vfdash/in/limits"


def counter(source, event):
    """Return an opaque deduplication key and tokens for this request only."""
    if source == "codex":
        if event.get("type") != "event_msg":
            return None
        payload = event["payload"]
        if payload.get("type") != "token_count" or not payload.get("info"):
            return None
        info = payload["info"]
        total = info["total_token_usage"]["total_tokens"]
        latest = info["last_token_usage"]["total_tokens"]
        # Rate-limit refreshes repeat the same running total. Forks may copy events.
        return (total, latest, info["total_token_usage"].get("output_tokens")), latest
    if event.get("type") != "assistant" or event.get("isApiErrorMessage"):
        return None
    msg = event["message"]
    usage = msg["usage"]
    if not msg.get("id"):
        return None
    tokens = sum(usage.get(field, 0) or 0 for field in
                 ("input_tokens", "output_tokens", "cache_read_input_tokens", "cache_creation_input_tokens"))
    return (msg["id"], event.get("requestId")), tokens


class Day:
    """Read only appended bytes between polls. Keep counters in RAM, never transcripts."""

    def __init__(self, day):
        self.day = day
        self.start = datetime.combine(day, datetime.min.time()).timestamp()
        self.offsets = {}
        self.previous = {}
        self.cutoff = self.start - 7 * 86400
        self.records = {"claude": {}, "codex": {}}

    def read(self, source, path):
        stat = path.stat()
        if stat.st_mtime < self.cutoff:
            return
        key = (source, stat.st_dev, stat.st_ino)
        offset = self.offsets.get(key, 0)
        if offset == stat.st_size:
            return
        marker = b'"token_count"' if source == "codex" else b'"usage"'
        with path.open("rb") as stream:
            if offset < stat.st_size:
                stream.seek(offset)
            while True:
                offset = stream.tell()
                line = stream.readline()
                if not line.endswith(b"\n"):
                    self.offsets[key] = offset
                    return
                if marker not in line:
                    continue
                try:
                    event = json.loads(line)
                    entry = counter(source, event)
                    if entry is None:
                        continue
                    stamp = datetime.fromisoformat(event["timestamp"].replace("Z", "+00:00"))
                    when = stamp.timestamp()
                    if when < self.cutoff:
                        continue
                    identity, n = entry
                    if source == "codex":
                        if self.previous.get(key) == identity:
                            continue
                        self.previous[key] = identity
                        identity = (when, identity)
                    records = self.records[source]
                    if type(n) is int and n >= 0:
                        fable = source == "claude" and "fable" in str(event["message"].get("model")).lower()
                        prior = records.get(identity)
                        if prior:
                            when, n = min(when, prior[0]), max(n, prior[1])
                        records[identity] = (when, n, fable)
                except (ValueError, TypeError, KeyError, AttributeError, OverflowError):
                    continue

    def totals(self, roots, now=None):
        now = time.time() if now is None else now
        data = {"h5": {}, "d7": {}}
        for source, folders in roots.items():
            readable = False
            for folder in folders:
                if not folder.is_dir():
                    continue
                readable = True
                for path in folder.rglob("*.jsonl"):
                    if not path.is_symlink():
                        try:
                            self.read(source, path)
                        except FileNotFoundError:
                            continue
            if readable:
                for name in ([source, "fable"] if source == "claude" else [source]):
                    data[name] = data["h5"][name] = data["d7"][name] = 0
                for when, tokens, fable in self.records[source].values():
                    if when > now or when <= now-7*86400:
                        continue
                    for name in ([source, "fable"] if fable else [source]):
                        data["d7"][name] += tokens
                        if when >= self.start:
                            data[name] += tokens
                        if when > now-5*3600:
                            data["h5"][name] += tokens
        if not data["d7"]:
            raise RuntimeError("No local usage records available")
        return data


def publish(data, limits):
    import paho.mqtt.client as mqtt

    cfg = dict(line.split("=", 1) for line in (ROOT / ".env").read_text().splitlines()
               if line.startswith("MQTT_") and "=" in line)
    if not cfg.get("MQTT_HOST") or not cfg.get("MQTT_USER"):
        raise RuntimeError("Configure an MQTT broker and account in .env")
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, reconnect_on_failure=False)
    client.username_pw_set(cfg["MQTT_USER"], cfg.get("MQTT_PASSWORD"))
    ready = threading.Event()
    client.on_connect = lambda *args: ready.set()
    client.connect(cfg["MQTT_HOST"], int(cfg["MQTT_PORT"]), keepalive=20)
    client.loop_start()
    try:
        if not ready.wait(8) or not client.is_connected():
            raise RuntimeError("Broker connection failed")
        for topic, payload in [(TOPIC, data), (LIMITS_TOPIC, limits)]:
            if not payload:
                continue
            sent = client.publish(topic, json.dumps(payload), qos=1, retain=False)
            sent.wait_for_publish(timeout=8)
            if not sent.is_published():
                raise RuntimeError("No acknowledgement from broker")
    finally:
        client.disconnect()
        client.loop_stop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--watch", action="store_true", help="Publish every minute until stopped")
    parser.add_argument("--dry-run", action="store_true", help="Print totals locally without publishing")
    parser.add_argument("--limits", action="store_true", help="Read plan limits via the signed-in CLIs")
    parser.add_argument("--knob", action="store_true", help="Control VFDash from a USB Keychron Q1 Max on macOS")
    args = parser.parse_args()
    if args.knob:
        if sys.platform != "darwin" or not args.watch or args.dry_run:
            parser.error("--knob requires --watch on macOS without --dry-run")
        import knob
        publisher = threading.Thread(target=update, args=(args,), daemon=True)
        publisher.start()
        return knob.run(publisher)
    return update(args)


def update(args):
    limits = None
    if args.limits:
        from limits import Limits
        limits = Limits()
    codex = Path(os.environ.get("CODEX_HOME") or Path.home() / ".codex")
    claude = Path(os.environ.get("CLAUDE_CONFIG_DIR") or Path.home() / ".claude")
    roots = {"claude": [claude / "projects"], "codex": [codex / "sessions", codex / "archived_sessions"]}
    day = None
    while True:
        start = time.monotonic()
        try:
            if limits:
                limits.poll()
                if not args.watch or day is None:
                    limits.worker.join(timeout=45)
            today = datetime.now().date()
            if day is None or day.day != today:
                day = Day(today)
            data = day.totals(roots)
            if args.dry_run:
                print(json.dumps({"usage": data, "limits": limits.payload() if limits else {}}), flush=True)
            else:
                publish(data, limits.payload() if limits else {})
                if not args.watch:
                    print("Broker acknowledged VFDash usage totals.")
        except (OSError, ValueError, KeyError, RuntimeError) as error:
            print("Usage update failed:", type(error).__name__, file=sys.stderr, flush=True)
            if not args.watch:
                return 1
        if not args.watch:
            return 0
        time.sleep(max(1, 60 - (time.monotonic() - start)))


if __name__ == "__main__":
    sys.exit(main())
