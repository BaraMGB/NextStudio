/*

This file is part of NextStudio.
Copyright (c) Steffen Baranowsky 2019-2026.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

*/


#pragma once

#include "EditViewState.h"

namespace MidiFiles
{
struct Part
{
    juce::String name;
    int channel;
    juce::MidiMessageSequence events; // Quarter-note timestamps, not seconds
    double endQuarter; // Relative to the file origin, including leading rests
    bool selected = true;
};

struct Song
{
    std::vector<Part> parts;
    juce::MidiMessageSequence map;
    bool hasTempo = false, hasMeter = false;
};

struct Options
{
    bool separate = true, tempo = false, meter = false;
    int trackHeight = 80;
    juce::Colour colour = juce::Colours::steelblue;
};

bool accepts(const juce::File &);
juce::File fromDropText(const juce::String &);
juce::Result read(const juce::File &, Song &);
juce::Result insert(te::Edit &, te::SelectionManager &, const Song &, const Options &,
                    tracktion::BeatPosition, te::AudioTrack *target);

// Neither target means the complete arrangement.
juce::Result write(const juce::File &, te::Edit &, te::AudioTrack * = nullptr, te::MidiClip * = nullptr);
void chooseExport(juce::Component &, EditViewState &, te::AudioTrack * = nullptr, te::MidiClip * = nullptr);
void showImport(juce::Component &, EditViewState &, std::shared_ptr<Song>, tracktion::BeatPosition, te::AudioTrack *);
} // namespace MidiFiles
