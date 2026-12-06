#!/usr/bin/env python3
"""Stationary-pointer clip/lasso scrolling through real X11 input and native MCP.

Use a private 1600x1000 Xvfb display. Each case owns a disposable project.
Assertions inspect committed models, selection identities and undo, not only views.
"""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import time
import wave

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("cursor_fixture", ROOT / "tools/native-cursor-regression.py")
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)
CASES = ["song-move", "song-wave", "song-copy-group", "song-move-down", "song-copy-down", "song-move-group-down",
         "song-lasso", "song-lasso-down", "song-lasso-cancel", "automation-lasso", "song-cancel", "song-resize", "song-delete",
         "midi-lasso", "midi-lasso-down", "midi-lasso-up", "midi-cancel", "velocity-lasso", "velocity-origin",
         "song-follow-page", "song-follow-continuous", "midi-follow-continuous", "song-page-grip", "song-page-copy-grip",
         "song-escape-held", "wave-escape-held",
         "song-release-outside", "wave-release-outside", "song-focus-loss", "wave-focus-loss",
         "song-capture-loss", "wave-capture-loss", "midi-lasso-focus-loss", "velocity-lasso-focus-loss"]


def drag_wave_across_header(s, start, check):
    from PIL import Image, ImageChops

    def header(name):
        s.shell("screenshot 1600", name + ".png")
        with Image.open(s.output / (name + ".png")) as im:
            return im.convert("RGB").crop((600, 215, 658, 253))

    s.x("mousemove", *start, "mousedown", 1)
    s.x("mousemove", 805, 235)
    bare = header("header-before")
    s.x("mousemove", 630, 235)
    over = header("header-during")
    s.x("mousemove", 805, 235)
    back = header("header-after")
    def changed(a, b):
        return sum(max(rgb) > 16 for rgb in ImageChops.difference(a, b).getdata())
    check("wave-image-on-header", changed(bare, over) > 500)
    check("wave-image-removed-on-return", changed(over, back) > 500 and changed(bare, back) < 120)


def escape_while_scrolling(s, output, start, before, state, view, model, check):
    from PIL import Image

    def ghost_visible(name):
        s.shell("screenshot 1600", name + ".png")
        with Image.open(output / (name + ".png")) as image:
            row = image.convert("RGB").crop((1490, 225, 1570, 226))
            # A clip header has a band of light pixels, unlike the lane's single grid lines.
            light = [min(rgb) > 125 and max(rgb) - min(rgb) < 20 for rgb in row.getdata()]
        return any(all(light[i:i + 5]) for i in range(len(light) - 4))

    s.x("mousemove", 1555, 104, "click", 3)
    s.click(1490, 189)  # Continuous Follow; the playhead is near the start of the song.
    s.shell("play")
    s.x("mousemove", *start, "mousedown", 1)
    s.x("mousemove", 1580, 235)
    first = state("at-edge")
    time.sleep(0.35)
    scrolling = state("still-scrolling")
    check("held-pointer-scrolling", view(scrolling) > view(first) + 10)
    check("ghost-visible-during-scroll", ghost_visible("before-escape"))
    s.x("key", "Escape")  # Keep the button down and the pointer inside the active edge band.
    cancelled = state("escape-held")
    check("ghost-gone-before-release", not ghost_visible("after-escape"))
    s.x("mousemove", 1585, 235)
    time.sleep(0.45)
    held = state("late-motion-held")
    check("view-frozen-before-release", view(held) == view(cancelled) and view(held) >= view(scrolling))
    check("motion-cannot-revive-ghost", not ghost_visible("still-held"))
    check("playback-continues", s.shell("transport-state")["playing"] is True)
    s.x("mouseup", 1)
    time.sleep(0.45)
    done = state("released")
    check("follow-resumes-after-release", view(done) < view(held) - 10)
    check("no-clip-edit", model(held) == model(before) == model(done))
    s.shell("stop")


def outside_window(s, case, clip, before, state, view, model, check):
    from PIL import Image

    window = subprocess.check_output(["xdotool", "search", "--onlyvisible", "--class", "^NextStudio$"], text=True).splitlines()[0]
    s.x("windowmove", "--", window, -300, 0)  # Keep the fixture layout, expose real desktop space at right.
    other = subprocess.Popen(["xmessage", "-name", "InputProbe", "-geometry", "190x80+1350+200", "Other window"],
                             stderr=subprocess.DEVNULL)
    try:
        foreign = subprocess.check_output(["xdotool", "search", "--sync", "--onlyvisible", "--name", "InputProbe"],
                                          text=True, timeout=5).splitlines()[0]
        s.x("windowfocus", window)
        s.x("mousemove", 480, 235, "mousedown", 1)
        s.x("mousemove", 1150, 235)
        s.x("mousemove", 1380, 235)
        arrival = view(state("arrival"))
        time.sleep(0.35)
        check("stationary-pointer-outside-scrolls", view(state("scrolling")) > arrival + 10)
        if case.endswith("focus-loss"):
            s.x("windowfocus", foreign)
            s.x("key", "Escape")  # Delivered to xmessage, NOT to NextStudio.
        elif case.endswith("capture-loss"):
            s.x("windowunmap", window)
            s.x("mouseup", 1)  # No release to the hidden source window.
            s.x("windowmap", window)
        else:
            s.x("mouseup", 1)  # Normal JUCE capture delivers this release outside the window.
        stopped = state("after-action")
        time.sleep(0.4)
        check("no-runaway-scroll", view(state("stationary-after-action")) == view(stopped))
        if not case.endswith("release-outside"):
            s.shell("screenshot 1600", "after-loss.png")
            with Image.open(s.output / "after-loss.png") as im:
                row = im.convert("RGB").crop((1490, 225, 1570, 226))
                light = [min(rgb) > 125 and max(rgb) - min(rgb) < 20 for rgb in row.getdata()]
            check("no-stale-ghost", not any(all(light[i:i + 5]) for i in range(len(light) - 4)))
            if case.endswith("focus-loss"):
                s.x("mousemove", 1385, 235, "mouseup", 1)
            s.x("windowfocus", window, "mousemove", 800, 235)
            check("no-late-commit", model(state("returned")) == model(before))
        else:
            moved = next(c for t in stopped["tracks"] for c in t.get("clips", []) if c["id"] == clip)
            check("outside-release-commits", moved["startSeconds"] > 44)
            s.click(1435 - 300, 40)
            check("exactly-one-undo", model(state("undo")) == model(before))
    finally:
        other.terminate()
        other.wait(timeout=5)


def lasso_focus_loss(s, start, end, before, state, view, model, check):
    s.x("mousemove", 1555, 624, "click", 3)
    s.click(1490, 709)  # Continuous Follow; keep playback stopped until after cancellation.
    window = subprocess.check_output(["xdotool", "search", "--onlyvisible", "--class", "^NextStudio$"],
                                     text=True).splitlines()[0]
    other = subprocess.Popen(["xmessage", "-name", "LassoFocusProbe", "-geometry", "190x80+1350+200", "Other window"],
                             stderr=subprocess.DEVNULL)
    try:
        foreign = subprocess.check_output(["xdotool", "search", "--sync", "--onlyvisible", "--name", "LassoFocusProbe"],
                                          text=True, timeout=5).splitlines()[0]
        s.x("windowfocus", window)
        s.x("mousemove", *start, "mousedown", 1)
        s.x("mousemove", *end)
        arrival = state("edge-arrival")
        time.sleep(0.5)
        scrolling = state("before-focus-loss")
        check("stationary-pointer-scrolls", view(scrolling) > view(arrival) + 1)
        check("lasso-changes-selection", scrolling["selection"] != before["selection"])
        s.x("windowfocus", foreign)
        stopped = state("focus-lost")
        time.sleep(0.5)
        inactive = state("inactive")
        check("focus-loss-stops-scroll", view(inactive) == view(stopped))
        check("focus-loss-restores-selection", inactive["selection"] == before["selection"])
        check("cancel-preserves-notes", model(inactive) == model(before))
        # Return with the same button press still captured: neither late movement
        # nor release may revive the cancelled lasso or apply its temporary selection.
        s.x("windowfocus", window)
        s.x("mousemove", end[0] - 5, end[1])
        time.sleep(0.3)
        late = state("late-motion")
        check("late-motion-does-not-restart", view(late) == view(stopped)
              and late["selection"] == before["selection"])
        # Cancellation, not a later release, must release the transient FollowPause.
        # The original button is still held; MCP starts the actual transport.
        s.shell("play")
        time.sleep(0.5)
        followed = state("follow-resumed")
        check("follow-pause-released", view(followed) < view(stopped) - 1)
        check("transport-running", s.shell("transport-state")["playing"] is True)
        s.shell("stop")
        s.x("mouseup", 1)
        released = state("late-release")
        check("late-release-preserves-selection", released["selection"] == before["selection"])
        check("late-release-preserves-notes", model(released) == model(before))
        # Restore the original hit-test coordinates through a real middle pan,
        # then prove a fresh selection works after the cancelled press.
        active_id = s.midi_view()["id"]
        initial = next(v for v in before["timelines"] if v["id"] == active_id)
        s.restore_midi_view(initial)
        s.click(951, 624)
        s.x("mousemove", *start, "mousedown", 1)
        s.x("mousemove", *end)
        s.x("mouseup", 1)
        fresh = state("fresh-lasso")
        check("next-lasso-works", fresh["selection"]["selectedMidiNoteCount"] > 0)
        check("next-lasso-preserves-notes", model(fresh) == model(before))
    finally:
        other.terminate()
        other.wait(timeout=5)


def page_grip(s, output, clip, copying, state, view, clips, check):
    from PIL import Image

    def ghost_left(name, pointer):
        # Read the rendered clip header (not the model or the snap indicator).
        s.shell("screenshot 1600", name + ".png")
        with Image.open(output / (name + ".png")) as image:
            row = image.convert("RGB").crop((pointer - 60, 225, pointer + 60, 226))
            light = [min(rgb) > 125 and max(rgb) - min(rgb) < 20 for rgb in row.getdata()]
        # Ignore isolated bright grid/playhead pixels. Allow the adaptive snap attraction radius.
        first = next((i for i in range(len(light) - 4) if all(light[i:i + 5])), None)
        check(name, sum(light) >= 55 and first is not None and abs(first - 32) <= 16)
        return pointer - 60 + first - 2  # header fill starts inside the clip border

    # Default Page follow: start playback just before the page boundary.
    s.x("mousemove", 1460, 174)
    s.x("mousedown", 1)
    s.x("mouseup", 1)
    check("seek-before-page", 36 <= s.shell("transport-state")["positionSeconds"] <= 38)
    s.shell("play")
    s.x("mousemove", 780, 235, "mousedown", 1)
    s.x("mousemove", 1510, 235)  # Inside the quiet area: Follow is still active.
    if copying:
        s.x("keydown", "ctrl")
    check("starts-on-first-page", view(state("pre-page")) == 0)
    ghost_left("grip-before-page", 1510)
    deadline = time.monotonic() + 8
    while view(state("page")) < 79 and time.monotonic() < deadline:
        time.sleep(0.1)
    check("playhead-turned-page", view(state("post-page")) >= 79)
    ghost_left("stationary-grip-after-page", 1510)
    s.x("mousemove", 1580, 235)
    time.sleep(0.4)
    s.x("mousemove", 1290, 235)
    held = state("after-edge")
    check("edge-scroll-after-page", view(held) > 90)
    left = ghost_left("grip-after-edge-scroll", 1290)
    s.x("mouseup", 1)
    if copying:
        s.x("keyup", "ctrl")
    s.shell("stop")
    records = [c for _, c in clips(state("released")) if c['name'] == 'First']
    moved = next(c for c in records if (c['id'] != clip) == copying)
    if copying:
        check("original-stays-put", any(c['id'] == clip and c['startSeconds'] == 2 for c in records))
    # Compare independently observed preview and committed model at fixture scale/tempo.
    commit_x = 710 + (2 * moved['startSeconds'] - view(held)) / 0.1
    check("commit-matches-painted-ghost", abs(commit_x - left) <= 3)


def run(args):
    checks = []
    result = {"case": args.case, "binarySha256": fixture.file_hash(args.binary), "checks": checks,
              "untested": ["Windows/macOS", "fractional/HiDPI displays", "physical pointer hardware",
                           "audio playback/export (no DSP changes)", "native track/component teardown"]}
    with fixture.Session(args, args.output) as s:
        def state(name):
            s.shell("state-dump", name + ".json")
            return json.loads((args.output / (name + ".json")).read_text())["edit"]

        def model(data):
            return [(t["id"], t.get("clips", [])) for t in data["tracks"]]

        def check(name, passed):
            checks.append({"name": name, "passed": bool(passed)})
            (args.output / "results.json").write_text(json.dumps(result, indent=2) + "\n")
            print(f"{args.case}/{name}: {'PASS' if passed else 'FAIL'}", flush=True)
            if not passed:
                raise AssertionError(name)

        midi = args.case.startswith(("midi", "velocity"))
        vertical = args.case.endswith(("-down", "-up"))
        copying = args.case.startswith("song-copy")
        group = args.case in ("song-copy-group", "song-copy-down", "song-move-group-down")
        cancel = args.case.endswith("cancel") or args.case == "song-resize"
        lasso = "lasso" in args.case or (midi and cancel)
        wave_clip = args.case == "song-wave" or args.case.startswith("wave-")
        track = s.cmd("ensure-track", type="audio" if wave_clip else "midi", name="Edge scroll")["trackId"]
        if args.case == "velocity-origin":
            clip = s.cmd("ensure-midi-clip", trackId=track, name="Origin", startSeconds=0, lengthSeconds=4)["clipId"]
            for beat in (0, 1):
                s.cmd("ensure-midi-note", clipId=clip, noteNumber=53, startBeats=beat, lengthBeats=0.25, velocity=80)
            s.cmd("select-track", trackId=track)
            s.x("mousemove", 742, 232, "click", "--repeat", 2, "--delay", 100, 1)
            s.click(951, 624)
            check("view-at-origin", s.midi_view()["startBeat"] == 0)
            s.x("mousemove", 550, 940, "mousedown", 1, "mousemove", 180, 880)
            s.x("mouseup", 1)
            notes = state("origin-release")["selection"]["selectedMidiNotes"]
            check("origin-marker-included", sorted(n["startBeats"] for n in notes) == [0, 1])
            return
        if wave_clip:
            snapshot = s.shell("state-dump")
            work = Path(json.loads(Path(snapshot["path"]).read_text())["ui"]["workDir"])
            if "mcp" not in work.parts:
                raise RuntimeError("Refusing a non-sandbox sample path")
            with wave.open(str(work / "Samples/707/BassDrum1.wav"), "wb") as sample:
                sample.setparams((1, 2, 44100, 0, "NONE", "not compressed"))
                sample.writeframes(b"\0\0" * 44100 * 4)
            s.click(45, 180)
            s.x("mousemove", 200, 80, "mousedown", 1)
            for point in [(250, 100), (400, 150), (600, 220), (750, 235)]:
                s.x("mousemove", *point)
            s.x("mouseup", 1)
            clip = next(c["id"] for t in state("audio-import")["tracks"] if t["id"] == track for c in t.get("clips", []))
        else:
            clip = s.cmd("ensure-midi-clip", trackId=track, name="First", startSeconds=2, lengthSeconds=4)["clipId"]
            s.cmd("ensure-midi-note", clipId=clip, noteNumber=53, startBeats=1, lengthBeats=1, velocity=80)
        if vertical and not midi:
            for i in range(24):
                destination = s.cmd("ensure-track", type="midi", name=f"Destination {i:02}")["trackId"]
                if lasso:
                    s.cmd("ensure-midi-clip", trackId=destination, name=f"Lane {i:02}", startSeconds=2, lengthSeconds=4)
                elif group and i == 0:
                    second = s.cmd("ensure-midi-clip", trackId=destination, name="Second", startSeconds=2, lengthSeconds=4)["clipId"]
                    s.cmd("ensure-midi-note", clipId=second, noteNumber=57, startBeats=2, lengthBeats=1, velocity=96)
        if copying and not vertical:
            second = s.cmd("ensure-midi-clip", trackId=track, name="Second", startSeconds=8, lengthSeconds=4)["clipId"]
            s.cmd("ensure-midi-note", clipId=second, noteNumber=57, startBeats=2, lengthBeats=1, velocity=96)
        if args.case.endswith("-grip"):
            s.cmd("ensure-midi-clip", trackId=track, name="Keep playing", startSeconds=110, lengthSeconds=4)
        if args.case == "song-lasso":
            s.cmd("ensure-midi-clip", trackId=track, name="Hidden", startSeconds=48, lengthSeconds=2)
        s.cmd("select-track", trackId=track)
        if midi:
            s.x("mousemove", 766, 232, "click", "--repeat", 2, "--delay", 100, 1)
            if vertical:
                hidden_pitch = 40 if args.case.endswith("down") else 70
                s.cmd("ensure-midi-note", clipId=clip, noteNumber=hidden_pitch, startBeats=1, lengthBeats=1, velocity=96)
            else:
                hidden = s.cmd("ensure-midi-clip", trackId=track, name="Hidden notes", startSeconds=8, lengthSeconds=4)["clipId"]
                s.cmd("ensure-midi-note", clipId=hidden, noteNumber=53, startBeats=1, lengthBeats=1, velocity=96)
            s.click(951, 624)
            if args.case in ("velocity-lasso", "velocity-lasso-focus-loss"):
                start, end = (480, 880), (1595, 940)
            elif vertical:
                start, end = ((480, 730), (650, 895)) if args.case.endswith("down") else ((480, 850), (650, 700))
            else:
                start, end = (480, 850), (1595, 800)
        elif args.case == "automation-lasso":
            s.click(837, 104)
            s.x("mousemove", 677, 228, "click", 3)
            s.click(780, 325)  # Production Volume/Pan menu: add automation lane.
            for point in [(780, 290), (850, 300), (920, 282)]:
                s.x("mousemove", *point, "click", "--repeat", 2, "--delay", 100, 1)
            # Pan to place a fourth point beyond the initial right edge, then restore the view.
            def pan(x1, x2):
                s.x("mousemove", x1, 235, "mousedown", 2)
                s.x("mousemove", x2, 235)
                s.x("mouseup", 2)

            pan(1450, 900)
            s.x("mousemove", 1470, 290, "click", "--repeat", 2, "--delay", 100, 1)
            pan(900, 1450)
            s.click(878, 104)
            start, end = (770, 276), (1595, 308)
        elif lasso:
            s.click(878, 104)
            start, end = (740, 212), ((900, 515) if vertical else (1595, 259))
        else:
            s.click(837, 104)
            if group:
                s.click(780, 235)
                s.x("keydown", "ctrl")
                s.click(780 if vertical else 900, 285 if vertical else 235)
                s.x("keyup", "ctrl")
            start, end = (829 if args.case == "song-resize" else 780, 235), ((800, 515) if vertical else (1595, 235))
        if cancel and not lasso:
            s.click(780, 235)  # Capture the pre-existing clip selection before cancellation.
        if args.case in ("midi-lasso-focus-loss", "velocity-lasso-focus-loss"):
            s.click(205, 822)  # Retain the explicit clip scope: select only its visible F note.
        before = state("before")
        timeline = next(v["id"] for v in before["timelines"] if v["id"] not in ("SongEditor", "PianoRoll")) if midi else "SongEditor"

        def view(data):
            v = next(v for v in data["timelines"] if v["id"] == timeline)
            return v["verticalScroll"] if vertical else v["startBeat"]

        def clips(data):
            return [(t["id"], c) for t in data["tracks"] for c in t.get("clips", [])]

        if args.case in ("midi-lasso-focus-loss", "velocity-lasso-focus-loss"):
            check("preexisting-note-selection", before["selection"]["selectedMidiNoteCount"] == 1)
            lasso_focus_loss(s, start, end, before, state, view, model, check)
            return
        if args.case.endswith(("-release-outside", "-focus-loss", "-capture-loss")):
            outside_window(s, args.case, clip, before, state, view, model, check)
            return
        if args.case.endswith("-escape-held"):
            escape_while_scrolling(s, args.output, start, before, state, view, model, check)
            return
        if args.case.endswith("-grip"):
            page_grip(s, args.output, clip, args.case == "song-page-copy-grip", state, view, clips, check)
            return
        if "-follow-" in args.case:
            continuous = args.case.endswith("continuous")
            # Open Follow's production context menu, then select the named mode.
            toolbar_y = 624 if midi else 104
            s.x("mousemove", 1555, toolbar_y, "click", 3)
            s.click(1490, toolbar_y + (85 if continuous else 63))
            s.shell("play")
            s.x("mousemove", *start, "mousedown", 1)
            s.x("mousemove", *end)
            time.sleep(0.9)
            s.x("mousemove", 1250, 800 if midi else 235)  # Quiet area, gesture still active.
            held = state("quiet")
            time.sleep(0.8)
            check("follow-paused-in-quiet-area", view(held) > (2 if midi else 10) and view(state("still-held")) == view(held))
            check("transport-still-running", s.shell("transport-state")["playing"] is True)
            if continuous:
                s.x("key", "Escape")
            s.x("mouseup", 1)
            time.sleep(1.0)
            finished = state("finished")
            check("follow-resumes", view(finished) < view(held) - (2 if midi else 5))
            if continuous:
                check("cancel-preserves-model", model(finished) == model(before))
            else:
                moved = next(c for _, c in clips(finished) if c["id"] == clip)
                # 120 BPM, pointer offset of 30 px from the clip start; allow one snap cell.
                check("commit-at-held-preview", abs(2 * moved["startSeconds"] - (view(held) + 51)) < 4)
            s.shell("stop")
            return
        if copying:
            s.x("keydown", "ctrl")
        if args.case == "song-wave":
            drag_wave_across_header(s, start, check)
        else:
            s.x("mousemove", *start, "mousedown", 1)
        s.x("mousemove", *end)
        first = state("edge-arrival")
        time.sleep(0.9)
        after = state("stationary")
        s.shell("screenshot 1600", "stationary.png")
        check("stationary-scroll" if args.case != "song-resize" else "resize-excluded",
              abs(view(after) - view(first)) > 1 if args.case != "song-resize" else view(after) == view(first))
        check("preview-does-not-edit", model(after) == model(before))
        if args.case == "song-cancel":
            s.x("mousemove", 1100, 300)
            quiet = state("quiet-arrival")
            time.sleep(0.3)
            check("quiet-area-stops-while-held", view(state("quiet-stationary")) == view(quiet))
        if args.case == "song-delete":
            s.x("key", "Delete")
            time.sleep(0.2)
            invalid = state("source-deleted")
            check("source-really-deleted", not any(c["id"] == clip for _, c in clips(invalid)))
            time.sleep(0.3)
            check("deleted-source-stops-scroll", view(state("invalid-stationary")) == view(invalid))
            s.x("mouseup", 1)
            s.click(1435, 40)
            check("deletion-undo", model(state("deletion-undo")) == model(before))
            return
        if cancel:
            s.x("key", "Escape")
            stopped = state("cancelled")
            s.x("mousemove", end[0] - 5, end[1])
            time.sleep(0.3)
            check("escape-stops-and-late-motion-cannot-revive", view(state("late-motion")) == view(stopped))
        s.x("mouseup", 1)
        if copying:
            s.x("keyup", "ctrl")
        stopped = state("released")
        time.sleep(0.3)
        check("release-stops-scroll", view(state("stopped")) == view(stopped))
        if cancel:
            check("cancel-preserves-model-and-selection", model(stopped) == model(before) and stopped["selection"] == before["selection"])
        elif not lasso:
            records = clips(stopped)
            if copying:
                check("copy-preserves-originals", all(any(t == ot and c == oc for t, c in records) for ot, oc in clips(before)))
                new = [(t, c) for t, c in records if c["id"] not in {oc["id"] for _, oc in clips(before)}]
                check("copy-count", len(new) == 2)
                if vertical:
                    lanes = [t["id"] for t in stopped["tracks"] if t["type"] == "midi"]
                    by_name = {c["name"]: (t, c) for t, c in new}
                    a, b = by_name["First"], by_name["Second"]
                    check("copy-to-hidden-tracks", lanes.index(a[0]) > 1 and lanes.index(b[0]) - lanes.index(a[0]) == 1)
                    check("vertical-group-timing-and-content", a[1]["startSeconds"] == b[1]["startSeconds"]
                          and all(by_name[c["name"]][1]["notes"] == c["notes"] for _, c in clips(before)))
                else:
                    new.sort(key=lambda pair: pair[1]["startSeconds"])
                    check("group-spacing-and-notes", abs(new[1][1]["startSeconds"] - new[0][1]["startSeconds"] - 6) < 1e-7
                          and [c["notes"] for _, c in new] == [c["notes"] for _, c in clips(before)])
            else:
                target, moved = next((t, c) for t, c in records if c["id"] == clip)
                check("committed-beyond-original-view", target != track if vertical else moved["startSeconds"] > 45)
                check("move-preserves-content", moved["lengthSeconds"] == 4 and moved.get("notes", []) == clips(before)[0][1].get("notes", []))
                if group:
                    lanes = [t["id"] for t in stopped["tracks"] if t["type"] == "midi"]
                    t2, c2 = next((t, c) for t, c in records if c["id"] == second)
                    check("move-group-track-spacing", lanes.index(t2) - lanes.index(target) == 1 and c2["startSeconds"] == moved["startSeconds"])
                    check("move-group-note-content", c2["notes"] == clips(before)[1][1]["notes"])
            s.click(1435, 40)
            check("single-undo", model(state("undo")) == model(before))
            s.click(1495, 40)
            check("single-redo", model(state("redo")) == model(stopped))
        else:
            check("selection-only-model-unchanged", model(stopped) == model(before))
            selected = stopped["selection"]
            if args.case == "automation-lasso":
                def curves(data):
                    return [(t["id"], p["id"], a["id"], a.get("automationPoints", []))
                            for t in data["tracks"] for p in t.get("plugins", []) for a in p.get("parameters", [])]
                points = next(points for tid, _, param, points in curves(before) if tid == track and param == "volume")
                geometry = next(v for v in before["timelines"] if v["id"] == timeline)
                right = geometry["startBeat"] + geometry["width"] * geometry["beatsPerPixel"]
                check("fourth-point-initially-offscreen", sum(p["timeSeconds"] * 2 > right for p in points) == 1)
                check("only-visible-points-at-edge-arrival", first["selection"]["selectedAutomationPointCount"] == 3)
                check("hidden-point-added-while-held", after["selection"]["selectedAutomationPointCount"] == 4)
                check("release-retains-four-points", selected["selectedAutomationPointCount"] == 4)
                check("curves-not-edited", curves(stopped) == curves(before))
                # Reverse through the left edge: the lane's initial point sits exactly at beat zero.
                s.click(878, 104)
                s.x("mousemove", 1530, 309, "mousedown", 1, "mousemove", 685, 265)
                for _ in range(40):
                    if view(state("left-edge")) == 0:
                        break
                    time.sleep(0.1)
                s.x("mouseup", 1)
                left = state("origin-release")
                check("origin-point-included", view(left) == 0 and left["selection"]["selectedAutomationPointCount"] == 5)
            elif not midi:
                check("hidden-clips-selected", selected["selectedClipCount"] > (6 if vertical else 1))
            else:
                pitches = sorted(n["noteNumber"] for n in selected.get("selectedMidiNotes", []))
                check("hidden-notes-selected", pitches == sorted([53, hidden_pitch] if vertical else [53, 53]))
        if args.case in ("song-move", "song-move-down"):
            # Reverse from the actual committed destination through the other edge.
            v = next(v for v in stopped["timelines"] if v["id"] == timeline)
            x = round(710 + (moved["startSeconds"] * 2 - v["startBeat"]) / v["beatsPerPixel"] + 30)
            if not vertical and x > 1558:
                # With snap still active the leading edge may land just beside the scrollbar.
                # Expose the clip body: never turn the reverse move into a resize.
                s.x("mousemove", 1200, 330, "mousedown", 2)
                s.x("mousemove", 1120, 330)
                s.x("mouseup", 2)
                origin = view(state("reverse-pan"))
                x = round(710 + (moved["startSeconds"] * 2 - origin) / v["beatsPerPixel"] + 30)
            x = max(715, min(1560, x))  # The vertical scrollbar overlays x >= 1570.
            lanes = [t for t in stopped["tracks"] if t["type"] in ("midi", "audio")]
            index = next(i for i, t in enumerate(lanes) if t["id"] == target)
            y = round(210 + index * 50 + v["verticalScroll"] + 25) if vertical else 235
            s.x("mousemove", x, y, "mousedown", 1)
            s.x("mousemove", x if vertical else 690, 195 if vertical else y)
            arrival = state("reverse-arrival")
            time.sleep(1.3)
            reverse = state("reverse-stationary")
            s.shell("screenshot 1600", "reverse-stationary.png")
            check("opposite-edge-scrolls", view(reverse) > view(arrival) if vertical else view(reverse) < view(arrival))
            time.sleep(0.3)
            check("origin-limit-stable", abs(view(state("origin-limit"))) < 1e-6)
            s.x("mouseup", 1)
            returned = state("returned")
            rt, rc = next((t, c) for t, c in clips(returned) if c["id"] == clip)
            check("opposite-edge-commit", rt == track if vertical else 0 <= rc["startSeconds"] < moved["startSeconds"])
            s.click(1435, 40)
            check("reverse-single-undo", model(state("reverse-undo")) == model(stopped))
        if args.case == "velocity-lasso":
            v0 = next(v for v in before["timelines"] if v["id"] == timeline)
            v1 = next(v for v in stopped["timelines"] if v["id"] == timeline)
            check("velocity-does-not-pan-pitch", v0["verticalScroll"] == v1["verticalScroll"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=ROOT / "autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio")
    parser.add_argument("--display", default=os.environ.get("DISPLAY", ""))
    parser.add_argument("--delay", type=float, default=0.15)
    parser.add_argument("--case", choices=CASES, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    run(args)


if __name__ == "__main__":
    main()
