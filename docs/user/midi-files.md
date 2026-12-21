# MIDI files

- Type: procedure
- Audience: users
- Scope: importing and exporting Standard MIDI Files

## Import

1. Drag **one .mid or .midi file** from the Home file browser or your operating system's file manager into the Song Editor. Drop on an unfrozen instrument track or below the tracks to create a new one. File managers that send the local file as an absolute path or a `file://` URI are also supported. The preview follows the project's grid; hold Shift for an unsnapped position.
2. Select the parts to import. Each part represents one track and MIDI channel. Leave **Create separate tracks** enabled to keep the channels. The first selected part goes to the target, with additional instrument tracks immediately below it. Turning this off combines all selected parts into one clip on the first selected channel.
3. By default, the project keeps its tempo and meter. If present in the file, **Import tempo changes** and **Import time signatures** add project-wide changes relative to the drop position. Matching positions are updated. Time signatures snap to whole project beats. Tempo must be 20–300 BPM.
4. Choose **Import** or press Enter. Each clip starts at the drop position, keeps leading rests and ends at its own last matched note-off or just after its last controller event. Empty space after the last event does not overwrite later clips. A merged clip ends at the latest event of the selected parts. The drop preview shows the first part with the default settings.
5. Only the first imported clip is selected. Drag it to move it independently, or select more clips to move them together. The normal overwrite rules still apply to actual overlaps. One Undo reverses the import, including new tracks, timing changes and any resulting changes to the loop range and playback start.

On Linux, use the normal drop position even when **Settings → General → Scaling Factor** is above 1.00. The preview should follow the pointer on the intended track.

The import keeps existing instruments. Add an instrument or route MIDI output to hear a new track. Projects store the imported events, not a link to the original file.

## Export

- Right-click a MIDI clip and choose **Save MIDI Clip As...** to write its visible range starting at time zero. Leading rests within the clip are preserved.
- Right-click an instrument track header and choose **Export Track as MIDI...** to keep the track's position relative to the project start.
- Choose **Export MIDI...** in the render panel for the complete arrangement. Select the destination in the save dialog. The WAV output fields and render range do not apply.

Clip and track files use Standard MIDI File type 0. Arrangement files use type 1, with a tempo and time-signature track plus one track per instrument track containing events. Files use 960 ticks per quarter note. Visible loops are expanded, and notes crossing the clip edges are trimmed. Notes, velocities, MIDI channels, CC, pitch bend, pressure and program changes come from the clips, not plugin output. Simultaneous controller and program changes retain their stored order, including in loop repetitions. Mute, solo, automation, plugin processing and instrument sounds are not exported.

## Limits

Import supports SMF types 0 and 1 with ticks per quarter note, not independent type 2 sequences or SMPTE timing. This is not a lossless MIDI file editor: SysEx, lyrics, markers and other non-channel data besides names, tempo and meter are not transferred. Tempo curves export as discrete changes at tempo points. Use a NextStudio project to retain editing and playback settings.
