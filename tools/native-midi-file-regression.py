#!/usr/bin/env python3
"""Exercise internal and external MIDI drops in a private 1600x1000 Xvfb session.

Uses the native cursor fixture, PyGObject/GTK3 (external file and text source) and Pillow.
"""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import time

from PIL import ImageGrab

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('fixture', ROOT / 'tools/native-cursor-regression.py')
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)


def external_source(path, mode):
    import gi
    gi.require_version('Gdk', '3.0')
    gi.require_version('Gtk', '3.0')
    from gi.repository import Gdk, Gtk
    window = Gtk.Window(title='MIDI file source')
    window.set_default_size(120, 80)
    window.move(100, 440)
    # JUCE on X11 picks the first supported format offered by the source.
    targets = [Gtk.TargetEntry.new('text/uri-list', 0, 0)]
    if mode != 'files':
        targets.insert(0, Gtk.TargetEntry.new('text/plain', 0, 1))

    def send_data(widget, context, data, info, timestamp):
        print(data.get_target().name(), flush=True)
        if info == 0:
            data.set_uris([path.as_uri()])
        else:
            data.set_text(path.as_uri() if mode == 'uri' else str(path), -1)

    window.drag_source_set(Gdk.ModifierType.BUTTON1_MASK, targets, Gdk.DragAction.COPY)
    window.connect('drag-data-get', send_data)
    window.show_all()
    Gtk.main()


def run(args):
    args.output.mkdir(parents=True, exist_ok=False)
    with fixture.Session(args, args.output) as s:
        s.shell('state-dump', 'initial.json')
        work = Path(json.loads((args.output / 'initial.json').read_text())['ui']['workDir'])
        if 'mcp' not in work.parts:
            raise RuntimeError('Expected isolated MCP work directory')
        path = work / 'probe.mid'
        events = bytes.fromhex('00 90 3c 5d 8f 00 80 3c 00 00 ff 2f 00')
        path.write_bytes(b'MThd' + struct.pack('>IHHH', 6, 0, 1, 480) + b'MTrk' + struct.pack('>I', len(events)) + events)
        track = s.cmd('ensure-track', type='midi', name='Drop target')['trackId']
        s.click(45, 310)
        s.click(395, 85)
        s.click(95, 85)
        time.sleep(0.5)

        def screenshot(name):
            ImageGrab.grab(xdisplay=args.display).save(args.output / (name + '.png'))

        def drag(name, x, y, dest_y):
            screenshot(name + '-before')
            s.x('mousemove', x, y, 'mousedown', 1)
            for point in [(x + 25, y), (400, dest_y), (600, dest_y), (750, dest_y), (800, dest_y)]:
                s.x('mousemove', *point)
            screenshot(name + '-preview')
            s.x('mouseup', 1)
            time.sleep(0.5)
            screenshot(name + '-dialog')
            s.x('key', 'Return')
            time.sleep(0.5)
            screenshot(name + '-after')
            model = s.model(name)
            clips = [(tid, clip) for tid, items in model for clip in items if clip['name'] == 'probe']
            if not clips:
                raise AssertionError(f'{name}: missing clip')
            for _, clip in clips:
                note, = clip['notes']
                assert (note['noteNumber'], note['velocity'], note['lengthBeats']) == (60, 93, 4)
            return [tid for tid, clip in clips]

        assert drag('internal', 200, 210, 235) == [track]
        previous = [track]
        for mode in ('files', 'uri', 'path'):
            process = subprocess.Popen([sys.executable, __file__, '--source', str(path), '--mode', mode],
                                       text=True, stdout=subprocess.PIPE)
            try:
                time.sleep(1)
                ids = drag('external-' + mode, 150, 475, 425)
            finally:
                process.terminate()
                formats, _ = process.communicate(timeout=5)
            expected = 'text/uri-list' if mode == 'files' else 'text/plain'
            assert set(formats.splitlines()) == {expected}, (mode, formats)
            assert ids[:-1] == previous and ids[-1] not in previous, (mode, ids)
            previous = ids


def check_arrangement(args):
    """Use real dialog clicks and clip drags, not the import API or painted ghosts."""
    output = args.output / 'arrangement'
    output.mkdir()
    path = (output / 'two parts.mid').resolve()

    def part(name, pitch, duration):
        data = (b'\x00\xff\x03\x04' + name + bytes([0, 0x90, pitch, 93])
                + duration + bytes([0x80, pitch, 0, 0, 0xff, 0x2f, 0]))
        return b'MTrk' + struct.pack('>I', len(data)) + data

    path.write_bytes(b'MThd' + struct.pack('>IHHH', 6, 1, 2, 480)
                     + part(b'Keys', 60, b'\x8f\x00') + part(b'Bass', 50, b'\xbc\x00'))
    with fixture.Session(args, output) as s:
        target = s.cmd('ensure-track', type='midi', name='Target')['trackId']
        old = s.cmd('ensure-midi-clip', trackId=target, name='Existing', startSeconds=12, lengthSeconds=10)['clipId']
        s.cmd('ensure-midi-note', clipId=old, noteNumber=69, startBeats=1, lengthBeats=1, velocity=75)
        before = s.model('before')
        neighbour, = dict(before)[target]

        def check(name, keys, bass=False):
            model = s.model(name)
            if not keys:
                assert model == before, name
                return
            clips = [(tid, clip) for tid, items in model for clip in items]
            assert (target, neighbour) in clips, (name, 'existing clip changed', clips)
            assert len(model) == len(before) + int(bass), (name, model)
            assert len(clips) == 1 + len(keys) + int(bass), (name, clips)
            assert sorted(c['startSeconds'] for tid, c in clips if tid == target and c['name'] == 'Keys') == keys, name
            for tid, clip in clips:
                if clip['id'] == old:
                    continue
                if clip['name'] == 'Bass':
                    assert tid != target and clip['startSeconds'] == 8, name
                    pitch, seconds = 50, 8
                else:
                    assert tid == target and clip['name'] == 'Keys', name
                    pitch, seconds = 60, 2
                note, = clip['notes']
                assert (clip['lengthSeconds'], note['noteNumber'], note['lengthBeats']) == (seconds, pitch, seconds * 2), name

        def edit_drag(start, end, copy=False):
            if copy:
                s.x('keydown', 'ctrl')
            s.x('mousemove', start, 235, 'mousedown', 1)
            for i in range(1, 5):
                s.x('mousemove', round(start + (end - start) * i / 4), 235)
            s.x('mouseup', 1)
            if copy:
                s.x('keyup', 'ctrl')

        process = subprocess.Popen([sys.executable, __file__, '--source', str(path), '--mode', 'uri'])
        try:
            time.sleep(1)
            for action in ('cancel', 'enter', 'button', 'both'):
                s.x('mousemove', 150, 475, 'mousedown', 1)
                for x, y in [(190, 475), (520, 445), (720, 345), (870, 235), (880, 235)]:
                    s.x('mousemove', x, y)
                s.x('mouseup', 1)
                time.sleep(0.5)
                if action != 'both':
                    s.click(731, 496)  # Deselect the long Bass part and leave keyboard focus there.
                ImageGrab.grab(xdisplay=args.display).save(output / (action + '-dialog.png'))
                if action == 'button':
                    s.click(765, 596)
                else:
                    s.x('key', 'Escape' if action == 'cancel' else 'Return')
                time.sleep(0.5)  # Allow the asynchronous Tracktion clip sort to run.
                if action == 'cancel':
                    check(action, [])
                    continue
                check(action, [8], action == 'both')
                if action != 'both':
                    s.x('key', 'ctrl+z')
                    check(action + '-undo', [])
        finally:
            process.terminate()
            process.wait(timeout=5)

        # First gesture on an imported clip: do not click to reset selection first.
        edit_drag(888, 808)
        check('move', [4], True)
        edit_drag(808, 888, copy=True)
        check('copy', [4, 8], True)
        for name, keys in [('copy', [4]), ('move', [8]), ('import', [])]:
            s.click(1435, 40)
            check('undo-' + name, keys, bool(keys))
        for name, keys in [('import', [8]), ('move', [4]), ('copy', [4, 8])]:
            s.click(1495, 40)
            check('redo-' + name, keys, True)


def check_drop_scale(args, scale, offset):
    """The pointer must hit the same bar and lane regardless of desktop window origin."""
    output = args.output / f'scale-{scale}-{offset[0]}'
    output.mkdir()
    path = (output / 'Übung + 2.MID').resolve()
    events = bytes.fromhex('00 90 3c 5d 8f 00 80 3c 00 00 ff 2f 00')
    path.write_bytes(b'MThd' + struct.pack('>IHHH', 6, 0, 1, 480) + b'MTrk' + struct.pack('>I', len(events)) + events)
    with fixture.Session(args, output) as s:
        target = s.cmd('ensure-track', type='midi', name='Drop target')['trackId']
        s.cmd('ensure-track', type='midi', name='Wrong lane')
        before = s.model('before')
        window = subprocess.check_output(['xdotool', 'search', '--onlyvisible', '--name', 'NextStudio'],
                                         text=True).splitlines()[0]
        # Change the application's real global scale in Settings > General.
        s.click(41, 375)
        s.click(291, 56)
        s.x('mousemove', 344, 92, 'click', '--repeat', 2, 1)
        s.x('key', 'ctrl+a')
        s.x('type', str(scale))
        s.x('key', 'Return')
        time.sleep(0.5)
        # Keep the instrument lanes visible above the mixer even at 150%.
        s.x('windowsize', window, 1600, round(1000 * scale), 'windowmove', window, *offset)
        process = subprocess.Popen([sys.executable, __file__, '--source', str(path), '--mode', 'files'])
        try:
            time.sleep(1)
            # Bar 5 is at logical x=870; drop ten pixels inside its snap cell.
            x = offset[0] + round(880 * scale)
            y = offset[1] + round(235 * scale)
            s.x('mousemove', 150, 475, 'mousedown', 1)
            for point in [(180, 475), (400, y), (x - 60, y), (x - 10, y), (x, y)]:
                s.x('mousemove', *point)
            ImageGrab.grab(xdisplay=args.display).save(output / 'preview.png')
            s.x('mouseup', 1)
            time.sleep(0.5)
            ImageGrab.grab(xdisplay=args.display).save(output / 'dialog.png')
            s.x('key', 'Return')
            time.sleep(0.5)
            after = s.model('after')
        finally:
            process.terminate()
            process.wait(timeout=5)
        assert [tid for tid, _ in before] == [tid for tid, _ in after], (scale, offset, after)
        clips = [(tid, clip) for tid, items in after for clip in items]
        assert len(clips) == 1, (scale, offset, clips)
        tid, clip = clips[0]
        assert (tid, clip['startSeconds'], clip['lengthSeconds']) == (target, 8, 2), (scale, offset, clips)
        assert clip['notes'][0]['noteNumber'] == 60


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', type=Path, default=ROOT / 'autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio')
    parser.add_argument('--display', default=os.environ.get('DISPLAY'))
    parser.add_argument('--delay', type=float, default=0.18)
    parser.add_argument('--mode', choices=('files', 'uri', 'path'), default='files', help=argparse.SUPPRESS)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--output', type=Path)
    group.add_argument('--source', type=Path, help=argparse.SUPPRESS)
    args = parser.parse_args()
    os.environ['DISPLAY'] = args.display
    if args.source:
        external_source(args.source, args.mode)
    else:
        run(args)
        check_arrangement(args)
        for scale in (1.0, 1.25, 1.5):
            for offset in ((0, 0), (130, 70)):
                check_drop_scale(args, scale, offset)
