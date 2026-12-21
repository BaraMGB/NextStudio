# Song Editor implementation

- Type: reference
- Audience: contributors
- Scope: current arrangement interaction contracts

## Purpose and boundaries

The arrangement uses Tracktion clips/tracks and the shared edit selection. `SongEditorView` coordinates clip/range gestures, drag/drop and preview rendering. `TrackLaneComponent` handles lane-local clip hits; `AutomationLaneComponent` handles automation. `EditComponent` composes the timeline, arrangement and [clip inspector](clip-properties-bar.md). This reference describes integration contracts, not every command or UI control; see [Song Editor](../ui/song-editor.md) for operation instructions.

## Source map

| Area | Source |
|---|---|
| Composition, inspector and follow-control wiring | `App/include/EditComponent.h`, `App/src/EditComponent.cpp`, `App/include/TimelineFollowButton.h`, `App/src/TimelineFollowButton.cpp` |
| MIDI clip join validation and command | `App/include/MidiClipJoinCommand.h`, `App/src/MidiClipJoinCommand.cpp`, `App/tests/MidiClipJoinCommandTests.cpp` |
| Track headers, list and insertion policy | `App/include/TrackHeadComponent.h`, `App/src/TrackHeadComponent.cpp`, `App/include/TrackListView.h`, `App/src/TrackListView.cpp`, `App/include/TrackInsertion.h`, `App/src/TrackInsertion.cpp` |
| Shared drag-edge scroll policy | `App/include/DragEdgeScroll.h`, `App/src/DragEdgeScroll.cpp` |
| Middle-button pan geometry | `App/include/PanDragGesture.h`, `App/tests/PanDragGestureTests.cpp` |
| Arrangement, time-range overlay and previews | `App/include/SongEditorView.h`, `App/src/SongEditorView.cpp` |
| Clip body/edge/fade hits, context actions and lane input | `App/include/TrackLaneComponent.h`, `App/src/TrackLaneComponent.cpp`, `App/include/ClipContextActions.h`, `App/src/ClipContextActions.cpp`, `App/tests/ClipContextActionsTests.cpp` |
| Track-aware Wave drops, cancellation and sampler-pad acceptance | `App/include/DragState.h`, `App/include/MainComponent.h`, `App/src/MainComponent.cpp`, `App/include/DrumPadComponent.h`, `App/src/DrumPadComponent.cpp`, `App/src/DrumSamplerView.cpp` |
| Automation input | `App/include/AutomationLaneComponent.h`, `App/src/AutomationLaneComponent.cpp` |
| Shared feasibility and ghost timing | `App/include/ClipGestureLimits.h`, `App/src/ClipGestureLimits.cpp` |
| Timeline and shared snap resolver | `App/include/TimeLineComponent.h`, `App/src/TimeLineComponent.cpp`, `App/include/TimelineSnapResolver.h` |

## Geometry, gesture and model boundaries

The Song Editor ToolHeader owns a right-aligned `TimelineFollowButton`; the global Header Bar no longer owns timeline following. Its enabled state and Page/Continuous mode live in the `SongEditor` view-data node and are independent from track-derived Piano Roll timeline nodes. Legacy global follow properties migrate once to this Song Editor node.

All lanes use the common [timeline view transform](timeline-view-transform.md). Clip bodies and frames retain floating-point edges; previews project actual time endpoints through the TempoSequence rather than translating a fixed pixel width across tempo changes. View-only navigation does not quantize musical data or create edit undo steps.

The authoritative [snapping contract](timeline-snapping.md) classifies hard/discrete and magnetic mouse consumers, inverse anchors, constraints, replay and feedback. Do not re-snap a feasible preview during release. `ClipGestureLimits` shares group feasibility and preview ranges with commit. A valid primary lane alone cannot authorize a group move; every selected destination must pass the same type/bounds checks as commit.

`SongEditorView::setSelectedTimeRangeRaw()` validates an already resolved mouse range without another rounding pass. The discrete setter remains available for explicitly quantized commands. Ordinary lasso remains geometric rather than magnetic.

Arrangement placement/overwrites retain the [central clip overwrite command](../architecture/clip-overwrite-command.md) and its atomic undo/model safeguards. Automation retains its existing live-mutation lifecycle; clip ghost and live-header previews must not be interpreted as approval for a new automation transaction model.

## Folder content collections

Folder lanes use Tracktion `FolderTrack::generateCollectionClips()` rather than a separate aggregation model. Overlapping descendant clips (including nested folders) form transient `CollectionClip` blocks; touching clips normally remain separate. The lane paints an opaque, subtly folder-tinted body and per-child-track coloured strips whether the folder is expanded or collapsed. `FolderCollectionDrawing.h` is shared with the drag preview: it uses contrast-adjusted frame/selection colours against the actual lane background (including Light's dark arrangement), a distinct hover surface, and stable separated child rows. A compact clip-count caption, with the folder name on wide blocks, is shown only when space permits; dense/narrow collections prioritise their contents. Time projection and visible-area clipping use the same lane transform as ordinary clips.

`TrackLaneComponent` listens to the folder subtree and coalesces regeneration through `AsyncUpdater`, after engine listeners have marked collections dirty. Initial construction, pending input hits and drag completion also refresh collections; painting never generates or mutates selection. The engine carries indirect selection across regenerated blocks. Lasso resolves folder rectangles to real clip states so its existing snapshot/add/toggle/shrink semantics remain identity-based.

`FolderCollection.h` provides deduplicated selection expansion and a drag guard retaining both collections and owning tracks. A grabbed collection and other selected collections are pinned with `setDragging(true)` until completion/cancellation. Source membership, tracks and positions are validated; competing model edits cancel the gesture. Escape/tool changes restore the captured selection, and the rest of the cancelled press cannot commit. `SharedSelectionSnapshot` falls back to live child clips if a captured virtual collection has since been destroyed.

Collection body gestures use the collection start as the magnetic anchor and constrain the delta across its real contents. They are horizontal only: clips retain their child tracks. Preview does not mutate the model; collection ghosts include the caption and all child strips, with each endpoint projected at its destination time even across tempo changes. Source collections are dimmed during a collection move/copy, keeping the destination legible when child lanes are hidden. Move/copy and duplicate expand selection through `getClipSelectionWithCollectionClipContents()` and retain the central overwrite command, automation-follow policy and single transaction. Delete expands the same selection and creates one transaction. Selecting both a parent collection and its children never processes a clip twice. Folder bus automation and track/plugin settings are not copied as clip contents.

Collection blocks have no resize, fade or gain handles. The Knife splits every represented child clip crossing the pointer while retaining child tracks and a single undo transaction. Per-clip fields stay disabled for a collection-only selection; the inspector still counts the contained clips and shows the union timing during its drag. Open the folder and select real clips for other per-clip edits. Collection identity is not persisted; saving/reloading reconstructs it from the unchanged engine child-track schema.

Model coverage lives in `App/tests/FolderCollectionTests.cpp`; real collapsed-folder input coverage lives in `tools/native-folder-collection-regression.py`. See [Testing](../development/testing.md#folder-collection-validation).

## MP3 Wave-clip playback

`AudioClipPlayback::useDirectMp3Playback()` in `App/include/AudioClipPlayback.h` sets `proxyAllowed=false` for MP3-backed Wave clips, matching Tracktion's `Edit::createEditForPreviewingFile()`. The arrangement then uses the buffered source decoder rather than relying on a separate cached WAV. An unreadable cached proxy must not make an otherwise playable MP3 silent. Other formats keep their existing playback policy.

`ClipEditing::applyOverwrite()` applies this policy within the placement transaction, so insertion/copy and undo/redo retain it. `MainComponent::setupEdit()` also applies it to MP3 clips in loaded projects, including nested container contents, before the playback/UI hierarchy is created. The flag is persisted in clip state; startup housekeeping remains outside the user's undo history.

Waveform loading is separate from audio playback: `SimpleThumbnail` forwards JUCE thumbnail changes through `ThumbNailManager` to repaint `SongEditorView`. The cache tracks the source file as well as the clip ID. See [audio import validation](../development/testing.md#audio-import-and-waveform-refresh) for actual device-output checks.

## Clip context actions, Wave export and track-aware plug-in drops

A plain clip press records pending selection instead of immediately replacing the current Track List selection. A release without dragging applies the normal click/Ctrl-toggle result. Once a drag begins, `TrackLaneComponent` selects the grabbed clip as required by arrangement move/copy helpers while retaining selected tracks; this keeps the currently displayed Track Chain available. Fade gestures remain on their direct path. Drop completion clears pending click state so a pad drop cannot also move the source clip.

Wave body drags start a JUCE drag with the `WaveClip` description in parallel with the arrangement preview. Its JUCE drag image stays in the main drag container alongside both supported targets (track headers and Drum Sampler pads); it does not open a second native window or take activation away from the editor. `DragState::targetTrack` is the host-owned routing target and `dropTargetAcceptsDrop` is the current target's acceptance signal. `TrackHeaderComponent` accepts that description, updates the target track, keeps the dragged clip selected during hover and makes itself the sole selected track. If the Lower Zone is showing Mixer or MIDI Editor, the header activates `LowerRangeView::pluginRack` through `EngineHelpers::setLowerRangeTrack()`. Plug-ins do not own global selection.

A sampler pad reports valid-pad enter/move/exit through the shared drag source but does not select tracks. On release, `TrackLaneComponent` confirms that the JUCE `WaveClip` drag is still active, ends the arrangement gesture first and commits the accepted target track selection. This ordering prevents the Wave clip from moving in the arrangement and keeps the destination chain visible before JUCE dispatches `itemDropped()`. `MainComponent::dragOperationEnded()` notifies the source lane when JUCE ends first (Escape or external cancellation); the lane then cancels its parallel arrangement gesture so the later mouse-up cannot commit a move or stale target.

The JUCE clip snapshot is an external-target affordance, not the arrangement preview. `TrackLaneComponent` replaces it with a transparent image while the pointer is inside any arrangement `TrackLaneComponent` and restores it over headers, the Lower Zone and other non-lane components. The normal arrangement ghost remains authoritative inside lanes.

`TrackLaneComponent` provides one body context menu for Wave and MIDI clips while fade-handle right-click remains reserved for fade curves. Rename uses an asynchronous `AlertWindow` and explicitly focuses/selects the text editor. Delayed focus retries account for window managers that activate the newly shown window after the first request. `ClipContextActions` owns the model operations: rename rejects an empty trimmed name and creates one `Rename Clip` undo transaction; delete acts on the clicked clip rather than the current multi-selection, starts one `Delete Clip` transaction and removes track automation in that clip's range before detaching it.

**Render to New Track** calls `EngineHelpers::renderCliptoNewTrack()` with the clicked clip. `ClipContextActions::createRenderPlan()` validates edit membership, positive range and track membership; constructs the render mask with `BigInteger::setBit(trackIndex)`; and supplies the exact clip list to `Renderer`. The resulting WAV is inserted on a new audio track at the source start while the source remains unchanged. Invalid or failed rendering does not insert a track and is reported by the menu callback.

`EngineHelpers::renderWaveClipToFile()` validates clip membership/range/track and renders only that clip over its edit range. It renders to a non-conflicting temporary WAV beside the requested destination and replaces the destination only after success, preserving an existing file when rendering fails. The Wave-only **Save As...** action uses an asynchronous `FileChooser` retained by the callback and a `SafePointer` to the lane. `ApplicationViewState` keeps the chosen parent directory as transient session state; the first chooser and any missing remembered directory fall back to the configured Samples directory. This value is intentionally not serialized.

Drum-pad drop rendering chooses a non-conflicting final file in the configured Samples directory. Rendering and sampler state changes may run nested callbacks and synchronously rebuild the plug-in view, so `DrumPadGridComponent` clears component-owned hover feedback before those operations, performs sampler mutation through retained engine objects and only revisits the UI through `SafePointer`. Pad selection is applied only after the source file is valid or rendering succeeded; a lifetime-independent view-state callback persists the index before sampler mutation, a surviving view refreshes the Sound Editor afterwards, and a rebuilt view restores the same index. Pad text changes must repaint immediately.

## MIDI files

See [MIDI file workflow](../user/midi-files.md) for user-facing options. `SongEditorView` accepts internal browser drags, native file lists and text drops. JUCE on X11 can choose `text/plain` before `text/uri-list` based on the source’s format order. `MidiFiles::fromDropText` accepts one existing local MIDI file as an absolute path or a local `file://` URI. Only URIs are percent-decoded, preserving literal plus signs. All adapters share preview, hit testing, snapping, drop validation and cleanup. The parsed MIDI data belongs to the drag and then to the asynchronous import dialog; there is no source-file dependency after insertion.

`App/src/MidiFileImport.cpp` reads Standard MIDI Files with JUCE and groups channel messages by track and channel. Use the tempo sequence's PPQ position to convert quarter notes to project beats across meter changes. Optional map updates remap the existing arrangement before placement. Tracktion remaps loop points and playback start outside its undo manager, so the import records those changes explicitly for rollback, Undo and Redo. Every part has its own end in quarter notes, independent of unmatched note-offs, trailing end-of-track markers and other parts. An instantaneous event needs one tick of room at the right edge. Preview uses the first default part; only a merged import uses the maximum selected end. Track creation and `ClipEditing::applyOverwrite` share the import transaction via `joinCurrentTransaction`; the caller must roll back preparation on preflight failure. Select only the first result and let Tracktion close the transaction after the asynchronous clip sort, or the sort can consume a separate Undo. The project stores ordinary Tracktion instrument tracks and MIDI clips. `MidiFileDialogs.cpp` guards asynchronous targets and holds the save lock only for model changes.

`App/src/MidiFileExport.cpp` expands looped source sequences and intersects notes with the visible clip range in beats. For controllers, expand the stored sequence directly: Tracktion's sorted controller list can reorder simultaneous bank selects and program changes, even during loop expansion. Export uses a clip-relative or project-relative PPQ origin and writes through a temporary file. It does not create playback graphs or change selection. See [validation](../development/testing.md#midi-file-validation).

## Joining MIDI clips

`MidiClipJoining` accepts at least two explicitly selected MIDI clips only when they belong to one track and occupy consecutive positions in that track's time-sorted clip list. A temporal gap does not break adjacency, but any unselected intervening clip does. Frozen tracks and mixed or cross-track selections are rejected before mutation. MIDI channel, MPE mode, quantisation, groove, clip volume, mute and bank-change settings must also match because one result clip cannot preserve different per-source playback settings. Rejections are shown as a five-second message bubble in the Song Editor.

The command consolidates events with Tracktion MIDI-list operations: the result spans the earliest start through the latest end, gaps remain silent, visible loop repetitions are expanded, and notes/controllers/SysEx outside each source clip boundary are trimmed. Source offsets are converted from both timeline endpoints so clips trimmed across tempo changes retain the correct visible events and positions. Missing common playback properties are copied explicitly to the new non-looped clip, which replaces the sources and becomes the sole clip selection. Validation, insertion, event copying and source removal are enclosed in one `Join MIDI clips` undo transaction; a failed merge rolls back the current transaction and restores the source selection.

## Track insertion hierarchy

Global add controls and empty-list actions append at the top-level end. Non-Master header actions resolve an explicit `TrackInsertPoint`: **Add Track Below** inserts after the target among its siblings, while **Add Track to Folder** appends to the folder's direct children. The Master header exposes neither insertion action. Folder targets are expanded after successful child creation. Instrument, audio and folder creation share the same placement policy, selection/lower-range update and one undo transaction; nested folders remain supported. Audio and instrument creation stops an active recording before modifying the track model.

Dropping a track on empty Track List space uses the same top-level-end policy. Dropping on a normal header retains the existing before-target behavior, while dropping on a folder appends to its direct children. Placement must use sibling/parent relationships rather than the last item in the recursively flattened track list.

## Canvas clicks and transport positioning

Arrangement canvas clicks never reposition the transport or its stored playback
start, including either click of a double-click that creates a MIDI clip (#98).
`TrackLaneComponent` retains immediate double-click insertion and its normal
clip/selection/tool dispatch. `TimeLineComponent` alone owns click-to-position
through the ruler above its loop lane. `EditComponent`'s recursive canvas mouse
listener handles middle-button panning only; it must not reintroduce a pending
left-click seek or a double-click-delay timer.

## Middle-button panning

`EditComponent` receives recursive mouse-listener events from the scrollable Arrangement Area and the fixed Master lane, and owns the complete middle-button pan lifetime. It captures the pointer and both view origins at mouse-down, then evaluates every drag from screen coordinates so vertically moving lane components cannot distort the delta. Horizontal pixels are converted with the captured beats-per-pixel scale and vertical pixels use the arrangement scrollbar's native units. Both requested starts are clamped to the existing beat and scrollbar ranges before being applied through `EditViewState::setNewStartAndZoom()` and `setVerticalScrollPosition()`, keeping Track List headers, lanes and scrollbars synchronized.

A middle-button press is rejected when another mouse button owns an edit gesture, and releasing the middle button ends panning even if another button remains held. Lane, automation and selected-range handlers do not start selection or model interactions for middle-button events. While panning, the timeline's transient position follower is suspended without changing its persisted enabled state or mode. Acquiring the gesture's reference-counted `EditViewState::FollowPause` discards stale Page interpolation; release drops only that owner's pause, and following resumes from the manually chosen view once no owner remains. The gesture displays the hand cursor, restores the prior contextual cursor on release, changes only edit-local view state and creates no undo transaction. `PanDragGesture` uses absolute anchors so clamping cannot accumulate view-state drift; its direction, independent axes, limits, reverse movement and invalid-input handling are covered by `PanDragGestureTests`.

## Clip and lasso edge scrolling

`SongEditorView` requests JUCE `beginDragAutoRepeat(1000 / 60)` when a captured lane drag enters an edge zone. Only dispatched `mouseDrag` (including JUCE repeat) advances the shared `DragEdgeScroll` ramp; modifier/geometry replay and `mouseUp` update the preview but never advance the view. Raw screen input remains separate from the clamped interaction point; the right edge excludes the overlaid vertical scrollbar. Horizontal deltas use the current beats-per-pixel transform and existing timeline limits. Vertical deltas pass through an owner callback to `EditComponent::setVerticalScrollPosition()`, synchronizing headers, lanes and the scrollbar. The callback is detached and the editor's auto-repeat request stopped before owner teardown.

Clip moves/copies use content-space pointer coordinates (local X plus the current view origin in pixels) for both the press and replay. A horizontal pan therefore contributes once, whether caused by edge scrolling or Page/Continuous follow before reaching the edge. Zoom, DPI, component geometry and snap-grid changes still re-anchor. Wave previews use the provisional clip position for waveform clipping and fades. `TrackLaneComponent` replays from the current screen pointer through its new lane transform, recomputes feasible time delta, snap feedback and destination, and commits the same clamped destination on release. Existing group/type validation, overwrite, automation-follow, copy and single-undo contracts remain authoritative. Folder collections use horizontal scrolling only and retain child tracks.

Lasso replay retains its original beat/lane anchor and recomputes clip or automation-point membership through the existing snapshot policy. Returning to the quiet area, reaching both axis limits, release, cancellation, invalid source/clip or teardown stops edge scrolling; an unblocked diagonal axis may continue. Lasso endpoints include the viewport boundary so point centres at beat zero remain selectable. The first applied horizontal scroll acquires a timeline-specific `EditViewState::FollowPause`, independent of auto-repeat. Cancelling an edge-scrolling clip move/copy transfers the pause to the held pointer press before clearing the drag. Matching late motion is ignored; the matching release drops the pause without committing. Loss of application focus cancels the gesture and releases transient Follow state; internal JUCE focus changes do not constitute an external focus change. A late native drop from a cancelled Wave gesture must not expose the source clip. There is no Song Editor scroll or release watchdog. External Wave drag imagery uses the raw screen position, not the clamped arrangement destination. Scrolling is view-only. Clip resizing/stretching, fades, gain, Range gestures and external file drops do not request edge repeat. Production-input coverage is maintained in [Testing](../development/testing.md#editing-edge-scroll-validation).

## Track reorder auto-scroll

Once `TrackHeaderComponent` starts a Track drag, it forwards the owning mouse source to `TrackListView`. The list samples the current screen pointer at 60 Hz and feeds its vertical position to the shared `DragEdgeScroll` policy, so moving header bounds never make cached local coordinates stale. The edge velocity ramps inside the top or bottom 40 pixels and remains capped when the pointer is outside the visible list.

`TrackListView` delegates each requested pixel delta to `EditComponent`, which clamps it through the existing vertical scrollbar and synchronously applies the resulting position to `EditViewState`, the Track List and the arrangement lanes. Scrolling is view-only and never mutates track order or creates undo state; the existing drop target alone performs the reorder. Because JUCE updates `DragAndDropTarget` hover state only on pointer movement, each applied timer scroll also hit-tests the newly positioned headers and synchronizes their visual destination feedback. This keeps the highlighted drop target under a stationary pointer accurate without synthesizing mouse events or changing final drop resolution.

The timer stops in the quiet area, at a scroll limit, on release/drop/cancellation, when the source or drag container becomes invalid, and during list teardown. At a scroll limit, the last valid target feedback remains visible until the next pointer event or drag teardown. Leaving the component does not itself stop the timer because outside-pointer scrolling is part of the contract. Track-height resizing and non-Track drags do not participate.

## Object lasso and TimeRange

The [shared selection contract](selection-gestures.md) separates object lasso from range creation. `SongEditorView` projects beat/lane anchors, delegates automation marker hits to their lanes, and applies a snapshot-based replace/add/toggle set through the existing selection manager. Ordinary lasso never creates a hidden TimeRange on release. Range has independent begin/update/end/cancel APIs and retains the existing snapped interval, selected-track/automation and overlay editing behavior. Escape/tool changes restore valid original selection and suppress late release events.

## Cursor working areas and stationary changes

- Knife uses the split cursor throughout clip-capable lanes, including clip gaps, without requiring an individual clip hit. Non-clip lanes such as Master use the normal pointer. The cut line still needs a valid clip/split hit.
- Lasso/Range retain selection cursors in empty space. Pointer/Time Stretch use contextual body/edge/fade feedback over editable objects and the normal pointer elsewhere.
- Active clip drags retain action cursors rather than having hover policy reapplied.

`TrackLaneComponent::refreshCursor(mods)` obtains the actual current mouse position, recomputes clip/edge/fade hits and reuses the private cursor selector. It skips active clip drags. A previous Range overlay hover cannot stand in for lane hit state after a tool change.

`SongEditorView::setTool()` cancels an interaction when the mode changes, synchronizes toolbar state and refreshes lanes. Master is external to its lane collection and is refreshed directly when it owns the pointer. The time-range overlay shares its position-based cursor update between hover and mode changes. JUCE may keep the previous component as cursor owner until the mouse moves, so `setTool()` resolves the effective new target and supplies its cursor to the stationary previous owner. Pointer's selected-range body and both edges must take precedence over underlying clip/gap cursors where the overlay is hit.

This is a direct cursor assignment/hit-test contract, not a separate policy or gesture layer. Do not introduce fake hover events or alter editing actions, snapping, persistence or undo to refresh a cursor.

## Live values and feedback

`SongEditorView` publishes pointer-free clip timing through the transient edit-local callback connected by `EditComponent`; the inspector uses the same feasible range as the ghost. [Shared feedback](timeline-snapping.md#snap-feedback-and-live-values) owns snap state/rendering and [ClipPropertiesBar](clip-properties-bar.md#live-canvas-values) owns field display/focus handling. A Piano Roll clip-overlay gesture can update arrangement clip values, but its snap signal belongs to the originating Piano Roll timeline.

## Validation and limitations

Use [Testing](../development/testing.md#timeline-cursor-validation) for native cursor checks; a helper returning booleans would not exercise JUCE cursor ownership or OS cursor images. The [#90 historical record](../archive/changes/tool-cursor-working-areas.md) preserves original before/after results and coverage limits, not current setup instructions.

Helper/model coverage does not certify every event dispatch, automation/stretch/overlay combination, platform or monitor transition. Scope each runtime result explicitly. UI behavior and the existing product workflow still require maintainer review.
