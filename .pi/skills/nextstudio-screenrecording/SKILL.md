---
name: nextstudio-screenrecording
description: Record real NextStudio workflows on Linux/X11. Use for video demos, cursor checks, and visual bug reports that need an MP4 with the native pointer and no added text.
---

# Record NextStudio

Perform the requested actions in a real NextStudio window on a private X11 display. Do not record the user's desktop. Debug screenshots alone do not capture the native pointer.

## Quick start

Run from the NextStudio repository root. You need a current NextStudio build, Python 3.10+, Node.js, `xvfb-run`, `xauth`, `xdotool`, X11/XFixes, FFmpeg with `x11grab` and `libx264`, and `ffprobe`. If the build is missing or outdated, run `BUILD_JOBS=12 ./build.sh rd`. If another NextStudio instance prevents startup, stop and report the conflict. Do not close or take over the user's session.

```bash
work=$(mktemp -d)/take
python3 .pi/skills/nextstudio-screenrecording/scripts/record_demo.py "$work"
```

The example creates a MIDI track, adds a clip, and opens the piano roll. It starts Xvfb and an isolated MCP-controlled NextStudio session, records the native pointer, and shuts down its own processes. The silent recording is saved to `$work/demo.mp4`. The screenshots and cursor images alongside it are for verification only. The script refuses to overwrite an existing working directory.

## Record a different workflow

1. Copy `scripts/record_demo.py` to a temporary directory, adapt `demo(session)`, and run the copy from the repository root. The example assumes a **1600 × 1000 display at 100% scale**. If the layout has changed, inspect a screenshot with `session.shell('screenshot 1600', 'layout.png')` before choosing click coordinates.
2. Use the MCP session to prepare any setup that is not part of the demonstration. Perform the actions being demonstrated with the mouse or keyboard. Pause over a target before clicking and leave the result visible. If you use a test surface, identify it as such in the delivery message rather than presenting it as part of the regular interface.
3. Keep `-draw_mouse 1` enabled. For small targets, crop or enlarge the recorded area with the pointer still in view. An X11 **X** in place of the expected arrow is a recording defect; do not cover it with a drawn pointer. Use `session.cursor('name')` to capture the native cursor image and hotspot for comparison.
4. **Do not add text.** No titles, subtitles, or step labels. The only text in the video should be part of the recorded interface.
5. **Hold the final view for at least four seconds.** Start counting once the result is fully visible. Keep the pointer and view still, preserve the hold when editing, and check it in the exported MP4.

## Verify and deliver

- Check the codec, dimensions, frame rate, and duration with `ffprobe`. Metadata alone does not verify the content or the pointer.
- Inspect the **exported MP4**, not just the setup screenshots. For the example, extract a frame after each action:

  ```bash
  for t in 3.3 5.8 9; do
      ffmpeg -n -v error -ss "$t" -i "$work/demo.mp4" -frames:v 1 "$work/check-$t.png"
  done
  ```

  Open the frames. Can you follow the pointer and the actions without captions? Is the piano roll open at the end? Choose timestamps that match your workflow. Record again if an action is wrong or unclear.
- Copy only the verified video to the requested destination (usually `~/Gemeinsam/` in this project). Choose a descriptive filename that does not already exist and report its actual path. Leave logs, the debug project, and raw images in the working directory.
