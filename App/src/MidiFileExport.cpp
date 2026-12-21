/*

This file is part of NextStudio.
Copyright (c) Steffen Baranowsky 2019-2026.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

*/


#include "MidiFiles.h"

namespace MidiFiles
{
namespace
{
using tracktion::BeatPosition;
using juce::MidiMessage;
using juce::MidiMessageSequence;
constexpr int resolution = 960;

struct Timeline
{
    te::TempoSequence &ts;
    BeatPosition origin;
    tracktion::tempo::Sequence::Position cursor = te::createPosition(ts);
    double offset = quarters(origin);

    double quarters(BeatPosition beat)
    {
        cursor.set(ts.toTime(beat));
        return cursor.getPPQTime();
    }

    double tick(BeatPosition beat) { return std::round((quarters(beat) - offset) * resolution); }

    void addMap(MidiMessageSequence &events, BeatPosition end)
    {
        auto tempo = [&](BeatPosition pos, double bpm)
        {
            events.addEvent(MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / bpm)), tick(pos));
        };
        auto meter = [&](BeatPosition pos, const te::TimeSigSetting &sig)
        {
            events.addEvent(MidiMessage::timeSignatureMetaEvent(sig.numerator, sig.denominator), tick(pos));
        };
        tempo(origin, ts.getBpmAt(ts.toTime(origin)));
        meter(origin, ts.getTimeSigAt(origin));
        for (auto *t : ts.getTempos())
            if (t->getStartBeat() > origin && t->getStartBeat() < end)
                tempo(t->getStartBeat(), t->getBpm());
        for (auto *s : ts.getTimeSigs())
            if (s->getStartBeat() > origin && s->getStartBeat() < end)
                meter(s->getStartBeat(), *s);
    }
};

void addClip(MidiMessageSequence &events, te::MidiClip &clip, Timeline &timeline)
{
    const auto start = clip.getStartBeat();
    const auto end = clip.getEndBeat();
    const auto offset = tracktion::toDuration(clip.getContentStartBeat());
    auto &source = clip.getSequenceLooped();
    const int channel = source.getMidiChannel().getChannelNumber();
    MidiMessageSequence notes;
    for (auto *note : source.getNotes())
    {
        const auto on = std::max(start, note->getStartBeat() + offset);
        const auto off = std::min(end, note->getEndBeat() + offset);
        if (off <= on)
            continue;
        const double tick = timeline.tick(on);
        const int pitch = note->getNoteNumber();
        notes.addEvent(MidiMessage::noteOn(channel, pitch, static_cast<juce::uint8>(note->getVelocity())), tick);
        notes.addEvent(MidiMessage::noteOff(channel, pitch), std::max(tick + 1, timeline.tick(off)));
    }
    // Both getControllerEvents() and Tracktion's loop expansion use an unstable
    // time sort. Read the stored order so bank selects still precede program changes.
    using CC = te::MidiControllerEvent;
    MidiMessageSequence controllers;
    for (const auto &state : clip.getSequence().state)
    {
        if (!state.hasType(te::IDs::CONTROL))
            continue;
        const CC event(state);
        auto beat = event.getBeatPosition();
        if (clip.isLooping())
        {
            if (!clip.getLoopRangeBeats().contains(beat))
                continue;
            beat = beat - tracktion::toDuration(clip.getLoopStartBeats());
        }
        const double at = beat.inBeats();
        const int value = event.getControllerValue();
        const int type = event.getType();
        switch (type)
        {
            case CC::programChangeType: controllers.addEvent(MidiMessage::programChange(channel, value >> 7), at); break;
            case CC::pitchWheelType: controllers.addEvent(MidiMessage::pitchWheel(channel, value), at); break;
            case CC::channelPressureType: controllers.addEvent(MidiMessage::channelPressureChange(channel, value >> 7), at); break;
            case CC::aftertouchType: controllers.addEvent(MidiMessage::aftertouchChange(channel, event.getMetadata(), value >> 7), at); break;
            default:
                if (type >= 0 && type < 128)
                    controllers.addEvent(MidiMessage::controllerEvent(channel, type, value >> 7), at);
        }
    }
    const auto repeats = clip.isLooping() && controllers.getNumEvents() > 0
        ? static_cast<int>(std::ceil((end - clip.getContentStartBeat()) / clip.getLoopLengthBeats())) : 1;
    for (int i = 0; i < repeats; ++i)
    {
        const auto base = offset + clip.getLoopLengthBeats() * i;
        for (auto *event : controllers)
        {
            const auto &m = event->message;
            const auto beat = BeatPosition::fromBeats(m.getTimeStamp()) + base;
            if (beat >= start && beat < end)
                events.addEvent(m.withTimeStamp(timeline.tick(beat)));
        }
    }
    // Stable ordering: apply program and controller changes before simultaneous notes.
    events.addSequence(notes, 0.0);
}
} // namespace

juce::Result write(const juce::File &file, te::Edit &edit, te::AudioTrack *track, te::MidiClip *clip)
{
    const bool arrangement = !track && !clip;
    Timeline timeline{edit.tempoSequence, clip ? clip->getStartBeat() : BeatPosition()};
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(resolution);
    if (arrangement)
    {
        MidiMessageSequence map;
        timeline.addMap(map, edit.tempoSequence.toBeats(te::Edit::getMaximumEditEnd()));
        midi.addTrack(map);
    }
    for (auto *audio : te::getAudioTracks(edit))
    {
        if ((track && audio != track) || (clip && clip->getTrack() != audio))
            continue;
        MidiMessageSequence events;
        events.addEvent(MidiMessage::textMetaEvent(3, clip ? clip->getName() : audio->getName()));
        BeatPosition end;
        for (auto *item : audio->getClips())
            if (auto *source = dynamic_cast<te::MidiClip *>(item); source && (!clip || source == clip))
            {
                addClip(events, *source, timeline);
                end = std::max(end, source->getEndBeat());
            }
        if (events.getNumEvents() == 1)
            continue;
        if (!arrangement)
            timeline.addMap(events, end);
        events.addEvent(MidiMessage::endOfTrack(), std::max(events.getEndTime(), timeline.tick(end)));
        midi.addTrack(events);
    }
    if (midi.getNumTracks() == (arrangement ? 1 : 0))
        return juce::Result::fail("No MIDI events to export.");

    juce::TemporaryFile temp(file);
    {
        juce::FileOutputStream stream(temp.getFile());
        if (!stream.openedOk() || !midi.writeTo(stream, arrangement ? 1 : 0))
            return juce::Result::fail("Could not write the MIDI file.");
        stream.flush();
        if (stream.getStatus().failed())
            return stream.getStatus();
    }
    if (!temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not replace the destination file.");
    return juce::Result::ok();
}
} // namespace MidiFiles
