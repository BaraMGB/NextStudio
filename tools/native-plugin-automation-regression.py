#!/usr/bin/env python3
"""Real NextStudio playback/export automation checks in a private X11 sandbox.

Uses the existing debug-shell client and native UI fixture. Project/automation
fixtures are written only into that session's sandbox, then opened through the
Projects browser. WAV exports use the real Render panel. Device output is
recorded from a dedicated temporary PipeWire sink, never the user's speakers.
"""
import argparse
from array import array
import copy
import importlib.util
import json
import math
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("audio_fixture", ROOT / "tools/native-audio-import-regression.py")
audio = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audio)
fixture = audio.fixture
RATE = 16000
WINDOWS = ((0.8, 1.8), (3.0, 5.0), (7.0, 7.8))
CASES = {
    "next_filter": ("frequency", 200, 8000, {}),
    "next_delay": ("mix", 0, 1, {"timeMs": 37, "feedback": 0.35}),
    # Fixed modulation depth makes the reference exports phase-repeatable. The
    # console suite separately exercises automated modulation depth/rate/width.
    "next_chorus": ("mixProportion", 0, 1, {"depthMs": 0, "width": 0}),
    "next_phaser": ("mixProportion", 0, 1, {"depth": 0}),
    "next_saturation": ("drive", 0, 24, {"quality": 0}),
    "peak_limiter": ("ceilingDb", -0.3, -12, {"inputGainDb": 12}),
    "simple_synth": ("level", -30, -6, {}),
    "arpeggiator": ("rate", 4, 5, {"gate": 0.5}),
}


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def state(session, output, name):
    session.shell("state-dump", name + ".json")
    return json.loads((output / (name + ".json")).read_text())


def decode(path):
    result = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(path), "-ac", "1", "-ar", str(RATE),
        "-f", "f32le", "-acodec", "pcm_f32le", "-",
    ])
    samples = array("f")
    samples.frombytes(result)
    require(all(math.isfinite(x) for x in samples), f"Non-finite samples in {path}")
    return samples


def segment(samples, start, end, offset=0):
    first, last = round((start + offset) * RATE), round((end + offset) * RATE)
    require(0 <= first < last <= len(samples), "Audio is shorter than the test window")
    return samples[first:last]


def relative_error(a, b):
    require(len(a) == len(b), "Reference length mismatch")
    return audio.rms(array("f", (x - y for x, y in zip(a, b)))) / max(audio.rms(b), 1e-9)


def analysis_signal(samples):
    # A five-sample moving average limits sensitivity to the different device
    # resamplers' near-Nyquist behavior. Full-band RMS is checked separately.
    result = array("f")
    total = 0.0
    for i, value in enumerate(samples):
        total += value
        if i >= 5:
            total -= samples[i - 5]
        result.append(total / 5)
    return result


def capture_window(samples, start, end, offset_samples):
    first = round(start * RATE) + offset_samples
    base = math.floor(first)
    fraction = first - base
    count = round(end * RATE) - round(start * RATE)
    require(base >= 0 and base + count < len(samples), "Capture is too short for waveform comparison")
    return array("f", ((1 - fraction) * samples[base + i] + fraction * samples[base + i + 1]
                       for i in range(count)))


def align_capture(live, exported, onset):
    # Fit one constant latency using only the initial, unautomated window.
    # Never refit individual windows: that could conceal a wrong wet/dry phase
    # or the wrong Arpeggiator rhythm after automation changes.
    reference = segment(exported, 0.8, 1.1)
    center = round(onset * RATE)

    def error(offset):
        actual = capture_window(live, 0.8, 1.1, offset)
        return sum((actual[i] - reference[i]) ** 2 for i in range(0, len(reference), 4))

    best = min(range(center - RATE // 100, center + RATE // 100 + 1), key=error)
    return min((best + i / 8 for i in range(-8, 9)), key=error)


def burst_count(samples):
    step = RATE // 200
    envelope = [audio.rms(samples[i:i + step]) for i in range(0, len(samples) - step + 1, step)]
    threshold = max(envelope, default=0) * 0.2
    active = False
    count = 0
    for value in envelope:
        now = value > threshold
        if now and not active:
            count += 1
        active = now
    return count


def seed_project(session, output):
    track_id = session.cmd("ensure-track", type="midi", name="Native automation")["trackId"]
    clip_id = session.cmd("ensure-midi-clip", trackId=track_id, name="Held A4", startSeconds=0, lengthSeconds=8)["clipId"]
    session.cmd("ensure-midi-note", clipId=clip_id, noteNumber=69, startBeats=0, lengthBeats=16, velocity=100)
    session.click(1450, 400)
    session.shell("project-save-as")
    session.x("type", "--clearmodifiers", "NativeAutomation")
    session.x("key", "Return")
    saved = state(session, output, "seed")
    project = Path(saved["edit"]["file"])
    work = Path(saved["ui"]["workDir"])
    require("debug-shell" in project.parts and project.is_relative_to(work), "Refusing a non-sandbox project")
    require(project.suffix == ".tracktionedit" and project.is_file(), "Failed to save fixture project")
    shutil.copyfile(project, output / "seed.tracktionedit")
    return project, work, track_id, ET.parse(project)


def project_variant(seed, track_id, kind, variant):
    root = copy.deepcopy(seed.getroot())
    track = next(t for t in root.findall("TRACK") if t.get("id") == track_id)
    track.set("name", kind + " " + variant)
    track.set("showLowerRange", "0")
    root.find("TRANSPORT").set("automationRead", "1")
    generator = ET.Element("PLUGIN", {
        "type": "simple_synth", "id": "2000", "enabled": "1", "wave": "2",
        "retrigger": "1", "level": "0", "cutoff": "20000", "filterType": "1",
        "filterEnvAmount": "0",
    })
    parameter, initial, changed, settings = CASES[kind]
    target = generator if kind == "simple_synth" else ET.Element("PLUGIN", {
        "type": kind, "id": "2001", "enabled": "1",
    })
    for key, value in settings.items():
        target.set(key, str(value))
    target.set(parameter, str(changed if variant == "high" else initial))
    if variant == "automated":
        curve = ET.SubElement(target, "AUTOMATIONCURVE", {"paramID": parameter})
        for t, v in ((0, initial), (2, initial), (2.01, changed), (5.99, changed), (6, initial), (8, initial)):
            ET.SubElement(curve, "POINT", {"t": str(t), "v": str(v), "c": "0"})
    # Keep the application's original volume/meter/output state. Insert the
    # fixture processors in their normal MIDI -> instrument -> audio ordering.
    index = next(i for i, child in enumerate(track) if child.tag == "PLUGIN")
    processors = [target, generator] if kind == "arpeggiator" else [generator, target]
    if target is generator:
        processors = [generator]
    for i, processor in enumerate(processors):
        track.insert(index + i, processor)
    return ET.ElementTree(root)


def load_variant(session, output, project, seed, track_id, kind, variant, tree=None):
    session.shell("stop")
    if tree is None:
        tree = project_variant(seed, track_id, kind, variant)
    tree.write(project, encoding="utf-8", xml_declaration=True)
    shutil.copyfile(project, output / (variant + ".tracktionedit"))
    session.click(44, 310)  # Switch away first: clicking the active Projects tab collapses it.
    session.click(44, 45)  # Projects
    session.shell("screenshot 1600", variant + "-projects-browser.png")
    session.x("mousemove", 200, 175, "click", "--repeat", 2, "--delay", 120, 1)
    deadline = time.monotonic() + 8
    last_activation = time.monotonic()
    while time.monotonic() < deadline:
        time.sleep(0.25)
        if session.shell("system-state")["projectWorkflowActive"] == "true":
            # Only this disposable debug-shell project exists in the session.
            # Never overwrite the newly written variant with the previous one.
            session.shell("screenshot 1600", variant + "-discard-fixture-changes.png")
            session.click(245, 588)  # Discard & Continue
            time.sleep(0.5)
        loaded = state(session, output, variant + "-loaded")
        track = next(t for t in loaded["edit"]["tracks"] if t["id"] == track_id)
        if track["name"] == kind + " " + variant:
            break
        if time.monotonic() - last_activation > 1:
            # A directory refresh can consume the first activation. Retry only
            # while the dump still confirms the previous project variant.
            session.x("mousemove", 200, 175, "click", "--repeat", 2, "--delay", 120, 1)
            last_activation = time.monotonic()
    else:
        session.shell("screenshot 1600", variant + "-load-failure.png")
        raise AssertionError("Projects did not reopen the modified fixture")
    parameter, initial, changed, _ = CASES[kind]
    plugin = next(p for p in track["plugins"] if p["type"] == kind)
    param = next(p for p in plugin["parameters"] if p["id"] == parameter)
    require(len(param["automationPoints"]) == (6 if variant == "automated" else 0), "Automation fixture was not loaded")
    session.cmd("select-track", trackId=track_id)
    # Keep the plugin editor closed: its repaint/update cadence must not be a
    # prerequisite for correct automation processing.
    session.click(58, 799)  # Mixer
    session.shell("screenshot 1600", variant + "-project.png")
    return param


def export(session, output, work, variant):
    directory = work / "Renders"
    require(directory.is_dir() and "debug-shell" in directory.parts, "Missing isolated render directory")
    before = set(directory.glob("*.wav"))
    session.click(44, 435)  # Render
    session.shell("screenshot 1600", variant + "-render-panel.png")
    session.click(245, 452)  # Start Render in the 1600x1000 fixture
    deadline = time.monotonic() + 60
    previous_size = None
    while time.monotonic() < deadline:
        new = set(directory.glob("*.wav")) - before
        if len(new) == 1:
            rendered = next(iter(new))
            size = rendered.stat().st_size
            if size > 100000 and size == previous_size:
                break
            previous_size = size
        time.sleep(0.3)
    else:
        session.shell("screenshot 1600", variant + "-export-failure.png")
        raise AssertionError("Render panel did not produce a complete WAV")
    # A shell request waits for the actual application render task to return.
    session.shell("ping")
    destination = output / (variant + "-export.wav")
    shutil.copyfile(rendered, destination)
    return decode(destination)


def playback(session, output, sink):
    destination = output / "device-output.wav"
    with (output / "record.log").open("w") as log:
        recorder = subprocess.Popen([
            "pw-record", "--target", sink, "--properties", "stream.capture.sink=true",
            "--rate", "48000", "--channels", "2", "--format", "f32", str(destination),
        ], stderr=log)
        try:
            time.sleep(0.7)
            require(recorder.poll() is None, "Device-output recorder failed")
            session.shell("play")
            time.sleep(8.3)
            transport = session.shell("transport-state")
            require(float(transport["positionSeconds"]) > 7.8, "Playback clock did not reach the return transition")
            session.shell("stop")
            (output / "pipewire.json").write_text(json.dumps(audio.pipewire_objects(), indent=2) + "\n")
        finally:
            recorder.send_signal(signal.SIGINT)
            try:
                recorder.wait(timeout=10)
            except subprocess.TimeoutExpired:
                recorder.kill()
                recorder.wait()
    samples = decode(destination)
    # Locate real signal arrival, not just the acknowledged Play command. The
    # 5 ms alignment granularity is small relative to the steady-state windows.
    step = RATE // 200
    onset = next((i / RATE for i in range(0, len(samples) - step, step)
                  if audio.rms(samples[i:i + step]) > 0.00002), None)
    require(onset is not None, "Playback produced no device output")
    return samples, onset, transport


def run_case(args, kind, sink):
    output = args.output / kind
    output.mkdir()
    with fixture.Session(args, output) as session:
        project, work, track_id, seed = seed_project(session, output)
        parameter = load_variant(session, output, project, seed, track_id, kind, "automated")
        # Let asynchronous initial device scanning finish before measuring Play.
        time.sleep(3)
        live, onset, transport = playback(session, output, sink)
        # Stop returns the playhead to zero; export is independent of the live
        # capture and is performed by the real project's Render panel.
        automated = export(session, output, work, "automated")
        exports = {}
        for variant in ("low", "high"):
            load_variant(session, output, project, seed, track_id, kind, variant)
            exports[variant] = export(session, output, work, variant)
        live_analysis = analysis_signal(live)
        export_analysis = analysis_signal(automated)
        midi_only = kind == "arpeggiator"
        alignment = None if midi_only else align_capture(live_analysis, export_analysis, onset)
        metrics = []
        for index, (start, end) in enumerate(WINDOWS):
            expected = segment(exports["high" if index == 1 else "low"], start, end)
            actual = segment(automated, start, end)
            recorded = segment(live, start, end, onset)
            error = relative_error(actual, expected)
            live_level, render_level = audio.rms(recorded), audio.rms(actual)
            require(render_level > 0.00001, "Export window is silent")
            rhythm = None
            waveform_error = None
            if midi_only:
                # This automation fixture checks audible rate, allowing one
                # pulse at a window boundary. Exact input timing and velocity
                # have a separate explicit-note reference regression.
                rhythm = {"reference": burst_count(expected), "export": burst_count(actual),
                          "device": burst_count(recorded)}
                require(abs(rhythm["export"] - rhythm["reference"]) <= 1,
                        f"Arpeggiator export rate mismatch in window {index}: {rhythm}")
                require(abs(rhythm["device"] - rhythm["export"]) <= 1,
                        f"Arpeggiator playback rate mismatch in window {index}: {rhythm}")
                error = None
            else:
                require(error < 0.02, f"Export does not match the static reference in window {index}: relative error={error}")
                waveform_error = relative_error(capture_window(live_analysis, start, end, alignment),
                                                segment(export_analysis, start, end))
                require(waveform_error < 0.15, f"Playback/export waveform mismatch in window {index}: relative error={waveform_error}")
            level_error = abs(live_level / render_level - 1)
            require(level_error < 0.12, f"Playback/export level mismatch in window {index}: relative error={level_error}")
            metrics.append({"seconds": [start, end], "exportReferenceRelativeError": error,
                            "deviceRms": live_level, "exportRms": render_level, "rhythmCounts": rhythm,
                            "playbackLevelRelativeError": level_error, "playbackWaveformRelativeError": waveform_error})
        low = segment(exports["low"], *WINDOWS[1])
        high = segment(exports["high"], *WINDOWS[1])
        response = abs(burst_count(low) - burst_count(high)) / max(burst_count(high), 1) if midi_only else relative_error(low, high)
        require(response > 0.1, "The chosen parameter did not affect the reference audio")
        result = {"plugin": kind, "passed": True, "parameter": parameter["id"],
                  "automationPoints": parameter["automationPoints"], "metrics": metrics,
                  "referenceResponse": response, "deviceOnsetSeconds": onset,
                  "waveformAlignmentSeconds": None if alignment is None else alignment / RATE, "transport": transport}
        (output / "result.json").write_text(json.dumps(result, indent=2) + "\n")
        print(f"PASS: {kind} actual playback and project export", flush=True)
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=ROOT / "autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio")
    parser.add_argument("--display", default=os.environ.get("DISPLAY"))
    parser.add_argument("--delay", type=float, default=0.18)
    parser.add_argument("--only", choices=CASES)
    parser.add_argument("--output", type=Path, required=True, help="New evidence directory")
    args = parser.parse_args()
    if sys.platform != "linux" or not args.display or not math.isfinite(args.delay) or args.delay <= 0:
        parser.error("Requires Linux, a private 1600x1000 DISPLAY and positive --delay")
    args.binary = args.binary.resolve()
    if not args.binary.is_file():
        parser.error("Build the application first")
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    result = {"binary": str(args.binary), "binarySha256": fixture.file_hash(args.binary),
              "checks": [], "passed": False,
              "scope": "Linux/X11 1600x1000, one representative parameter per plugin, actual PipeWire output and WAV project exports; not physical hardware, all parameter combinations or Windows/macOS"}
    try:
        with audio.VirtualOutput() as sink:
            for kind in ([args.only] if args.only else CASES):
                try:
                    result["checks"].append(run_case(args, kind, sink.name))
                except Exception as error:
                    result["checks"].append({"plugin": kind, "passed": False, "error": str(error)})
                    print(f"FAIL: {kind}: {error}", file=sys.stderr, flush=True)
        result["passed"] = bool(result["checks"]) and all(check["passed"] for check in result["checks"])
    except Exception as error:
        result["error"] = str(error)
        print("FAIL: " + str(error), file=sys.stderr)
    (args.output / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"{'PASS' if result['passed'] else 'FAIL'}: evidence in {args.output}")
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
