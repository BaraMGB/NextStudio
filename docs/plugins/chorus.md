# Chorus

## Overview

| Property | Value |
|---|---|
| Type ID | `next_chorus` |
| Category | Effect |
| Channels | Stereo (max 2 outputs) |
| Base Delay | 20 ms (fixed) |

## Controls

| Parameter | Range | Description |
|---|---|---|
| Depth | 0–30 ms | Modulation depth of the delay time |
| Speed | 0.02–10 Hz | LFO modulation speed |
| Width | — | Stereo width of the chorus effect |
| Mix | Dry–Wet | Dry/wet ratio |

## Graph

Live LFO modulation curve showing the current depth and speed settings.

## Automation

Depth, Speed, Width and Mix follow automation during playback and rendering even with the editor closed. Their existing 30 ms smoothing remains active.
