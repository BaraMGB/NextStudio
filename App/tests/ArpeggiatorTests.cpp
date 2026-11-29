#include "ArpeggiatorPlugin.h"

#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
namespace te = tracktion_engine;
struct Event
{
    double time;
    int note, velocity; // zero is note-off
};

void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void expect(const std::vector<Event> &actual, const std::vector<Event> &expected)
{
    require(actual.size() == expected.size(), "Wrong event count");
    for (size_t i = 0; i < actual.size(); ++i)
    {
        require(actual[i].note == expected[i].note, "Wrong output pitch");
        require(actual[i].velocity == expected[i].velocity, "Wrong output velocity");
        require(std::abs(actual[i].time - expected[i].time) < 1e-8, "Wrong output timestamp");
    }
}

struct Fixture
{
    Fixture(te::Engine &engine, double rate = 48000)
        : edit(te::Edit::createSingleTrackEdit(engine)), sampleRate(rate)
    {
        edit->tempoSequence.getTempo(0)->setBpm(120);
        plugin = edit->getPluginCache().createNewPlugin("arpeggiator", {});
        require(plugin != nullptr, "Plugin creation failed");
        set("rate", 4); // quarter beat = 125 ms at 120 BPM
        set("gate", 0.5f);
        plugin->baseClassInitialise({{}, sampleRate, 32768});
        edit->getUndoManager().clearUndoHistory();
    }

    ~Fixture() { plugin->baseClassDeinitialise(); }

    void set(const char *id, float value)
    {
        plugin->getAutomatableParameterByID(id)->setParameter(value, juce::dontSendNotification);
    }

    std::vector<Event> block(double start, int count, const std::vector<Event> &input = {},
                             bool playing = true, bool rendering = true, double midiOffset = 0,
                             bool allOff = false, bool controller = false)
    {
        te::MidiMessageArray midi;
        midi.isAllNotesOff = allOff;
        for (const auto &e : input)
            midi.addMidiMessage(e.velocity ? juce::MidiMessage::noteOn(1, e.note, (juce::uint8)e.velocity)
                                          : juce::MidiMessage::noteOff(1, e.note),
                                e.time + midiOffset, te::MPESourceID{});
        if (controller)
            midi.addMidiMessage(juce::MidiMessage::controllerEvent(3, 74, 91), midiOffset + 0.003, te::MPESourceID{});
        te::PluginRenderContext context(nullptr, 0, count, &midi, midiOffset,
            {tracktion::TimePosition::fromSeconds(start), tracktion::TimePosition::fromSeconds(start + count / sampleRate)},
            playing, false, rendering, false);
        plugin->applyToBufferWithAutomation(context);
        require(midi.isAllNotesOff == allOff, "Lost all-notes-off flag");
        std::vector<Event> output;
        int controllers = 0;
        double previous = -1;
        for (const auto &m : midi)
        {
            const double time = m.getTimeStamp() - midiOffset;
            require(time >= previous, "Unsorted MIDI output");
            previous = time;
            if (m.isNoteOnOrOff())
            {
                require(time >= -1e-9 && time < count / sampleRate - 1e-10, "Event outside half-open processing block");
                require(m.getChannel() == 1, "Changed generated channel policy");
                output.push_back({time, m.getNoteNumber(), m.isNoteOn() ? (int)m.getVelocity() : 0});
            }
            else if (m.isController())
            {
                ++controllers;
                require(m.getChannel() == 3 && m.getControllerNumber() == 74 && m.getControllerValue() == 91
                        && std::abs(time - 0.003) < 1e-9, "Changed non-note MIDI");
            }
        }
        require(controllers == (controller ? 1 : 0), "Lost/duplicated controller");
        return output;
    }

    std::unique_ptr<te::Edit> edit;
    te::Plugin::Ptr plugin;
    double sampleRate;
};
} // namespace

int runArpeggiatorTests(te::Engine &engine)
{
    int checks = 0, failures = 0;
    const auto check = [&](const char *name, const std::function<void()> &fn)
    {
        ++checks;
        try { fn(); std::cout << "PASS: arpeggiator/" << name << '\n'; }
        catch (const std::exception &e) { ++failures; std::cerr << "FAIL: arpeggiator/" << name << ": " << e.what() << '\n'; }
    };
    check("short note within block", [&]
    {
        Fixture f(engine);
        expect(f.block(0.120, 1024, {{0.001, 60, 37}, {0.010, 60, 0}}), {{0.005, 60, 37}, {0.010, 60, 0}});
    });
    check("future note cannot affect earlier step", [&]
    {
        Fixture f(engine);
        expect(f.block(0.120, 1024, {{0.010, 60, 37}}), {});
    });
    check("release is not pulled to block start", [&]
    {
        Fixture f(engine);
        f.set("gate", 1);
        f.block(0, 480, {{0, 60, 37}});
        expect(f.block(0.010, 1024, {{0.005, 60, 0}}), {{0.005, 60, 0}});
    });
    check("press exactly on grid", [&]
    {
        Fixture f(engine);
        expect(f.block(0.120, 1024, {{0.005, 60, 37}}), {{0.005, 60, 37}});
    });
    check("release exactly on grid", [&]
    {
        Fixture f(engine);
        f.set("gate", 1);
        f.block(0, 5760, {{0, 60, 37}});
        expect(f.block(0.120, 1024, {{0.005, 60, 0}}), {{0.005, 60, 0}});
    });
    check("same-time release/retrigger ordering", [&]
    {
        Fixture f(engine);
        f.set("gate", 1);
        f.block(0, 5760, {{0, 60, 37}});
        // Intentionally give the on before the off at an identical timestamp.
        expect(f.block(0.120, 1024, {{0.005, 60, 99}, {0.005, 60, 0}}),
               {{0.005, 60, 0}, {0.005, 60, 99}});
    });
    check("multiple gate ends in one block", [&]
    {
        Fixture f(engine);
        expect(f.block(0, 19200, {{0, 60, 37}}),
               {{0, 60, 37}, {0.0625, 60, 0}, {0.125, 60, 37}, {0.1875, 60, 0},
                {0.25, 60, 37}, {0.3125, 60, 0}, {0.375, 60, 37}});
    });
    check("half-open grid and gate boundaries", [&]
    {
        Fixture f(engine);
        expect(f.block(0, 3000, {{0, 60, 37}}), {{0, 60, 37}});
        expect(f.block(0.0625, 3000), {{0, 60, 0}});
        expect(f.block(0.125, 3000), {{0, 60, 37}});
    });
    check("per-note velocity and overlapping octave pitches", [&]
    {
        Fixture f(engine);
        f.set("octave", 1);
        const auto events = f.block(0, 24000, {{0, 60, 31}, {0, 72, 101}});
        expect(events, {{0, 60, 31}, {0.0625, 60, 0}, {0.125, 72, 101}, {0.1875, 72, 0},
                        {0.25, 72, 31}, {0.3125, 72, 0}, {0.375, 84, 101}, {0.4375, 84, 0}});
    });
    check("velocity refresh for repeated held pitch", [&]
    {
        Fixture f(engine);
        const auto events = f.block(0, 14400, {{0, 60, 31}, {0.1, 60, 99}});
        expect(events, {{0, 60, 31}, {0.0625, 60, 0}, {0.125, 60, 99}, {0.1875, 60, 0}, {0.25, 60, 99}});
    });
    check("all modes preserve note-origin velocity", [&]
    {
        for (int mode = 0; mode < 4; ++mode)
        {
            Fixture f(engine);
            f.set("mode", (float)mode);
            f.set("octave", 2);
            auto events = f.block(0, 30000, {{0, 60, 1}, {0, 64, 127}});
            require(!events.empty(), "Mode produced no notes");
            for (const auto &e : events)
                if (e.velocity)
                    require(e.velocity == (e.note % 12 == 0 ? 1 : 127), "Mode lost source velocity");
        }
    });
    check("deterministic mode pitch order", [&]
    {
        const std::vector<std::vector<int>> expected{{60, 64, 72, 76, 60}, {76, 72, 64, 60, 76}, {60, 64, 72, 76, 72}};
        for (int mode = 0; mode < 3; ++mode)
        {
            Fixture f(engine);
            f.set("mode", (float)mode);
            f.set("octave", 1);
            const auto events = f.block(0, 30000, {{0, 60, 37}, {0, 64, 81}});
            std::vector<int> actual;
            for (const auto &e : events)
                if (e.velocity)
                    actual.push_back(e.note);
            require(actual == expected[(size_t)mode], "Changed mode pitch order");
        }
    });
    check("octave automation refresh and MIDI upper limit", [&]
    {
        Fixture f(engine);
        expect(f.block(0, 6000, {{0, 120, 81}}), {{0, 120, 81}, {0.0625, 120, 0}});
        f.set("octave", 3);
        expect(f.block(0.125, 6000), {{0, 120, 81}, {0.0625, 120, 0}});
    });
    check("stopped audition starts at actual press", [&]
    {
        Fixture f(engine);
        expect(f.block(0, 9600, {{0.010, 60, 37}}, false, false),
               {{0.010, 60, 37}, {0.0725, 60, 0}, {0.135, 60, 37}, {0.1975, 60, 0}});
        expect(f.block(0, 4800, {{0.020, 60, 0}}, false, false), {});
        expect(f.block(0, 4800, {{0.030, 64, 81}}, false, false), {{0.030, 64, 81}, {0.0925, 64, 0}});
    });
    check("stop releases generated note before live retrigger", [&]
    {
        Fixture f(engine);
        f.set("gate", 1);
        f.block(0, 480, {{0, 60, 37}});
        expect(f.block(0.010, 4800, {{0.020, 60, 81}}, false, false), {{0, 60, 0}, {0.020, 60, 81}});
    });
    check("reset and panic clear pattern state", [&]
    {
        Fixture f(engine);
        f.block(0, 480, {{0, 60, 37}});
        f.plugin->reset();
        expect(f.block(0, 4800), {});
        f.block(0, 480, {{0, 64, 81}});
        f.plugin->midiPanic();
        expect(f.block(0, 4800), {});
    });
    check("all-notes-off flag releases and clears held notes", [&]
    {
        Fixture f(engine);
        f.block(0, 480, {{0, 60, 37}});
        expect(f.block(0.010, 9600, {}, true, true, 0, true), {{0, 60, 0}});
        expect(f.block(0.210, 9600), {});
    });
    check("MIDI offsets and non-note passthrough", [&]
    {
        Fixture f(engine);
        expect(f.block(0.120, 1024, {{0.001, 60, 37}, {0.010, 60, 0}}, true, true, 0.040, false, true),
               {{0.005, 60, 37}, {0.010, 60, 0}});
    });
    check("tempo change within processing block", [&]
    {
        Fixture f(engine);
        f.edit->tempoSequence.insertTempo(tracktion::BeatPosition::fromBeats(0.5), 60, 1.0f);
        // Disable ramping: first half-beat takes .25 s, then a quarter takes .25 s.
        f.edit->tempoSequence.getTempo(0)->setCurve(1.0f);
        const auto events = f.block(0, 30000, {{0, 60, 37}});
        expect(events, {{0, 60, 37}, {0.0625, 60, 0}, {0.125, 60, 37}, {0.1875, 60, 0},
                        {0.25, 60, 37}, {0.375, 60, 0}, {0.5, 60, 37}});
        for (const auto &e : events)
        {
            const double beat = f.edit->tempoSequence.toBeats(tracktion::TimePosition::fromSeconds(e.time)).inBeats();
            const double grid = e.velocity ? 0.25 : 0.125;
            require(std::abs(beat / grid - std::round(beat / grid)) < 1e-7, "Event off tempo-mapped grid");
        }
    });
    check("block-size independent playback and rendering", [&]
    {
        for (double rate : {44100., 48000.})
            for (bool rendering : {false, true})
                for (int size : {127, 256, 1024, 16000})
                {
                    Fixture f(engine, rate);
                    const std::vector<Event> input{{0.121, 60, 37}, {0.130, 60, 0}, {0.249, 64, 81}, {0.270, 64, 0}};
                    std::vector<Event> output;
                    for (int pos = 0; pos < (int)(rate * 0.4); pos += size)
                    {
                        std::vector<Event> local;
                        for (const auto &e : input)
                            if (e.time >= pos / rate && e.time < (pos + size) / rate)
                                local.push_back({e.time - pos / rate, e.note, e.velocity});
                        for (auto e : f.block(pos / rate, size, local, true, rendering))
                        {
                            e.time += pos / rate;
                            output.push_back(e);
                        }
                    }
                    expect(output, {{0.125, 60, 37}, {0.130, 60, 0}, {0.25, 64, 81}, {0.270, 64, 0}});
                    require(!f.edit->getUndoManager().canUndo(), "Processing modified Undo history");
                }
    });
    std::cout << checks - failures << '/' << checks << " arpeggiator checks passed\n";
    return failures == 0 ? 0 : 1;
}
