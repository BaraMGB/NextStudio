# Changelog

All notable changes to NextStudio are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- **MIDI file import and export (#117)** — Drag a MIDI file from Home or your system file manager into the Song Editor, including from file managers that send the path or file URI as plain text. Select parts, optionally import tempo and meter changes, and export MIDI clips, instrument tracks or the full arrangement without rendering plugins. Unmatched note-offs never extend an overwrite. Only the first clip is selected, and one Undo reverses the import including loop changes. Export preserves the order of simultaneous bank and program changes. Linux external drops account for the application’s GUI scale when locating the target track and bar.
- **Native MCP agent control** — `NextStudio --mcp` now exposes standard MCP 2025-11-25 tools over stdio for isolated state inspection, screenshots, transport and deterministic editing. Application and Tracktion settings both stay in the disposable session. Queued tool calls can be cancelled without affecting later requests. Results use typed structured content and direct PNG image blocks; the maintained official-SDK client, native fixtures and CI replace the former private debug-shell protocol and Pi extension.
- **In-app Quit controls (#109)** — A theme-aware power button at the far right of the Header, separated from Undo/Redo, and Ctrl/Cmd+Q use the existing project-aware quit workflow. Unsaved changes still require Save, Discard or Back; cancelling or failing a save never completes an abandoned quit request.
- **Per-window plugin editor pinning (#59)** — Each separately opened plugin editor now has a non-persistent title-bar pin that can keep only that window above normal windows. Pinning is independent per editor, survives hiding and reopening the retained host during the current session, and does not modify the project or undo history. Linux changes the existing X11/XWayland window's EWMH stacking state without recreating the native plugin host.
- **Folder content blocks (#95)** — Folder lanes now show overlapping child clips as compact CollectionClip blocks, including nested and collapsed folders. Select or lasso blocks, move them horizontally, Ctrl/Cmd-drag to copy, duplicate, delete or Knife-split their contents while retaining child tracks and relative timing. Operations support single-step undo/redo; Escape cancels dragging without changing clips. Blocks use opaque tinted surfaces, contrast-safe Dark/Light selection and hover feedback, compact captions, and content-preserving drag previews.
- **Per-clip audio gain (#102)** — Selected audio clips have a six-pixel circular gain handle centred on a non-interactive guide line below the clip header, plus an exact GAIN field. Dragging adjusts playback and waveform levels live in 0.5 dB steps; selected audio clips keep their relative levels, Escape restores the originals, double-click resets to 0 dB, and each drag is one undoable edit. Gain persists in the project without changing source audio or track volume. The handle is available at the default track height; narrow/minimized clips retain field-based editing.
- **Arrangement clip context actions** — Wave and MIDI clip context menus can now render the clicked clip to a new audio track, rename it through an immediately focused editor, or delete it. Rename and delete are undoable, rendering keeps the source clip in place and includes only the clicked clip, and Wave **Save As...** remembers the most recently chosen folder for the current application session.

### Fixed

- **macOS MCP build** — Fixed compilation against macOS SDK signal-set macros while retaining writer-thread-only SIGPIPE protection. macOS CI now checks real MCP startup, repeated responses, EOF/quit exit and sandbox cleanup rather than only loading the client module.
- **Editing edge auto-scroll (#100, #97)** — Clip moves/copies now scroll the Song Editor at viewport edges; object lassos scroll both the arrangement and Piano Roll, including under a stationary outside pointer. Groups retain their spacing; velocity lassos and folder content blocks scroll horizontally only. Clip previews retain their grip across Follow Playhead page turns. Escape cancels a scrolling clip drag without stopping playback and pauses Follow until mouse-up; external focus loss cancels clip drags and lassos without late edits. Piano Roll lassos restore selection and release Follow on deactivation. Beat-zero points remain selectable, Wave drag images appear over track headers, and clip resizing/Range gestures are unchanged.
- **MCP validation and lifecycle** — Strict JSON-RPC envelopes and notification IDs are validated before application changes, including in overload replies. Bounded asynchronous output keeps slow or disconnected clients from blocking the GUI or crashing the session; EOF/quit cleanup no longer requires a responsive reader. Playback/workflow tools advertise their non-idempotent behavior, and state snapshots expose native plugin parameter bounds. The maintained client owns its process without private SDK access; native workflow/audio fixtures correctly consume typed MCP booleans.
- **Track Chain contrast (#106)** — Track Chain now uses opaque alternating main/secondary surfaces: main container, secondary side/rack panels, main plugin cards/editor grounds, then secondary groups and preset panels inside editors. Frames and list separators use the theme's border colour directly; list text and icons follow the current theme, including Light. Layout, preset formats and processing are unchanged.
- **Arpeggiator timing and velocity (#114, #115)** — Incoming notes, rhythmic steps and gate endings now run in timestamp order, avoiding lost short notes and premature notes within processing blocks. Generated notes retain each source note's velocity, including octave transpositions; stopped-transport audition starts at the actual key press and stopping releases the active note.
- **Native plugin automation (#113)** — Filter, Delay, Chorus, Phaser, Saturation, Peak Limiter, Simple Synth and Arpeggiator now process current automation values without waiting for asynchronous UI/state updates. Existing smoothing and parameter formats are preserved; Arpeggiator octave automation also updates patterns while notes remain held.
- **Computer-keyboard startup routing (#110)** — Opening or recovering a project now explicitly reconciles MIDI focus after the initial track selection, so the computer keyboard does not depend on a subsequent track switch to reach the selected instrument. Manual MIDI assignments and the Exclusive MIDI Focus policy are preserved.
- **MP3 arrangement playback (#112)** — MP3 Wave clips now use buffered direct-source playback, matching the sample preview, instead of depending on a separate cached WAV proxy. This avoids silent clips caused by unreadable proxy files; existing MP3 clips adopt the same setting when their project is opened. WAV playback is unchanged.
- **MP3 clip waveform refresh (#112)** — Waveforms refresh automatically when background loading completes and follow changes of the playback file. Compressed audio can use the readable source for its waveform while a playback proxy is unavailable.

## [v0.06-alpha] - 2026-10-27

### Added

- **Embedded project, setup and recovery workflows** — Project browsing, Save As, unsaved-change confirmation, first-run setup and crash recovery now stay inside the main window instead of opening separate project workflow windows. Invalid projects and write errors are reported in place, background editing is safely locked when required, and restored recovery projects remain protected until they are saved or explicitly discarded.
- **Editor tool shortcuts (#54)** — The Song Editor tools now use `Cmd/Ctrl+1..5`, and the MIDI Editor tools use `Cmd/Ctrl+1..6`. Each editor keeps its own active tool and toolbar state.
- **Mouse-wheel tool cycling (#93)** — Holding `Shift+Cmd/Ctrl` while scrolling cycles forward or backward through the active Song Editor or MIDI Editor tools, wrapping at either end without moving or zooming the view.
- **Wave-clip export and Drum Sampler drops** — Wave clips can now be rendered to WAV from their context menu or dragged directly onto Drum Sampler pads. Track-header hover selects and reveals the destination Track Chain from Mixer or MIDI Editor, successful drops retain the arrangement clip while selecting the sampler track and pad, and pad labels/editors refresh immediately.
- **Plug-in favorites and custom collections (#58)** — The Instruments and Effects browsers now provide persistent favorites, sortable star columns, collection filters, and collection assignment through each plug-in's context menu. Five starter collections can be renamed or removed, and Track Chain add menus expose role-compatible favorites and populated custom collections ahead of the unchanged manufacturer tree.
- **Two-dimensional middle-mouse panning (#56)** — Holding the middle mouse button over the Song Editor arrangement (including the Master lane) or Piano Roll note grid now pans time and tracks/pitches together. The gesture follows the pointer, respects existing horizontal and vertical limits, temporarily pauses playhead following, shows a hand cursor, and leaves tools, selection, musical data and undo history unchanged.
- **Join adjacent MIDI clips (#82)** — `Cmd/Ctrl+J` now replaces an explicitly selected direct-neighbour block on one track with one undoable MIDI clip. Gaps remain silent, visible loop repetitions are expanded, and material beyond each source clip boundary is trimmed with tempo-aware source offsets. Common playback settings are preserved; incompatible selections show a five-second Song Editor message instead of changing their sound.
- **Independent timeline follow controls (#83)** — Song Editor and Piano Roll ToolHeaders now have right-aligned follow-playhead controls with Page and Continuous modes. Follow state and smooth scrolling are isolated per timeline, MIDI timelines default to off, and the former global setting migrates to the Song Editor.
- **Configurable Piano Roll note audition (#72)** — A persistent, default-enabled music-note-and-pencil toolbar toggle now controls editing previews. Draw sustains the inserted pitch until release, Pointer double-click insertion gives a brief preview, and note moves retain pitch-change audition. Active guide notes are stopped on their exact clip MIDI channels on release, cancellation, tool/track changes, toggle-off and editor teardown.
- **Track-list reorder auto-scroll (#86)** — Dragging track headers near or beyond the visible Track List edges now scrolls the headers and arrangement lanes together with progressive speed. Scrolling continues under a stationary outside pointer, keeps visual drop-target feedback synchronized as headers move, stops at the existing vertical limits, and preserves single/multi-track and folder drop behavior.
- **Piano Roll note-drag auto-scroll (#74)** — Moving notes near or beyond a grid edge now scrolls the view with progressive speed while keeping the grabbed reference visible. Movement scrolls in both axes, horizontal note-edge resizing scrolls in time, and scrolling stops at timeline, resize and all-selected-note pitch limits. Existing snap, copy, preview and single-undo behavior is preserved.
- **Contextual track insertion (#85)** — Non-Master track-header menus can add instrument, audio, or folder tracks directly below the target at the same hierarchy level or append them inside a folder. Global add controls continue to append at the top level, each creation is one undoable edit, and creating an audio or instrument track stops an active recording first.
- **Selected-track Arm, Mute and Solo shortcuts (#81)** — Configurable application commands toggle Record Arm, Mute and Solo for the current Track List selection, including mixed multi-track selections, with `Cmd/Ctrl+Shift+A`, `Cmd/Ctrl+Shift+M` and `Cmd/Ctrl+Shift+S` defaults.
- **Project and save information (#87)** — The widened position display now shows the edit name and current save state in a new right section. Successful Save and Save As temporarily show `Saved` there for three seconds, without an additional dialog or focus change. Repeated saves refresh the confirmation; failed/cancelled saves and recovery autosave do not show it. Responsive full, compact and minimal modes preserve exact position/time and save feedback at narrower window and sidebar combinations.
- **Snap hold feedback** — Active magnetic detents show a target guide and a diamond on the manipulated edge, with held/free/Shift/off/limit status beside the unchanged snap grid choice. Knife accents its existing line; feasibility limits and invalid destinations do not appear as held targets.
- **Live clip and note header values** — Start, End and Duration follow canvas move/copy/resize previews; note Pitch follows vertical movement and Draw displays its new note immediately. Only a subtle font tint distinguishes values during dragging, without a Preview badge. Multi-selection shows the grabbed reference and real count; commit/cancel restores the normal selection display and text color without preview-only model or undo changes.
- **Inline sidebar theme editor** — General settings now provides a custom, responsive HSV/hex color editor, grouped theme colors, live preview, built-in quick themes, a searchable virtualized preset browser, non-modal custom-preset management and direct theme activation by double-clicking files in the Home browser.
- **Metronome audio settings** — The Audio settings tab now provides a common click-volume control and separate custom WAV selection for accented and regular beats. Imported samples are copied into NextStudio's application-data directory so the originals are no longer required.

### Removed

- **Unused panel-background theme color** — Removed the unused `BackgroundColour3` setting; older settings and presets are normalized automatically when loaded.

### Changed

- **Independent Lasso and Range selection** — Object lassos and musical ranges now have separate gestures. Lasso uses Shift to add and Ctrl/Command to toggle against the original selection; shrinking removes transient hits, and Escape/tool changes restore valid original selection. Pointer selection keeps its original musical anchor without switching tools mid-drag. Arrangement lassos no longer create hidden time ranges; MIDI Range has its own translucent preview.
- **Magnetic timeline mouse snapping** — Note and clip movement/resizing, Knife previews, ranges, loops, automation time movement, and audio drag/drop now lock to nearby snap points but can be pulled free to continuous between-grid positions. Shift and Snap Off bypass attraction; keyboard nudging, quantization, numeric edits, and timeline-ruler playhead positioning retain discrete behavior.
- **Compact Pitch Shifter editor** — The built-in Pitch Shifter now uses one third of its former rack width, with a continuous Semitones knob and a Pitch Map that follows automation and supports undoable whole-semitone dragging of its output point; the native parameter range and audio behavior remain unchanged.
- **Compressor and Delay control layouts** — Dense effect editors now use wider side-by-side graph and control layouts, providing substantially larger knobs and unclipped labels while preserving existing parameter and automation behavior.

### Fixed

- **MIDI input focus routing** — Exclusive MIDI Focus now follows exactly one selected MIDI track without replacing manual input assignments or delivering duplicate events through aggregate inputs. The computer keyboard continues to follow the selected MIDI track independently.
- **Song Editor time-range automation edits** — Time-range operations now preserve and update automation consistently with the edited arrangement range.
- **Level-meter graph rebuilds (#69)** — Rebuilding the audio graph no longer leaves a phantom peak displayed in level meters.
- **Sample preview playhead tracking** — The sample-preview playhead now follows playback correctly after view and transport updates.
- **Time-signature refresh and stepping (#63)** — Time-signature changes now update editor grids immediately, and segmented time-signature adjustments advance in single steps.
- **macOS application startup paths** — Packaged macOS builds now resolve the application bundle and executable paths correctly when launched outside the build tree.
- **Piano Roll playhead positioning (#76)** — Removed the accidentally implemented behavior that repositioned the playhead when clicking empty note-grid space. Note editing and insertion no longer seek the transport; the timeline ruler remains the explicit playhead-positioning control.
- **Piano Roll right-click deletion (#73)** — Right-clicking a note now deletes only that note in both Pointer and Draw modes as one undoable edit. Empty-space right-clicks no longer trigger Pointer deselection or Draw creation, preserving context-menu behavior outside note hits.
- **Velocity-marker click selection** — Clicking a lollipop outside explicit Lasso now selects its note; Shift adds and Ctrl/Command toggles. Selection occurs only on a non-drag release, preserving selected-group and unselected-single-note velocity dragging without model/undo changes from clicks.
- **Note-property completion before velocity gestures** — Valid typed properties now commit on leaving the field for velocity selection or marker dragging, matching the note grid. Invalid text is rejected, Escape discards text, and delayed focus notifications cannot reapply the edit to a new selection.
- **Piano-key selection after a lasso** — Clicking a piano key again selects all matching notes after grid/velocity lassos, Range selection or clearing notes. The explicit target clip scope survives note-only selection; selecting different clips updates it without including unrelated clips or restoring arrangement clip selection.
- **Velocity-lane lasso selection (#84)** — Lasso and Pointer empty-space drags now select notes by circular velocity-marker heads through the shared MIDI selection system. Shift adds, Ctrl/Command toggles, Escape/tool changes restore the original selection, and selected heads remain highlighted. Direct selected-group and unselected-single-note velocity dragging are preserved.
- **Selection review corrections** — Standing Shift/Ctrl changes now reach arrangement and automation selection. Escape restores shared selections across Song/Piano Roll, including MIDI membership and retained automation proxies. MIDI rejects canceled/superseded press events independently of hover. Selection lookups use per-update indices; duplicate cancellation and hidden lasso-child management are removed.
- **Song Editor drag lifecycle** — Normal clip/range drag completion no longer invokes selection cancellation or repeats a finished range commit. Canceled selection releases are scoped to their original mouse-down, and stale events cannot consume a later move/copy gesture. Existing overwrite rules are unchanged.
- **Timeline tool cursor working areas** — Piano Roll Draw, Knife and Eraser show their tool cursor throughout MIDI clip time ranges, including between notes, and the normal pointer outside clips and in clip gaps. The Song Editor Knife remains visible between clips on clip-capable tracks. Selection tools remain available in empty space; entry, tool changes and release refresh cursor feedback without changing editing actions. Stationary Song Range-to-Pointer/Time-Stretch transitions now resolve fresh clip and selected-range body/edge cursors instead of retaining the I-beam or stale hover state.
- **Gesture lifecycle review fixes** — Pending clip/note text edits complete before canvas gestures even with queued JUCE focus loss; Escape suppresses continued ruler dragging instead of entering pan/zoom; move/copy snap feedback validates every selected clip destination and clears held cues for invalid groups.
- **Piano Roll snap cue layering** — Ruler guides and diamonds now paint above clip headers, including stationary Shift/cancel refresh; clip-overlay body guides do not double the ruler stroke. Hit testing and snapping are unchanged.
- **Live loop previews** — Moving or resizing an existing loop now paints the already resolved range during the gesture instead of retaining the old transport range until release.
- **Creation anchors at meter changes** — Mouse-created notes, clips, ranges and loops use the resolver's corrected downward targets; adaptive bar snapping can no longer start a new note ahead of the mouse position after a meter change. Discrete commands remain unchanged.
- **Tempo-aware range and audio-drop previews** — Preview positions and widths are projected from their actual time endpoints, including moved clip slices and automation points, rather than using an average seconds-per-pixel shift or a fixed width.
- **Knife preview alignment** — MIDI Knife previews retain fractional grid coordinates instead of truncating to integer pixels. Arrangement previews use the grid's stroke width and process every hover position, including final one- or two-pixel moves into a snap point.
- **Unified snap radius** — Both Song Editor and MIDI Editor now use an 18-physical-pixel attraction radius per side. Their existing interval caps remain 40% and 30%, respectively.
- **Stronger Song Editor snapping** — Arrangement mouse gestures now use a separate 24-physical-pixel/40% magnetic profile, including narrow grids. MIDI Editor attraction remains unchanged at 12 pixels/30%; both profiles still allow between-grid positioning and Shift/Snap Off bypass.
- **Stronger magnetic snapping** — Increased mouse snap attraction to twelve physical pixels per side, capped at 30% of the adjacent interval, following input-feel testing. Intermediate positions remain reachable and Shift/Snap Off still bypass attraction.
- **Pencil note shortening** — Insert length is now a click default rather than a drag minimum. Coarse snapping immediately aligns the default end to the next snap point; relative dragging can shorten below both snap and insert length, with matching preview/commit, actual Last Inserted duration, and a single undo transaction. Note timing conversions now account for clip offsets and variable tempo.
- **Adjoining clip frame alignment** — Normal and selected clip frames now retain the same fractional edges as their fills and content, avoiding frame offsets or false one-pixel gaps/overlaps from independent position/width rounding; musical positions and the existing frame style remain unchanged.
- **Uniform editor grid at fractional zoom levels** — Song Editor and Piano Roll now normalize the shared horizontal zoom to evenly rasterized visual grid intervals, including fractional UI/display scaling, while keeping grid and object coordinates together. Small zoom gestures accumulate, pointer anchors are retained, clip fitting uses the editor's post-layout viewport even when reopening a track after resizing, and musical positions/lengths remain unchanged. Fits at or beyond the interactive zoom limit keep the requested content visible instead of silently leaving the old view. The visible adaptive grid is independent of transport tempo; zoom uses nearby discrete scales rather than rounding individual lines.
- **Alphabetical plug-in selection menus** — Plug-in categories and entries in the Track Chain add menus now use one stable, case-insensitive natural order for MIDI effects, instruments, and audio effects.
- **Sidebar plug-in default sorting** — The Instruments and Effects browsers now open grouped by ascending format with names alphabetized inside each format, matching the visible Format-column indicator; search refreshes and plug-in-list changes retain the active sort.
- **Complete plug-in bypass appearance** — Bypassed effects, MIDI plug-ins, and instruments now show their complete embedded GUI in grayscale with a contrasting BYPASSED badge, while retaining usable controls and restoring original colours when re-enabled.
- **Reverb header readability** — Removed the redundant Wet/Dry/Freeze status from the chamber header so its title no longer overlaps at narrow plug-in widths; current values remain visible on their controls.
- **EQ band reset** — Double-clicking an EQ graph handle, or choosing **reset values** from its right-click menu, now restores that band's frequency, gain, and Q factory defaults as one undoable action.
- **Editor grid rendering with opaque themes** — Alternating timeline bands now derive a subtle render-time overlay from the opaque theme tint, keeping piano-key rows, clip shading, notes, and automation visible in the Song Editor and Piano Roll.
- **Theme text-color consistency** — Mixer scale markings and clip/note property labels now use the configured Menu Text color.
- **Theme-editor wheel scrolling** — Mouse-wheel input over theme color fields and controls now scrolls General settings without modifying color values.
- **Metronome bar accents** — Edits without an explicit Tracktion emphasis setting now accent the first beat of every bar.

## [v0.05-alpha] - 2026-08-29

### Added

- **Configurable computer MIDI keyboard** — The computer MIDI keyboard is now fully configurable. A new settings panel lets you assign QWERTY keys to MIDI notes, set the base octave, and adjust velocity. The implementation uses JUCE's `MidiKeyboardState` controller with a BigInteger-based key map, replacing the previous command-based approach that was susceptible to OS key-repeat artifacts.
- **Collapsible plugin rack side panels** — The plugin chain view now has collapsible side panels for the plugin browser and rack list, giving more horizontal space for the chain itself. Toggle buttons control each panel independently.
- **Collapsible lower range** — The piano roll lower range (velocity editor, controller lanes) can now be collapsed to give more vertical space to the note grid.
- **Arrangement knife preview** — Hovering a clip with the Knife tool now shows a vertical split preview that follows the arrangement snap setting. The preview and actual split bypass snapping while `Shift` is held.
- **Timeline loop interaction hints** — The loop lane now shows contextual hints and cursors for drawing, moving, and resizing the start or end of a loop range.
- **Song editor toolbar sync** — The song editor toolbar now highlights the currently active tool and stays in sync when the tool changes via keyboard shortcuts or other means.
- **Application logging system** — A structured logging system has been added, replacing scattered `juce::Logger` calls. Logs are written to a diagnostics file for troubleshooting.
- **Agent debug shell** — A debug shell interface allows external agents to inspect and control NextStudio's transport, take screenshots, and dump application state. Includes a Pi extension for remote debugging.
- **Windows startup diagnostics** — Comprehensive startup diagnostics for Windows, including renderer selection, Wine detection, and RDP session handling. Diagnostics are written to a log file for support.
- **Wine renderer fallback** — NextStudio now falls back to JUCE's software renderer under Wine, bypassing DXGI startup that could cause blank windows. A software renderer repaint path drives updates without DXGI.
- **RDP session support** — The main window stays visible across Remote Desktop connect/disconnect cycles. Software renderer is automatically selected for RDP sessions.
- **UI and plugin documentation** — Comprehensive documentation added for all UI components (header bar, side browser, song editor, mixer, track chain, shortcuts) and all built-in plugins.

### Changed

- **Plugin chain view refactored** — The plugin chain view has been split into focused components (rack content, drag-and-drop handler, layout, sections), improving maintainability and scroll behavior on small displays.
- **Visible timeline loop lane** — The lower loop-editing lane is identified by a 30%-opaque black overlay. Loop ranges use 50% opacity while looping is enabled and 20% opacity while it is disabled.
- **Collapsible sidebar splitter** — The sidebar splitter behavior has been improved with better collapse handling and default width.
- **Scrollbar visibility** — Scrollbar thumbs are now always visible instead of auto-hiding, improving discoverability.
- **Expanded Projects sidebar on startup** — The Projects sidebar starts expanded by default for better first-run orientation.
- **Computer MIDI keyboard architecture** — Replaced the command-based `ApplicationCommandManager` approach with a direct `MidiKeyboardState` controller, eliminating stuck notes from OS key-repeat.

### Fixed

- **Playhead clicks** — Clicking the playhead no longer triggers unexpected playback jumps in both the song editor and piano roll.
- **Main window geometry restoration** — Window position and size are now correctly restored across platforms (Windows, macOS, Linux) after restart.
- **Settings panel scrolling** — The General and Keys settings panels now scroll correctly when content exceeds the visible area.
- **Piano roll lower-range resize** — Resizing and reopening the piano roll lower range no longer causes layout glitches or incorrect heights.
- **Hanging notes on MIDI clip move** — Moving MIDI clips no longer leaves stuck notes playing. (#51)
- **Mixer channel button states** — Mixer channel buttons (mute, solo, etc.) now reflect the correct state when switching tracks.
- **Plugin rack scroll range** — The plugin rack now scrolls correctly on small displays without clipping content.
- **Position display readability** — The position display remains readable in narrow layouts without overlapping or truncation.
- **Wine font selection** — An available UI font is now selected under Wine instead of falling back to a default that might not exist.
- **Wine window creation** — The renderer fallback is now applied before showing any window, preventing brief blank windows on startup.
- **Setup wizard restoration** — The default setup wizard window is restored correctly after the Wine renderer fallback.
- **Stable loop draw cursor** — The loop lane reuses its pencil cursor instead of resetting and recreating it on every pointer movement, preventing cursor flicker.

### Developer / Build

- **Debug agent system** — Full debug shell with transport control, screenshot capture, state introspection, and snapshot writing. Includes a JavaScript client (`tools/debug-shell-client.js`) and Pi extension.
- **Test coverage expanded** — New tests for clip overwrite commands, computer MIDI keyboard layout, debug protocol/controller/snapshot, MIDI note overlap, pending paste, piano roll note length, plugin chain layout, position display, and splitter collapse controller.
- **Documentation** — Architecture docs (overview, state/events, project lifecycle, clip overwrite, playback graph), component docs (piano roll, note/clip properties, plugin chain), development docs (building, source layout, testing, Wine/Bottles), and change records for major features.

## [v0.04-alpha] - 2026-08-21

### Added

- **Arrangement clip properties bar** — The Song Editor now provides exact Start, End, and Duration fields for selected clips, including mixed-value display, text entry, wheel stepping, drag scrubbing with a non-destructive preview, and multi-clip edits that preserve selection-relative offsets.
- **Independent arrangement snapping and insertion length** — Arrangement snapping can be Off, Adaptive, or fixed from 1/1 through 1/128. Newly created MIDI clips use a separately configurable Adaptive or fixed insertion length.
- **Piano Roll snap and insert length selectors** — The piano roll now has its own snap selector and insert length selector, giving independent control over grid snapping and note insertion duration.
- **Provisional MIDI note paste** — Pasted MIDI notes are now inserted provisionally, allowing preview before committing. Note properties (velocity, length) are preserved during paste.
- **Live MIDI feedback on piano roll keyboard** — The piano roll keyboard now lights up in real time during playback, showing which notes are currently sounding.
- **Resize selected piano roll notes together** — Selecting multiple notes and resizing now resizes all selected notes as a group.
- **Centralized clip overwrite edits** — Destructive clip overwrite operations are now centralized through a single code path, ensuring consistent behavior across clip automation, range edits, and clip duplication.

### Fixed

- **Piano Roll velocity synchronization** — Velocity changes previewed or committed through the note-properties bar now immediately update the velocity lane.
- **Double-click note selection** — A note inserted with the pointer tool by double-click is now selected and replaces the previous MIDI-note selection.
- **Piano Roll pointer pitch display** — The footer now derives pitch from note-grid-local coordinates, updates after vertical view changes, clears when the pointer leaves the grid, and limits values to MIDI range 0–127. Updates are emitted only when the pointer crosses a note boundary.
- **Playhead click and playback return behavior** — Clicking the playhead no longer triggers unexpected playback jumps. Playback returns to the correct position after reaching the loop end.
- **Piano roll note cursor display** — The note cursor in the piano roll now displays correctly after vertical scroll and view changes.
- **MIDI note overlap handling** — Overlapping MIDI notes are now handled safely, preserving note properties when notes overlap or are moved on top of each other.
- **Plugin preservation during clip duplication** — Duplicating clips no longer drops or resets plugins on the target track.
- **Clip automation and range edit safety** — Clip automation data and range edits are now handled safely during overwrite operations, preventing data corruption.
- **New MIDI clip snap point** — Newly created MIDI clips now snap to the preceding grid point, preventing clips from starting slightly off-grid.
- **Provisional note property edits** — Note property edits (velocity, length) are now provisional and snap-aware, ensuring smooth drag editing without accidental value jumps.

## [v0.03-alpha] - 2026-08-13

### Added

- **Direct parameter value entry** — Click any value label (volume, pan, gain, mixer controls) and type in a numeric value directly. This provides precise control without having to nudge knobs back and forth. Works across the mixer, track headers, and plugin chain controls. (#29)
- **Ctrl+S save shortcut** — Pressing Ctrl+S now saves the current project. A confirmation flash indicates a successful save. (#27)
- **Save As action** — A new Save As action allows saving the current project to a new file without overwriting the original. Useful for creating variations or snapshots of a project.
- **Editable position display** — BPM and time signature are now editable via double-click directly in the position display. The BPM field accepts numeric input, and the time signature field allows setting numerator/denominator. The display layout has been refined with better interaction handling, improved visual alignment, and stabilized column widths that no longer shift when values change. (#19)

### Fixed

- **MIDI note duplication (Ctrl+D)** — Selecting MIDI notes in the piano roll and pressing Ctrl+D now correctly duplicates the selected notes. Previously, the shortcut had no effect. This is a standard DAW shortcut that was not wired up. (#23)
- **Drum sampler gain/pan default values** — When navigating from the master track back to a drum sampler track, gain and pan no longer reset to incorrect default values of -48 and 0 respectively. The controls now correctly retain and display the actual stored values of the drum sampler. (#24)
- **Drum sampler gain/pan text sync** — The text labels for gain and pan on drum sampler tracks now stay in sync with knob positions when switching between samples. Previously, the knobs updated correctly but the text values remained stale, showing the previous sample's values. (#25)
- **Project load/cancel lifecycle** — Cancelling the "Load Project" file dialog no longer discards the current project and starts a new one. The entire project lifecycle — new, load, save, save as — has been hardened to prevent unintended state transitions and data loss. This includes proper cleanup of state when a load operation is cancelled mid-way.
- **Plugin window persistence during chain rebuilds** — Plugin editor windows now stay open when the plugin chain view is rebuilt (e.g., when adding, removing, or reordering plugins). Previously, chain rebuilds would destroy and recreate all plugin windows, causing flickering, state loss in plugin UIs, and potential crashes. (#plugin-stability)
- **Native plugin editor lifecycle** — When a plugin editor window is closed by the user, the native editor is now hidden rather than destroyed. This preserves the plugin's internal UI state (scroll positions, tab selections, etc.) when the window is reopened later.
- **Modal input blocking during plugin window creation** — Fixed an issue where creating a plugin window could globally block keyboard/mouse input to other windows. Plugin window creation no longer grabs global modal focus.
- **Linux plugin window stacking** — On Linux, plugin editor windows now follow normal window stacking order. Previously, they could appear behind the main window or other plugin windows in certain desktop environments.
- **Position display undo transactions** — Editing BPM and time signature in the position display now creates proper undo transactions. Previously, these edits were not correctly tracked by the undo system, making it impossible to undo/redo tempo and time signature changes. (#19)

### Changed

- **Source tree restructured** — The project source tree has been flattened into an `include/` + `src/` layout, similar to how LMMS organizes its codebase. This separates public headers from implementation files and makes the project structure cleaner and more navigable for contributors. Build scripts and CMake configuration have been updated accordingly.
- **Position display layout improvements** — The position display has been refined with better visual alignment, improved click targets for editing, and more consistent spacing between BPM, time signature, and position fields.

### Removed

- No features or components were removed in this release.

### Developer / Build

- **GCC 15 build fix** — Suppressed `-Wtemplate-body` warnings for tracktion nanorange.hpp header. GCC 15 introduced stricter template-body checks that flagged false positives in the tracktion engine's nanorange implementation. The warning is now disabled for that specific translation unit.
- **Project lifecycle tests** — Added automated tests for the project lifecycle (new, load, save, save as, cancel) to the test suite. These tests verify that project state is correctly managed across all lifecycle operations and that no data loss occurs during transitions.
- **Test script** — Added `test.sh` for running the test suite locally.

## [v0.02-alpha] - 2026-06-23

### Added

- **Mono & Portamento (Glide) for Simple Synth** — Switch Simple Synth to monophonic mode with optional pitch glide. Three glide modes: Off, Always, and Legato. Glide time adjustable up to 2 seconds.
- **Automation Read/Write** — Record and play back parameter automation for any automatable control. Global toggles in the Header Bar.
- **MIDI Learn** — Assign any MIDI CC to sliders, knobs, and toggles via right-click → MIDI Learn. Works across all automatable parameters in the Track Chain.
- **Built-in SoundFont Player** — Load `.sf2` files and play them via MIDI. 16-channel support, up to 256 voices, preset selection.
- **Peak Limiter** — Transparent brickwall limiter with fixed look-ahead. Mono and stereo. Controls for ceiling, release, and mix.
- **Selectable Timestretch Algorithms** — Choose between different time-stretch algorithms in Settings for different speed/quality trade-offs.
- **Track Presets (Audio & MIDI)** — Track preset system now distinguishes between audio and MIDI tracks.
- **Pre-roll Counter** — Count-in before recording starts. Configurable number of beats.
- **Plugin Setup in First-Run Wizard** — New users get guided plugin setup on first launch.
- **Light & Dark Themes** — Built-in light and dark themes with selection in the startup wizard.

### Fixed

- Simple Synth renders MIDI sample-accurately
- Muted tracks excluded from render exports
- Arpeggiator notes stop cleanly on transport stop
- Plugin chain insert and ordering stabilized
- Multi-track header dragging improved
- Track selection actions aligned with editor state
- View state kept out of undo history
- Autosave recovery stays current during playback
- Lowpass plugin rack crash fixed
- Audio clip fade handle editing improved
- Header undo/redo buttons with reset on startup
- Folder mute buttons kept in sync
- Shift+Space stop shortcut added
- Alpha warning in welcome wizard
- Configurable editor scrollbar thickness
- Configurable build jobs
- Automation lane height persistence fixed
- Time range dragging restricted to pointer tool
- `build.sh` shows proper usage message when called without arguments

### Removed

- **Four Osc Synth** — Superseded by Simple Synth, which now covers the same feature set with a cleaner interface.
- **Bundled SoundFont** — No default `.sf2` shipped; users load their own SoundFont files.

## [v0.01-alpha.1] - 2026-03-02

### Added

- Initial alpha release of NextStudio
- Cross-platform DAW built with JUCE and Tracktion Engine
- MIDI and audio track support
- Plugin chain with sectioned layout (MIDI plugins, instrument, audio effects)
- Piano roll MIDI editor
- Simple Synth built-in instrument
- Drum sampler built-in instrument
- Audio clip editing with fade in/out
- Mixer view with gain and pan controls
- Transport controls with loop and punch recording
- Project save/load
- Undo/redo system
- Light and dark theme support
