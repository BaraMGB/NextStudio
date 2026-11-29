"""Private X11 recording fixture; see ../SKILL.md. Run from the repository root."""
import argparse
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import time
from types import SimpleNamespace


def demo(session):
    def step(x, y, clicks=1):
        session.x('mousemove', x, y)
        time.sleep(0.8)
        session.x('click', '--repeat', clicks, '--delay', 100, 1)
        time.sleep(1.4)

    step(632, 184)     # Create a MIDI track.
    step(765, 236, 2)  # Create a clip.
    step(768, 236, 2)  # Open the piano roll.


def record(work):
    root = Path.cwd()
    fixture = runpy.run_path(str(root / 'tools/native-cursor-regression.py'))
    binary = root / 'autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio'
    if not binary.is_file():
        sys.exit('NextStudio binary not found. Run BUILD_JOBS=12 ./build.sh rd first.')
    args = SimpleNamespace(binary=binary, display=os.environ['DISPLAY'], delay=0.12)
    with fixture['Session'](args, work) as session:
        session.x('mousemove', 560, 270)
        session.cursor('native-pointer')  # independent XFixes reference for visual QA
        cmd = ['ffmpeg', '-n', '-hide_banner', '-loglevel', 'error', '-f', 'x11grab',
               '-draw_mouse', '1', '-framerate', '25', '-video_size', '1600x1000',
               '-i', args.display, '-an', '-c:v', 'libx264', '-threads', '4',
               '-preset', 'fast', '-crf', '17', '-pix_fmt', 'yuv420p', '-movflags', '+faststart', 'demo.mp4']
        with subprocess.Popen(cmd, cwd=work, stdin=subprocess.PIPE) as capture:
            try:
                time.sleep(1.5)
                if capture.poll() is not None:
                    raise RuntimeError('FFmpeg could not start recording.')
                demo(session)
                time.sleep(4)  # Keep the final view on screen before stopping capture.
            finally:
                try:
                    capture.communicate(b'q\n', timeout=15)
                except subprocess.TimeoutExpired:
                    capture.kill()
                    raise
        if capture.returncode:
            raise RuntimeError(f'FFmpeg exited with status {capture.returncode}')
    info = subprocess.check_output(['ffprobe', '-v', 'error', '-show_entries',
                                    'stream=codec_name,width,height,r_frame_rate:format=duration',
                                    '-of', 'json', str(work / 'demo.mp4')], text=True)
    print(json.dumps(json.loads(info), indent=2), work / 'demo.mp4', sep='\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work', type=Path, help='New working directory (must not already exist)')
    parser.add_argument('--private-display', action='store_true', help=argparse.SUPPRESS)
    opts = parser.parse_args()
    work = opts.work.resolve()
    if not opts.private_display:
        work.mkdir(parents=True, exist_ok=False)
        sys.exit(subprocess.call(['xvfb-run', '-a', '-s', '-screen 0 1600x1000x24 -dpi 96 -nolisten tcp',
                                  sys.executable, str(Path(__file__).resolve()), '--private-display', str(work)]))
    record(work)
