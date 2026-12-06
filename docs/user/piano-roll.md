# Piano Roll

- Type: reference
- Audience: users
- Scope: current MIDI editing workflow

## Overview

The Piano Roll edits MIDI notes on the active MIDI track. It combines a note grid, piano keyboard, timeline, playhead, velocity editor, exact note-property editor, tool bar, scrollbar, and status footer.

The MIDI Editor tab in the lower range becomes available when a MIDI clip is selected.

## Open the Piano Roll

1. Select a MIDI clip in the arrangement.
2. Open **MIDI Editor** in the lower range, or double-click the MIDI clip in the arrangement. If the lower range is collapsed, a double-click expands it automatically.
3. Resize the lower range by dragging its upper splitter if needed. Drag upward to enlarge the Piano Roll, or drag downward to shrink it back toward the standard height before collapsing the lower range. The maximum height stops at the bottom edge of the Song Editor timeline.

The editor follows the selected clip's track. It may display and edit MIDI material from multiple clips on that track. Keyboard-wide pitch selection uses the explicitly selected MIDI clips belonging to the active track and retains that clip scope during note selection.

If no active track is available, the grid displays a prompt to select a MIDI clip.

## Layout

From top to bottom:

1. **Tool bar** — the note-audition toggle is left-aligned; pointer, draw, range, eraser, knife, and lasso remain grouped in the center; Follow Playhead is right-aligned.
2. **Note properties bar** — selection count, exact note properties, position snapping, and inserted-note length.
3. **Timeline** — musical time and overlay above the note grid.
4. **Piano keyboard and note grid** — pitch vertically, time horizontally.
5. **Velocity editor** — velocity stems/handles for notes.
6. **Horizontal scrollbar and footer** — horizontal position and note name under the pointer.

The playhead overlays the timeline/grid region. Click the timeline ruler to position it; clicks in the note grid edit or select notes and do not reposition the playhead. The right-aligned Follow Playhead button enables automatic scrolling for the current MIDI timeline and defaults to off. Right-click it to select smooth Page or centered Continuous scrolling. Its state is independent from the Song Editor and other MIDI timelines. Alternating timeline bands provide orientation without hiding piano-key rows, clip-range shading, notes, or editing previews. The band tint follows the selected theme while its subtle intensity is controlled by the editor.

## Live timing and snap feedback

Start, End and Duration follow the note being moved/copied/resized, and Pitch
follows vertical movement. Draw shows the new note's values from mouse-down without
adding it to the selection count. During dragging only the text color changes
subtly; there is no extra Preview label. Release/cancel restores normal color and
the current selection display. `NOTES (REF):` identifies the grabbed reference in
a multi-note gesture while retaining the real selection count.

A held snap target shows a thin guide and outlined diamond at the manipulated
start/end edge, with status below SNAP. Between targets the held guide disappears;
Shift/Off removes it immediately even without pointer movement. Duration/start
limits are not snap targets. Knife accents its existing split line. These signals
do not change the grid setting, magnetic strength or keyboard/numeric snap policy.

## Note selection

### Pointer selection

With the pointer tool:

- click a note to select it;
- `Shift`-click adds a note to the current selection;
- right-click a note to delete only that note; right-clicking empty space leaves the selection unchanged;
- click empty space to clear the MIDI-note selection;
- drag from empty space to begin lasso selection.

The note selection is represented by a Tracktion `SelectedMidiEvents` object and is shared with command handling and the properties bar.

### Lasso selection

Choose the lasso tool or drag empty space with the pointer tool. Drag a rectangle over notes and release. Normal dragging replaces the selection; hold `Shift` to add or `Ctrl/Command` to toggle enclosed notes. Changing modifiers or shrinking the rectangle recomputes from the original selection. Escape or changing tools cancels and restores that selection. The musical start stays anchored while navigating the view. The dedicated lasso tool returns to Pointer; an empty-space Pointer gesture stays on Pointer.

### Range selection

The range tool independently selects a musical time/pitch interval and displays a translucent preview. It remains active after release. Escape cancels the gesture and restores the previous note selection.

### Select notes by piano key

Clicking a key in the left keyboard selects notes of that pitch in the targeted MIDI clips on the active track and auditions the pitch. The last explicit clip selection remains the keyboard's target after grid/velocity lassos, Range selection or clearing notes. Selecting different clips updates that target; it does not automatically expand to every clip on the track.

- normal click replaces the note selection with all matching notes;
- `Shift`-click toggles that pitch: if any matching notes are selected, all matching notes are removed; otherwise they are added.

Dragging across the keyboard auditions successive pitches.

### Live MIDI key feedback

The keyboard lights keys for live MIDI routed to the track currently displayed in the Piano Roll. This includes external MIDI devices and NextStudio's virtual MIDI input. Held white keys use the application's PrimeColour; held black keys use a darker variant. Releasing a note restores the normal key color.

The feedback is track-aware: MIDI routed to a different track does not light the displayed keyboard. Several simultaneously held notes can be shown at once. Lighting indicates only held/released state and does not vary with velocity. It visualizes live input, not notes played back from MIDI clips in the arrangement.

Fast dragging across the clickable keyboard sends successive note-off/note-on pairs. These events are batched internally, but released keys are cleared at the end of each batch so they do not remain lit after the mouse is released.

### Note audition

The left-aligned music-note-and-pencil button in the tool bar enables or disables note audition. It is enabled by default and its state persists across application sessions. When enabled:

- Draw sounds the fixed pitch for as long as the mouse button is held;
- Pointer double-click insertion gives the new note a short preview;
- moving notes auditions pitch changes.

Release, Escape, tool or track changes, disabling the button, and editor/application teardown stop active guide notes on the MIDI channel assigned to each clip. The toggle affects editing previews only; clicking or dragging the piano keyboard continues to audition pitches directly.

## Tools

### Pointer

The pointer tool selects, moves, copies, resizes, and inserts notes.

#### Select and move

Click the body of a note and drag:

- horizontal movement changes time;
- vertical movement changes pitch;
- selected notes move together;
- guide notes audition pitch changes during the drag.

Snapping is enabled during drag. Hold `Shift` to temporarily disable it.

#### Copy and paste in place

`Command+C` copies the selected notes. `Command+V` starts a provisional in-place paste: preview blocks appear exactly over the source notes, but the project model and undo history are not changed yet.

While the paste is pending:

- arrow keys move the preview using the same snap and pitch steps as normal note nudging;
- `Command+Up` / `Command+Down` move the preview by one octave;
- `Enter` positively commits the paste, including an unshifted in-place paste;
- `Escape` always cancels the paste;
- clicking/deselecting without moving cancels it, leaving only the originals;
- clicking/deselecting after moving commits the copies at their preview positions.

The pasted destination always has priority during commit. Source notes remain unchanged when the moved preview no longer overlaps them; if a preview still overlaps a source or another same-pitch note, the existing note is trimmed or removed so the pasted note remains complete. Confirming an unshifted preview with `Enter` replaces the notes at the same ranges rather than stacking duplicate note events. The complete commit is one `Paste MIDI Notes` undo transaction.

#### Copy while dragging

Hold `Ctrl` during mouse release after dragging to create copies instead of removing the original notes. This path currently checks the physical Control modifier directly.

Dragging only previews the copy; the model is changed on drop. The destination range is cleared of same-pitch material before the copy is inserted. If the destination overlaps the original note, the overlapping part of the original is removed:

- dragging right trims the original's end;
- dragging left trims the original's start;
- a destination that exactly covers the original removes it.

This keeps the pitch monophonic in the affected range.

#### Resize

Drag the left or right edge of a note. The cursor changes near resizable edges. If the dragged note is part of a multi-note selection, the same edge delta is applied to every selected note, matching the drag preview. Dragging a left edge changes each selected note's start and duration; dragging a right edge changes each duration while preserving its start. Resizing does not change the remembered last-inserted length.

#### Auto-scroll while dragging

Object lasso selection also scrolls horizontally and vertically near or beyond the grid edges, including when the pointer stays still. Its original musical anchor remains fixed and membership updates as notes come into view. Velocity-lane lassos scroll horizontally only. Switching to another application cancels either lasso, stops scrolling and restores the previous selection; returning or releasing the mouse does not resume the cancelled gesture. Focus changes inside NextStudio do not cancel it. Release, Escape, returning to the central area or reaching the view limits stops scrolling. Horizontal lasso scrolling pauses Follow Playhead until release or cancellation without changing its setting. Velocity markers on beat zero can be selected by dragging all the way to the left edge. Independent Range selection keeps its existing behavior.

Moving notes into a grid edge automatically scrolls the Piano Roll horizontally and vertically. The speed increases as the pointer approaches or passes the edge, and scrolling continues while the pointer is held outside the grid. The grabbed reference note remains at the visible boundary. Horizontal auto-scroll also applies while resizing a note edge; resize gestures do not scroll vertically. Scrolling stops in a direction when the selection cannot move any farther, including at its left movement or minimum-duration limit. For multi-note moves, vertical scrolling stops as soon as any selected note reaches MIDI pitch 0 or 127. Beat zero and the visible timeline and piano-key ranges also limit scrolling without changing the existing move, copy, snap, or undo behavior.

#### Insert by double-click

Double-click empty grid space over a MIDI clip to insert a note using the length selected by **INSERT LENGHT**. The previous MIDI-note selection is cleared and the inserted note becomes selected. With note audition enabled, the inserted pitch plays briefly.

#### Overlap handling

Move/copy/create operations clear conflicting note material of the same pitch in the destination range. Depending on the overlap, existing notes may be removed, trimmed, or split so same-pitch destinations do not overlap.

### Draw

The draw tool creates a note over an existing MIDI clip. Its pencil cursor is shown over clip time ranges; outside clips and in clip gaps, the normal pointer remains visible. Clicking there does not create a note or clip. An ongoing draw retains the pencil while crossing a clip boundary.

- clicking shows the selected **INSERT LENGHT** default immediately and, when note audition is enabled, sustains that pitch until release;
- with snapping enabled, the start aligns downward and the default end aligns to the first snap point at or after that duration. A coarser snap therefore immediately gives the note an end at the next snap point;
- dragging changes this initial end relatively: right extends, left shortens, including below both the insert length and snap interval;
- nearby snap points are magnetic detents. Continue moving to pull the end free and reach any intermediate position;
- the start and pitch stay fixed during drawing; the minimum duration is one tick (`1/960` beat);
- `Shift` bypasses magnetic snapping. Holding it at mouse-down also bypasses initial alignment;
- Escape or changing tools cancels the provisional draw;
- the actual inserted duration becomes **Last Inserted**, and the new note becomes selected.

Double-click uses the same default-range rule. Right-clicking an existing note deletes only that note as an undoable edit; right-clicking empty space does not begin drawing or change selection. Draw otherwise remains a creation tool with overlap cleanup; use Pointer edges to resize an existing note in place.

### Range

Drag to select a time/pitch interval using the independent Range gesture. Its bounds are not magnetically snapped, and it does not use object-lasso modifier rules.

### Eraser

- click a note to delete it immediately;
- drag across notes to collect and delete them as one named undo transaction;
- double-click a note to delete all notes in the same clip whose start beat matches within a small tolerance.

The eraser cursor remains visible throughout MIDI clip time ranges, including between notes. Outside clips and in clip gaps it becomes the normal pointer, like Draw and Knife. Hover deletion highlighting is currently limited.

### Knife

Click inside a note to split it at the cursor.

- the split position is magnetically attracted to nearby snap points but can lie between them;
- hold `Shift` to bypass snapping;
- the split must lie strictly inside the note;
- the original note becomes the first segment and a second segment is added with the same pitch, velocity, and color;
- the operation is grouped as `Split MIDI Note` in undo history.

The Knife cursor stays visible throughout MIDI clip time ranges, including between notes; outside clips and in clip gaps it becomes the normal pointer. A vertical split preview is drawn only over a note at a valid split position; a missing note within a clip does not change the tool cursor.

### Lasso

Drag to select notes in a rectangular area. Releasing switches back to the pointer tool. Lasso and Range show their selection cursors over empty space too, since a selection can begin there. Pointer retains its normal cursor in empty space and move/resize feedback over notes. Ongoing drags retain the cursor of their current action.

## Snapping

Use the **SNAP** selector in the note-properties bar to choose **Off**, a fixed note value from **1/1** through **1/128**, or **Adaptive**. Adaptive snapping derives its resolution from the timeline zoom and is the default.

Mouse move/resize, drawing, and knife preview use **soft snapping**: the edited position stays exactly on a nearby snap point until you pull it out of the magnetic region, then moves continuously toward the next point. The mouse pointer itself is not warped. The attraction region accounts for display scaling and is capped on narrow grids; its exact profiles are defined in the [shared snapping contract](../components/timeline-snapping.md#magnetic-curve).

Hold `Shift` to bypass enabled snapping temporarily. Changing the modifier can produce a small bounded position change, without accumulating offsets. Keyboard nudging, explicit quantization, exact property edits, and playhead positioning on the timeline ruler retain discrete behavior.

## Inserted-note length

Use the independent **INSERT LENGHT** selector next to **SNAP** to choose:

- **Adaptive** — the zoom-dependent interval that adaptive snapping would use, regardless of the selected SNAP mode;
- **Last Inserted** — the actual duration of the most recently created note on the active track timeline;
- a fixed note value from **1/1** through **1/128**.

The selected length is a click default, **not a drag minimum**. With snapping enabled, the default end rounds upward to the next valid snap point, including fractional Last Inserted durations; Off/Shift keeps the raw duration. Drawing can shorten below this default. Creating a note updates **Last Inserted** with the actual committed duration; resizing an existing note does not. The default mode is **Last Inserted**.

View, snap, and inserted-note-length state are stored in edit-local UI state and do not create musical undo steps.

## Exact note properties

The properties bar displays:

- number of selected notes;
- `START`;
- `END`;
- `DURATION`;
- `PITCH`;
- `VELOCITY`.

If selected notes have different values, the field displays `—`. Entering a value applies it to all selected notes.

### Editing a field

- double-click to type;
- or focus the read-only field and press `Enter`/`F2`;
- press `Enter` to commit; leaving the field also commits valid input, including clicks into the note grid or velocity lane;
- press `Escape` to cancel;
- use `Tab` or `Shift+Tab` to commit and move between fields;
- use the mouse wheel for one-step changes;
- drag vertically for continuous scrubbing.

Invalid active input is shown in red. Invalid Enter/Tab keeps the field open for correction; leaving the field discards invalid text and restores its displayed value.

### Supported values

| Property | Examples |
|---|---|
| Start/end | `6.2.240`, `6.2`, `6`, `+1/16`, `-120 ticks` |
| Duration | `1/4`, `1/16`, `960 ticks`, `+1/16` |
| Pitch | MIDI number such as `60`, or relative `+1 st`, `-12 st` |
| Velocity | `100`, `+5`, `-10` |

Use MIDI numbers for unambiguous absolute pitch entry. The current name parser differs by an octave from displayed names: displayed C4 is MIDI 60, but typing `C4` currently enters MIDI 72. Detailed formats and this known limitation are documented in [Property-field input](../components/property-field-input.md#note-pitch-and-velocity); component planning/validation is in [NotePropertiesBar](../components/note-properties-bar.md).

## Velocity editor

The velocity lane draws one vertical stem and handle for each visible note. Selected handles keep a white outline.

Use Lasso in this lane, or drag empty space with Pointer, to select notes by their circular handle centres (time and velocity), not by stems or pitch. The selection is shared with the note grid. Shift adds; Ctrl/Command toggles; shrinking and live modifier changes recompute from the original selection. Escape or changing tools cancels and restores it. Explicit Lasso returns to Pointer on release. Outside Lasso, clicking a handle selects its note on release: a normal click replaces the selection, Shift adds, and Ctrl/Command toggles. Clicking does not change velocity. Direct handle dragging retains its previous behavior without changing selection:

- move over a handle to mark its note as hovered;
- drag a handle vertically to change velocity;
- if the hovered note belongs to the current selected MIDI events, all selected notes are changed by the same delta from their individual starting velocities;
- otherwise only the hovered note changes;
- values are clamped to `0..127` in the velocity-lane drag path;
- the reference value updates the remembered last velocity.

Dragging the Velocity field in the exact properties bar previews the changed stems and handles immediately in the velocity lane, before the values are committed on release.

The exact properties bar uses a `1..127` clamp for committed property values, so velocity zero behavior differs between these two editing paths in the current implementation.

## Navigation and zoom

### Two-dimensional pan

Hold the middle mouse button over the note grid and drag in any direction. The grid follows the pointer horizontally through musical time and vertically through pitches. Both axes move together and stop at beat zero, the timeline end-scroll range, and the available MIDI-key range. Follow Playhead pauses until the gesture ends. The gesture works independently of the selected note tool and does not change notes, clips, selection, pending paste, or undo history.

### Horizontal scroll

Use the bottom horizontal scrollbar to move through musical time.

In the note grid:

- `Shift` + mouse wheel scrolls horizontally;
- `Command` modifier + mouse wheel zooms horizontally around the pointer position (`Ctrl` on Windows/Linux, `Command` on macOS through JUCE's command modifier);
- `Shift+Command` + mouse wheel cycles through the MIDI tools in toolbar order and wraps at either end;
- plain mouse wheel scrolls vertically through pitches.

Interactive horizontal zoom is limited to a broad safe range to prevent invalid or unusably extreme view lengths. Nearby discrete zoom scales give equal-rank grid subdivisions uniform pixel coverage, including fractional UI scaling. Small ruler-drag movements accumulate; the pointer's beat remains anchored except when the view is clamped at beat zero.

Opening a clip fits it using the Piano Roll's current layout, also when reopening a previously visited track after resizing the window. Very long clips can require a fitted view wider than the interactive zoom limit; fitting prioritizes complete content visibility. At extreme extents where grid intervals become subpixel, uniform pixel coverage is not guaranteed.

Panning moves grid, notes, clips, velocity, automation, and playhead through the same mapping. No note/clip position or length is rounded to screen pixels. The visible grid stays adaptive regardless of the selected SNAP mode, and its display spacing is independent of transport tempo. Fixed snapping can still place notes between visible grid lines.

### Vertical keyboard zoom

Dragging from the keyboard area into its surrounding component can change vertical scale and scroll. The calculation keeps the initially clicked pitch anchored while clamping visible pitch count and MIDI range.

The Piano Roll's vertical scroll and scale are stored per active-track timeline ID.

## Note name under the pointer

The footer displays the pitch row currently under the pointer while the pointer is inside the note grid. It updates when the pointer crosses into another pitch row and clears when the pointer leaves the grid. Vertical scrolling, zooming, and layout changes recalculate the value even when the pointer itself has not moved. Displayed values are limited to valid MIDI notes `0..127`.

## Keyboard shortcuts

`Command` means `Ctrl` on Windows/Linux and `Command` on macOS.

| Action | Shortcut |
|---|---|
| Pointer / Draw / Range / Eraser / Split / Lasso tool | `Command+1` / `Command+2` / `Command+3` / `Command+4` / `Command+5` / `Command+6` |
| Delete selected notes | `Backspace`, `Delete`, or `Command+X` |
| Copy selected notes | `Command+C` |
| Paste notes in place (pending) | `Command+V` |
| Confirm pending paste | `Enter` |
| Cancel pending paste | `Escape` |
| Duplicate selected notes | `Command+D` |
| Nudge pitch up/down | `Up` / `Down` |
| Nudge time left/right | `Left` / `Right` |
| Nudge one octave | `Command+Up` / `Command+Down` |

Time nudging uses the current best snap type. Pitch nudges use one semitone or twelve semitones.

## Duplication behavior

`Command+D` duplicates the current MIDI-note selection by the selected time range length:

1. source note properties and owning clips are captured;
2. the old selection is cleared;
3. all destination ranges are cleared before any new notes are created;
4. copied notes are added and selected.

Clearing all destinations first prevents one newly created duplicate from erasing another duplicate when several selected notes share a pitch.

## Undo and model updates

Piano Roll operations use the edit's undo manager. Named transactions are used for multi-note changes, copying, movement, splitting, deletion, and property editing. Each Pointer/Draw right-click deletion is one `Delete MIDI Note` undo step. Copying and the provisional `Command+V` preview do not change the model; committing the preview creates one `Paste MIDI Notes` transaction.

Model changes trigger deferred refreshes for:

- note rendering;
- velocity rendering;
- exact property values;
- clip cache/selection coverage;
- keyboard layout;
- scrollbar state.

Deleting selected notes clears selection before removing model objects so property UI cannot retain deleted pointers.

## Clip offsets and displayed time

MIDI notes store positions in clip-content coordinates. The Piano Roll displays notes in project coordinates by accounting for clip start and content offset.

The properties bar uses:

```text
global beat = clip start + note start - clip offset
```

When setting a global start, it converts back to clip coordinates before updating the note.

## Limitations and current behavior

- The MIDI Editor tab requires a selected MIDI clip.
- The active view is track-oriented and may show multiple MIDI clips on that track.
- Some operations use selected clips, while the viewport's note selection can cover all cached MIDI clips on the active track; be mindful of selection context.
- Velocity lane dragging permits zero, while the exact velocity property clamps to one or higher.
- Eraser hover preview is minimal.
- Time-stretch is an arrangement tool and is not implemented as a Piano Roll `ToolStrategy`.
- Piano-key lighting represents routed live MIDI input only and does not encode velocity or arrangement playback.

## Related documents

- [Lower Zone](../ui/lower-zone.md)
- [NotePropertiesBar](../components/note-properties-bar.md)
- [Getting Started](getting-started.md)
- [Architecture Overview](../architecture/overview.md)
- [State and Event Model](../architecture/state-and-events.md)
