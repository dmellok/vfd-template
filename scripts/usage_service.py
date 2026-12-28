"""Install or remove the per-user macOS login helper. Run with the project's virtualenv."""
import argparse
import os
from pathlib import Path
import plistlib
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
LABEL = "local.vfdash.usage"
TARGET = Path.home() / "Library" / "LaunchAgents" / (LABEL + ".plist")
DOMAIN = f"gui/{os.getuid()}"
SCRIPT = str(ROOT / "scripts" / "usage.py")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["install", "remove"])
    parser.add_argument("--limits", action="store_true", help="Refresh account limits through the CLIs")
    parser.add_argument("--knob", action="store_true", help="Enable the USB Keychron Q1 Max knob")
    args = parser.parse_args()
    if sys.platform != "darwin":
        parser.error("Use usage.py --watch on this platform")
    if TARGET.exists():
        existing = plistlib.loads(TARGET.read_bytes())
        if SCRIPT not in existing.get("ProgramArguments", []):
            parser.error("Another service owns this label")
    if args.action == "install":
        import paho.mqtt.client  # Verify that this interpreter has the runtime dependency.
        if not (ROOT / ".env").is_file():
            parser.error("Missing .env")
        TARGET.parent.mkdir(parents=True, exist_ok=True)
        config = {
            "Label": LABEL, "ProgramArguments": [sys.executable, SCRIPT, "--watch"],
            "RunAtLoad": True, "KeepAlive": {"SuccessfulExit": False},
            "ProcessType": "Background", "ThrottleInterval": 60,
        }
        if args.knob:
            config["ProgramArguments"].append("--knob")
        if args.limits:
            config["ProgramArguments"].append("--limits")
            # The npm Codex launcher uses /usr/bin/env node. launchd omits Homebrew.
            config["EnvironmentVariables"] = {
                "PATH": "/usr/bin:/bin:/usr/sbin:/sbin:/opt/homebrew/bin:/usr/local/bin:" + str(Path.home() / ".local/bin")
            }
        for name in ("CODEX_HOME", "CLAUDE_CONFIG_DIR"):
            if os.environ.get(name):
                config.setdefault("EnvironmentVariables", {})[name] = os.environ[name]
        TARGET.write_bytes(plistlib.dumps(config))
        TARGET.chmod(0o600)
    if TARGET.exists():
        subprocess.run(["launchctl", "bootout", DOMAIN + "/" + LABEL], stderr=subprocess.DEVNULL)
        if args.action == "install":
            # bootout can return before the old process has left the launchd domain.
            for delay in (0.5, 1, 2, 3):
                time.sleep(delay)
                result = subprocess.run(["launchctl", "bootstrap", DOMAIN, TARGET], capture_output=True)
                if result.returncode == 0:
                    return
                if result.returncode != 5:
                    break
            sys.exit(result.stderr.decode())
        else:
            TARGET.unlink()


if __name__ == "__main__":
    main()
