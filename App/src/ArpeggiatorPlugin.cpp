/*
  ==============================================================================

    ArpeggiatorPlugin.cpp
    Created: 26 Jan 2026
    Author:  NextStudio

  ==============================================================================
*/

#include "ArpeggiatorPlugin.h"
#include "Utilities.h"

#include <limits>

using namespace tracktion_engine;

ArpeggiatorPlugin::ArpeggiatorPlugin(PluginCreationInfo info)
    : Plugin(info)
{
    auto um = getUndoManager();

    // Mode Param
    modeParam = addParam(
        "mode", "Mode", {0.0f, 3.0f, 1.0f},
        [](float v)
        {
            int mode = juce::roundToInt(v);
            if (mode == up)
                return "Up";
            if (mode == down)
                return "Down";
            if (mode == upDown)
                return "Up/Down";
            if (mode == random)
                return "Random";
            return "Unknown";
        },
        [](const juce::String &s)
        {
            if (s == "Up")
                return (float)up;
            if (s == "Down")
                return (float)down;
            if (s == "Up/Down")
                return (float)upDown;
            if (s == "Random")
                return (float)random;
            return 0.0f;
        });

    // Rate Param
    rateParam = addParam(
        "rate", "Rate", {0.0f, 6.0f, 1.0f},
        [](float v)
        {
            int r = juce::roundToInt(v);
            if (r == 0)
                return "1/1";
            if (r == 1)
                return "1/2";
            if (r == 2)
                return "1/4";
            if (r == 3)
                return "1/8";
            if (r == 4)
                return "1/16";
            if (r == 5)
                return "1/32";
            if (r == 6)
                return "1/64";
            return "1/8";
        },
        [](const juce::String &s)
        {
            if (s == "1/1")
                return 0.0f;
            if (s == "1/2")
                return 1.0f;
            if (s == "1/4")
                return 2.0f;
            if (s == "1/8")
                return 3.0f;
            if (s == "1/16")
                return 4.0f;
            if (s == "1/32")
                return 5.0f;
            if (s == "1/64")
                return 6.0f;
            return 3.0f;
        });

    // Octave Param
    octaveParam = addParam("octave", "Octave", {0.0f, 3.0f, 1.0f}, [](float v) { return juce::String(juce::roundToInt(v) + 1); }, [](const juce::String &s) { return (float)(s.getIntValue() - 1); });

    gateParam = addParam("gate", "Gate", {0.1f, 1.0f});

    // State linking
    modeValue.referTo(state, "mode", um, 0.0f);
    rateValue.referTo(state, "rate", um, 3.0f);
    octaveValue.referTo(state, "octave", um, 0.0f);
    gateValue.referTo(state, "gate", um, 0.8f);

    modeParam->attachToCurrentValue(modeValue);
    rateParam->attachToCurrentValue(rateValue);
    octaveParam->attachToCurrentValue(octaveValue);
    gateParam->attachToCurrentValue(gateValue);

    // MIDI notes are unique pitches; reserve the complete four-octave expansion
    // before processing so octave automation does not allocate on the audio thread.
    heldNotes.reserve(128);
    sortedNotes.reserve(128 * 4);
    refreshAudioParameters();
}

ArpeggiatorPlugin::~ArpeggiatorPlugin()
{
    notifyListenersOfDeletion();

    modeParam->detachFromCurrentValue();
    rateParam->detachFromCurrentValue();
    octaveParam->detachFromCurrentValue();
    gateParam->detachFromCurrentValue();
}

void ArpeggiatorPlugin::initialise(const PluginInitialisationInfo &info) { refreshAudioParameters(); }

void ArpeggiatorPlugin::deinitialise() {}

void ArpeggiatorPlugin::reset()
{
    heldNotes.clear();
    sortedNotes.clear();
    lastNotePlayed = -1;
    lastNoteStartBeat = -1.0;
    lastNoteDuration = 0.0;
    currentStep = 0;
    goingUp = true;
    stoppedModeBeats = 0.0;
    wasPlaying = false;
}

void ArpeggiatorPlugin::refreshAudioParameters()
{
    audioParams.mode = modeParam->getCurrentValue();
    audioParams.rate = rateParam->getCurrentValue();
    audioParams.octave = octaveParam->getCurrentValue();
    audioParams.gate = gateParam->getCurrentValue();
}

void ArpeggiatorPlugin::restorePluginStateFromValueTree(const juce::ValueTree &v)
{
    auto restore = [&](te::AutomatableParameter::Ptr &param, const char *name)
    {
        if (v.hasProperty(name))
            param->setParameter((float)v.getProperty(name), juce::sendNotification);
    };

    restore(modeParam, "mode");
    restore(rateParam, "rate");
    restore(octaveParam, "octave");
    restore(gateParam, "gate");
}

void ArpeggiatorPlugin::midiPanic()
{
    heldNotes.clear();
    sortedNotes.clear();
    lastNotePlayed = -1;
    lastNoteStartBeat = -1.0;
    lastNoteDuration = 0.0;
    currentStep = 0;
    goingUp = true;
    stoppedModeBeats = 0.0;
    wasPlaying = false;
}

double ArpeggiatorPlugin::getRateInBeats(float rateIndex)
{
    int index = std::round(rateIndex);
    return 4.0 / std::pow(2.0, index);
}

void ArpeggiatorPlugin::updateSortedNotes()
{
    sortedNotes.clear();
    m_sortedOctave = juce::roundToInt(audioParams.octave.load());

    if (heldNotes.empty())
        return;

    std::sort(heldNotes.begin(), heldNotes.end(), [](const NoteInfo &a, const NoteInfo &b)
              { return a.note < b.note; });

    int octaves = std::round(audioParams.octave) + 1;

    for (int oct = 0; oct < octaves; ++oct)
    {
        for (const auto &held : heldNotes)
        {
            int newNote = held.note + (oct * 12);
            if (newNote <= 127)
                sortedNotes.push_back({newNote, held.velocity});
        }
    }
}

ArpeggiatorPlugin::NoteInfo ArpeggiatorPlugin::getNextNote()
{
    if (sortedNotes.empty())
        return {-1, 0};

    int mode = std::round(audioParams.mode);

    if (mode == random)
    {
        juce::Random r;
        return sortedNotes[r.nextInt(sortedNotes.size())];
    }

    if (mode == up)
    {
        currentStep = (currentStep + 1) % sortedNotes.size();
    }
    else if (mode == down)
    {
        currentStep--;
        if (currentStep < 0)
            currentStep = sortedNotes.size() - 1;
    }
    else if (mode == upDown)
    {
        if (goingUp)
        {
            currentStep++;
            if (currentStep >= sortedNotes.size())
            {
                currentStep = sortedNotes.size() - 2;
                goingUp = false;
                if (currentStep < 0)
                    currentStep = 0;
            }
        }
        else
        {
            currentStep--;
            if (currentStep < 0)
            {
                currentStep = 1;
                goingUp = true;
                if (currentStep >= sortedNotes.size())
                    currentStep = 0;
            }
        }
    }

    if (currentStep >= 0 && currentStep < sortedNotes.size())
        return sortedNotes[currentStep];

    return sortedNotes[0];
}

void ArpeggiatorPlugin::applyToBuffer(const PluginRenderContext &fc)
{
    if (fc.bufferForMidiMessages == nullptr || fc.bufferNumSamples <= 0)
        return;

    refreshAudioParameters();
    auto &midi = *fc.bufferForMidiMessages;
    midi.sortByTimestamp();
    const int inputCount = midi.size();

    // Append output behind the original input, using indices rather than
    // iterators/references: addMidiMessage may grow the host's MIDI storage.
    // Remove only original note events after the scheduler has consumed them.
    const auto releaseNote = [&](double offset)
    {
        if (lastNotePlayed != -1)
        {
            midi.addMidiMessage(juce::MidiMessage::noteOff(1, lastNotePlayed),
                                fc.midiBufferOffset + offset, te::MPESourceID{});
            lastNotePlayed = -1;
        }
    };

    const bool justStopped = wasPlaying && !fc.isPlaying;
    if (justStopped || midi.isAllNotesOff)
    {
        releaseNote(0);
        reset();
    }
    wasPlaying = fc.isPlaying;

    if (m_sortedOctave != juce::roundToInt(audioParams.octave.load()))
        updateSortedNotes();

    auto &ts = edit.tempoSequence;
    const auto startPos = fc.editTime.getStart();
    const double startSeconds = startPos.inSeconds();
    const double duration = fc.isPlaying ? fc.editTime.getLength().inSeconds()
                                         : fc.bufferNumSamples / sampleRate;
    const double beatsPerSecond = ts.getTempoAt(startPos).getBpm() / 60.0;
    double startBeats = fc.isPlaying ? ts.toBeats(startPos).inBeats() : stoppedModeBeats;
    const double stepBeats = getRateInBeats(audioParams.rate);
    const float gate = audioParams.gate;

    // Only compensate floating-point round-off, never snap an event by a
    // musical tolerance (which would pull notes across processing boundaries).
    constexpr double epsilon = 1.0e-10;
    const double gridIndex = startBeats / stepBeats;
    double nextGridBeat = (std::abs(gridIndex - std::round(gridIndex)) < epsilon
                              ? std::round(gridIndex) : std::ceil(gridIndex)) * stepBeats;
    const auto beatToOffset = [&](double beat)
    {
        return fc.isPlaying ? ts.toTime(tracktion::BeatPosition::fromBeats(beat)).inSeconds() - startSeconds
                            : (beat - startBeats) / beatsPerSecond;
    };

    const auto advanceTo = [&](double limit, bool inclusive)
    {
        for (;;)
        {
            const double gridOffset = std::max(0.0, beatToOffset(nextGridBeat));
            const double gateOffset = lastNotePlayed != -1
                ? std::max(0.0, beatToOffset(lastNoteStartBeat + lastNoteDuration * gate))
                : std::numeric_limits<double>::infinity();
            const double offset = std::min(gridOffset, gateOffset);
            // Processing ranges are half-open: boundary events belong to the
            // next call, including gate-offs that coincide with that boundary.
            if (offset >= duration - epsilon || offset > limit + epsilon
                || (!inclusive && offset >= limit - epsilon))
                break;

            if (gateOffset <= gridOffset + epsilon)
            {
                releaseNote(gateOffset);
            }
            else
            {
                releaseNote(gridOffset);
                const auto note = getNextNote();
                if (note.note != -1)
                {
                    midi.addMidiMessage(juce::MidiMessage::noteOn(1, note.note, (juce::uint8)note.velocity),
                                        fc.midiBufferOffset + gridOffset, te::MPESourceID{});
                    lastNotePlayed = note.note;
                    lastNoteStartBeat = nextGridBeat;
                    lastNoteDuration = stepBeats;
                }
                nextGridBeat += stepBeats;
            }
        }
    };

    for (int index = 0; index < inputCount;)
    {
        const double offset = juce::jlimit(0.0, duration, midi[index].getTimeStamp() - fc.midiBufferOffset);
        advanceTo(offset, false);
        bool notesChanged = false;
        // Consume the entire same-time input group before generating its step.
        // The engine sort gives note-offs precedence over simultaneous note-ons.
        do
        {
            if (midi[index].isNoteOn())
            {
                const int note = midi[index].getNoteNumber();
                const int velocity = midi[index].getVelocity();
                const bool wasEmpty = heldNotes.empty();
                auto found = std::find_if(heldNotes.begin(), heldNotes.end(),
                                          [note](const NoteInfo &held) { return held.note == note; });
                if (found == heldNotes.end())
                    heldNotes.push_back({note, velocity});
                else
                    found->velocity = velocity;

                if (wasEmpty)
                {
                    currentStep = -1;
                    goingUp = true;
                    if (!fc.isPlaying)
                    {
                        // Live audition restarts the free-running pattern at
                        // the press timestamp, not at the beginning of its block.
                        startBeats = -offset * beatsPerSecond;
                        nextGridBeat = 0;
                    }
                }
                notesChanged = true;
            }
            else if (midi[index].isNoteOff())
            {
                const int note = midi[index].getNoteNumber();
                heldNotes.erase(std::remove_if(heldNotes.begin(), heldNotes.end(),
                                                [note](const NoteInfo &held) { return held.note == note; }),
                                heldNotes.end());
                if (heldNotes.empty())
                    releaseNote(offset);
                notesChanged = true;
            }
            ++index;
        }
        while (index < inputCount
               && std::abs(juce::jlimit(0.0, duration, midi[index].getTimeStamp() - fc.midiBufferOffset) - offset) < epsilon);

        if (notesChanged)
            updateSortedNotes();
        advanceTo(offset, true);
    }
    advanceTo(duration, false);
    stoppedModeBeats = fc.isPlaying ? ts.toBeats(fc.editTime.getEnd()).inBeats()
                                    : startBeats + duration * beatsPerSecond;

    for (int index = inputCount; --index >= 0;)
        if (midi[index].isNoteOnOrOff())
            midi.remove(index);
    midi.sortByTimestamp();
}
