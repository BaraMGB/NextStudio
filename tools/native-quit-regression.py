#!/usr/bin/env python3
"""Exercise real header Quit/Ctrl+Q through the project-aware workflow on X11.

Requires a private 1600x1000 display and the native-cursor fixture dependencies.
Only isolated debug-shell settings/projects are touched. The disposable Projects
folder is redirected to the new evidence directory so saved XML survives exit.
"""
import argparse
import importlib.util
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("fixture", ROOT / "tools/native-cursor-regression.py")
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def run(args, output, action, decision):
    checks = []
    with fixture.Session(args, output) as s:
        def check(name, condition):
            require(condition, name)
            checks.append(name)
            print(f"PASS: {action}/{decision}/{name}", flush=True)

        def state(name):
            s.shell("state-dump", name + ".json")
            return json.loads((output / (name + ".json")).read_text())

        def locked():
            return s.shell("system-state")["projectWorkflowActive"] == "true"

        def capture(name):
            s.shell("screenshot 1600", name + ".png")

        def trigger(width=1600):
            if action == "button":
                s.click(width - 20, 40)
            else:
                s.x("key", "ctrl+q")

        s.click(1450, 400)
        window = subprocess.check_output(["xdotool", "getwindowfocus"], text=True).strip()
        pid = int(subprocess.check_output(["xdotool", "getwindowpid", window], text=True))

        def alive():
            try:
                os.kill(pid, 0)
                return True
            except ProcessLookupError:
                return False

        def exited():
            deadline = time.monotonic() + 8
            while alive() and time.monotonic() < deadline:
                time.sleep(0.05)
            check("application-exited", not alive())

        initial = state("initial")
        work = Path(initial["ui"]["workDir"])
        projects = work / "Projects"
        require("debug-shell" in work.parts and projects.is_dir() and not projects.is_symlink(), "Refusing non-sandbox Projects")
        retained = output / "projects"
        retained.mkdir()
        projects.rename(work / "Projects-original")
        projects.symlink_to(retained, target_is_directory=True)
        track = s.cmd("ensure-track", type="midi", name="Quit fixture")["trackId"]
        clip = s.cmd("ensure-midi-clip", trackId=track, name="Keep this note", startSeconds=0, lengthSeconds=2)["clipId"]
        s.cmd("ensure-midi-note", clipId=clip, noteNumber=60, startBeats=1, lengthBeats=1, velocity=81)
        before = s.model("before-model")
        capture("header")

        if decision == "discard":
            if action == "button":
                for name, light in (("light", True), ("dark", False)):
                    s.click(44, 375)  # Settings -> General -> built-in theme.
                    s.click(295, 54)
                    s.click(300 if light else 165, 284)
                    s.click(44, 45)  # Projects.
                    s.x("mousemove", 1565, 40)
                    time.sleep(1)
                    capture("header-" + name + "-tooltip")
                s.x("mousemove", 1450, 400)
                check("theme-switch-preserves-project", s.model("theme-model") == before)
            for width in (1600, 1200, 900):
                s.x("windowsize", window, width, 1000)
                # Ensure ordinary keyboard focus after resize and before shortcut.
                s.click(width - 100, 400)
                capture(f"header-{width}")
                trigger(width)
                check(f"dirty-confirmation-{width}", alive() and locked())
                capture(f"confirmation-{width}")
                # The interaction overlay must prevent the header from
                # bypassing/replacing the active confirmation workflow.
                s.click(width - 20, 40)
                check(f"locked-header-cannot-bypass-confirmation-{width}", alive() and locked())
                s.click(375, 588)  # Back in the existing embedded Projects flow.
                check(f"back-preserves-project-{width}", alive() and not locked()
                      and s.model(f"back-model-{width}") == before)
            s.x("windowsize", window, 1600, 1000)
            trigger()
            s.click(110, 588)  # Save & Continue -> Save As for a temporary edit.
            check("save-as-is-locked", alive() and locked())
            capture("save-as")
            s.x("key", "Escape")
            check("cancel-save-as-aborts-quit", alive() and not locked() and s.model("cancel-model") == before)
            s.x("key", "ctrl+s")
            s.x("type", "--clearmodifiers", "StandaloneAfterCancel")
            s.x("key", "Return")
            check("standalone-save-cannot-resume-cancelled-quit", alive() and not locked())
            s.cmd("ensure-midi-note", clipId=clip, noteNumber=64, startBeats=2, lengthBeats=1, velocity=99)
            trigger()
            check("discard-confirmation", locked())
            capture("discard")
            s.click(245, 588)
            exited()
            saved = ET.parse(retained / "StandaloneAfterCancel.tracktionedit")
            check("discard-did-not-save-new-note", {n.get("p") for n in saved.findall(".//NOTE")} == {"60"})
        elif decision == "save":
            # Save & Continue must really write the new project before exiting.
            trigger()
            check("save-confirmation", alive() and locked())
            s.click(110, 588)
            s.x("type", "--clearmodifiers", "SavedOnQuit")
            capture("save-as")
            s.x("key", "Return")
            exited()
            saved = ET.parse(retained / "SavedOnQuit.tracktionedit")
            check("saved-before-exit", any(n.get("p") == "60" and n.get("v") == "81" for n in saved.findall(".//NOTE")))
        else:
            s.x("key", "ctrl+s")
            s.x("type", "--clearmodifiers", "Existing")
            s.x("key", "Return")
            saved = state("saved")
            path = Path(saved["edit"]["file"])
            require(path.is_relative_to(work) and path.is_file(), "Refusing a non-sandbox save target")
            s.cmd("ensure-midi-note", clipId=clip, noteNumber=64, startBeats=2, lengthBeats=1, velocity=99)
            backup = path.with_suffix(".backup")
            path.rename(backup)
            path.mkdir()
            try:
                trigger()
                check("failed-save-confirmation", locked())
                s.click(110, 588)
                capture("save-error")
                check("failed-save-cannot-exit", alive())
                s.x("key", "Escape")
                check("failed-save-cancels-pending-quit", alive() and not locked())
            finally:
                path.rmdir()
                backup.rename(path)
            s.x("key", "ctrl+s")
            check("retry-save-cannot-resume-failed-quit", alive() and not locked())
            saved = ET.parse(path)
            check("retry-save-wrote-changes", {n.get("p") for n in saved.findall(".//NOTE")} == {"60", "64"})
            capture("clean-before-exit")
            trigger()
            exited()
    return checks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=ROOT / "autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio")
    parser.add_argument("--display", default=os.environ.get("DISPLAY"))
    parser.add_argument("--delay", type=float, default=0.18)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.binary = args.binary.resolve()
    if sys.platform != "linux" or not args.display or not args.binary.is_file() or not math.isfinite(args.delay) or args.delay <= 0:
        parser.error("Requires Linux, a private 1600x1000 DISPLAY, an existing binary and positive --delay")
    os.environ["DISPLAY"] = args.display
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    result = {"binarySha256": fixture.file_hash(args.binary), "checks": [], "passed": False,
              "scope": "Linux/X11, real header clicks and Ctrl+Q; not native Hyprland/Wayland, Windows/macOS or separately focused plugin windows"}
    for action in ("button", "shortcut"):
        for decision in ("discard", "save", "failure-clean"):
            output = args.output / (action + "-" + decision)
            output.mkdir()
            try:
                checks = run(args, output, action, decision)
                result["checks"].append({"action": action, "decision": decision, "passed": True, "checks": checks})
            except Exception as error:
                result["checks"].append({"action": action, "decision": decision, "passed": False, "error": str(error)})
                print(f"FAIL: {action}/{decision}: {error}", file=sys.stderr, flush=True)
    result["passed"] = all(check["passed"] for check in result["checks"])
    (args.output / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"{'PASS' if result['passed'] else 'FAIL'}: evidence in {args.output}")
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
