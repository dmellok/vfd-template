"""Read usage limits through signed-in CLIs. No account credentials are extracted."""
from datetime import datetime
import fcntl
import json
import os
from pathlib import Path
import pty
import select
import shutil
import struct
import subprocess
import termios
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
WORKDIR = ROOT.parent
WINDOW = 15 * 60


def executable(name):
    path = shutil.which(name, path=os.environ.get("PATH", "") + ":/opt/homebrew/bin:/usr/local/bin:" +
                        str(Path.home() / ".local/bin"))
    if not path:
        raise FileNotFoundError(name)
    return path


def read_codex():
    # No thread or turn is created. The app-server is used only for account metadata.
    process = subprocess.Popen([executable("codex"), "app-server"], cwd=ROOT,
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                               stderr=subprocess.DEVNULL)
    timeout = threading.Timer(25, process.kill)
    timeout.start()
    try:
        for method, params, ident in [
            ("initialize", {"clientInfo": {"name": "vfdash", "title": "VFDash", "version": "1.0"}}, 1),
            ("initialized", {}, None),
            ("account/rateLimits/read", {}, 2),
        ]:
            request = {"method": method, "params": params}
            if ident:
                request["id"] = ident
            process.stdin.write(json.dumps(request) + "\n")
            process.stdin.flush()
            if ident:
                for line in process.stdout:
                    reply = json.loads(line)
                    if reply.get("id") == ident:
                        break
                else:
                    raise RuntimeError("No Codex reply")
        limits = reply["result"]["rateLimits"]
        data = {}
        for bucket in ("primary", "secondary"):
            item = limits.get(bucket) or {}
            window = {300: "h5", 10080: "week"}.get(item.get("windowDurationMins"))
            if window:
                data[window] = (item["usedPercent"], item["resetsAt"])
        return {"codex": data}
    finally:
        timeout.cancel()
        process.terminate()
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
        process.stdin.close()
        process.stdout.close()


def claude_cache():
    config = Path(os.environ["CLAUDE_CONFIG_DIR"]) / ".claude.json" if os.environ.get("CLAUDE_CONFIG_DIR") else Path.home() / ".claude.json"
    return json.loads(config.read_bytes()).get("cachedUsageUtilization", {})


def claude_windows(cache):
    data = {"claude": {}, "fable": {}}
    usage = cache["utilization"]
    for field, interval in [("five_hour", "h5"), ("seven_day", "week")]:
        row = usage.get(field)
        if row and row.get("resets_at"):
            data["claude"][interval] = (row["utilization"], parse_time(row["resets_at"]))
    for row in usage.get("limits") or []:
        model = ((row.get("scope") or {}).get("model") or {}).get("display_name", "")
        if row.get("group") == "weekly" and str(model).lower().startswith("fable") and row.get("resets_at"):
            data["fable"]["week"] = (row["percent"], parse_time(row["resets_at"]))
    return data


def parse_time(stamp):
    return datetime.fromisoformat(stamp.replace("Z", "+00:00")).timestamp()


def read_claude():
    # The CLI writes an updated usage snapshot on closing its built-in /usage view.
    # Never accept trust prompts or submit text unless the local command is offered.
    cli = executable("claude")
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 48, 150, 0, 0))
    started = time.time()
    try:
        proc = subprocess.Popen(
            [cli, "--ax-screen-reader", "--strict-mcp-config", "--settings",
             '{"disableAllHooks":true}', "--tools", ""],
            stdin=slave, stdout=slave, stderr=slave, start_new_session=True, cwd=WORKDIR,
            env={**os.environ, "TERM": "xterm-256color", "NO_COLOR": "1", "DISABLE_AUTOUPDATER": "1"})
    except Exception:
        os.close(master)
        raise
    finally:
        os.close(slave)
    try:
        start = time.monotonic()
        output = b""
        typed = submitted = False
        while proc.poll() is None and time.monotonic() - start < 14:
            if select.select([master], [], [], .2)[0]:
                chunk = os.read(master, 65536)
                if not chunk:
                    break
                output = (output + chunk)[-32768:]
            if b"trust this folder" in output.lower() or b"quick safety check" in output.lower():
                break
            if not typed and b"Claude Code v" in output and time.monotonic()-start >= 3:
                os.write(master, b"/usage")
                typed = True
            if typed and not submitted and b"Show session cost" in output:
                os.write(master, b"\r")
                submitted = True
            if submitted and b"Usage tab" in output and time.monotonic()-start > 10:
                break
    finally:
        if proc.poll() is None:
            try:
                for key in [b"\x1b", b"\x03", b"\x03"]:
                    os.write(master, key)
                    time.sleep(.2)
                proc.wait(timeout=3)
            except (OSError, subprocess.TimeoutExpired):
                proc.terminate()
                try:
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
        os.close(master)
    cache = claude_cache()
    if cache.get("fetchedAtMs", 0) / 1000 < started - WINDOW:
        raise RuntimeError("No recent Claude usage snapshot")
    return claude_windows(cache)


class Limits:
    """Refresh in the background. Drop expired or stale readings independently."""

    def __init__(self):
        self.sources = {}
        self.next_refresh = 0
        self.worker = None

    def refresh(self):
        for read in (read_codex, read_claude):
            try:
                result = read()
                self.sources[read] = (time.time(), result)
            except (OSError, ValueError, TypeError, KeyError, RuntimeError, subprocess.SubprocessError):
                continue

    def poll(self):
        if time.time() >= self.next_refresh and not (self.worker and self.worker.is_alive()):
            self.next_refresh = time.time() + WINDOW
            self.worker = threading.Thread(target=self.refresh, daemon=True)
            self.worker.start()

    def payload(self):
        result = {}
        now = time.time()
        for fetched, data in list(self.sources.values()):
            if now - fetched > WINDOW * 2:
                continue
            for name, limits in data.items():
                for key, (used, reset) in limits.items():
                    if not isinstance(used, (int, float)) or not isinstance(reset, (int, float)) or reset <= now:
                        continue
                    item = result.setdefault(name, {})
                    item[key] = int(used)
                    if key == "week":
                        item["reset"] = datetime.fromtimestamp(reset).strftime("%a %H:%M")
        return result
