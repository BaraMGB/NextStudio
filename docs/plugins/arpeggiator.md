# Arpeggiator

## Overview

| Property | Value |
|----------|-------|
| Type ID | `arpeggiator` |
| Category | MIDI Effect |
| Audio | No (MIDI only) |
| Placement | MIDI plugin section of Track Chain |

Turns held notes into rhythmic patterns. Incoming MIDI notes are arpeggiated according to the selected mode and rate.

## Controls

| Parameter | Range | Description |
|-----------|-------|-------------|
| Mode | Up, Down, Up/Down, Random | Direction pattern for arpeggiation |
| Rate | Musical note values (1/8, 1/16, etc.) | Speed of arpeggiation steps |
| Octave | Octave range | Number of octaves the pattern spans |
| Gate | 0–100% | Note length relative to rate (shorter = staccato, longer = legato) |

## Timing and velocity

Notes are held and released at their actual MIDI timestamps. A note held across a rhythmic step can generate that step even if its press and release occur within one processing block; a later press cannot affect an earlier step. Gate endings are timed within the block, and releasing the final held note ends the active generated note immediately.

Every generated note retains its source note's velocity, including octave-transposed notes in all four modes. Pressing an already-held pitch updates its velocity for subsequent steps. Generated notes use MIDI channel 1; held notes are identified by pitch, not by input channel. Other MIDI messages pass through unchanged.

With playback stopped, the first press starts a fresh pattern at that press's timestamp. Stopping playback releases the active generated note and clears the old held-note pattern.

## Automation

Mode, Rate, Octave and Gate follow automation during playback and rendering without requiring editor refresh. Changing Octave updates the pattern even while the same notes remain held; releasing and pressing them again is not required. Parameter automation and end-to-end host MIDI timing have separate [test coverage and limits](../development/testing.md#arpeggiator-event-timing-and-velocity).
