#!/usr/bin/env python3
"""Check real PluginChain surfaces/text on a private 1600x1000 Linux/X11 display.

Uses the existing debug-shell/native-cursor fixture, plus Pillow. Only the fresh
sandbox is modified. Pixel assertions cover opaque surfaces, not whole-image
baselines or accessibility certification. Screenshots retain the visual states.
"""
import argparse
import importlib.util
import json
import math
import os
from pathlib import Path
import sys
import time
import xml.etree.ElementTree as ET

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("fixture", ROOT / "tools/native-cursor-regression.py")
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)


def run(args, result):
    def check(name, condition, detail=None):
        result["checks"].append({"name": name, "passed": bool(condition), "detail": detail})
        print(f"{'PASS' if condition else 'FAIL'}: {name}" + (f" {detail}" if not condition else ""), flush=True)

    with fixture.Session(args, args.output) as s:
        def capture(name):
            s.x("mousemove", 1450, 400)
            s.shell("screenshot 1600", name + ".png")
            return Image.open(args.output / (name + ".png")).convert("RGB")

        def state(name):
            s.shell("state-dump", name + ".json")
            return json.loads((args.output / (name + ".json")).read_text())

        def model(name):
            return [{"id": t["id"], "clips": t.get("clips", []),
                     "plugins": [{k: p.get(k) for k in ("id", "type", "enabled", "parameters")}
                                 for p in t.get("plugins", [])]}
                    for t in state(name)["edit"]["tracks"]]

        def pixel(name, im, xy, colour):
            actual = im.getpixel(xy)
            check(name, actual == colour, {"xy": xy, "actual": actual, "expected": colour})

        def border(name, im, xy, ink, surface):
            # A straight one-pixel path on an integer edge has half-pixel
            # coverage here. Check the theme ink, allowing raster rounding.
            expected = tuple(round((a + b) / 2) for a, b in zip(ink, surface))
            actual = im.getpixel(xy)
            check(name, max(abs(a - b) for a, b in zip(actual, expected)) <= 2,
                  {"xy": xy, "actual": actual, "expected": expected})

        def theme(name):
            s.click(44, 375)
            s.click(295, 54)
            s.click(300 if name == "Light" else 165, 284)
            s.click(44, 245)

        def panels():
            # Toggle Presets first; the Modifiers rail shifts by 142 pixels.
            s.click(145, 665)
            s.click(315, 665)

        def toggle_bypass():
            # Settle the small eye hit target before pressing; keep a real
            # down interval rather than an immediate synthetic down/up pair.
            s.x("mousemove", 396, 765)
            s.x("mousedown", 1, "sleep", 0.05, "mouseup", 1)

        def toggle_card():
            # Settle hover/deferred rack reconstruction after undo/redo before
            # starting the gesture. Also separate it from the previous pair:
            # JUCE dispatches mouseDoubleClick for click counts 3 and 4 too.
            s.x("mousemove", 843, 820)
            time.sleep(1.0)
            s.x("mousedown", 1, "sleep", 0.05, "mouseup", 1, "sleep", 0.1,
                "mousedown", 1, "sleep", 0.05, "mouseup", 1)

        def drag_effect(y, target):
            s.x("mousemove", 220, y, "mousedown", 1)
            s.x("mousemove", 400, y)
            s.x("mousemove", target, 800)
            s.x("mouseup", 1)

        track = s.cmd("ensure-track", type="midi", name="Appearance fixture")["trackId"]
        s.cmd("select-track", trackId=track)
        clip = s.cmd("ensure-midi-clip", trackId=track, name="Preserved note", startSeconds=0, lengthSeconds=2)["clipId"]
        s.cmd("ensure-midi-note", clipId=clip, noteNumber=60, startBeats=0, lengthBeats=1, velocity=85)
        s.click(44, 245)
        drag_effect(158, 815)   # Delay -> Audio Effects.
        drag_effect(318, 1277)  # Volume/Pan after Delay.
        initial = state("initial")
        plugins = next(t["plugins"] for t in initial["edit"]["tracks"] if t["id"] == track)
        if sum(p["type"] == "next_delay" for p in plugins) != 1 or sum(p["type"] == "volume" for p in plugins) != 2:
            raise RuntimeError("Fixture insertion failed; expected Delay, visible Volume/Pan and channel-strip tail")
        before = model("before")
        work = Path(initial["ui"]["workDir"])
        if "debug-shell" not in work.parts:
            raise RuntimeError("Refusing non-sandbox theme destination")
        diagnostic = ET.parse(ROOT / "App/resources/Themes/Dark.nxttheme")
        diagnostic.getroot().set("BackgroundColour1", "ffff0000")
        diagnostic.getroot().set("BackgroundColour2", "ffe0f000")
        diagnostic.getroot().set("BorderColour", "ff0080ff")
        diagnostic_dir = work / "AppearanceTheme"
        diagnostic_dir.mkdir()
        diagnostic.write(diagnostic_dir / "Diagnostic.nxttheme", encoding="utf-8", xml_declaration=True)

        def diagnostic_theme():
            s.click(44, 302)  # Home: load the isolated theme through the real browser.
            s.click(270, 85)
            s.x("key", "ctrl+a")
            s.x("type", "--clearmodifiers", str(diagnostic_dir))
            s.x("key", "Return")
            time.sleep(0.5)
            s.x("mousemove", 220, 110, "click", "--repeat", 2, "--delay", 100, 1)
            s.click(44, 245)

        for name in ("Dark", "Light", "Diagnostic", "Dark-restored"):
            if name == "Diagnostic":
                diagnostic_theme()
                xml = diagnostic.getroot()
            else:
                theme(name)
                xml = ET.parse(ROOT / f"App/resources/Themes/{'Light' if name == 'Light' else 'Dark'}.nxttheme").getroot()
            rgb = lambda key: tuple(bytes.fromhex(xml.get(key)[2:]))
            im = capture(name + "-rack")
            pixel(name + "/rack-ground", im, (613, 670), rgb("BackgroundColour1"))
            for label, xy in (("midi", (600, 670)), ("instrument", (780, 670)), ("audio", (1000, 670))):
                pixel(name + "/" + label + "-section-surface", im, xy, rgb("BackgroundColour2"))
            pixel(name + "/card-surface", im, (1240, 720), rgb("BackgroundColour1"))
            pixel(name + "/editor-ground", im, (856, 679), rgb("BackgroundColour1"))
            pixel(name + "/editor-group-surface", im, (869, 720), rgb("BackgroundColour2"))
            pixel(name + "/list-row-surface", im, (360, 760), rgb("BackgroundColour2"))
            check(name + "/selection-visible", im.getpixel((360, 788)) != im.getpixel((360, 760)))
            pixel(name + "/row-border-uses-theme", im, (360, 753), rgb("BorderColour"))
            border(name + "/card-border-uses-theme", im, (1261, 820), rgb("BorderColour"), rgb("BackgroundColour1"))
            for label, xy in (("midi", (608, 820)), ("instrument", (788, 820)), ("audio", (799, 820))):
                border(name + "/" + label + "-border-uses-theme", im, xy, rgb("BorderColour"), rgb("BackgroundColour2"))
            # A rendered glyph must approach the current theme ink. This rejects
            # the lightgrey eye-icon colour leaking into the following label.
            ink = rgb("MenuTextColour")
            glyphs = list(im.crop((220, 758, 253, 772)).getdata())
            check(name + "/label-uses-theme-ink", min(max(abs(a-b) for a, b in zip(p, ink)) for p in glyphs) < 15)
            eye = list(im.crop((391, 760, 403, 770)).getdata())
            check(name + "/eye-uses-theme-ink", min(max(abs(a-b) for a, b in zip(p, ink)) for p in eye) < 15)
            panels()
            expanded = capture(name + "-panels")
            for label, xy in (("presets", (220, 900)), ("modifiers", (370, 900)), ("plugin-list", (640, 900))):
                pixel(name + "/" + label + "-surface", expanded, xy, rgb("BackgroundColour2"))
            # Expanded panels leave a genuinely scrollable rack. Wheel input
            # over the section heading must scroll without changing parameters.
            s.x("mousemove", 1250, 665, "click", "--repeat", 8, "--delay", 40, 5)
            scrolled = capture(name + "-scrolled")
            rack_bounds = (715, 655, 1480, 965)
            check(name + "/rack-scrolls", scrolled.crop(rack_bounds).tobytes() != expanded.crop(rack_bounds).tobytes())
            s.x("mousemove", 1250, 665, "click", "--repeat", 20, "--delay", 40, 4)
            # Collapse in reverse order: the Modifiers header is still at x315.
            s.click(315, 665)
            s.click(145, 665)
            toggle_bypass()
            disabled = state(name + "-disabled")
            check(name + "/bypass-enabled-state", any(p["type"] == "next_delay" and not p["enabled"]
                  for t in disabled["edit"]["tracks"] if t["id"] == track for p in t.get("plugins", [])))
            bypassed = capture(name + "-bypassed")
            p = bypassed.getpixel((1240, 720))
            check(name + "/bypass-grayscale", p[0] == p[1] == p[2])
            s.x("key", "ctrl+z")
            check(name + "/bypass-undo", model(name + "-undo") == before)
            s.x("key", "ctrl+shift+z")
            redo = state(name + "-redo")
            check(name + "/bypass-redo", any(p["type"] == "next_delay" and not p["enabled"]
                  for t in redo["edit"]["tracks"] if t["id"] == track for p in t.get("plugins", [])))
            toggle_card()
            collapsed = capture(name + "-collapsed")
            pixel(name + "/collapsed-next-card-surface", collapsed, (1000, 720), rgb("BackgroundColour1"))
            toggle_card()
            toggle_bypass()
            capture(name + "-restored")
            check(name + "/musical-model-preserved", model(name + "-state") == before)

        # The shared preset panel is also embedded inside instrument cards.
        s.click(44, 110)
        drag_effect(98, 680)  # Simple Synth -> empty Instrument section.
        instrument = state("instrument-inserted")
        check("instrument/inserted", any(p["type"] == "simple_synth"
              for t in instrument["edit"]["tracks"] if t["id"] == track for p in t.get("plugins", [])))
        im = capture("Dark-instrument")
        pixel("Dark/instrument-preset-surface", im, (520, 900), (47, 48, 48))
        pixel("Dark/instrument-ground", im, (590, 900), (25, 30, 28))
        pixel("Dark/instrument-group-surface", im, (610, 900), (47, 48, 48))
        with_instrument = model("instrument-before-theme")
        theme("Light")
        im = capture("Light-instrument")
        pixel("Light/instrument-preset-surface", im, (520, 900), (187, 187, 181))
        pixel("Light/instrument-ground", im, (590, 900), (122, 124, 109))
        pixel("Light/instrument-group-surface", im, (610, 900), (187, 187, 181))
        check("instrument/theme-preserves-musical-model", model("instrument-after-theme") == with_instrument)
        theme("Dark")

        # Retain populated modifier/detail appearance; no DSP claim is made.
        panels()
        s.click(390, 695)
        s.x("key", "Down", "Return")  # LFO in the existing Add modifier menu.
        s.click(350, 724)
        im = capture("Dark-modifier-detail")
        pixel("Dark/modifier-editor-ground", im, (730, 810), (25, 30, 28))
        pixel("Dark/modifier-editor-group", im, (510, 820), (47, 48, 48))
        dark_border = ET.parse(ROOT / "App/resources/Themes/Dark.nxttheme").getroot().get("BorderColour")
        pixel("Dark/modifier-row-border-uses-theme", im, (360, 709), tuple(bytes.fromhex(dark_border[2:])))
        with_modifier = model("modifier-before-theme")
        theme("Light")
        im = capture("Light-modifier-detail")
        pixel("Light/modifier-editor-ground", im, (730, 810), (122, 124, 109))
        pixel("Light/modifier-editor-group", im, (510, 820), (187, 187, 181))
        light_border = ET.parse(ROOT / "App/resources/Themes/Light.nxttheme").getroot().get("BorderColour")
        pixel("Light/modifier-row-border-uses-theme", im, (360, 709), tuple(bytes.fromhex(light_border[2:])))
        check("modifier/theme-preserves-musical-model", model("modifier-after-theme") == with_modifier)

        for modifier_name, down_count, row_y in (("Step", 2, 766), ("Random", 3, 808)):
            theme("Dark")
            s.click(390, 695)
            s.x("key", *(["Down"] * down_count), "Return")
            s.click(350, row_y)
            for appearance in ("Dark", "Light"):
                if appearance == "Light":
                    theme("Light")
                im = capture(appearance + "-modifier-" + modifier_name)
                main = (25, 30, 28) if appearance == "Dark" else (122, 124, 109)
                pixel(appearance + "/modifier-" + modifier_name + "-ground", im, (650, 664), main)
                if modifier_name == "Step":
                    secondary = (47, 48, 48) if appearance == "Dark" else (187, 187, 181)
                    pixel(appearance + "/modifier-Step-group", im, (510, 690), secondary)

        # The same ground role must survive each concrete editor's own paint(),
        # not just the outer wrapper. Use separate real tracks, not fake editors.
        s.click(315, 665)
        s.click(145, 665)
        editors = [("4bandEq", 78), ("next_chorus", 118), ("compressor", 138),
                   ("next_delay", 158), ("next_filter", 178), ("peak_limiter", 198),
                   ("next_phaser", 218), ("pitchShifter", 238), ("reverb", 258),
                   ("next_saturation", 278), ("spectrum_analyzer", 298), ("volume", 318),
                   ("arpeggiator", 98), ("soundfont_player", 118), ("sampler", 78)]
        for plugin_type, row_y in editors:
            theme("Dark")
            editor_track = s.cmd("ensure-track", type="midi", name="Editor " + plugin_type)["trackId"]
            s.cmd("select-track", trackId=editor_track)
            instrument = plugin_type in ("soundfont_player", "sampler")
            if instrument:
                s.click(44, 110)
            target = 680 if instrument else (455 if plugin_type == "arpeggiator" else 815)
            drag_effect(row_y, target)
            inserted = state("editor-" + plugin_type + "-inserted")
            check("editor/" + plugin_type + "/inserted", any(p["type"] == plugin_type
                  for t in inserted["edit"]["tracks"] if t["id"] == editor_track for p in t.get("plugins", [])))
            point = (496, 679) if plugin_type == "arpeggiator" else (856, 679)
            if instrument:
                point = (585, 678) if plugin_type == "sampler" else (783, 679)
            editor_before = model("editor-" + plugin_type + "-before")
            for appearance in ("Dark", "Light"):
                if appearance == "Light":
                    theme("Light")
                im = capture("editor-" + plugin_type + "-" + appearance)
                expected = (25, 30, 28) if appearance == "Dark" else (122, 124, 109)
                pixel("editor/" + plugin_type + "/" + appearance + "-ground", im, point, expected)
                if plugin_type == "next_filter":
                    secondary = (47, 48, 48) if appearance == "Dark" else (187, 187, 181)
                    pixel("editor/filter/" + appearance + "-group", im, (869, 720), secondary)
            check("editor/" + plugin_type + "/theme-preserves-model",
                  model("editor-" + plugin_type + "-after") == editor_before)

        # Reproduce the approved two-Filter mockup with real rendering, not
        # image recolouring. A wider window exposes all panels and both cards.
        theme("Dark")
        filter_track = s.cmd("ensure-track", type="midi", name="Editor next_filter")["trackId"]
        s.cmd("select-track", trackId=filter_track)
        drag_effect(178, 1134)
        filters = state("two-filters")
        check("mockup/two-filters-inserted", sum(p["type"] == "next_filter"
              for t in filters["edit"]["tracks"] if t["id"] == filter_track for p in t.get("plugins", [])) == 2)
        panels()
        window = fixture.subprocess.check_output(["xdotool", "getwindowfocus"], text=True).strip()
        s.x("windowsize", window, 2000, 1000)
        wide_before = model("mockup-before-themes")
        for appearance in ("Dark", "Light", "Diagnostic"):
            if appearance == "Diagnostic":
                diagnostic_theme()
                xml = diagnostic.getroot()
            else:
                theme(appearance)
                xml = ET.parse(ROOT / f"App/resources/Themes/{appearance}.nxttheme").getroot()
            rgb = lambda key: tuple(bytes.fromhex(xml.get(key)[2:]))
            s.x("mousemove", 1450, 400)
            s.shell("screenshot 2000", "Filter-mockup-" + appearance + ".png")
            im = Image.open(args.output / ("Filter-mockup-" + appearance + ".png")).convert("RGB")
            pixel("mockup/" + appearance + "/container", im, (898, 900), rgb("BackgroundColour1"))
            pixel("mockup/" + appearance + "/section", im, (850, 900), rgb("BackgroundColour2"))
            pixel("mockup/" + appearance + "/plugin", im, (1390, 850), rgb("BackgroundColour1"))
            pixel("mockup/" + appearance + "/group", im, (1151, 780), rgb("BackgroundColour2"))
            border("mockup/" + appearance + "/border", im, (1402, 850), rgb("BorderColour"), rgb("BackgroundColour1"))
        check("mockup/theme-preserves-model", model("mockup-after-themes") == wide_before)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=ROOT / "autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio")
    parser.add_argument("--display", default=os.environ.get("DISPLAY"))
    parser.add_argument("--delay", type=float, default=0.2)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.binary = args.binary.resolve()
    if sys.platform != "linux" or not args.display or not args.binary.is_file() or not math.isfinite(args.delay) or args.delay <= 0:
        parser.error("Requires Linux, a private 1600x1000 DISPLAY, an existing binary and positive --delay")
    os.environ["DISPLAY"] = args.display
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=False)
    result = {"binarySha256": fixture.file_hash(args.binary), "checks": [], "passed": False}
    try:
        run(args, result)
        result["passed"] = all(c["passed"] for c in result["checks"])
    except Exception as error:
        result["error"] = str(error)
        print(f"ERROR: {error}", file=sys.stderr)
    (args.output / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"{'PASS' if result['passed'] else 'FAIL'}: {args.output}")
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
