# Testing NextStudio

- Type: procedure
- Audience: contributors
- Scope: current console, native and documentation validation

## Overview

NextStudio currently has focused console test executables for logic that can be isolated from the full GUI and audio engine. CTest registers and runs these executables.

The current suites are:

| CTest name | Executable/production area | Test source |
|---|---|---|
| `MidiFileIO` | MIDI file parsing, overwrite, map, project state, undo and actual SMF output | `App/tests/MidiFileTests.cpp` |
| `PositionDisplayHelpers` | position parsing and formatting | `App/tests/PositionDisplayTests.cpp` |
| `PluginChainLayout` | rack scroll limits and reorder destination indices | `App/tests/PluginChainLayoutTests.cpp` |
| `SplitterCollapseController` | lower-range splitter/collapse layout boundaries | `App/tests/SplitterCollapseControllerTests.cpp` |
| `ComputerMidiKeyboardLayout` | computer-key aliases, mapping and key-state transitions | `App/tests/ComputerMidiKeyboardLayoutTests.cpp` |
| `ClipFrameDrawing` | production normal/selected clip frames against independent float edge-band raster reference; adjoining fractional widths/origins, offscreen clips, both paint orders, all selection pairs, 100/125/150/200% scaling, legacy-rounding control and unchanged integer-coordinate appearance | `App/tests/ClipFrameDrawingTests.cpp` |
| `DragEdgeScroll` | shared progressive edge velocity, horizontal/vertical axis gating, outside-pointer speed cap, elapsed-time cap, small/invalid viewports and in-bounds interaction clamping | `App/tests/DragEdgeScrollTests.cpp` |
| `PanDragGesture` | absolute two-axis pan direction and scaling, independent axes, clamping, reverse movement after boundaries, cancellation and invalid geometry | `App/tests/PanDragGestureTests.cpp` |
| `ToolWheelCycling` | MIDI/Song tool order and wrapping, stepped and smooth wheel input, direction reversal, idle reset, inertial suppression and one-step event limits | `App/tests/ToolWheelCyclingTests.cpp` |
| `TimelineViewGeometry` | normalized shared zoom, interval transitions, anchor/fit policy, long/panned ranges, fractional raster scales, accumulated intent, and JUCE line-coverage images | `App/tests/TimelineViewGeometryTests.cpp` |
| `TimelineViewState` | production view setters/conversions with real Tracktion clips/notes, coordinate coincidence, deferred fit, restore/resize, independent views and per-timeline follow state/migration/defaults/transient suspension, variable tempo, unchanged musical state and undo isolation | `App/tests/TimelineViewStateTests.cpp` |
| `PluginMenuOrdering` | recursive stable, case-insensitive natural ordering of plug-in categories and entries, filtered-menu equivalence, and sidebar format/name ordering | `App/tests/PluginMenuOrderingTests.cpp` |
| `PluginCollections` | starter/custom collection lifecycle, internal/external identity, favorites and bidirectional favorite ordering, multi-collection membership, legacy category migration, cleanup and XML persistence | `App/tests/PluginCollectionsTests.cpp` |
| `PluginBypassPresentation` | whole-subtree grayscale, RGB/ARGB alpha and source preservation, initial/default bypass states, undo/redo colour restoration, teardown, unchanged control enablement/hit testing and state, and status badge bounds/contrast | `App/tests/PluginBypassPresentationTests.cpp` |
| `PitchShiftDrag` | whole-semitone graph edits, persistence, single-step undo/redo with exact fractional restoration, balanced gestures, no-op/cancel/destruction, and unchanged continuous native range | `App/tests/PitchShiftDragTests.cpp` |
| `EffectEditorLayout` | responsive Compressor, Delay, and Pitch Shifter graph/control rectangles, minimum sizes, non-overlap, compact pitch width/size caps, and interval-map positions including fractional shifts and whole-semitone drag mapping | `App/tests/EffectEditorLayoutTests.cpp` |
| `MainInteractionState` | setup/project lock composition and foreground priority | `App/tests/MainInteractionStateTests.cpp` |
| `HeaderPresentation` | production position-display save feedback, deferred unlock activation, monotonic expiry/repeat/late callbacks, cancellation/replacement clearing, bounded centred/non-overlapping transport-only widened-header layout, and full/compact/minimal display geometry at effective sidebar widths | `App/tests/HeaderPresentationTests.cpp` |
| `DebugSnapshotWriter` | PNG success, decode validation, and failure paths | `App/tests/DebugSnapshotWriterTests.cpp` |
| `DebugStateFilter` | binary-like state filtering and bounded strings | `App/tests/DebugStateFilterTests.cpp` |
| `DebugSettingsIsolation` | explicit sandbox settings persistence, including the default-enabled MIDI note-audition toggle and disabled-state round trip | `App/tests/DebugSettingsIsolationTests.cpp` |
| `DebugAppController` | transport-independent fake-host validation, readiness, artifacts, errors, and quit | `App/tests/DebugAppControllerTests.cpp` |
| `McpServer` | MCP lifecycle, tool schemas, typed state/image results, protocol/tool errors, workflow locks and queued cancellation | `App/tests/McpServerTests.cpp` |
| `ProjectLifecycle` | extensions, validation, direct-save targets, load inspection, and exact save rollback snapshots | `App/tests/ProjectLifecycleTests.cpp` |
| `ProjectWorkflow` | pending operations, save-error cleanup, recovery confirmation, deferred-execution guards, cancellation, errors, and interaction-lock states | `App/tests/ProjectWorkflowTests.cpp` |
| `MidiNoteOverlap` | Piano Roll overlap clearing | `App/tests/MidiNoteOverlapTests.cpp` |
| `MidiPendingPaste` | provisional MIDI paste state machine | `App/tests/MidiPendingPasteTests.cpp` |
| `SelectionGestures` | independent Lasso/TimeRange state, floating musical anchor projection, velocity head mapping/resize/stem exclusion, retained keyboard clip scope/identity/teardown, reverse/empty rectangles, inclusive marker boundaries, snapshot-based replace/add/toggle/shrink policy, real Tracktion note identity resolution and selection-only model/undo isolation | `App/tests/SelectionGestureTests.cpp` |
| `PianoRollNoteLength` | inserted-note length modes, note values, finite fallbacks, and tick-only draw floor | `App/tests/PianoRollNoteLengthTests.cpp` |
| `PianoRollMouseActions` | Pointer/Draw primary, secondary-hit deletion, empty-space suppression and other-tool routing policy | `App/tests/PianoRollMouseActionsTests.cpp` |
| `TimelineSoftSnap` | continuous/monotonic physical-pixel curve, MIDI/Song attraction profiles and default MIDI profile selection, exact detents and detailed plateau classification, dense sweeps, narrow/unequal/long intervals, inverse anchors, bounded slope/displacement, invalid profiles, and non-idempotence | `App/tests/TimelineSoftSnapTests.cpp` |
| `TimelineSnapping` | production fixed/adaptive resolver, tempo ramps/meter/triplet boundaries (including engine bar-rounding failures), 100/125/150/200% physical scaling, MIDI Knife preview coordinate-type and grid raster-coverage regression, corrected downward creation anchors, production time-range/drop endpoint projection through tempo changes/ramps at four scales and panned/off-screen views, raw bypass/context transitions, relative Draw state, real offset-clip creation/overlap, fractional persistence and one-step undo/redo, note/clip/automation group constraints, held/free/bypass/limit/invalid feedback and reset, stationary Draw Shift reporting, queued JUCE TextEditor focus-loss completion/rejection and idempotence, whole-group move destinations including invalid secondary lanes and extreme offsets, shared clip preview ranges, theme-derived font tint and fractional lane-clipped guide/diamond raster rendering and JUCE sibling/header versus foreground ruler-cue ordering at four scales | `App/tests/TimelineSnappingTests.cpp` |
| `ClipOverwriteCommand` | incoming-wins clip placement, trimming, identity, selection, and undo | `App/tests/ClipOverwriteCommandTests.cpp` |
| `FolderCollection` | nested overlap aggregation, touching boundaries, deduplicated selection, pinned drag identity, cancellation/regeneration, competing edits, atomic Knife/copy/move undo/redo, reconstruction from saved state, theme contrast, hover/selection raster states, shared content/ghost drawing and narrow/dense/off-screen lane clipping at 100–200% | `App/tests/FolderCollectionTests.cpp` |
| `ClipGainEdit` | strict dB parsing, live/group gain, shared bounds, cancellation/no-op/deletion/competing changes, MIDI exclusion, atomic undo/redo, edit-state reload and circular handle/header exclusion | `App/tests/ClipGainEditTests.cpp` |
| `MidiInputRouting` | automatic default focus, default-route deduplication, always-focused virtual PC keyboard, startup clear/restore with initial selection and optional default input, empty/non-MIDI startup selection, persistent manual targets, pinning, migration, and atomic routing undo/redo | `App/tests/MidiInputRoutingTests.cpp` |
| `MetronomeSampleManager` | WAV validation, settings-relative managed copies, source independence, and role-specific cleanup | `App/tests/MetronomeSampleManagerTests.cpp` |
| `ThemePresetModel` | preset validation/lifecycle, color conversion, scalable preset-browser filtering, and mouse-wheel forwarding from the inline hex editor | `App/tests/ThemePresetModelTests.cpp` |
| `EqBandReset` | all four EQ bands, parameter-owned factory defaults, synchronous updates, and atomic undo/redo | `App/tests/EqBandResetTests.cpp` |
| `PluginAutomation` | live automation-to-audio/MIDI transfer for all own automatable plugins, manual-reference/control comparisons without UI dispatch, sample rates/block sizes/channels, state round trips, reset and bypass | `App/tests/PluginAutomationTests.cpp` |
| `Arpeggiator` | production event scheduling, gate/block boundaries, source velocity and octave/mode traversal, stopped audition, stop/reset/panic, MIDI offsets/passthrough, tempo changes and block-size independence | `App/tests/ArpeggiatorTests.cpp` |

## Folder collection validation

`FolderCollectionTests` exercises the real engine model and overwrite command. For actual folder controls, collapsed-lane hit testing, preview-only movement, move/copy, Knife, keyboard duplicate/delete, lasso, Escape and single-step undo/redo, run the native fixture on a private display:

```bash
xvfb-run -a -s '-screen 0 1600x1000x24' python3 tools/native-folder-collection-regression.py --appearance --output /path/to/new-evidence-directory
```

The fixture requires Linux/X11, Xvfb, Node.js, Python 3.10+, `xdotool`, libX11 and libXfixes. It starts an isolated MCP workspace and creates the folder hierarchy through real header drags. Screenshots, model snapshots, checks and the binary hash go into the new output directory. `--appearance` additionally switches the isolated application's built-in Dark/Light presets through Settings and captures expanded, collapsed, hovered, selected and drag-preview states without committing the preview. Visually inspect these images; they are not pixel-baseline assertions. This covers a two-MIDI-track folder at 100% scale, not physical audio output, other platforms or native fractional scaling. Nested folders and persistence have model coverage; visually review dense, mixed audio/MIDI and deeply nested projects separately.

## MIDI file validation

`MidiFileIO` runs in `ClipOverwriteCommandTests --midi-files` and uses real JUCE SMFs and Tracktion edits. It covers invalid input, selection, channel merging, existing/new tracks, overwrite, map changes, rollback, undo/redo, project XML reload, type 0 and 1 export, note timing, orphan note-offs next to existing clips, transport restoration after map changes and failed imports, CC, pitch bend, simultaneous bank/program ordering across loop repetitions and offsets. For the import path through the Linux UI, run in a private display with the native cursor dependencies plus GTK3, PyGObject and Pillow:

```bash
xvfb-run -a -s '-screen 0 1600x1000x24' python3 tools/native-midi-file-regression.py --output /tmp/nextstudio-midi-drop-test
```

Use a new output directory. The fixture drags a generated file from Home to an instrument track, then from a separate GTK source to empty space. It tests a native URI list and two text-first drags (file URI and absolute path). It verifies the requested MIME type at the source and checks each newly created track and note through MCP. A second session drops a two-part file onto a populated instrument track. It checks cancel, deselection with Enter and button confirmation, independent clip lengths, the first move without reselecting, Ctrl-drag copy, and single-step undo/redo after asynchronous sorting. The existing clip and its note must remain unchanged throughout.

The scale cases set **Settings → General → Scaling Factor** to 1.00, 1.25 and 1.50 and position the window at (0, 0) and (130, 70) on a single X11 display. A file drop on the first of two instrument lanes must create exactly one clip on that lane at bar 5 (8 seconds at 120 BPM) without adding a track. The fixture retains preview/dialog screenshots and checks model positions, not just dialog visibility. It does not cover mixed-DPI displays, Wayland compositors, Windows or macOS file managers, save choosers or overwrite confirmation. For manual acceptance, also check Shift drop placement, multi-part selection/cancel, optional project map changes and all three export entry points in [MIDI files](../user/midi-files.md).

## Audio import and waveform refresh

On a private Linux/X11 display at 1600×1000 and 100% scale:

```bash
xvfb-run -a -s '-screen 0 1600x1000x24' sh -c 'python3 tools/native-audio-import-regression.py --display "$DISPLAY" --output /path/to/new-evidence-directory'
```

Requires the native cursor fixture dependencies above, FFmpeg, Pillow and a running PipeWire server (`pw-cli`, `pw-dump`, `pw-record`). The isolated MCP fixture generates mono CBR MP3, stereo VBR MP3, 48 kHz stereo CBR MP3 and a WAV control, drags each onto a Wave track, and checks clip type, duration, placement and actual source/playback paths. Actual desktop captures verify that asynchronous waveform loading repaints without further input; debug screenshots would themselves repaint and mask this bug. The fixture routes NextStudio to its own temporary virtual sink, starts real transport playback, records the device output and requires both non-silent samples and the generated 440 Hz tone. Decoding a proxy alone is not evidence of successful playback. No system default is explicitly changed and the application is not routed to speakers.

The broken-cache case pre-seeds an unreadable WAV proxy before importing a valid MP3. It checks audible preview, direct arrangement playback despite that cache entry, and actual playback after saving/reopening a legacy project with `proxyAllowed=1`. `--broken-proxy-only` runs just this scenario. `ClipOverwriteCommandTests` also uses the generated MP3 fixture in `App/tests/fixtures/` to verify direct playback configuration, WAV exclusion, legacy migration, persistence and atomic undo/redo.

Evidence includes output recordings, PipeWire graphs, live captures, model snapshots, results and the binary hash. Coverage does not include physical speakers/hardware drivers, Windows/macOS, damaged source MP3s or all encoders; the seeded bad-cache scenario reproduces one concrete failure mechanism, not proof of the cause of every reported silent clip.

## Built-in plugin automation

`PluginAutomationTests` compiles the production Filter, Delay, Chorus, Phaser, Saturation, Peak Limiter, Simple Synth and Arpeggiator implementations. It drives real Tracktion automation curves through `applyToBufferWithAutomation()` without dispatching UI messages, comparing their audio samples or generated MIDI events to a manually scheduled reference in a separate edit. An unchanged third plugin proves each fixture actually exercises an audible/MIDI-visible parameter effect; reference writes cannot contaminate the automated edit's Undo history.

The cases exercise every parameter in these eight plugins, including conditional delay modes/sync, synth voice/glide/oscillator settings and octave changes with continuously held Arpeggiator notes. They cover return-to-base transitions, 44.1/48 kHz, different block sizes, mono/stereo effects, active-buffer offsets, finite output, offline-render and playing contexts, and Undo isolation. XML round trips preserve parameter IDs/values and curve points; preset restoration, reset and existing effect/instrument bypass behavior are checked separately. Random synthesis/pattern modes are not sample-identical fixtures. The matrix tests selected transitions, not every possible value/combination. It does not certify full-project export, hardware audio, native UI automation gestures, all platform builds, or end-to-end host MIDI timestamp handling.

```bash
BUILD_JOBS=12 ./build.sh rd
ctest --test-dir autobuild/RelWithDebInfo -R '^PluginAutomation$' --output-on-failure
```

Use an available display or a private Xvfb display on headless Linux. The [state/event reference](../architecture/state-and-events.md#built-in-plugin-automation) owns the parameter-source/thread contract.

### Native playback and project export

For an application-level check using the MCP server, real device output and the Render panel:

```bash
xvfb-run -a -s '-screen 0 1600x1000x24' \
  python3 tools/native-plugin-automation-regression.py \
  --output /path/to/new/automation-evidence
```

Requires the native cursor fixture dependencies, FFmpeg, Pillow and a running PipeWire server (`pw-cli`, `pw-dump`, `pw-record`). `--binary`, `--display`, `--delay` and `--only` (a tested plugin type ID) are supported. The output directory must not already exist. The fixture creates its own temporary output sink without changing the system default or routing audio to speakers, starts a fresh MCP workspace for each plugin, and saves a real MIDI project. It writes controlled plugin/automation variants only into that sandbox and reopens them through Projects, explicitly discarding only previous disposable fixture changes when prompted. Plugin editors remain closed.

One representative parameter per plugin runs through initial → changed → initial values over eight seconds: Filter Frequency (200 → 8000 → 200 Hz), Delay/Chorus/Phaser Mix, Saturation Drive, Limiter Ceiling, Synth Level and Arpeggiator Rate. The test records the actual PipeWire sink during MCP Play/Stop, exports the automated project through the real Render panel, then opens and exports fixed-initial and fixed-changed reference projects. Away from transitions, the seven audio-plugin exports must match the appropriate reference with under 2% normalized RMS sample error. References must differ by over 10%, preventing a silent/no-op fixture from passing; the limiter fixture includes input gain to ensure the ceiling actually limits the signal. Recorded playback and export full-band window RMS must agree within 12%. An additional waveform comparison applies the same five-sample moving average to both signals to reduce near-Nyquist resampler differences, fits a single capture latency from the initial unautomated window, then requires under 15% normalized error in every window without refitting. Signal onset is detected at 5 ms resolution, and the latency fit is bounded to ±10 ms around it. These checks do not claim bit-identical device delivery.

Controlled Chorus/Phaser fixtures use zero modulation depth for repeatable reference phases; the console suite covers their modulation parameters. Arpeggiator uses a single held pitch and checks actual audio-burst counts against the fixed-rate exports in each window, allowing one burst at a window boundary. It requires a clear rate difference between the two references and matching playback/export counts and levels. Phase-identical Arpeggiator exports are deliberately not required by this rate-only fixture; exact plugin event timing and velocity have separate regression coverage below. Evidence retains the binary hash, project variants, loaded automation-point dumps, actual recordings, three WAV exports per plugin, screenshots, PipeWire graph and numeric comparisons. Every requested case must pass. No application code or debug command is added by this fixture.

This covers these Linux/X11 workflows and representative playback/export settings, not physical speakers/hardware drivers, every parameter combination, native drawing of automation curves, Windows/macOS, or the host automation-sub-block MIDI timing limitation described below. For manual acceptance, also draw automation through the UI, save/reopen ordinary projects and listen for artifacts.

## Arpeggiator event timing and velocity

CTest `Arpeggiator` runs `PluginAutomationTests --arpeggiator`, compiling [ArpeggiatorTests.cpp](../../App/tests/ArpeggiatorTests.cpp) against the actual plugin, not a copied scheduler. Explicit event expectations cover short notes held only within one block, future input, release offsets, same-time note-off/retrigger/grid ordering, several gate endings per block, half-open boundaries, source velocity including overlapping octave pitches, velocity updates, all modes, upper MIDI limits, stopped audition, transport stop, reset/panic, the host all-notes-off flag, MIDI offsets and controller passthrough. The tempo-change case includes explicit expected timestamps. A block-size/sample-rate matrix checks identical events in playback/rendering contexts and unchanged Undo history. The existing `PluginAutomation` suite separately drives parameter automation and serialization.

```bash
BUILD_JOBS=12 ./build.sh rd
ctest --test-dir autobuild/RelWithDebInfo -R '^(Arpeggiator|PluginAutomation)$' --output-on-failure
```

For actual application output, using the same private-display/PipeWire prerequisites as the plugin automation fixture:

```bash
xvfb-run -a -s '-screen 0 1600x1000x24' \
  python3 tools/native-arpeggiator-regression.py \
  --output /path/to/new/arpeggiator-evidence
```

The fixture records device output, exports through the Render panel, and exports an independent explicit-note reference with Arpeggiator bypassed. Short input intervals straddle known grid steps; additional intervals just after a step must remain silent. A sustained chord exercises distinct source velocities and their octave transpositions. Every expected pulse must be audible with the appropriate level (export within 20%, recorded output within 30% of reference RMS), and every early-pulse window must remain below 0.001 RMS. Five-millisecond RMS envelopes must match the reference within 15% normalized error for export and 25% for device output. Only one constant capture latency, fitted from the first two pulses, is allowed. Project variants, loaded-state dumps, captures, exports, pulse metrics and binary hash are retained in the new output directory. `--binary`, `--display` and `--delay` follow the existing native fixtures. These tolerances allow device resampling and oscillator phase; they are not sample-exact MIDI timestamp assertions.

**Independent host limitation:** when automation activates fine-grain processing, [Tracktion PluginNode](../../modules/tracktion_engine/modules/tracktion_engine/playback/graph/tracktion_PluginNode.cpp) subtracts each sub-block's start from input MIDI timestamps but merges later sub-block output without adding that start back. A downstream instrument can therefore receive early/misordered events despite correct plugin-local scheduling. The native explicit-note comparison deliberately uses fixed plugin parameters to isolate #114/#115 from this host defect. Parameter-automation console tests and the rate-only native automation fixture do not certify that host merge. This batch does not modify third-party engine code or resolve that independent defect. Physical hardware, Windows/macOS, all MIDI controllers and multichannel held-note identity also remain outside this native check.

## MIDI startup routing

`MidiInputRoutingTests` covers clearing and restoring automatic routes against the real engine model, with initial selection already established, optional default-device focus enabled/disabled, manual-route preservation, idempotence and Undo isolation. It does not construct `MainComponent`.

To exercise the actual owner call site on Linux/X11, build RelWithDebInfo and run with GDB (including its Python support), Xvfb and debug symbols matching the source tree:

```bash
xvfb-run -a -s '-screen 0 1600x1000x24' \
  gdb -q -batch -x tools/native-midi-startup-regression.gdb \
  autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio
```

The fixture starts an isolated MCP process, seeds a MIDI track before editor construction, allows the virtual input to become available, consumes the selection notification, and explicitly resets automatic routing. It then resumes the real `setupEdit()` path and requires its synchronous reconciliation to have restored the route before header construction. Without the startup call, the probe would have to repair the route and the test fails. A repeated probe must remain a no-op. Source markers locate the checkpoints; missing symbols, changed markers or a failed fixture precondition are failures, not skipped checks. The process is terminated at the checkpoint; normal settings and recovery files are untouched, but its disposable MCP directory can remain in the system temporary directory.

This deliberately forced ordering is an owner-integration regression, not proof that every normal launch reproduces the timing issue. It does not press performance keys, load an instrument, measure audio output, or certify project recovery or Windows/macOS. Manual acceptance must open/recover an instrument project without first switching tracks, play and release computer-keyboard notes, repeat with Exclusive MIDI Focus on/off, and check project switches and manual MIDI assignments. See [MIDI routing](../architecture/midi-input-routing.md#edit-startup).

## Run all tests

The simplest workflow is:

```bash
./test.sh rd
```

Accepted build types are:

```bash
./test.sh d
./test.sh r
./test.sh rd
```

The script first calls `build.sh` and then runs CTest with failure output enabled.

Parallel build jobs may be customized for the current machine:

```bash
BUILD_JOBS=8 ./test.sh rd
```

## Run CTest directly

After building:

```bash
./build.sh rd
ctest --test-dir autobuild/RelWithDebInfo --output-on-failure
```

Other configurations use their corresponding directory:

```bash
ctest --test-dir autobuild/Debug --output-on-failure
ctest --test-dir autobuild/Release --output-on-failure
```

Useful CTest commands:

```bash
# List tests without running them
ctest --test-dir autobuild/RelWithDebInfo -N

# Run one suite by name
ctest --test-dir autobuild/RelWithDebInfo -R PositionDisplayHelpers --output-on-failure

# Verbose output
ctest --test-dir autobuild/RelWithDebInfo -V

# Repeat until failure when investigating intermittent behavior
ctest --test-dir autobuild/RelWithDebInfo --repeat until-fail:20 --output-on-failure
```

## Timeline grid tests

The two timeline suites exercise the shared [view transform](../components/timeline-view-transform.md). Geometry tests sweep both nearest and conservative-fit policies through every rendered interval transition and the full interactive zoom range at several widths, meters, and raster scales. They also cover fits beyond the interactive upper limit and the extreme subpixel fallback. State regressions cover stale cached contexts on reopening, latest-fit replacement, pan/zoom cancellation, passive resize after a settled fit, and large range/clip fits surviving asynchronous context refresh and restore. State tests compile the production `EditViewState`, not a second copy of its coordinate formulas, and create real Tracktion clips/notes. `ClipFrameDrawingTests` additionally exercises the production outline helper over 960 adjoining-clip cases, comparing interior scanlines against independently derived float edge bands using an explicit software renderer. Bands are rasterized as a union to avoid a separate rectangle fast path's different 8-bit coverage rounding. Native-renderer checks instead verify physical position, thickness and selection colour with bounded tolerances and negative controls; they do not require exact pixel equality across different drawing primitives/renderers. Graphics contexts finish before native image readback. Grid translated-coverage comparisons likewise allow the implemented small channel tolerance. Complete clip body/content/frame compositing, gesture routing, drag previews and hit-testing still need focused runtime validation.

For visual regression checks, capture Song Editor and Piano Roll with snapped starts/ends and unsnapped examples, and record slow pan/zoom sequences. Compare same-rank grid lines rather than differently emphasized beat/bar lines. At fractional UI/display scaling, use a native desktop capture for physical-pixel comparisons; logical-resolution agent screenshots can have a different raster phase. `state-dump` includes `edit.timelines` for checking actual view scales and anchors.

Include exactly adjoining fractional-length clips, not just whole-beat examples: independent rounding of x and width can otherwise escape visual checks. Compare unselected, left-selected, right-selected, and both-selected pairs in the complete application, including a partly offscreen first clip. Preserve selection/geometry across before/after captures and confirm musical clip/note data remain unchanged after slow pan/zoom and UI-scale changes. A float outline removes the separate frame-coordinate rounding; it does not promise constant raw RGB samples across different underlying content/bands or eliminate antialiasing.

## Timeline cursor validation

The working-area contracts belong in [Piano Roll](../components/piano-roll-editor.md#tool-cursor-working-areas) and [Song Editor](../components/song-editor.md#cursor-working-areas-and-stationary-changes). These direct GUI assignments require real OS cursor checks, not a helper reproducing the policy.

NextStudio components request semantic JUCE cursor roles. `NextLookAndFeel::getMouseCursorFor` resolves inheritance, maps every visible standard role to bundled `App/resources/cursors/` artwork at the configured mouse scale, and passes existing custom tool cursors and intentionally hidden cursors through. Native window decorations, system dialogs and third-party plug-in UIs are outside this policy. The 100% working-area fixture checks the native size and hotspots of the normal arrow, range and lasso cursors so an X11 fallback is not accepted as the reference.

`tools/native-cursor-regression.py` contains two maintained Linux/X11 procedures derived from the #90 scripts:

- **Working areas:** 53 cursor comparisons for MIDI tool clip/gap/empty-row/re-entry behavior, Lasso/Range empty space, Song Knife clip/gap and Master. Full musical clip/note records must remain unchanged.
- **Transitions:** 16 stationary Song Range-to-Pointer/Time-Stretch checks over gaps, clip bodies/both edges, selected-range bodies/both edges, and external Master. Toolbar focus/Return changes mode without moving the pointer; native reference cursors are obtained by real hover first.

Prerequisites: Python 3.10+, Node.js, `xdotool`, `libX11.so.6`, `libXfixes.so.3`, and Xvfb (`xvfb-run` also requires `xauth`). Use a **private 1600×1000 X display without window-manager decorations**, with a fresh 100% application/cursor-scale debug sandbox and no other NextStudio instance. The tool fixes window size/position and creates temporary model fixtures; never run it on a normal working desktop/session. Its fixed UI coordinates are an explicit fixture contract. Layout/theme defaults changing may require fixture updates, not cursor-policy changes.

From the repository root, after building:

```bash
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-cursor-regression.py \
  --output "./artifacts/native-cursor-$(date +%Y%m%d-%H%M%S)"
```

`--binary` selects another build, `--suite transitions|working-areas|all` selects scope, `--display` selects an already private display, and `--delay` adjusts event settling on slower machines. The output directory must not exist. It retains results, binary hash, actual XFixes cursor PNG/JSON, model dumps, fixture screenshots and bridge diagnostics; keep relevant results with a retained CI/release artifact when a durable validation snapshot is needed. No Pillow, Python Xlib module, HTTP server or fixed port is required. The private JSON-lines bridge reuses `mcp-client.js`, verifies sandbox settings, runs suites serially and cleans up its own application process.

A nonzero exit indicates failed cursor/model checks or invalid prerequisites/fixture. Reference images must be visible and distinguish tool/body/edge states, preventing an all-normal-cursor fixture from passing. Against the retained pre-correction binary the working-area procedure detects the original 12 failures; the current binary passes. This does not create new cross-platform or fractional-scale certification.

Additional focused manual/runtime checks still cover active drag cursors, release/cancellation, stationary MIDI tool changes and pan, real Draw/Knife/Eraser actions and undo/redo. These are **not** automated by the two maintained suites. Native higher scaling, monitor transitions, other platforms and exhaustive automation/overlay cases require separately scoped runs. The [historical #90 record](../archive/changes/tool-cursor-working-areas.md) preserves the original 100/125% evidence and follow-up limits.

## MIDI secondary-click deletion validation

`PianoRollMouseActions` covers the production dispatch decision without duplicating GUI or model mutation. After building, validate native routing and undo integration with the same isolated 1600×1000 X11/MCP prerequisites as the cursor procedure:

```bash
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-midi-secondary-delete-regression.py \
  --output "./artifacts/midi-secondary-delete-$(date +%Y%m%d-%H%M%S)"
```

The maintained procedure selects two notes, deletes only the hit note in Pointer mode, verifies retained selection, and exercises one-step undo/redo. It then checks that Pointer empty-space right-click preserves model and selection without suppressing the next primary click, that Draw right-click deletes with undo, and that Draw empty-space right-click neither creates nor deletes notes. The procedure uses real native button events and state dumps. `--binary`, `--display`, `--delay`, sandbox safety and the non-existing output-directory requirement follow the cursor procedure. Fixed coordinates assume the default 100% layout/theme. Platform popup gestures on macOS, physical/fractional displays, drag-time secondary-button chords and future context-menu presentation are not certified by this Linux/X11 procedure.

## Editing edge-scroll validation

Use the private X11/MCP prerequisites from the [cursor procedure](#timeline-cursor-validation). The full suite additionally requires Pillow and `xmessage` (`python3-pil` and `x11-utils` on Debian/Ubuntu). Run each maintained case sequentially in its own private 1600x1000 Xvfb display and disposable MCP project:

```bash
for case in song-move song-wave song-copy-group song-move-down song-copy-down \
  song-move-group-down song-lasso song-lasso-down song-lasso-cancel \
  automation-lasso song-cancel song-resize song-delete midi-lasso \
  midi-lasso-down midi-lasso-up midi-cancel velocity-lasso velocity-origin \
  song-follow-page song-follow-continuous midi-follow-continuous \
  song-page-grip song-page-copy-grip song-escape-held wave-escape-held \
  song-release-outside wave-release-outside song-focus-loss wave-focus-loss \
  song-capture-loss wave-capture-loss midi-lasso-focus-loss velocity-lasso-focus-loss; do
  xvfb-run -a --server-args='-screen 0 1600x1000x24' \
    python3 tools/native-edge-scroll-regression.py \
    --case "$case" --output "test-results/edge-scroll-$case" || exit 1
done
```

The fixture checks progression without further pointer motion, real move/copy commits beyond the original viewport, multi-track/group spacing and MIDI content, Wave moves, opposite clip edges and origin limits, quiet-area/release/Escape stopping, late-event rejection, deletion of an active clip source, preview/model isolation, and one-step undo/redo. Selection cases compare actual newly revealed clip/note membership and unchanged musical records; the automation case checks three points on arrival and a newly revealed fourth while the pointer is still held, reverses to include the point at beat zero, and compares curve data. `velocity-origin` checks that the left-edge marker is included. The Follow cases run the transport in the Song Editor and Piano Roll and check that Page/Continuous do not reclaim the view in the quiet area, then verify resumption after a commit or Escape. `song-page-grip` and `song-page-copy-grip` start playback just before a page boundary. They sample the rendered clip header (Pillow, default theme) at a stationary grip after the page turn, then after edge scrolling, and compare its pixel position to the committed clip. `song-escape-held` and `wave-escape-held` press Escape during measured edge scrolling with Continuous Follow and playback active. Before release, they check the painted ghost is gone, view position is stable, and late motion cannot revive it; after release, Follow must resume without committing. The six `release-outside` / `focus-loss` / `capture-loss` cases move the main window, open a separate `xmessage` window, and assert normal captured release/undo versus deactivation or an unmapped source with a lost release (no runaway scroll, stale painted ghost or late edit). `song-wave` compares the rendered track header before, during and after a Wave drag to check that the drag image appears there and disappears on returning to the lane. The `midi-lasso-focus-loss` and `velocity-lasso-focus-loss` cases retain an existing note selection, scroll under a stationary held pointer, focus an external `xmessage` window, and verify scrolling stops, the original selection returns, and late motion/release cannot revive the gesture or edit notes. They start real playback before releasing the held button to verify cancellation releases Follow Playhead, then check a fresh lasso still works. Internal component/peer focus changes are excluded from deactivation by the production focus listener; these two cases do not certify every internal peer transition. Velocity-lane scrolling must not pan the pitch view. Collapsed folder move/copy and shared child-clip edge deltas are additionally covered by `tools/native-folder-collection-regression.py`. Resize is an explicit excluded-gesture check, not a new resizing feature.

State snapshots expose `verticalScroll` and `verticalScale` per timeline as well as horizontal geometry. Coordinate-based selection/keyboard fixtures restore their view through real middle-button pans after completing edge-reaching gestures; they must not assume selection leaves view state unchanged. Continue to run the existing selection, velocity, keyboard and arrangement-drag fixtures. The pre-change binary fails the stationary-scroll assertion for clip movement, arrangement lasso and Piano Roll lasso. Tests do not certify physical/fractional displays, Windows/macOS, native track/component destruction, DSP output or every mixed clip-type/destination combination.

## Selection gesture validation

The [selection contract](../components/selection-gestures.md) owns independent Lasso/TimeRange state, musical anchors, source hit tests, snapshots and cancellation. `SelectionGestureTests` exercises the production geometry/policy helpers and real Tracktion MIDI selection adapter, including deleted/recreated note identity and changed clip sets, plus mouse-down ownership, replay identity and cancellation not consuming a subsequent edit release. Shared-manager tests restore multiple MIDI owners, controller membership and external clips, retain automation proxies, reject deleted point/event-owner and detached clip identities, and check model/undo isolation. Indexed policy tests preserve distinct equal-content/propertyless identities, rebuild after property-storage changes, and print 2,000/20,000-identical-content-object update timings without machine-dependent pass thresholds. It is not a substitute for mouse dispatch or rendered selection checks.

After building, use the same private X11/MCP prerequisites and undecorated 1600×1000, 100%-scale fixture as the cursor procedure:

```bash
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-selection-regression.py \
  --output "./artifacts/selection-$(date +%Y%m%d-%H%M%S)"
```

The maintained procedure verifies MIDI Pointer down-anchor preservation, lasso expand/shrink, Shift addition, Ctrl toggling, Escape/restoration/late events, a new MIDI press without tool reset after cancellation, independent MIDI Range, stationary-pointer zoom, arrangement object/range separation, and automation selection with the same snapshot policies. Shift/Ctrl are pressed and released after drag initiation without pointer movement in all three sources. Cross-editor Lasso/Range cancellation compares the complete shared selection before/after, including automation proxy restoration after asynchronous cleanup. It creates its automation lane/points through the real control/menu and mouse handlers, not through a second selector. Musical note/clip records and automation-point summaries must remain unchanged during selection. State dumps include MIDI membership and automation selection count; screenshots cover rectangle/range appearance. Retain relevant output as CI/release evidence when needed; local output alone is not durable certification.

`--binary`, `--display` and `--delay` control the isolated fixture. The output directory must not exist. The procedure imports the existing cursor test's maintained session/bridge and inherits its dependency and safety checks. Fixed UI coordinates depend on default layout/theme; fixture changes must be reviewed, not treated as selection-policy changes.

Separately validate active tool/track changes, source deletion/reordering, multiple automation lanes, vertical pan and fractional UI/display scaling. Native tests do not inject superseded-source mouse events directly into the production viewport; helper tests and explicit press-ownership dispatch guards cover that rejection contract. Unit/model coverage checks some of these identities/projections but does not prove full native routing. Other native platforms and physical displays require scoped runs.

### Velocity-lane source (#84)

```bash
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-velocity-selection-regression.py \
  --output "./artifacts/velocity-selection-$(date +%Y%m%d-%H%M%S)"
```

The same isolated session supports `--binary`, `--display` and `--delay`. Checks cover lane expansion/shrinking, live Shift/Ctrl transitions, toggling an initially selected note, Escape/shared restoration and late events, a subsequent press, reverse Pointer selection, head-versus-stem hits, explicit Lasso on a head, stationary-pointer zoom and unchanged complete musical records during selection. Subsequent selected-group and unselected-single-marker drags compare actual model changes and selection membership. Note-field text typed without Enter must commit to the original selection before Pointer/Lasso lane presses; complete model comparisons cover delayed callback idempotence, one-step undo/redo, retention after lasso cancellation, invalid-focus rejection, text Escape and marker hit/drag origins after completion. The pre-correction binary fails at `property-pointer-focus-commit`. Marker click checks cover deferred release, replace/add/toggle (including selected/empty membership), unchanged right clicks and complete musical-model isolation; the pre-click-fix binary fails at `marker-click-replace`. Existing group/single-drag checks must continue to pass. Screenshots record the lane rectangle and persistent selected-head outline; these are visual evidence, not automated pixel assertions. Unit tests additionally cover velocity projection at small/zero and multiple lane heights. Physical/fractional displays, other platforms, active source deletion and multi-clip combinations still need scoped native runs.

### Piano-key selection after note selection

```bash
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-keyboard-selection-regression.py \
  --output "./artifacts/keyboard-selection-$(date +%Y%m%d-%H%M%S)"
```

The same isolated session checks exact note identities after grid/velocity lassos, Range, empty membership and an unmatched pitch; repeated piano-key clicks and Shift pitch addition/removal must work without reselecting arrangement clips. An unrelated sibling is excluded until explicitly selected. Single- and multi-clip targets update on real arrangement clicks and survive subsequent note selection. Complete musical records remain unchanged. The delivered pre-fix binary fails at `keyboard-after-grid-lasso`. `SelectionGestureTests` additionally validates retained clip scope, explicit replacement, duplicate filtering, deleted/recreated identity rejection, track-scope filtering, teardown and model/undo isolation. Native clip deletion/track teardown, audio audition, physical/fractional displays and other platforms are not certified by this procedure.

## Song Editor canvas/playhead validation

Use the same private X11/MCP prerequisites and undecorated 1600×1000,
100%-scale fixture as the cursor procedure:

```bash
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-song-playhead-regression.py \
  --output "./artifacts/song-playhead-$(date +%Y%m%d-%H%M%S)"
```

The procedure sets a nonzero position through the real ruler, splits a native
double-click into first release/second press/second release, and asserts that
none seeks the transport. A clip must already exist on the second press, with
one-step insertion undo/redo and unchanged original clip data. It also checks
clip selection, empty MIDI/audio/background/Master clicks, Pointer/Lasso/Range/
Knife/Stretch clicks, lasso/range drags and middle-button view panning without
transport or musical-model changes; ruler positioning must still work afterward.
The pre-fix build fails at `double-first-release-no-seek` (4 s jumps to 12 s).
Results retain the binary hash, assertions, screenshots and state dumps.

`--binary`, `--display` and the non-existing output directory follow the cursor
procedure. Keep the default short `--delay` (0.08 s) so the split presses remain
inside JUCE's double-click timeout. Run the existing selection and arrangement
drag procedures separately to validate their model/commit behavior. Active
playback, physical/fractional displays and Windows/macOS need separate coverage.

## Arrangement drag commit validation

Selection tests do not certify the subsequent move/copy commit. `tools/native-arrangement-drag-regression.py` uses the same private X11/MCP fixture and prerequisites as the cursor procedure. Run native sessions sequentially, with no competing NextStudio instance.

```bash
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-arrangement-drag-regression.py \
  --output "./artifacts/drag-clean-$(date +%Y%m%d-%H%M%S)"
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-arrangement-drag-regression.py --existing-overlaps \
  --output "./artifacts/drag-overlaps-$(date +%Y%m%d-%H%M%S)"
```

Both variants expect committed clip/range moves and copies, stable MIDI contents and untouched legacy material. Checks use actual post-release model dumps, not just visible previews. The default variant uses clean tracks. The default variant also cancels a lasso before clip editing and cancels a replacement range before editing the restored interval. The second variant is a separate legacy-data diagnostic: it seeds an unrelated overlapping pair through the engine fixture helper to represent existing/imported project state. It still returns failure under the unchanged [global overwrite contract](../architecture/clip-overwrite-command.md). That diagnostic is not an established reproduction of the maintainer's universal drag regression and does not authorize changing the overwrite policy. Do not treat it as passing acceptance.

`--binary`, `--display`, `--delay` and the non-existing output directory follow the cursor procedure. Fixed coordinates assume default 100% layout/theme. Audio, vertical/group dragging, physical displays, native fractional scaling and Windows/macOS require separate scoped coverage.

## Clip context menu, Wave export and Drum Sampler drop validation

`ClipContextActionsTests` covers trimmed/non-empty rename validation and undo/redo, clicked-only deletion with automation removal and one-step undo, exact clip/range/track render-plan isolation, detached-clip rejection, and session-only Wave save-directory state. Run it from the repository root after the RelWithDebInfo build:

```bash
ctest --test-dir autobuild/RelWithDebInfo -R '^ClipContextActions$' --output-on-failure
```

The model test does not exercise JUCE popup/focus handling, actual audio rendering or new-track insertion. Use the private 1600x1000 X11/MCP fixture and real pointer input for those behaviors, target enter/exit ordering, nested render callbacks and drag-image visibility.

1. Create one MIDI track and one audio track with `ensure-track`. Insert the built-in Sampler on the MIDI track through the Instruments browser.
2. Add a bundled sample from the Samples browser to the audio track so it becomes a Wave clip. Select the audio track and show Mixer; repeat the focused run with a selected MIDI clip and MIDI Editor visible.
3. Press the Wave clip body. Before crossing the drag threshold, the old Lower Zone owner must remain. While moving inside arrangement lanes, only the arrangement preview should be visible; the additional JUCE drag snapshot should appear after leaving the lanes.
4. Hover the sampler track header. `state-dump` must report that track selected and `lowerRangeView: pluginRack`; the sampler must be visible for both Mixer and MIDI Editor starting cases.
5. Drop on a pad other than the initially selected pad. After event settling, capture a screenshot and state dump. The source clip ID/start/length must be unchanged, the sampler track must be the sole selected track, no clip may remain selected, and the destination pad must show the rendered sample name with selected styling while the former pad is unselected. The process must remain alive.
6. Repeat the pad hover, press Escape before release, then release the mouse. No WAV may be created, no pad may load and the source clip position must remain unchanged.
7. Right-click a Wave clip body, use **Save As...**, and verify a readable non-empty `.wav`; when overwriting, a failed/cancelled render must leave the previous destination intact. Choose a directory other than Samples, open **Save As...** on another Wave clip and confirm that the chooser starts in the previously chosen directory. Restart the application and confirm that the chooser returns to Samples. Right-click a fade handle separately and confirm it still opens the fade-curve menu.
8. Open **Rename Clip...** on both Wave and MIDI clips. Without clicking the field, type a replacement name and press Enter; the selected original name must be replaced. Verify one-step undo/redo and confirm that an empty trimmed name does not change the clip.
9. Use **Render to New Track** on isolated Wave and MIDI clips. Each result must be one Wave clip on a new audio track at the source start and cover the clicked clip's visible range; the source clip and unrelated overlapping clips must remain unchanged. Include a processed MIDI track and confirm that its audible instrument/effect output is rendered. Undo behavior for the inserted track follows the existing render workflow and is not newly certified by this context-menu check.
10. With several clips selected, right-click a different clip and choose **Delete Clip**. Only the clicked clip and automation in its range may be removed; one-step undo must restore them. The prior multi-selection must not cause additional clips to be deleted.

A focused Linux run completed during the Wave-drag implementation covered Mixer-to-Plugins, MIDI-Editor-to-Plugins, header hover, non-default pad selection, immediate pad-label refresh, unchanged source clip, Escape before release and post-drop/post-cancel process survival. It also confirmed that the active/persisted lower-range track is the sampler track after a successful hover/drop. Its temporary artifacts are not durable repository evidence. Other platforms, long renders, forced render/replacement failure, external plug-ins and multi-clip/group drags remain outside that run.

## Live MIDI input and key lighting

Current contracts: [Computer MIDI keyboard](../components/computer-midi-keyboard.md), [MIDI routing](../architecture/midi-input-routing.md), and [Piano Roll lighting](../components/piano-roll-editor.md#live-midi-key-lighting). Use an isolated project/settings environment and record platform, input/device, displayed track and mapping.

1. Route physical/virtual input to the displayed track; hold/release one and several notes and confirm the expected keys light/clear.
2. Route input to another track and confirm the displayed keyboard does not react.
3. Rapidly drag across the visible keyboard, then release; no released key should remain lit.
4. Verify computer primary keys, configured upper-C alias, key repeat and multi-key passages, including focus leaving main/plugin roots and track/edit changes.
5. Enter/leave the project/setup lock with notes held and verify note release/current-state rebinding, not an old device reference.
6. Change theme and confirm active white/black keys use the current PrimeColour variants.
7. Clear/switch track and close the application/plugin window while input/audition is active; check cleanup without stuck notes or stale callbacks.

Lighting is binary routed **live input**, not velocity brightness or arrangement-playback visualization. Dispatcher note-offs-last is a batching policy, not reconstructed original event order. Layout/routing unit tests do not replace this native/device checklist. These are recommended checks, not a newly completed runtime run for the documentation migration.

## MIDI note-audition validation

Use a MIDI track with an audible instrument and a clip open in the Piano Roll:

1. Confirm the music-note-and-pencil toggle defaults to enabled, survives an application restart, and can be changed while no track is displayed.
2. In Draw, press and hold on the grid: the fixed pitch must sound until release while horizontal dragging changes only the provisional duration. Repeat with clips assigned to MIDI channels 1, 2 and 16.
3. Cancel an active Draw with Escape and by changing tools; switch/clear the track and close the editor while auditioning. No guide note may remain active on any tested MIDI channel.
4. With Pointer, double-click empty clip space and confirm one brief audition; move notes vertically and confirm changed pitches are auditioned. Include a multi-selection spanning clips with different MIDI channels and verify every preview pitch receives its matching note-off.
5. Disable the toggle and repeat Draw, double-click insertion and Pointer movement. Editing and undo behavior must remain unchanged and silent; piano-key clicking/dragging must remain audible.

`DebugSettingsIsolationTests` covers default and persisted toggle state. Guide-note audio routing, duration and native mouse/tool teardown require this focused runtime check.

## Documentation checks

```bash
python3 -m unittest discover -s tools/tests -p 'test_check_docs.py'
python3 tools/check-docs.py
```

These standard-library checks need no application build. They validate local file links, supported heading anchors, reference links and current index coverage; they do not fetch external URLs or treat historical/redirect pages as current entries. Fenced/indented examples and inline code are excluded from link checks. See [Contributing](contributing.md#documentation-only-changes-and-development-tools) for prerequisites/CI and the [maintenance schema](documentation-policy.md#7-responsibility-and-review-checklist) for manual review.

## MCP agent-control tests

`McpServerTests` compiles the same MCP state machine, tool registry and controller used by the application. It checks that invalid JSON cannot invoke a tool and an incomplete `clientInfo` does not prevent a corrected initialize request. It also covers initialization ordering, tool discovery, typed structured results, state and image content, schema failures, JSON-RPC errors, project-workflow blocking and cancellation of queued requests. Invalid request IDs must return `-32600` without invoking the host; string/integer-valued IDs retain their value. The production parser shares strict envelope validation with cancellation and queue-overflow handling. Tests also reject numeric JSON-RPC versions and request IDs on notification methods before any host access, and verify tool idempotency annotations. The focused controller, PNG writer, state-filter and settings-isolation tests retain fake-host validation, invalid images, encode/decode dimensions, unopenable output and disposable settings paths.

Full process behavior is covered by `tools/mcp-client.js` through the pinned official MCP SDK. The maintained `mcp-process-transport.js` owns the child explicitly using Node APIs and public SDK framing helpers; `smoke-protocol` independently uses the unmodified official SDK stdio transport. Editing checks assert real model IDs, counts, selection, note velocity, parameter bounds and a native-range parameter mutation. Other modes cover lifecycle, errors, structured state, image content, settings isolation and EOF/quit cleanup.

`node --test tools/tests/mcp-client.test.js` checks real fixture children, including duplicate starts during handshake, use and shutdown, reuse after stop, early exit, handshake timeout, spawn failure, malformed/oversized frames, fragmented UTF-8, write-after-close rejection, EOF, forced/graceful shutdown and exit-wait cleanup. Each worker has an outer process deadline so a leaked timer fails rather than hanging the test runner.

`xvfb-run -a python3 tools/tests/mcp-stdio-regression.py` checks the real application's valid/invalid IDs, confirms rejected mutations leave the track snapshot unchanged, and requires a rejected second-instance client to terminate while preserving the original session. It compares both application and engine settings in empty and pre-populated throwaway profiles after quit and EOF.

`xvfb-run -a python3 tools/tests/mcp-transport-regression.py` separately covers malformed envelopes, notification IDs, annotations, stalled-reader EOF/quit, broken output pipes, input/output overload, oversized input and queued cancellation. Its atomic input batch is admitted before message-thread dispatch, allowing cancellation to be checked without blocking the GUI. Every case verifies real process exit, sandbox removal and an unchanged seeded normal profile. Both Python regressions run actual Linux processes on an isolated display; they do not certify Windows/macOS pipe behavior. SDK smokes wait for child closure and sandbox removal; the maintained transport also checks successful exit status. Forced termination is failure cleanup, not evidence of correct application cleanup.

Native Python fixtures consume MCP booleans directly; string comparisons are not a compatibility layer. See [Native MCP agent control](../agent-debug.md) for commands, transport bounds and CI distribution.

## Clip overwrite tests

`ClipOverwriteCommandTests` creates real Tracktion edits and verifies selective
victim splitting, move identity, copy-on-self, block and cross-track moves,
multiple removal masks, winner validation, selection, and atomic undo/redo.
It also covers audio fades/takes/clip plug-ins, horizontal and vertical
automation, resize/time-stretch placement finalisation, multi-track time ranges,
commit rollback, frozen/bounds/duplicate-source validation, grouped copies,
arrangement recording policy, and a 200-clip bulk regression.

## Position display tests

`NextStudioTests` compiles:

- `App/src/PositionDisplayHelpers.cpp`;
- `App/tests/PositionDisplayTests.cpp`.

It links only the JUCE core and Tracktion core dependencies required by those helpers.

Current coverage includes:

- strict integer parsing, including overflow and trailing characters;
- strict finite floating-point parsing;
- BPM formatting;
- time-signature formatting and parsing;
- time display formatting;
- bars/beats/ticks parsing and formatting;
- abbreviated bars/beats input;
- invalid bars/beats/ticks component counts and ranges;
- clock-time parsing variants and invalid ranges;
- negative-time parsing and clamping;
- denominator index helpers.

The suite uses a small local `REQUIRE`/`REQUIRE_EQ` harness and returns a non-zero process status when failures occur.

## Project lifecycle tests

`ProjectLifecycleTests` compiles:

- `App/src/ProjectLifecycle.cpp`;
- `App/tests/ProjectLifecycleTests.cpp`.

It links JUCE core and data structures.

Current coverage includes:

- `.tracktionedit` normalization, repeated extension handling and case-insensitive recognition;
- exact existing-path preservation for direct Save and canonical new targets;
- project name/target validation and directory/persistent-file browser filtering;
- distinction between persistent and recovery files;
- save-target selection for Save and Save As;
- exact property rollback, including missing properties, duplicate captures and successful dismissal;
- inspection of missing, unsupported, empty, corrupt, and wrong-root files;
- acceptance of XML and binary `EDIT` state;
- context-sensitive acceptance of `.nextTemp` recovery files.

Temporary test files are created in a unique child of JUCE's temporary directory and removed by RAII cleanup. Typed pending-operation, Save/Discard/Cancel, failed-write continuation cleanup and deferred-execution guards belong to `ProjectWorkflowTests`, not the removed project-request adapter. Neither suite instantiates the complete sidebar/editor replacement path.

## Track Chain appearance

Use a private 1600×1000 X11 display with the native cursor fixture prerequisites above, plus Python Pillow:

```bash
xvfb-run -a -s '-screen 0 1600x1000x24' \
  python3 tools/native-plugin-chain-appearance-regression.py \
  --output /path/to/new/plugin-chain-evidence
```

The fixture creates an isolated MCP project with a MIDI note and inserts Delay and Volume/Pan through real browser drags. It switches Dark → Light → a sandbox-only red/yellow-green diagnostic theme with a separate blue border → Dark, sampling the real application's opaque container, all three rack sections, card/list/preset surfaces and rendered list text/icons. Section, card and list-row borders must match `BorderColour`; straight one-pixel paths allow half-pixel coverage and raster rounding. No component-specific brightness or contrast threshold substitutes for the theme. Expanded panels exercise horizontal scrolling; real eye clicks, undo/redo and header double-clicks exercise bypass and card collapse. State dumps check that clips, notes, plugin IDs, enabled states, parameters and automation remain unchanged after each restored workflow. It then inserts Simple Synth to check Main editor ground plus Secondary oscillator/preset groups, and adds/selects LFO, Step and Random modifiers to capture their editor grounds and existing group surfaces in Dark and Light. A native editor sweep inserts each built-in browser effect, SoundFont Player and Sampler on separate MIDI tracks, checks the concrete editor ground in Dark/Light and compares plugin/clip/note data across the theme switch. It does not infer every graph/control's correctness from that ground sample. Finally a real 2000-pixel-wide two-Filter scene exposes both cards with expanded panels; Dark, Light and diagnostic samples assert Main container → Secondary section → Main plugin → Secondary inner group and the theme border, with unretouched screenshots.

`--binary` selects an existing build, `--display` an already private display and `--delay` event settling. The output directory must not exist. Evidence includes the binary hash, assertion results, state dumps and screenshots; visually inspect the images as well as the pixel assertions. An uncorrected binary fails the opaque-ground, section/preset/list-surface, theme-border and Light list-text checks. The section and theme-border assertions also reject the intermediate rendering that left sections on the container background and derived borders from text. Editor-ground/group assertions reject the intermediate all-Secondary card rendering. Colours are read from the built-in theme files rather than duplicating the production paint implementation.

This is a fixed 100%-scale Linux/X11 fixture, not a whole-image baseline, accessibility certification, repaint benchmark or audio test. It does not certify every control/graph state, external plug-in parameter editors or native plugin windows, modulation-assignment editing, preset save/load, arbitrary custom themes, native Wayland, fractional scaling or other platforms. No normal user settings/projects are modified. The [component reference](../components/plugin-chain-view.md#surface-rendering) owns the local colour-role contract.

## Header Quit controls

`HeaderPresentationTests` exercises the production Header layout across widths/heights, including the rightmost Quit slot, separation from Undo/Redo, non-overlapping bounds and the unchanged centered position display. `ProjectWorkflowTests` covers typed Quit intents, Save-As continuation, cancellation, discard and failed-save cleanup, but does not itself instantiate the Header or command manager.

For real button and keyboard dispatch, use the private 1600×1000 Linux/X11 fixture and prerequisites from the cursor procedure:

```bash
xvfb-run -a -s '-screen 0 1600x1000x24' \
  python3 tools/native-quit-regression.py \
  --output /path/to/new/quit-evidence
```

For both Header clicks and `Ctrl+Q`, the fixture checks dirty-project confirmation, Back without changing the musical model, an interaction overlay that blocks further Header clicks, cancelled Save As and a later standalone save that cannot revive Quit, explicit discard without writing new changes, successful Save & Continue before actual process exit, deterministic failed direct save and a safe retry, and immediate clean-project exit. The dirty/Back checks include 1600-, 1200- and 900-pixel windows; screenshots also retain Dark/Light button and tooltip appearance for visual review, not pixel-baseline assertions. `--binary`, `--display`, `--delay` and the new output directory follow the cursor fixture.

Only the fresh MCP sandbox is modified. Its Projects folder is redirected by a symlink into the new evidence directory, allowing real saved XML to be checked after application cleanup. The failure case temporarily replaces only a sandbox save target with a directory and restores it in `finally`. Evidence includes the tested binary hash, complete model dumps, screenshots, preserved project XML and process-exit checks. The test uses actual UI actions, never the MCP client's forced process termination, to establish successful application exit. Native Hyprland/Wayland, Windows/macOS, physical/fractional displays, separately focused plugin windows and setup/recovery UI are not certified by this Linux run; the existing lifecycle/controller regressions cover their shared model contracts.

## Save feedback validation

The [project lifecycle](../architecture/project-lifecycle.md#saving-and-save-as) owns the save-success routing and transient state; the [header reference](../ui/header-bar.md#project-and-save-information) describes user-visible behavior. `HeaderPresentationTests` calls the production state/layout helpers with explicit time values, including repeated blocking/unblocking, clearing pending feedback before replacement, late expiry and narrow/zero bounds. It also checks full, compact and minimal position-display modes at the effective header widths left by expanded sidebars, including persistent status space and position/time priority. It does not instantiate the complete header or prove GUI dispatch.

After building, use the same private 1600×1000 X11/MCP fixture and prerequisites as the cursor procedure, **plus Python Pillow**:

```bash
xvfb-run -a --server-args='-screen 0 1600x1000x24' \
  python3 tools/native-save-feedback-regression.py \
  --output "./artifacts/save-feedback-$(date +%Y%m%d-%H%M%S)"
```

The maintained procedure checks actual first Save, keyboard/sidebar Save and explicit Save As, three-second disappearance, repeated-save lifetime restart, cancellation, a deterministic failed direct-save target and retry, another browser/collapsed sidebar, 1200-pixel compact and 900-pixel minimal windows, long names, New-project clearing and completed silent recovery autosave. A real shortcut remains active during feedback, and complete musical track/clip/note records remain unchanged across saves. PNG comparisons use fixed information-section crops comparing transient and stable save states in the same isolated session; screenshots retain full layout/error evidence. The failure fixture temporarily replaces only a sandbox target with a directory and restores the file in `finally`. Never use this tool against a normal project/session. `--binary`, `--display`, `--delay` and a non-existing output directory follow the cursor procedure. Results include the binary hash and copied screenshots/model dumps; retain relevant evidence with a CI/release artifact when needed.

Default-theme/Linux/X11 routing and this fixture do not certify Windows/macOS, physical/fractional display scaling, all themes, recording-related internal writes, or complete Save & Continue/load/quit orchestration. Unit state tests cover deferred activation/clearing; broader workflow tests cover continuation guards. Keep these limits distinct from UI acceptance.

## Audio clip gain

On a private Linux/X11 display at 1600×1000 and 100% scale, run from the repository root:

```bash
DISPLAY=:97 python3 tools/native-clip-gain-regression.py --output /path/to/new/gain-evidence
```

The display must already exist; use a private Xvfb instance, not a normal user session. Dependencies and fixture setup follow the native cursor procedure above. `--binary`, `--display`, `--delay` and a non-existing `--output` directory are supported. The script replaces only a bundled sample inside the fresh MCP workspace with a generated eight-second sine wave and inserts it through the real Sample Browser. It checks circle dragging at the default track height, circle/line/corner/header cursor separation, live gain, single-step undo/redo, Escape and canceled release, double-click reset, numeric validation, field wheel/drag, selection cancellation, audio groups, undo during a drag, project-workflow cancellation and mixed MIDI/audio selection. JSON state dumps, screenshots and results identify the tested binary hash. The console suite separately checks persistence by reloading serialized Engine state.

This is not physical audio-output validation or Windows/macOS/fractional-native-renderer coverage. Also inspect narrow-window layouts and listen during playback before release acceptance. [ClipPropertiesBar](../components/clip-properties-bar.md#audio-clip-gain) owns the gain contract.

## Numeric property-field validation

[Property-field input](../components/property-field-input.md) owns formats and shared interaction rules; [NotePropertiesBar](../components/note-properties-bar.md) and [ClipPropertiesBar](../components/clip-properties-bar.md) own distinct planners/commit routing.

`PositionDisplayTests` tests shared production conversion/parsing helpers. `TimelineSnappingTests` tests the shared queued JUCE TextEditor completion path. Neither directly exercises every local note/clip duration/pitch parser, full bar focus handler or owner-installed model commit. Source inspection found the documented pitch-name/display octave mismatch; it was not fixed or certified by a new full-component runtime test in this migration.

For numeric changes, cover absolute/relative and mixed selection, zero/invalid/overflow input, clip offsets and tempo changes, focus-loss/Tab order, preview without model mutation, all-group rejection, scrub no-op, overlap/recreation/selection and one-step undo/redo. Recommend tests against production code, not copied parser/formula implementations.

## MidiNoteOverlap tests

`MidiNoteOverlapTests` compiles:

- `App/src/MidiNoteOverlap.cpp`;
- `App/tests/MidiNoteOverlapTests.cpp`.

The helper is pure (no Tracktion or JUCE dependency), so the executable links only JUCE core.

Current coverage includes:

- no intersection and touching boundaries;
- clear range fully containing the note;
- exact equality between note and clear range;
- splitting a note into two pieces;
- trimming the note end and note start;
- regression coverage that an inserted range wins against an overlapping right-hand note;
- multiple clear ranges producing multiple pieces;
- overlapping and adjacent clear ranges;
- clear ranges outside the note;
- sub-epsilon pieces being dropped;
- empty note and empty clear inputs;
- full coverage by several clear ranges;
- unsorted clear ranges.

This is the planning layer behind `MidiViewport::cleanUnderNoteRanges()`. The mutation layer (applying the plan to real `MidiClip`/`MidiNote` objects) is not exercised by this suite.

## MidiPendingPaste tests

`MidiPendingPasteTests` compiles:

- `App/src/MidiPendingPaste.cpp`;
- `App/tests/MidiPendingPasteTests.cpp`.

Current coverage includes:

- inactive commands producing no resolution;
- deselect without movement cancelling the preview;
- deselect after movement committing accumulated offsets;
- `Enter` committing positively with zero offset;
- `Enter` committing accumulated beat/pitch movement;
- `Escape` cancelling after movement;
- zero nudges not marking the state as moved;
- repeated `begin()` resetting previous offsets;
- moving away and back to the origin still counting as a positive edit.

This suite exercises the pure pending-paste state machine. Clipboard capture, preview rendering, clip resolution, destination cleanup, note creation, command routing, and undo integration remain covered by application compilation and focused manual testing.

## What is not covered yet

The C++ suites and limited native procedures above do not fully certify:

- complete GUI layout and mouse/keyboard interaction;
- full application-level project replacement;
- asynchronous autosave worker timing;
- audio-device configuration;
- real-time DSP behavior;
- external plug-in scanning and native editor windows;
- arrangement tools and Piano Roll tool gestures;
- complete `NotePropertiesBar` / `ClipPropertiesBar` parsing, planning and owner-installed model application;
- platform packaging.

These areas currently depend on compilation, manual testing, and runtime assertions. This is a coverage gap, not an indication that the behavior is unimportant.

## Choosing what to test

Prefer extracting deterministic logic into a helper when it can be tested without a GUI, audio device, or full engine. Good candidates include:

- string parsing and formatting;
- range and coordinate calculations;
- validation matrices;
- file-type and request-state rules;
- conversion between persistent representations;
- ordering and filtering;
- transaction-planning logic that can be separated from mutation.

Avoid duplicating production behavior inside a test. The test should call the same helper used by the component.

## Adding a test suite

### 1. Create a test source

Place it under `App/tests/`, for example:

```text
App/tests/MyFeatureTests.cpp
```

A console test must return `0` on success and non-zero on failure.

### 2. Isolate production logic

If possible, put non-GUI logic in a small header/source pair under `App/include/` and `App/src/`. Keep dependencies minimal so the test executable does not have to link the complete application.

### 3. Register the executable in CMake

Test sources are listed explicitly in `App/CMakeLists.txt`. A typical pattern is:

```cmake
juce_add_console_app(MyFeatureTests
        PRODUCT_NAME "MyFeatureTests")
juce_generate_juce_header(MyFeatureTests)

target_sources(MyFeatureTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/MyFeature.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/MyFeatureTests.cpp)

target_include_directories(MyFeatureTests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(MyFeatureTests PRIVATE
        juce::juce_core)

add_test(NAME MyFeature COMMAND MyFeatureTests)
```

Add only the libraries actually required by the production helper.

### 4. Reconfigure and run

```bash
./build.sh rd
ctest --test-dir autobuild/RelWithDebInfo -R MyFeature --output-on-failure
```

## Test design guidelines

1. Test valid, boundary, and invalid inputs.
2. Test defaults and abbreviated forms when the UI accepts them.
3. For file tests, use isolated temporary directories and deterministic cleanup.
4. Assert the externally meaningful result, not private implementation details.
5. Include regression cases for every fixed bug that can be represented without excessive infrastructure.
6. Avoid dependence on locale, wall-clock timing, installed plug-ins, or physical audio devices in unit tests.
7. Keep test output concise but include the failed expression and source line.
8. Ensure a failed assertion affects the executable's exit code.
9. Run the test in Debug at least once when Tracktion/JUCE assertions are relevant.
10. Keep tests compatible with Linux, Windows, and macOS CI environments.

## Manual validation checklist

For UI or engine changes without automated coverage, record and execute a focused checklist. Depending on the subsystem, include:

- new project, load, Save, Save As, and cancelled chooser behavior;
- undo/redo boundaries;
- selection changes and object deletion;
- narrow and large window layouts;
- dark and light themes;
- project switch while a child editor is open;
- playback/recording state transitions;
- clean shutdown and crash-recovery behavior;
- Debug build assertions;
- at least one relevant platform-specific path.

For the arrangement overwrite feature, additionally verify mouse-driven move,
Ctrl-copy, resize, time stretch, MIDI double-click creation, audio drag/drop,
time-range duplication, and audio/MIDI recording while playback is active.

For Piano Roll playhead input, click and double-click empty note-grid space with Pointer and Draw, then perform note selection and lasso gestures; none may reposition the playhead. Clicking and dragging the timeline ruler must continue to position it.

Manual validation should supplement rather than replace extractable unit tests.

## CI

The independent documentation workflow runs link/index checks and their regression tests for documentation/checker changes. Build/release CI skips changes limited to Markdown and checker infrastructure, but release tags/manual builds retain the full pipeline. Mixed application changes still run build validation. The native cursor suites are currently a focused local Linux/X11 procedure, not automatically part of CI.

GitHub Actions builds and runs CTest and the display-independent MCP client lifecycle regressions on Linux, Windows, and macOS. Linux additionally runs the complete MCP smoke suite and the real-process request-ID/second-instance regression under Xvfb; hosted Linux runners have no audio device/clock and immediately stop playback, so CI disables the sustained-playing and clock-advance assertions with `NEXTSTUDIO_REQUIRE_AUDIO_CLOCK=0` while still requiring successful `play` and `stop` acknowledgements and a final stopped state. These assertions do not establish audible output. Windows and macOS run MCP startup/repeated-tool/EOF/quit smoke tests against the real application, checking process exit and sandbox cleanup. The macOS step launches `NextStudio.app/Contents/MacOS/NextStudio` directly with stdio pipes instead of merely importing the client module. The complete application build compiles the platform-specific stdio transport against each SDK, including macOS signal-set macros; C++ protocol tests alone do not compile that transport. Native stalled/broken-pipe coverage remains Linux-only. Floating-point assertions must use a tolerance appropriate to the production value type. Packaging follows successful tests. Local validation should still use the repository build command, CTest, and the relevant smoke mode before pushing logic changes.

## Related documents

- [Building](building.md)
- [Source Layout](source-layout.md)
- [Project Lifecycle](../architecture/project-lifecycle.md)
- [State and Event Model](../architecture/state-and-events.md)
- [Agent Debug System](../agent-debug.md)
