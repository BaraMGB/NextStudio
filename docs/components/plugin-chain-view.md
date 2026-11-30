# PluginChainView

- Type: reference
- Audience: contributors
- Scope: current rack ownership, layout, ordering and bypass presentation

## Purpose

`PluginChainView` implements the Track Chain shown by the Plugins tab in the Lower Zone. It coordinates the selected track, track presets, modifiers, the plug-in list, horizontally arranged plug-in editors, the channel strip, drag-and-drop, selection, ordering, and scrolling.

User-facing behavior is documented in [Track Chain](../ui/track-chain.md).

## Component structure

```text
PluginChainView
├── track name rail
├── RackPanelToggleButton (Track Presets)
├── PresetManagerComponent
├── RackPanelToggleButton (Modifiers)
├── ModifierSidebar
├── ModifierDetailPanel
├── plugin-list panel
│   ├── juce::Viewport
│   └── RackPluginListItem entries
├── plug-in canvas
│   └── RackContentComponent
│       ├── section frames and add buttons
│       └── PluginChainItemView entries
├── horizontal scrollbar
└── MixerChannelStripComponent
```

The Track Presets and Modifiers panels are collapsed by default. Each keeps a narrow labeled rail for restoring the panel. The controls use the same arrow resources as track headers. Collapsing Modifiers also hides its detail panel without clearing the selected modifier.

## Source responsibilities

| File | Responsibility |
|---|---|
| `App/include/PluginChainView.h`, `App/src/PluginChainView.cpp` | orchestration, selected-track listeners, rack order, rebuilding, selection, layout, and scrolling |
| `App/include/PluginChainRackContent.h`, `App/src/PluginChainRackContent.cpp` | section sizing, plug-in-editor placement, add-button placement, and plug-in-list panel frame |
| `App/src/PluginChainDragDrop.cpp` | typed drag-source classification and plug-in/file drop handling |
| `App/include/RackPluginListItem.h`, `App/src/RackPluginListItem.cpp` | plug-in-list rows, hit testing, menus, row reordering, and cached icons |
| `App/include/RackPanelToggleButton.h`, `App/src/RackPanelToggleButton.cpp` | expanded-header and collapsed-rail controls |
| `App/include/PluginChainSections.h` | MIDI/audio section definitions |
| `App/include/PluginBypassPresentation.h`, `App/src/PluginBypassPresentation.cpp` | renderer-only whole-item grayscale, enabled-state listener, and contrasting vertical bypass badge |
| `App/include/PluginChainLayout.h` | pure scroll-range and reorder-index calculations |
| `App/include/PluginMenu.h`, `App/src/PluginMenu.cpp` | shared plug-in tree construction, favorites/custom-collection projection and deterministic menu ordering |
| `App/include/PluginCollections.h`, `App/src/PluginCollections.cpp` | persistent plug-in identity, favorites and custom-collection metadata |

## Surface rendering

The existing theme colours have explicit semantic roles, not automatic alternation for every GUI child:

| Surface | Theme colour |
|---|---|
| Track Chain container, gaps and canvas outside sections | `BackgroundColour1` |
| Track Presets, Modifiers, modifier-detail frame, plug-in list and MIDI Plugins/Instrument/Audio Effects sections | `BackgroundColour2` |
| Individual plug-in card and its editor ground; modifier editor ground | `BackgroundColour1` |
| Framed groups inside editors, including graphs' surrounding panels, synthesizer sections and embedded preset panels | `BackgroundColour2` |

These permanent surfaces are opaque. Unselected list rows share their panel surface. Rounded corners expose the enclosing surface deliberately, not an additional translucent layer. The shared `PresetManagerComponent` uses Secondary both for track presets and inside instrument cards. Concrete plug-in editors must not repaint their Main ground as Secondary; their existing internal group fills use Secondary. No group is invented around controls that do not already have one. Functional plots, pads, buttons, knobs and highlights retain their own colour roles.

Panel/card/section outlines and list separators use `BorderColour` directly, without alpha attenuation or substitute colours derived from text. The theme, not an automatic contrast rule or a parent's compositing colour, owns the surface and border colours. Track colours still identify headers/rails; selection, hover and drag feedback remain separate interaction overlays. Internal editor graphs/controls and whole-item bypass grayscale retain their own rendering contracts. There are no new theme properties, preset migration or global header-drawing changes.

List text explicitly selects the current theme ink after drawing icons. Cached trash and panel-arrow drawables are recoloured only when their required colour changes, without reparsing SVGs on each repaint. Modifier placeholder ink is refreshed from the current theme before painting its child label. These are presentation-only changes; layout, hit regions, project state and undo ownership are unchanged.

## State ownership

### Application settings

The following `ApplicationViewState` values live under `AppSettings/Behavior`:

- `TrackPresetPanelCollapsed`;
- `ModifierPanelCollapsed`.

They are application-wide workspace preferences, not musical project data. They apply when switching tracks and persist through `AppSettings.xml`. Both default to `true`.

### Edit-local rack state

`EditViewState::trackPluginChainViewState` stores state associated with the current edit and track, including:

- visual rack-item order;
- collapsed individual plug-in editors;
- selected modifier state.

These view changes do not enter musical undo history.

### Transient state

The current horizontal offset, animated scroll target, selected rack item, drag hover, and asynchronous rebuild flags remain component state.

## Layout flow

`PluginChainView::resized()` delegates to three focused stages:

1. `layoutSidePanels()` lays out the optional preset panel, modifier stack/detail, and collapsed rails;
2. `layoutPluginList()` lays out the fixed-width list and its vertical viewport;
3. `layoutRack()` assigns the remaining width to the plug-in canvas and horizontal scrollbar.

Expanded side panels use named constants rather than local numeric widths. A collapsed side panel occupies only `COLLAPSED_PANEL_WIDTH`, returning the remaining space to the plug-in list and canvas.

### Compact Pitch Shifter editor

`PluginChainItemView` selects `PitchShiftPluginComponent` rather than the generic VST parameter list. The [built-in effect contract](built-in-effect-editors.md#compact-pitch-shifter-and-pitch-map) owns its compact geometry, parameter listener and graph-specific gesture/undo rules; [Pitch Shifter](../plugins/pitch-shifter.md) describes user controls. Compressor/Delay responsive layout and EQ/Reverb graph policies are documented in that same scoped effect reference, not repeated in the rack orchestrator.

### Whole-item bypass presentation

Each plug-in `PluginChainItemView` owns `PluginBypassPresentation`, which observes the `enabled` ValueTree property directly with the engine's true default, avoiding CachedValue notification-order delays. Initial bypass, toggles and undo/redo attach/detach its effect immediately; unrelated parameter changes do not perform extra bypass work.

JUCE renders the complete item/subtree at physical resolution; `PluginBypassEffect` desaturates a private image copy and composites using the original alpha. Shared child/source images and track/theme colors are never modified. Active/re-enabled items have no filter/offscreen-effect cost and recover original rendering. Modifier items and separately opened native plugin windows are outside this rack-item treatment.

A high-contrast **BYPASSED** badge reserves a separate lower rail region, including collapsed items, leaving the editor-open button and name disjoint. It remains meaningful for monochrome themes/tracks without covering/moving controls. The list's crossed-out eye indication remains. Controls stay enabled and interactive, with no extra opacity reduction or engine/parameter/DSP state edits.

The view explicitly destroys the presentation before its child editors/base Component; the presentation unregisters its listener and detaches its owned effect. Do not replace this whole-subtree treatment with per-editor color changes that miss independent accents.

## Rack sections and ordering

MIDI tracks expose these sections in signal-flow order:

1. MIDI Plugins;
2. Instrument;
3. Audio Effects.

Audio tracks expose Audio Effects only. `PluginChainSections.h` is the shared source for both canvas and list section definitions.

The persisted rack order contains stable item IDs. Hidden channel-strip tail plug-ins are excluded from the visible order. Conversion between visible plug-in ordinals, visual rack indices, and Tracktion plug-in-list indices is kept explicit because modifiers and hidden plug-ins occupy different domains.

## Plug-in selection menus

After built-in and external plug-ins have been assembled, `PluginTreeBase::sortSubItemsRecursively()` sorts every group by its displayed name. The comparison is case-insensitive and natural, and equivalent names retain registration order. Sorting the shared tree once preserves the category hierarchy and gives both the unfiltered `PluginMenu` and the role-filtered Track Chain add menus the same deterministic category and entry order.

`PluginMenu` overlays populated Favorites and My Collections groups before that original tree. Curated entries are sorted with the same comparison, may intentionally repeat a plug-in available through its manufacturer, and receive monotonically allocated command IDs rather than name hashes. Every command ID maps back to the same owned `PluginTreeItem`, so the creation path is independent of the selected group and cannot collide on duplicate names. Role filtering happens before curated groups are emitted; assigning an audio effect to a custom collection cannot make it available in an instrument or MIDI slot.

`PluginCollections` is application-wide metadata. It does not mutate `PluginDescription::category`, `KnownPluginList`, Tracktion project state or undo history. Internal identities use XML types; external identities use format, file/identifier and JUCE unique IDs.

## Scrolling

The plug-in canvas uses a horizontal content offset and explicit scrollbar. The maximum offset is based on full content width:

```text
max(0, content width - visible canvas width)
```

This guarantees that the complete final plug-in GUI remains reachable on narrow windows. Selection can animate toward an item's left edge; wheel and scrollbar movement stop the animation and clamp the new position.

## Drag-and-drop

`PluginChainDragDrop.cpp` maps external descriptions to a single internal drag-kind enum. Supported sources include:

- plug-in browser entries;
- instrument/effect chooser entries;
- SoundFont files;
- existing plug-in components;
- automation/modifier drags where applicable.

Plug-in creation from browser sources and insertion feedback are centralized so the rack background and add-button paths do not maintain duplicate insertion logic.

## Refresh model

`PluginChainView` observes the selected track, its plug-in list, and its edit-local rack state. `FlaggedAsyncUpdater` separates:

- structural plug-in reconstruction;
- layout-only refreshes.

Callbacks that may outlive a component use `juce::Component::SafePointer` before touching it. Reordering updates the engine and persisted rack order during the drop, but structural reconstruction remains on the existing `FlaggedAsyncUpdater`. It must not call `rebuildView()` synchronously from `itemDropped()`: doing so destroys the JUCE drag source and drop target while `DragImageComponent::mouseUp()` is still dispatching the drop.

## Tests

`PluginChainLayoutTests` covers the pure scroll-range and reorder-destination calculations. `PluginMenuOrderingTests` covers recursive category/entry ordering, case-insensitive natural comparison, stable equivalent names, category preservation, and filtered-order equivalence. `PluginCollectionsTests` covers default/custom collection lifecycle, identity separation, bidirectional favorite ordering with alphabetical ties, multi-collection membership, legacy category migration, cleanup and XML round trips. `DebugSettingsIsolationTests` covers defaults and persistence for the two side-panel settings.

`PluginBypassPresentationTests` exercises the production presentation/filter with RGB/ARGB alpha/source preservation, full parent/child/grandchild rendering, default/initial bypass, undo/redo restoration, teardown, unchanged state/control enablement/hits and badge bounds/contrast. It is role-independent, not complete native testing of every editor. Effect-specific layout/pitch/reset coverage belongs in [built-in effect editors](built-in-effect-editors.md).

`tools/native-plugin-chain-appearance-regression.py` exercises actual rack insertion, opaque surfaces, theme ink, boundaries, panel/card collapse, scrolling, bypass/undo/redo and parameter/model preservation through the debug shell and native pointer/keyboard input. The [test procedure](../development/testing.md#track-chain-appearance) defines the sampled regions and untested scope. Full rack rendering, arbitrary drag/drop combinations and Tracktion insertion still need additional integration/visual tests. Original screenshots and observed large-rack responsiveness are [historical evidence](../archive/changes/complete-bypass-presentation.md), not a formal repaint benchmark or expanded platform/audio certification.

## Related documents

- [Track Chain](../ui/track-chain.md)
- [Built-in effect editors](built-in-effect-editors.md)
- [State and Event Model](../architecture/state-and-events.md)
- [Source Layout](../development/source-layout.md)
- [Testing](../development/testing.md)
