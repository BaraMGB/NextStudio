# Filter

## Overview

| Property | Value |
|---|---|
| Type ID | `next_filter` |
| Category | Effect |
| Channels | Mono, Stereo |
| Default | Lowpass, 1400 Hz, 24 dB/oct |

## Controls

| Parameter | Range | Description |
|---|---|---|
| Frequency | 20–20000 Hz | Cutoff frequency |
| Resonance | 0.3–6.0 | Emphasis at the cutoff point |
| Mode | Lowpass / Highpass | Filter topology |
| Slope | 12, 24, 36, 48 dB/oct | Steepness of the filter roll-off |

## Graph

Live filter frequency response curve showing the current mode, cutoff, resonance, and slope.

## Automation

All four controls follow automation during playback and rendering, independently of editor refresh. Frequency and resonance retain their 30 ms smoothing; mode and slope follow the current processing block's values.
