/*

This file is part of NextStudio.
Copyright (c) Steffen Baranowsky 2019-2026.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

*/


#include "MidiFiles.h"
#include "ClipOverwriteCommand.h"
#include "TrackInsertion.h"

namespace MidiFiles
{
using tracktion::BeatPosition;
using juce::Result;

bool accepts(const juce::File &file)
{
    return file.hasFileExtension("mid;midi");
}

juce::File fromDropText(const juce::String &text)
{
    auto path = text.trim();
    if (path.startsWithIgnoreCase("file://"))
    {
        // Decode the URI only once. A literal '+' is not a space in a file path.
        path = path.substring(7);
        if (path.startsWithIgnoreCase("localhost/"))
            path = path.substring(9);
        if (!path.startsWithChar('/') || path.containsAnyOf("?#") || path.contains("%00"))
            return {};
        path = juce::URL::removeEscapeChars(path.replace("+", "%2B"));
       #if JUCE_WINDOWS
        path = path.substring(1);
       #endif
    }

    if (path.containsAnyOf("\r\n") || path.startsWith("//"))
        return {};
   #if JUCE_WINDOWS
    if (!juce::CharacterFunctions::isLetter(path[0]) || path.substring(1, 2) != ":" || !path.substring(2, 3).containsAnyOf("/\\"))
        return {};
   #else
    if (!path.startsWithChar('/'))
        return {};
   #endif
    const juce::File file(path);
    return accepts(file) && file.existsAsFile() ? file : juce::File();
}

Result read(const juce::File &file, Song &song)
{
    song = {};
    juce::FileInputStream stream(file);
    juce::MidiFile midi;
    int type = -1;
    if (!stream.openedOk() || !midi.readFrom(stream, true, &type))
        return Result::fail("Cannot read this MIDI file.");
    if ((type != 0 && type != 1) || midi.getTimeFormat() <= 0)
        return Result::fail("Expected a type 0 or 1 MIDI file with ticks per quarter note.");

    const double ppq = midi.getTimeFormat();
    for (int i = 0; i < midi.getNumTracks(); ++i)
    {
        juce::String name;
        std::map<int, juce::MidiMessageSequence> channels;
        for (auto *event : *midi.getTrack(i))
        {
            auto m = event->message;
            m.setTimeStamp(m.getTimeStamp() / ppq);
            if (m.isTrackNameEvent())
                name = m.getTextFromTextMetaEvent().trim();
            else if (m.isTempoMetaEvent())
            {
                if (m.getMetaEventLength() != 3 || m.getTempoSecondsPerQuarterNote() <= 0)
                    return Result::fail("Invalid tempo event.");
                song.hasTempo = true;
                song.map.addEvent(m);
            }
            else if (m.isTimeSignatureMetaEvent())
            {
                if (m.getMetaEventLength() < 2 || m.getMetaEventData()[0] == 0 || m.getMetaEventData()[1] > 6)
                    return Result::fail("Invalid time signature.");
                song.hasMeter = true;
                song.map.addEvent(m);
            }
            else if (m.getChannel() > 0 && !m.isNoteOff())
            {
                auto &events = channels[m.getChannel()];
                events.addEvent(m);
                if (m.isNoteOn())
                {
                    // Only matched releases contribute to the clip and its overwrite mask.
                    const auto *off = event->noteOffObject;
                    if (!off || off->message.getTimeStamp() <= event->message.getTimeStamp())
                        return Result::fail("A MIDI note has no valid end.");
                    events.addEvent(off->message.withTimeStamp(off->message.getTimeStamp() / ppq));
                }
            }
        }
        if (name.isEmpty())
        {
            name = file.getFileNameWithoutExtension();
            if (midi.getNumTracks() > 1)
                name += " " + juce::String(i + 1);
        }
        for (auto &[channel, events] : channels)
        {
            // The overwrite region must not extend to other channels or a trailing
            // end-of-track marker. Include instantaneous events at the right edge.
            double endQuarter = 0;
            for (auto *event : events)
            {
                const auto &m = event->message;
                endQuarter = std::max(endQuarter, m.getTimeStamp() + (m.isNoteOff() ? 0.0 : 1.0 / ppq));
            }
            song.parts.push_back({name, channel, std::move(events), endQuarter});
        }
    }
    if (song.parts.empty())
        return Result::fail("No MIDI channel events found.");
    return Result::ok();
}

namespace
{
// Tracktion remaps these positions outside the edit's UndoManager.
struct TransportPositions
{
    explicit TransportPositions(te::TransportControl &transport)
        : start(transport.startPosition.get()), loop(transport.getLoopRange()) {}

    tracktion::TimePosition start;
    tracktion::TimeRange loop;
};

class TransportRemap final : public juce::UndoableAction
{
public:
    TransportRemap(te::TransportControl &t, TransportPositions original)
        : transport(t), before(original), after(t) {}

    bool perform() override { return apply(after); }
    bool undo() override { return apply(before); }

private:
    bool apply(const TransportPositions &positions)
    {
        if (before.start != after.start)
            transport.startPosition = positions.start;
        if (before.loop != after.loop)
            transport.setLoopRange(positions.loop);
        return true;
    }

    te::TransportControl &transport;
    const TransportPositions before, after;
};

Result applyMap(te::Edit &edit, const Song &song, const Options &options, BeatPosition start)
{
    auto &ts = edit.tempoSequence;
    te::EditTimecodeRemapperSnapshot snapshot;
    snapshot.savePreChangeState(edit);
    for (auto *event : song.map)
    {
        const auto &m = event->message;
        auto cursor = te::createPosition(ts);
        cursor.set(ts.toTime(start));
        cursor.setPPQTime(cursor.getPPQTime() + m.getTimeStamp());
        const auto beat = cursor.getBeats();
        if (options.tempo && m.isTempoMetaEvent())
        {
            const double bpm = 60.0 / m.getTempoSecondsPerQuarterNote();
            if (bpm < te::TempoSetting::minBPM || bpm > te::TempoSetting::maxBPM)
                return Result::fail("Tempo outside the supported range (20–300 BPM).");
            auto &previous = ts.getTempoAt(beat);
            if (std::abs((previous.getStartBeat() - beat).inBeats()) < 1.0e-8)
                previous.set(previous.getStartBeat(), bpm, 1.0f, false);
            else
                ts.insertTempo(beat, bpm, 1.0f);
        }
        if (options.meter && m.isTimeSignatureMetaEvent())
        {
            int n, d;
            m.getTimeSignatureInfo(n, d);
            const auto rounded = tracktion::roundToNearestBeat(beat);
            auto *meter = &ts.getTimeSigAt(rounded);
            if (meter->getStartBeat() != rounded)
                meter = ts.insertTimeSig(rounded).get();
            meter->numerator = n;
            meter->denominator = d;
        }
    }
    ts.updateTempoData();
    auto &transport = edit.getTransport();
    const TransportPositions before(transport);
    snapshot.remapEdit(edit);
    if (before.start != transport.startPosition.get() || before.loop != transport.getLoopRange())
        edit.getUndoManager().perform(new TransportRemap(transport, before));
    return Result::ok();
}
} // namespace

Result insert(te::Edit &edit, te::SelectionManager &selection, const Song &song, const Options &options,
              BeatPosition start, te::AudioTrack *target)
{
    if (target && (target->isFrozen(te::Track::anyFreeze) || !target->state.isAChildOf(edit.state) || !target->state.getProperty(IDs::isMidiTrack)))
        return Result::fail("Select an instrument track.");
    double selectedEnd = 0;
    for (const auto &part : song.parts)
        if (part.selected)
            selectedEnd = std::max(selectedEnd, part.endQuarter);
    if (selectedEnd <= 0)
        return Result::fail("No tracks selected.");

    edit.getTransport().stopIfRecording();
    auto &undo = edit.getUndoManager();
    undo.beginNewTransaction("Import MIDI");
    te::Edit::UndoTransactionInhibitor inhibit(edit);
    te::TransportControl::ReallocationInhibitor graph(edit.getTransport());
    auto rollback = [&](const Result &error)
    {
        undo.undoCurrentTransactionOnly();
        return error;
    };
    if (options.tempo || options.meter)
    {
        if (auto result = applyMap(edit, song, options, start); result.failed())
            return rollback(result);
    }

    auto &ts = edit.tempoSequence;
    auto cursor = te::createPosition(ts);
    const auto time = ts.toTime(start);
    cursor.set(time);
    const double ppqStart = cursor.getPPQTime();
    cursor.setPPQTime(ppqStart + selectedEnd);
    const auto selectionEnd = ts.toTime(cursor.getBeats());
    if (selectionEnd <= time || selectionEnd > te::Edit::getMaximumEditEnd())
        return rollback(Result::fail("MIDI file exceeds the project range."));

    std::vector<ClipEditing::Placement> placements;
    for (const auto &part : song.parts)
    {
        if (!part.selected)
            continue;
        if (!target || !placements.empty())
        {
            auto point = target ? TrackInsertion::afterTrack(*target) : TrackInsertion::atEndOfEdit(edit);
            auto track = edit.insertNewAudioTrack(point, nullptr);
            if (!track)
                return rollback(Result::fail("Could not create an instrument track."));
            target = track.get();
            target->state.setProperty(IDs::isMidiTrack, true, &undo);
            target->state.setProperty(te::IDs::height, options.trackHeight, nullptr);
            target->state.setProperty(IDs::isTrackMinimized, false, nullptr);
            target->setColour(options.colour);
            target->setName(part.name);
        }
        auto &p = placements.emplace_back();
        p.mode = ClipEditing::PlacementMode::insertMidi;
        p.destination = target;
        p.name = part.name;
        cursor.setPPQTime(ppqStart + part.endQuarter);
        p.finalPosition.time = {time, options.separate ? ts.toTime(cursor.getBeats()) : selectionEnd};
        p.finalize = [&, source = &part](te::Clip &clip)
        {
            auto &seq = static_cast<te::MidiClip &>(clip).getSequence();
            seq.setMidiChannel(te::MidiChannel(source->channel));
            auto append = [&](const Part &input)
            {
                auto events = input.events;
                for (auto *event : events)
                {
                    auto &m = event->message;
                    cursor.setPPQTime(ppqStart + m.getTimeStamp());
                    m.setTimeStamp((cursor.getBeats() - start).inBeats());
                    m.setChannel(source->channel);
                }
                events.updateMatchedPairs();
                seq.importMidiSequence(events, nullptr, {}, &undo);
            };
            if (options.separate)
                append(*source);
            else
                for (const auto &input : song.parts)
                    if (input.selected)
                        append(input);
            return true;
        };
        if (!options.separate)
            break;
    }
    ClipEditing::Options placementOptions;
    placementOptions.joinCurrentTransaction = true;
    const auto result = ClipEditing::applyOverwrite(edit, selection, std::move(placements), placementOptions);
    if (!result.succeeded)
        return rollback(Result::fail(result.error));
    // A drag on the first clip must not move all other imported parts as a group.
    selection.selectOnly(result.clips.getFirst().get());
    // As with other clip placements, let Tracktion close this transaction after
    // its asynchronous ClipOwner sort. Closing here adds an extra sort-only undo.
    return Result::ok();
}
} // namespace MidiFiles
