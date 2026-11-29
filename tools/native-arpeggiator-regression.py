#!/usr/bin/env python3
"""Compare real Arpeggiator playback/export with explicit reference MIDI notes.

Linux/X11 1600x1000, isolated debug-shell project and temporary PipeWire sink.
The reference bypasses Arpeggiator; its expected notes are specified by the
fixture, not obtained from a second copy of the scheduler under test.
"""
import argparse
from array import array
import importlib.util
import json
import math
import os
from pathlib import Path
import sys
import time
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("automation", ROOT / "tools/native-plugin-automation-regression.py")
automation = importlib.util.module_from_spec(spec)
spec.loader.exec_module(automation)


def notes(reference):
    result = []
    # Sixteen short held intervals straddle a known 1/64 grid step. Added
    # intervals just AFTER another grid step must never produce an early note.
    for i in range(16):
        step = 0.75 + i * 0.125
        velocity = (37, 109, 63, 91)[i % 4]
        before = (0.0007, 0.0013, 0.0021, 0.0031)[i % 4]
        after = (0.0011, 0.0023, 0.0037, 0.0053)[i % 4]
        result.append((step if reference else step - before, step + after, 69, velocity))
        if not reference:
            result.append((step + 0.03225, step + 0.03625, 69, 81))
    # Sustained two-note chord expanded over two octaves: every fourth step
    # must return to the same source velocity, including transposed notes.
    if reference:
        for i in range(96):
            pitch, velocity = ((60, 37), (64, 109), (72, 37), (76, 109))[i % 4]
            start = 4 + i * 0.03125
            result.append((start, start + 0.015625, pitch, velocity))
    else:
        result.extend(((4, 7, 60, 37), (4, 7, 64, 109)))
    return sorted(result)


def project(seed, track_id, reference):
    variant = "reference" if reference else "scheduled"
    tree = automation.project_variant(seed, track_id, "arpeggiator", "low")
    track = next(t for t in tree.getroot().findall("TRACK") if t.get("id") == track_id)
    track.set("name", "arpeggiator " + variant)
    arp = next(p for p in track.findall("PLUGIN") if p.get("type") == "arpeggiator")
    arp.set("rate", "6")
    arp.set("gate", "0.5")
    # Fixed parameters isolate the scheduler from the host's independent
    # fine-grain-automation sub-block MIDI merge. Short notes finish before
    # their next (transposed) step; the sustained chord spans two octaves.
    arp.set("octave", "1")
    arp.set("enabled", "0" if reference else "1")
    synth = next(p for p in track.findall("PLUGIN") if p.get("type") == "simple_synth")
    for key, value in {"attack": 0.001, "decay": 0.001, "sustain": 1,
                       "release": 0.001, "filterSustain": 1}.items():
        synth.set(key, str(value))
    sequence = track.find("MIDICLIP/SEQUENCE")
    for child in list(sequence):
        sequence.remove(child)
    for start, end, pitch, velocity in notes(reference):
        ET.SubElement(sequence, "NOTE", {"p": str(pitch), "b": str(start * 2),
                                        "l": str((end - start) * 2), "v": str(velocity), "c": "0"})
    return tree


def envelope(samples, offset=0):
    # Fixed 5 ms RMS bins tolerate device resampling and oscillator phase while
    # retaining missing/early pulses and source-velocity level differences.
    return array("f", (automation.audio.rms(automation.capture_window(samples, t / 200, (t + 1) / 200, offset))
                       for t in range(100, 1480)))  # .5 to 7.4 seconds


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=ROOT / "autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio")
    parser.add_argument("--display", default=os.environ.get("DISPLAY"))
    parser.add_argument("--delay", type=float, default=0.18)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if sys.platform != "linux" or not args.display or not math.isfinite(args.delay) or args.delay <= 0:
        parser.error("Requires Linux, a private 1600x1000 DISPLAY and positive --delay")
    args.binary = args.binary.resolve()
    if not args.binary.is_file():
        parser.error("Build the application first")
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    result = {"passed": False, "binarySha256": automation.fixture.file_hash(args.binary),
              "scope": "Linux/X11, actual PipeWire playback and Render-panel WAV exports; not hardware drivers or Windows/macOS"}
    try:
        with automation.audio.VirtualOutput() as sink, automation.fixture.Session(args, args.output) as session:
            path, work, track_id, seed = automation.seed_project(session, args.output)
            automation.load_variant(session, args.output, path, seed, track_id, "arpeggiator", "scheduled", project(seed, track_id, False))
            time.sleep(3)
            live, onset, transport = automation.playback(session, args.output, sink.name)
            actual = automation.export(session, args.output, work, "scheduled")
            automation.load_variant(session, args.output, path, seed, track_id, "arpeggiator", "reference", project(seed, track_id, True))
            reference = automation.export(session, args.output, work, "reference")
            reference_env = envelope(reference)
            actual_env = envelope(actual)
            export_error = automation.relative_error(actual_env, reference_env)
            automation.require(automation.audio.rms(reference_env) > 0.0001, "Silent reference")
            automation.require(export_error < 0.15, f"Export/reference envelope mismatch: {export_error}")
            # Fit ONE constant device latency using only the first two pulses;
            # the rest of the recording must match without local realignment.
            expected_latency = round((onset - 0.75) * automation.RATE)
            initial_reference = reference_env[:80]  # .5-.9 s
            def alignment_error(offset):
                values = array("f", (automation.audio.rms(automation.capture_window(live, t / 200, (t + 1) / 200, offset))
                                     for t in range(100, 180)))
                return automation.relative_error(values, initial_reference)
            radius = automation.RATE // 100
            alignment = min(range(expected_latency - radius, expected_latency + radius + 1, 2), key=alignment_error)
            live_env = envelope(live, alignment)
            live_error = automation.relative_error(live_env, reference_env)
            automation.require(live_error < 0.25, f"Playback/reference envelope mismatch: {live_error}")
            # Check every individual short pulse, every spurious early-pulse
            # window, and each chord position/velocity independently.
            pulse_metrics = []
            for start, end, pitch, velocity in notes(True):
                expected = automation.audio.rms(automation.segment(reference, start, end + 0.003))
                rendered = automation.audio.rms(automation.segment(actual, start, end + 0.003))
                recorded = automation.audio.rms(automation.capture_window(live, start, end + 0.003, alignment))
                automation.require(expected > 0.0001, "Silent expected pulse")
                automation.require(abs(rendered / expected - 1) < 0.20, f"Missing/wrong export pulse at {start}")
                automation.require(abs(recorded / expected - 1) < 0.30, f"Missing/wrong playback pulse at {start}")
                pulse_metrics.append({"seconds": start, "pitch": pitch, "velocity": velocity,
                                      "referenceRms": expected, "exportRms": rendered, "deviceRms": recorded})
            for i in range(16):
                start = 0.75 + i * 0.125 + 0.03125
                for samples, offset in ((actual, 0), (live, alignment)):
                    level = automation.audio.rms(automation.capture_window(samples, start, start + 0.012, offset))
                    automation.require(level < 0.001, f"Unexpected early pulse at {start}: {level}")
            result.update(passed=True, exportEnvelopeRelativeError=export_error,
                          playbackEnvelopeRelativeError=live_error, latencySeconds=alignment / automation.RATE,
                          pulses=pulse_metrics, transport=transport)
    except Exception as error:
        result["error"] = str(error)
        print("FAIL: " + str(error), file=sys.stderr, flush=True)
    (args.output / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"{'PASS' if result['passed'] else 'FAIL'}: evidence in {args.output}")
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
