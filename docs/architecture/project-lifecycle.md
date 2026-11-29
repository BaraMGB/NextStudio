# Project Lifecycle

- Type: reference
- Audience: contributors
- Scope: current file, save, autosave, recovery and replacement invariants

## Scope

This document describes creation, loading, saving, save-as, unsaved-change handling, autosave, crash recovery, and project replacement. The main implementation is split between:

- `App/include/ProjectLifecycle.h`
- `App/src/ProjectLifecycle.cpp`
- `App/include/MainComponent.h`
- `App/src/MainComponent.cpp`
- `App/include/EditComponent.h`
- `App/src/EditComponent.cpp`
- `App/include/DirectoryBrowser.h`
- `App/src/DirectoryBrowser.cpp`
- `App/src/ProjectsBrowser.cpp`

## File types

### Persistent project

Normal projects use:

```text
.tracktionedit
```

`ProjectLifecycle::isPersistentProjectFile()` performs a case-insensitive extension check. Newly selected targets receive the canonical extension; `normaliseSaveTarget()` preserves the exact existing path for direct saves, including extension case.

### Recovery snapshot

Autosave/recovery files use:

```text
.nextTemp
```

They are stored in Tracktion Engine's temporary directory and are intentionally not treated as normal persistent projects. The loader permits this extension only when the file is known to be a recovery file in the active temporary directory.

## Startup flow

`MainComponent` initializes engine services and built-in plug-ins, then calls `openValidStartEdit()`. Recovery is resolved before a required Setup Wizard is shown, so closing the wizard cannot delete an unoffered snapshot during normal shutdown.

```text
Resolve/create engine temp directory
→ find most recent recovery edit
→ if recovery is valid, setupEdit(recovery file)
→ show Restore Project / Discard Recovery in the Projects sidebar
   ├── Restore: keep the loaded recovery edit
   └── Discard: setupEdit(empty file argument), removing old recovery data
→ after the choice, show the Setup Wizard if required
→ if no valid recovery exists: setupEdit(empty file argument)
```

The recovery choice uses the same embedded Projects workflow surface and interaction lock as unsaved-project decisions. It does not create an `AlertWindow` or enter a modal loop. A restored edit is marked dirty because its `.nextTemp` source is not a persistent project. The loaded snapshot is retained across shutdown until the user successfully saves, explicitly discards, or replaces it.

An empty `juce::File` argument means “create a new project.” It is converted into a new `.nextTemp` target before the Tracktion edit is created.

## Project operation requests

`ProjectsBrowserComponent` does not replace the edit directly. `ProjectWorkflow::Controller` stores a typed pending operation for New, Load, or Quit. A configured operation callback invokes `MainComponent::executeProjectOperation()`, which posts replacement through `MessageManager::callAsync()`.

The Header Quit button and `Ctrl/Cmd+Q` invoke the same `quitApplication` command in `MainComponent`. It calls `requestApplicationQuit()`, also used by the normal native-window close path, rather than calling `JUCEApplication::quit()` from the Header. The command is appended to `KeyPressCommandIDs` so existing command IDs remain stable. Existing setup/project interaction locks disable the Header and command dispatch; they are not bypassed for Quit. The final application exit remains inside the guarded asynchronous project operation, after a clean project or successful Save/Discard decision. The new controls do not change persistence, Undo, recovery retention or save-failure continuation rules.

The Projects and Home directory browsers invoke typed callbacks directly. Home project activation calls `MainComponent::requestProjectOperation()` without an intermediate `ChangeBroadcaster` request state.

The workflow enters `committing` and activates the interaction/engine lock before asynchronous execution. Consequently the edit cannot become dirty after an unsaved-change decision and before replacement.

## Load validation

Before replacing the current edit, `ProjectLifecycle::inspectLoadFile()` checks:

1. the file exists;
2. the extension is supported in the current context;
3. the file is not empty;
4. XML data has an `EDIT` root, or binary `ValueTree` data has type `EDIT`.

Possible statuses are:

- `valid`;
- `missing`;
- `unsupportedExtension`;
- `empty`;
- `invalidData`.

`MainComponent::setupEdit()` maps invalid statuses to a user-visible reason and leaves the current project untouched.

## Unsaved-change decision

Before New, Load, or Quit replaces or closes an existing dirty edit, `ProjectsBrowserComponent` shows an inline decision:

- **Save & Continue** — save and continue only if saving succeeds;
- **Discard & Continue** — explicitly authorize the pending operation;
- **Back** — keep the current project.

If Save requires a target, the typed pending operation survives the embedded Save-As workflow and resumes only after a successful write. Cancel or a failed write discards that operation. Returning to Save As after an error can retry saving, but the retry is standalone and cannot execute the abandoned New, Load, or Quit intent. Home-browser loading and drag-and-drop are routed through the same flow. `setupEdit()` no longer opens a modal unsaved-project alert.

## Safe project replacement

`setupEdit()` follows a defensive order designed to preserve the old project until a valid replacement exists.

### 1. Determine request type

- empty input file: new edit;
- input file inside the engine temp directory: recovery edit;
- other supported file: persistent edit.

### 2. Validate the input

Non-new projects are inspected before any current UI or model is destroyed.

### 3. Respect the workflow decision

The [project workflow](project-workflow.md) handles dirty-state decisions/locking before calling replacement, including the post-lock clean check and deferred execution guard. Cancellation or failed saving prevents that call; `setupEdit()` must not open a second modal unsaved-change decision.

### 4. Construct the replacement first

The replacement is created in a local `std::unique_ptr<te::Edit>`:

- `te::createEmptyEdit()` for a new project;
- `te::loadEditFromFile()` for an existing or recovery project.

Exceptions are logged. A null replacement shows an error and leaves the current edit active.

### 5. Detach current state

Once a replacement exists:

- global selection is cleared;
- custom UI behavior is detached from the old edit;
- edit and transport listeners are removed.

### 6. Destroy old dependents

All components referencing the old edit are destroyed before `m_edit`:

```text
m_editorContainer
m_header
m_editComponent
m_lowerRange
m_sideBarBrowser
m_editViewState
m_edit
```

### 7. Manage recovery files

When loading a recovery edit, its source file must survive replacement. For other switches, old `*.nextTemp` snapshots are removed. The temporary directory is then ensured to exist.

### 8. Install and initialize the replacement

The new edit becomes `m_edit`; focused UI behavior is updated; a new project has its default audio tracks cleared; the temp directory is assigned; playback and transport are initialized; input devices are configured.

If the edit target does not yet exist, Tracktion writes its initial state.

### 9. Recreate edit-bound UI

`EditViewState`, `EditComponent`, `LowerRangeComponent`, `HeaderComponent`, `EditorContainer`, and `SidebarComponent` are reconstructed and connected to the replacement edit.

### 10. Reset startup bookkeeping

Initial setup should not be user-undoable, so undo history is cleared and the edit's changed status is reset.

## Saving and Save As

The Projects sidebar exposes **Save** and **Save As**. `Ctrl/Cmd+S` is registered as the normal save command.

`MainComponent::saveCurrentProject(bool saveAs)` decides whether a target is already available:

- an existing persistent `.tracktionedit` path is saved directly;
- explicit Save As enters the embedded sidebar browser;
- Save for a new `.nextTemp` edit also enters the embedded Save-As browser.

Selection and execution are separated. `DirectoryBrowserComponent` owns reusable asynchronous directory navigation, while `ProjectsBrowserComponent` owns project filtering, filename validation and inline overwrite confirmation. `MainComponent::saveCurrentProjectTo()` delegates the confirmed path to `GUIHelpers::saveEditToFile()`, which never creates a file dialog.

Save As is modal in behavior without a JUCE modal loop. `MainComponent::setProjectWorkflowActive()` stops transport, sends MIDI panic, frees the playback context, disables editor/lower-range and plugin-window component trees, detaches keyboard MIDI, and marks commands inactive. The overlay provides dimming and consumes outside clicks; it is not the enforcement boundary. Normal project browsing remains non-modal, but the lock is activated for the committed replacement.

On success:

1. `EditComponent::projectSaved()` stops/invalidates autosave work and removes recovery snapshots;
2. the window title is updated from the persistent project filename;
3. the filtered Projects directory browser is refreshed when the saved file belongs to its displayed directory;
4. `HeaderComponent::projectSaved()` forwards the confirmed success to `PositionDisplayComponent`. The three-second monotonic deadline begins only when the existing main interaction lock releases, not while Save As is still active.

`PositionDisplayInfoState` owns pending/visible/blocked confirmation state without edit, undo or file dependencies. `PositionDisplayComponent` owns its timer and paints a non-interactive right information section inside the widened display: a persistent edit name plus `Unsaved changes` for temporary/dirty edits, `Up to date` for clean persistent edits, or transient `Saved`. `HeaderLayout::calculate()` keeps the widened display centred and compacts controls at narrow sizes without overlaps. `PositionDisplayLayout` switches between full, compact and minimal presentation: compact mode removes labels before values become unreadable, while minimal mode retains position/time and project/save information ahead of tempo and loop fields. The complete name and status remain available as a tooltip. Theme colours are read at paint time, and long names use an ellipsis. Repeated successful saves replace the text and restart the deadline; late timer callbacks consult the current deadline. A new save attempt or interaction workflow clears previous success. Valid project replacement clears pending feedback before unlocking/destroying the old header; destruction stops its timer. Failed/cancelled writes never queue feedback, and recovery autosave plus internal initial/recording engine writes stay silent. Existing save locking, persistence, errors and continuation semantics are unchanged.

Save results are `saved`, `cancelled`, or `failed` and are compatible with the lifecycle decision helper. Before Save As mutates clip-source and SoundFont-path properties, `ProjectLifecycle::PropertyRollback` snapshots their exact values and whether each property existed. The scope guard restores snapshots unless a successful write explicitly dismisses it. A failed write also restores the previous edit-file retriever and edit name instead of attempting a potentially lossy reverse path conversion. Save failures are displayed inline with the affected path and clear pending continuation intent.

## Autosave

### Triggering dirty state

`EditComponent` listens for `te::IDs::lastSignificantChange`. Each significant change:

- increments `m_autoSaveGeneration`;
- sets `EditViewState::m_needAutoSave`;
- marks another write as queued if a write is already in progress.

A timer runs at `ApplicationViewState::m_autoSaveInterval` milliseconds and calls `saveTempFile()`. Construction also marks the new edit dirty and requests an initial recovery snapshot.

### Conditions that suppress autosave

Autosave returns without writing when:

- `m_isSavingLocked` is true;
- the transport is recording;
- no autosave is needed.

`ScopedSaveLock` is used around operations that should not be snapshotted in an intermediate state.

### Snapshot creation

The edit's `ValueTree` is copied on the message thread. Source paths in the copy are rewritten relative to the recovery target directory where possible. The copy, not the live edit state, is sent to the worker thread.

### Background write

A one-thread pool named `Autosave` serializes the copied tree. `juce::TemporaryFile` writes to a temporary path and atomically overwrites the target when complete. This avoids exposing a partially written recovery file.

Completion returns to the message thread via `MessageManager::callAsync()` and a `Component::SafePointer`.

### Generation counter

The generation identifies the model state represented by a snapshot.

- If the completed write still matches the current generation, `m_needAutoSave` can be cleared.
- If changes occurred during copying or writing, the dirty state remains and another save is queued.
- `projectSaved()` increments the generation, cancels queued work, waits briefly for jobs, and removes recovery files only after autosave has stopped.

This prevents an older background snapshot from incorrectly marking newer changes as saved.

## Recovery cleanup and shutdown

On clean `MainComponent` destruction:

- edit-bound UI and edit objects are destroyed in dependency order;
- application settings are saved;
- the engine temporary directory is removed unless it still contains the active, unpersisted crash recovery.

A restored crash snapshot survives shutdown until it is saved, explicitly discarded, or successfully replaced. If the process crashes, normal shutdown cleanup does not run, likewise leaving a `.nextTemp` file that `openValidStartEdit()` can discover on the next launch.

## Tests

`App/tests/ProjectLifecycleTests.cpp` covers the pure lifecycle rules:

- extension normalization and persistent/recovery distinction;
- save-target selection;
- exact ValueTree property rollback, including properties that did not previously exist;
- project-browser filtering, including case-insensitive extensions;
- load inspection for missing, unsupported, empty, corrupt, wrong-root, XML, binary, and recovery files.

`HeaderPresentationTests` exercises production feedback state, monotonic expiry/restart, deferred activation, clear/cancellation/replacement rules, bounded widened-header layout, and full/compact/minimal position-display geometry at effective widths produced by expanded sidebars. The [native save-feedback procedure](../development/testing.md#save-feedback-validation) exercises real Save/Save As dispatch, the position-display information section and recovery autosave.

`ProjectWorkflowTests` cover failed-save continuation cleanup, recovery-confirmation locking, and deferred-execution guards. Full GUI orchestration, Tracktion edit construction, and the asynchronous autosave worker are not currently integration-tested.

## Invariants

Contributors changing project handling should preserve these invariants:

1. Cancelling the embedded browser never changes the current project.
2. Invalid input never destroys the current project.
3. Cancelling or failing an unsaved-project save never proceeds.
4. The replacement edit is constructed before the current edit is destroyed.
5. Objects referencing an edit are destroyed before that edit.
6. Recovery files are accepted only in an explicit recovery context.
7. Background autosave cannot clear dirty state for a newer generation.
8. A normal successful save removes obsolete recovery files.
9. View/setup bookkeeping does not pollute initial undo history.
10. Clean shutdown removes obsolete temporary recovery data but preserves an active, unpersisted restored snapshot.
11. A discovered crash snapshot is offered in the Projects sidebar before setup UI or normal shutdown can remove it.
12. Recovery, Project Load, and Save As do not create a top-level dialog or enter a modal loop.
13. Save As blocks the rest of the main UI while preserving splitter resizing and outside-click cancellation.

## Related documents

- [Architecture Overview](overview.md)
- [State and Event Model](state-and-events.md)
- [Testing](../development/testing.md)
- [Project workflow controller](project-workflow.md)
- [Shared directory browser](../components/directory-browser.md)
- [Getting Started](../user/getting-started.md)
