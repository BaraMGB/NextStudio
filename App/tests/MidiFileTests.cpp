/*

This file is part of NextStudio.
Copyright (c) Steffen Baranowsky 2019-2026.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

*/


#include "MidiFiles.h"
#include <iostream>

namespace
{
using namespace MidiFiles;
using M = juce::MidiMessage;
using B = tracktion::BeatPosition;
using D = tracktion::BeatDuration;

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr " failed\n"; return 1; } } while (false)

bool load(juce::MidiFile &file, const juce::File &path, int expectedType)
{
    juce::FileInputStream in(path);
    int type = -1;
    return in.openedOk() && file.readFrom(in, true, &type) && type == expectedType;
}

bool contains(const juce::MidiMessageSequence &events, const M &message, double tick)
{
    for (auto *e : events)
        if (e->message.getTimeStamp() == tick && e->message.getRawDataSize() == message.getRawDataSize()
            && std::memcmp(e->message.getRawData(), message.getRawData(), message.getRawDataSize()) == 0)
            return true;
    return false;
}
} // namespace

int runMidiFileTests()
{
    juce::ScopedJuceInitialiser_GUI gui;
    te::Engine engine("NextStudioMidiFileTests");
    auto edit = te::Edit::createSingleTrackEdit(engine);
    te::SelectionManager selection(engine);
    auto *track = te::getFirstAudioTrack(*edit);
    auto &ts = edit->tempoSequence;
    auto &undo = edit->getUndoManager();
    const auto originalTempo = ts.getTempo(0)->getBpm();
    auto &transport = edit->getTransport();
    const auto originalLoop = ts.toTime(tracktion::BeatRange(B::fromBeats(1), B::fromBeats(4)));
    const auto originalStart = ts.toTime(B::fromBeats(2));
    transport.setLoopRange(originalLoop);
    transport.startPosition = originalStart;
    juce::TemporaryFile input(".MIDI"), output(".mid");
    CHECK(accepts(input.getFile()) && accepts(output.getFile()));
    CHECK(!accepts(input.getFile().withFileExtension("wav")));
    // A native text drop must describe exactly one existing local MIDI file.
    juce::TemporaryFile named(juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getNonexistentChildFile("Piano + Bass %20", ".midi"));
    const auto file = named.getFile();
    CHECK(file.create().wasOk());
    const auto path = file.getFullPathName();
    const auto uri = juce::URL(file).toString(false);
    CHECK(fromDropText(path) == file);
    CHECK(fromDropText(uri + "\r\n") == file);
    CHECK(fromDropText(uri.replace("%2B", "+")) == file);
    CHECK(fromDropText(uri.replace("file:///", "file://localhost/")) == file);
    CHECK(fromDropText(uri.replace("file:///", "file://remote/")) == juce::File());
    CHECK(fromDropText(path + "\n" + path) == juce::File());
    CHECK(fromDropText("relative.mid") == juce::File());
    CHECK(fromDropText("https://example.com/song.mid") == juce::File());
    CHECK(fromDropText(path + ".mid") == juce::File());
    Song song;
    CHECK(input.getFile().replaceWithText("invalid"));
    CHECK(read(input.getFile(), song).failed());
    CHECK(input.getFile().deleteFile());
    const auto on = M::noteOn(3, 62, static_cast<juce::uint8>(101));
    const auto off = M::noteOff(3, 62);
    const auto cc = M::controllerEvent(3, 11, 99);
    const auto pitch = M::pitchWheel(3, 12000);
    const auto program = M::programChange(3, 42);
    const auto bankMSB = M::controllerEvent(3, 0, 2);
    const auto bankLSB = M::controllerEvent(3, 32, 1);
    auto bankBeforeProgram = [](const juce::MidiMessageSequence &events, double tick)
    {
        std::vector<int> changes;
        for (auto *e : events)
        {
            const auto &m = e->message;
            if (m.getTimeStamp() != tick)
                continue;
            if (m.isController())
                changes.push_back(m.getControllerNumber());
            if (m.isProgramChange())
                changes.push_back(-1);
        }
        return changes == std::vector<int>{0, 32, -1};
    };
    {
        juce::MidiFile fixture;
        fixture.setTicksPerQuarterNote(480);
        juce::MidiMessageSequence map, first, second;
        map.addEvent(M::tempoMetaEvent(600000));
        map.addEvent(M::timeSignatureMetaEvent(3, 4));
        map.addEvent(M::tempoMetaEvent(750000), 1440);
        map.addEvent(M::timeSignatureMetaEvent(6, 8), 1440);
        first.addEvent(M::textMetaEvent(3, "Keys"));
        first.addEvent(bankMSB);
        first.addEvent(bankLSB);
        first.addEvent(program);
        // Enough events to expose unstable sorting of the three simultaneous changes.
        for (int i = 1; i <= 20; ++i)
            first.addEvent(M::controllerEvent(3, 11, i), i);
        first.addEvent(on, 240);
        first.addEvent(cc, 480);
        first.addEvent(pitch, 600);
        first.addEvent(off, 960);
        first.addEvent(M::noteOff(3, 64), 3600); // No matching note-on: must not touch the neighbour.
        first.addEvent(M::endOfTrack(), 3840); // Trailing silence is not an overwrite mask.
        second.addEvent(M::textMetaEvent(3, "Bass"));
        second.addEvent(M::noteOn(7, 42, static_cast<juce::uint8>(78)), 1440);
        second.addEvent(M::noteOff(7, 42), 1920);
        fixture.addTrack(map);
        fixture.addTrack(first);
        fixture.addTrack(second);
        juce::FileOutputStream stream(input.getFile());
        CHECK(fixture.writeTo(stream, 1));
    }
    CHECK(read(input.getFile(), song).wasOk());
    CHECK(song.parts.size() == 2 && song.parts[1].name == "Bass");
    CHECK(song.parts[0].endQuarter == 2 && song.parts[1].endQuarter == 4);
    Options options;
    options.tempo = options.meter = true;
    CHECK(insert(*edit, selection, song, options, {}, track).failed());
    track->state.setProperty(IDs::isMidiTrack, true, nullptr);
    auto old = track->insertMIDIClip("old", {ts.toTime(B()), ts.toTime(B::fromBeats(1))}, nullptr);
    undo.clearUndoHistory();
    CHECK(insert(*edit, selection, song, options, {}, track).wasOk());
    CHECK(te::getAudioTracks(*edit).size() == 2);
    CHECK(ts.getNumTempos() == 2 && ts.getTempo(0)->getBpm() == 100);
    CHECK(ts.getNumTimeSigs() == 2 && ts.getTimeSig(1)->denominator == 8);
    const auto mappedLoop = transport.getLoopRange();
    const auto mappedStart = transport.startPosition.get();
    CHECK(mappedLoop != originalLoop && mappedStart != originalStart);
    CHECK(track->getClips().size() == 1 && track->getClips()[0]->getName() == "Keys");
    CHECK(track->getClips()[0]->getEndBeat() == B::fromBeats(2));
    CHECK(selection.getItemsOfType<te::Clip>().size() == 1 && selection.isSelected(track->getClips()[0]));
    auto loaded = te::Edit::createEditForExamining(engine, juce::ValueTree::fromXml(*edit->state.createXml()));
    CHECK(loaded && te::getAudioTracks(*loaded).size() == 2);
    CHECK(write(output.getFile(), *loaded).wasOk());
    juce::MidiFile exported;
    CHECK(load(exported, output.getFile(), 1) && exported.getNumTracks() == 3);
    CHECK(contains(*exported.getTrack(0), M::tempoMetaEvent(750000), 2880));
    CHECK(contains(*exported.getTrack(0), M::timeSignatureMetaEvent(6, 8), 2880));
    CHECK(contains(*exported.getTrack(2), M::noteOff(7, 42), 3840));
    auto &keys = *exported.getTrack(1);
    CHECK(contains(keys, on, 480) && contains(keys, off, 1920));
    CHECK(bankBeforeProgram(keys, 0));
    CHECK(contains(keys, cc, 960) && contains(keys, pitch, 1200) && contains(keys, program, 0));
    CHECK(undo.undo());
    CHECK(te::getAudioTracks(*edit).size() == 1 && ts.getNumTempos() == 1 && ts.getNumTimeSigs() == 1);
    CHECK(ts.getTempo(0)->getBpm() == originalTempo && track->getClips()[0]->getName() == "old");
    CHECK(transport.getLoopRange() == originalLoop && transport.startPosition.get() == originalStart);
    CHECK(undo.redo());
    CHECK(transport.getLoopRange() == mappedLoop && transport.startPosition.get() == mappedStart);
    CHECK(te::getAudioTracks(*edit).size() == 2 && ts.getNumTempos() == 2);
    CHECK(write(output.getFile(), *edit, track).wasOk());
    CHECK(load(exported, output.getFile(), 0) && contains(*exported.getTrack(0), cc, 960));
    CHECK(undo.undo());
    // Reject after remapping transport, not while validating the map itself.
    auto tooLong = song;
    tooLong.parts.front().endQuarter = 1000000;
    CHECK(insert(*edit, selection, tooLong, options, {}, track).failed());
    CHECK(transport.getLoopRange() == originalLoop && transport.startPosition.get() == originalStart);
    CHECK(ts.getNumTempos() == 1 && ts.getNumTimeSigs() == 1);
    options.tempo = options.meter = false;
    options.separate = false;
    CHECK(insert(*edit, selection, song, options, B::fromBeats(4), nullptr).wasOk());
    CHECK(te::getAudioTracks(*edit).size() == 2 && ts.getTempo(0)->getBpm() == originalTempo);
    auto *added = te::getAudioTracks(*edit).getLast();
    auto *clip = dynamic_cast<te::MidiClip *>(added->getClips().getFirst());
    CHECK(clip && clip->getSequence().getNotes().size() == 2);
    CHECK(clip->getLengthInBeats() == D::fromBeats(4));
    CHECK(write(output.getFile(), *edit, added).wasOk());
    CHECK(load(exported, output.getFile(), 0) && contains(*exported.getTrack(0), on, 4320));
    clip->setLoopRangeBeats({B(), B::fromBeats(2)});
    CHECK(write(output.getFile(), *edit, nullptr, clip).wasOk());
    CHECK(load(exported, output.getFile(), 0) && contains(*exported.getTrack(0), on, 480));
    CHECK(contains(*exported.getTrack(0), on, 2400) && contains(*exported.getTrack(0), cc, 2880));
    CHECK(bankBeforeProgram(*exported.getTrack(0), 0) && bankBeforeProgram(*exported.getTrack(0), 1920));
    Song loop;
    CHECK(read(output.getFile(), loop).wasOk() && loop.parts.size() == 1);
    auto position = clip->getPosition();
    position.offset = ts.toTime(B::fromBeats(1)) - ts.toTime(B());
    clip->setPosition(position);
    CHECK(write(output.getFile(), *edit, nullptr, clip).wasOk());
    CHECK(load(exported, output.getFile(), 0) && contains(*exported.getTrack(0), on, 0));
    CHECK(contains(*exported.getTrack(0), off, 960));
    // A longer, unselected part may not extend the overwrite into a neighbour.
    song.parts[1].selected = false;
    auto neighbour = track->insertMIDIClip("Keep", {ts.toTime(B::fromBeats(4)), ts.toTime(B::fromBeats(8))}, nullptr);
    const auto saved = neighbour->state.createCopy();
    CHECK(insert(*edit, selection, song, options, B::fromBeats(2), track).wasOk());
    CHECK(track->getClips().size() == 3 && neighbour->state.isEquivalentTo(saved));
    CHECK(undo.undo() && track->getClips().size() == 2 && neighbour->state.isEquivalentTo(saved));
    song.parts[0].selected = false;
    CHECK(insert(*edit, selection, song, options, {}, nullptr).failed());
    CHECK(te::getAudioTracks(*edit).size() == 2);
    song.parts[1].selected = true;
    options.separate = true;
    options.tempo = true;
    song.map.addEvent(M::tempoMetaEvent(100000), 3.5);
    CHECK(insert(*edit, selection, song, options, {}, nullptr).failed());
    CHECK(ts.getNumTempos() == 1 && ts.getTempo(0)->getBpm() == originalTempo);
    CHECK(te::getAudioTracks(*edit).size() == 2);
    options.tempo = false;
    CHECK(insert(*edit, selection, song, options, B::fromBeats(8), nullptr).wasOk());
    CHECK(te::getAudioTracks(*edit).size() == 3 && te::getAudioTracks(*edit).getLast()->getName() == "Bass");
    CHECK(undo.undo() && te::getAudioTracks(*edit).size() == 2);
    return 0;
}
