import unittest
from unittest.mock import call, patch

from scripts import knob


class ShortcutTests(unittest.TestCase):
    def test_vial_mac_encoder(self):
        # Hyper is command + control + shift + option. Plain arrows must stay free.
        self.assertEqual(knob.SHORTCUTS, [(125, 6912, "previous"), (126, 6912, "next"),
                                          (46, 6912, "press")])

    def gestures(self, *events):
        gestures = knob.Gestures()
        return [action for t, key in events for action in gestures.feed(key, t)]

    def test_turns_and_pinning(self):
        self.assertEqual(self.gestures((0, "previous"), (0.01, "next"), (0.02, "next")),
                         ["previous", "next", "next"])
        self.assertEqual(self.gestures((0, "press"), (.11, "release"), (.45, None)), ["pin"])
        self.assertEqual(self.gestures((0, "press"), (.1, "release"), (.2, "next")), ["pin", "next"])

    def test_secondary_actions(self):
        self.assertEqual(self.gestures((0, "press"), (.1, "release"), (.2, "press"),
                                       (.25, "release"), (2, None)), ["auto"])
        self.assertEqual(self.gestures((0, "press"), (.1, "press"), (1, "release")), ["power"])
        self.assertEqual(self.gestures((0, "press"), (.2, "next"), (1, "previous"),
                                       (2, "release"), (3, "next")), ["brighter", "dimmer", "next"])

    def test_lost_release(self):
        self.assertEqual(self.gestures((0, "press"), (11, None), (12, "previous")), ["previous"])


class Controls(unittest.TestCase):
    def check(self, action, expected, **changes):
        state = dict(active="clock", standby=False, held=False, override=0, brightness=128)
        state.update(changes)
        with patch.object(knob, "request", return_value=state) as request:
            knob.control(action)
            self.assertEqual(request.call_args_list, [call("/api/apps")] + [
                call("/api/control" if "action" in item else "/api/show", item) for item in expected])

    def test_navigation(self):
        self.check("previous", [dict(app="previous")])
        self.check("next", [dict(app="next"), dict(action="hold")], held=True)
        self.check("pin", [dict(action="hold")])
        self.check("pin", [dict(action="resume")], held=True)
        self.check("pin", [dict(app="dismiss")], active="notify")

    def test_brightness(self):
        for action, old, new in [("auto", 180, 0), ("dimmer", 5, 1), ("brighter", 244, 255),
                                  ("brighter", 0, 144), ("dimmer", 180, 164)]:
            self.check(action, [dict(action="brightness", value=new)], override=old)

    def test_standby(self):
        self.check("power", [dict(action="standby")])
        for action in ("pin", "next", "power"):
            self.check(action, [dict(action="wake")], standby=True)
