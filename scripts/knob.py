"""Mac controls for a USB Keychron Q1 Max, hosted by the usage publisher."""
import ctypes as ct
import http.client
import json
from pathlib import Path
import queue
import re
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
# Vial layer 0 sends HYPR(KC_DOWN), HYPR(KC_UP), HYPR(KC_M).
# Carbon uses command, shift, option and control in bits 8, 9, 11 and 12.
HYPER = 0x0100 | 0x0200 | 0x0800 | 0x1000
SHORTCUTS = [(0x7D, HYPER, "previous"), (0x7E, HYPER, "next"), (0x2E, HYPER, "press")]


class Gestures:
    """The knob already holds all four modifiers. Use its button for secondary actions."""
    def __init__(self):
        self.down = None
        self.turned = False
        self.click_due = None

    def feed(self, key, now):
        if self.click_due is not None and (now >= self.click_due or key in ("previous", "next")):
            self.click_due = None
            yield "pin"
        if key == "press" and self.down is None:
            self.down = now
            self.turned = False
        elif key == "release" and self.down is not None:
            if not self.turned:
                if now - self.down >= 0.9:
                    self.click_due = None
                    yield "power"
                elif self.click_due is not None:
                    self.click_due = None
                    yield "auto"
                else:
                    self.click_due = now + 0.28
            self.down = None
        elif key in ("previous", "next"):
            if self.down is None:
                yield key
            else:
                self.turned = True
                yield "brighter" if key == "next" else "dimmer"
        if self.down is not None and now - self.down > 10:
            self.down = None  # Recover if unplugged while held.


class Pair(ct.Structure):
    # Carbon EventTypeSpec and EventHotKeyID both contain two UInt32 fields.
    _fields_ = [("kind", ct.c_uint32), ("number", ct.c_uint32)]


def tag(name):
    return int.from_bytes(name.encode("ascii"), "big")


def shortcuts():
    """Yield only registered shortcuts. No keyboard event tap or input monitoring."""
    carbon = ct.CDLL("/System/Library/Frameworks/Carbon.framework/Carbon")
    ptr, uint = ct.c_void_p, ct.c_uint32
    callback = ct.CFUNCTYPE(ct.c_int32, ptr, ptr, ptr)
    carbon.GetApplicationEventTarget.restype = ptr
    carbon.GetEventDispatcherTarget.restype = ptr
    carbon.RegisterEventHotKey.argtypes = [uint, uint, Pair, ptr, uint, ct.POINTER(ptr)]
    carbon.UnregisterEventHotKey.argtypes = [ptr]
    carbon.InstallEventHandler.argtypes = [ptr, callback, uint, ct.POINTER(Pair), ptr, ct.POINTER(ptr)]
    carbon.RemoveEventHandler.argtypes = [ptr]
    carbon.ReceiveNextEvent.argtypes = [uint, ct.POINTER(Pair), ct.c_double, ct.c_bool, ct.POINTER(ptr)]
    carbon.SendEventToEventTarget.argtypes = [ptr, ptr]
    carbon.GetEventParameter.argtypes = [ptr, uint, uint, ptr, uint, ptr, ct.POINTER(Pair)]
    carbon.GetEventKind.argtypes = [ptr]
    carbon.ReleaseEvent.argtypes = [ptr]
    target = carbon.GetApplicationEventTarget()
    dispatcher = carbon.GetEventDispatcherTarget()
    signature = tag("VFDS")
    received = []

    @callback
    def on_hotkey(_, event, context):
        key = Pair()
        err = carbon.GetEventParameter(event, tag("----"), tag("hkid"), None,
                                       ct.sizeof(key), None, ct.byref(key))
        if err or key.kind != signature or key.number >= len(SHORTCUTS):
            return -9874  # eventNotHandledErr
        name = SHORTCUTS[key.number][2]
        if carbon.GetEventKind(event) == 5:
            received.append(name)
        elif name == "press":
            received.append("release")
        return 0

    types = (Pair * 2)(Pair(tag("keyb"), 5), Pair(tag("keyb"), 6))
    handler, event = ptr(), ptr()
    err = carbon.InstallEventHandler(target, on_hotkey, 2, types, None, ct.byref(handler))
    if err:
        raise RuntimeError(f"Cannot install shortcut handler ({err})")
    handles = []
    try:
        for index, (key, mods, action) in enumerate(SHORTCUTS):
            handle = ptr()
            err = carbon.RegisterEventHotKey(key, mods, Pair(signature, index), target, 1, ct.byref(handle))
            if err:
                raise RuntimeError(f"Cannot register {action} ({err})")
            handles.append(handle)
        report("status", "ready (Hyper + Down, Up, M)")
        while True:
            err = carbon.ReceiveNextEvent(0, None, 0.1, True, ct.byref(event))
            if not err:
                try:
                    carbon.SendEventToEventTarget(event, dispatcher)
                finally:
                    carbon.ReleaseEvent(event)
            elif err != -9875:  # eventLoopTimedOutErr
                raise RuntimeError(f"Carbon event loop error {err}")
            if received:
                yield from received
                received.clear()
            else:
                yield None
    finally:
        for handle in handles:
            carbon.UnregisterEventHotKey(handle)
        carbon.RemoveEventHandler(handler)


def request(path, data=None):
    config = dict(line.split("=", 1) for line in (ROOT / ".env").read_text().splitlines()
                  if line.startswith(("KNOB_HOST=", "OTA_HOST=")))
    host = config.get("KNOB_HOST") or config.get("OTA_HOST") or "vfdash.local"
    if not re.fullmatch(r"[A-Za-z0-9.-]+", host):
        raise ValueError("Invalid KNOB_HOST")
    conn = http.client.HTTPConnection(host, timeout=1.5)
    try:
        if data is None:
            conn.request("GET", path)
        else:
            conn.request("POST", path, json.dumps(data), {"Content-Type": "application/json"})
        response = conn.getresponse()
        body = response.read(8192)
        if response.status != 200:
            raise OSError(f"Pico returned HTTP {response.status}")
        if data is None:
            return json.loads(body)
    finally:
        conn.close()


def control(action):
    state = request("/api/apps")
    if state["standby"]:
        return request("/api/control", {"action": "wake"})
    if action == "power":
        return request("/api/control", {"action": "standby"})
    if action in ("brighter", "dimmer", "auto"):
        level = state["override"] or state["brightness"]
        level = max(1, min(255, level + (16 if action == "brighter" else -16)))
        return request("/api/control", {"action": "brightness", "value": 0 if action == "auto" else level})
    if state["active"] == "notify":
        request("/api/show", {"app": "dismiss"})
        if action == "pin":
            return
    if action == "pin":
        return request("/api/control", {"action": "resume" if state["held"] else "hold"})
    if action in ("previous", "next"):
        request("/api/show", {"app": action})
        if state["held"]:
            request("/api/control", {"action": "hold"})


def report(name, result):
    # Keep a single status snapshot for troubleshooting a headless login item.
    try:
        (ROOT / ".pio" / ("knob-" + name)).write_text(result + "\n")
    except OSError:
        pass


def dispatch(pending):
    while True:
        when, action = pending.get()
        if time.monotonic() - when > 1:
            continue  # Don't play back old turns after a network outage.
        try:
            control(action)
            report("result", action + " OK")
        except (OSError, ValueError, KeyError, TypeError, http.client.HTTPException) as error:
            report("result", action + " " + type(error).__name__)


def run(publisher):
    """Keep Carbon on the main thread, separate from network and CLI calls."""
    pending = queue.Queue(maxsize=20)
    threading.Thread(target=dispatch, args=(pending,), daemon=True).start()
    gestures = Gestures()
    try:
        for key in shortcuts():
            if not publisher.is_alive():
                return 1
            now = time.monotonic()
            for action in gestures.feed(key, now):
                if not pending.full():
                    pending.put_nowait((now, action))
    except KeyboardInterrupt:
        return 0
    except (OSError, RuntimeError, AttributeError) as error:
        report("status", str(error))
        publisher.join()
    return 1
