#include "ArpeggiatorPlugin.h"
#include "NextChorusPlugin.h"
#include "NextDelayPlugin.h"
#include "NextFilterPlugin.h"
#include "NextPhaserPlugin.h"
#include "NextSaturationPlugin.h"
#include "PeakLimiterPlugin.h"
#include "SimpleSynthPlugin.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
namespace te = tracktion_engine;
using Settings = std::vector<std::pair<const char *, float>>;
int failures = 0;
int checks = 0;

void require(bool condition, const std::string &message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct Case
{
    const char *type;
    const char *parameter;
    float initial;
    float changed;
    Settings settings{};
};

struct Fixture
{
    Fixture(te::Engine &engine, const Case &test, double rate, int blockSize)
        : edit(te::Edit::createSingleTrackEdit(engine)),
          referenceEdits{te::Edit::createSingleTrackEdit(engine), te::Edit::createSingleTrackEdit(engine)}
    {
        for (size_t index = 0; index < plugins.size(); ++index)
        {
            auto &owner = index == 0 ? *edit : *referenceEdits[index - 1];
            owner.getAutomationRecordManager().setReadingAutomation(true);
            auto &plugin = plugins[index];
            plugin = owner.getPluginCache().createNewPlugin(test.type, {});
            require(plugin != nullptr, "Plugin creation failed");
            if (std::string(test.type) == SimpleSynthPlugin::xmlTypeName)
                set(*plugin, {{"retrigger", 1}, {"level", -12}, {"wave", 0},
                              {"cutoff", 3000}, {"filterEnvAmount", 50},
                              {"sustain", 0.4f}, {"filterSustain", 0.3f}});
            if (std::string(test.type) == NextDelayPlugin::xmlTypeName)
                set(*plugin, {{"timeMs", 40}, {"feedback", 0.7f}, {"mix", 0.7f},
                              {"syncDivision", 5}, {"stereoOffsetMs", 50}});
            if (std::string(test.type) == ArpeggiatorPlugin::xmlTypeName)
                set(*plugin, {{"rate", 4}, {"octave", 0}, {"mode", 0}});
            set(*plugin, test.settings);
            parameter(*plugin, test.parameter)->setParameter(test.initial, juce::dontSendNotification);
        }

        auto &curve = parameter(*plugins[0], test.parameter)->getCurve();
        // Deliberately avoid message dispatch during processing. Automation must
        // work even while the attached ValueTree still contains the base value.
        for (const auto &[time, value] : std::array<std::pair<double, float>, 6>{{
                 {0, test.initial}, {0.25, test.initial}, {0.25001, test.changed},
                 {0.70, test.changed}, {0.70001, test.initial}, {4, test.initial}}})
            curve.addPoint(tracktion::TimePosition::fromSeconds(time), value, 0, nullptr);

        for (auto &plugin : plugins)
            plugin->baseClassInitialise({{}, rate, blockSize});
        edit->getUndoManager().clearUndoHistory();
    }

    ~Fixture()
    {
        for (auto &plugin : plugins)
            if (plugin != nullptr && !plugin->baseClassNeedsInitialising())
                plugin->baseClassDeinitialise();
    }

    static te::AutomatableParameter::Ptr parameter(te::Plugin &plugin, const char *id)
    {
        auto parameter = plugin.getAutomatableParameterByID(id);
        require(parameter != nullptr, std::string("Missing parameter: ") + id);
        return parameter;
    }

    static void set(te::Plugin &plugin, const Settings &settings)
    {
        for (const auto &[id, value] : settings)
            parameter(plugin, id)->setParameter(value, juce::dontSendNotification);
    }

    std::unique_ptr<te::Edit> edit;
    // Manual reference writes must not contaminate the automated edit's Undo history.
    std::array<std::unique_ptr<te::Edit>, 2> referenceEdits;
    // Automated plugin, manually scheduled reference, and unchanged control.
    std::array<te::Plugin::Ptr, 3> plugins;
};

struct NoteEvent
{
    double time;
    int note;
    bool on;
};

void addNotes(te::MidiMessageArray &midi, int position, int count, double rate, bool retriggerCase)
{
    const std::vector<NoteEvent> notes = retriggerCase
        ? std::vector<NoteEvent>{{0.30, 60, true}, {0.62, 60, false}}
        : std::vector<NoteEvent>{{0, 60, true}, {0.28, 67, true}, {0.45, 67, false},
                                 {0.60, 60, false}, {0.75, 64, true}, {0.90, 64, false}};
    for (const auto &event : notes)
    {
        const auto sample = juce::roundToInt(event.time * rate);
        if (sample >= position && sample < position + count)
            midi.addMidiMessage(event.on ? juce::MidiMessage::noteOn(1, event.note, (juce::uint8)96)
                                        : juce::MidiMessage::noteOff(1, event.note),
                                (sample - position) / rate, te::MPESourceID{});
    }
}

void testAudio(te::Engine &engine, const Case &test, double rate = 48000, int blockSize = 256, int channels = 2, bool rendering = true)
{
    Fixture f(engine, test, rate, blockSize);
    auto automatedParameter = Fixture::parameter(*f.plugins[0], test.parameter);
    auto referenceParameter = Fixture::parameter(*f.plugins[1], test.parameter);
    double error = 0, response = 0;
    bool changed = false, returned = false;
    const bool synth = std::string(test.type) == SimpleSynthPlugin::xmlTypeName;
    const bool retriggerCase = synth && std::string(test.parameter) == "retrigger";
    constexpr int offset = 3;

    for (int position = 0; position < (int)rate; position += blockSize)
    {
        const int count = std::min(blockSize, (int)rate - position);
        const auto time = tracktion::TimePosition::fromSeconds(position / rate);
        const float expected = automatedParameter->getCurve().getValueAt(time, test.initial);
        referenceParameter->setParameter(expected, juce::dontSendNotification);
        std::array<juce::AudioBuffer<float>, 3> buffers;
        for (size_t i = 0; i < buffers.size(); ++i)
        {
            auto &buffer = buffers[i];
            buffer.setSize(channels, count + offset + 2);
            for (int ch = 0; ch < channels; ++ch)
            {
                for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
                    buffer.setSample(ch, sample, 0.123f);
                for (int sample = 0; sample < count; ++sample)
                {
                    const double t = (position + sample) / rate;
                    const double envelope = std::fmod(t, 0.08) < 0.04 ? 1.0 : 0.06;
                    const float signal = (float)(envelope * (std::sin(2 * juce::MathConstants<double>::pi * 110 * t)
                        + 0.4 * std::sin(2 * juce::MathConstants<double>::pi * 2200 * t)
                        + 0.3 * std::sin(2 * juce::MathConstants<double>::pi * 6800 * t)));
                    buffer.setSample(ch, offset + sample, synth ? 0 : signal * (ch == 0 ? 1 : 0.23f));
                }
            }
            te::MidiMessageArray midi;
            if (synth)
                addNotes(midi, position, count, rate, retriggerCase);
            te::PluginRenderContext context(&buffer, offset, count, &midi, 0,
                {time, tracktion::TimePosition::fromSeconds((position + count) / rate)}, true, false, rendering, false);
            f.plugins[i]->applyToBufferWithAutomation(context);
            for (int ch = 0; ch < channels; ++ch)
                require(buffer.getSample(ch, 0) == 0.123f && buffer.getSample(ch, offset + count) == 0.123f,
                        "Processing touched samples outside the active range");
        }
        const auto current = automatedParameter->getCurrentValue();
        require(std::abs(current - referenceParameter->getCurrentValue()) < 0.001f,
                "Engine automation did not reach the expected parameter value");
        if (std::abs(current - test.initial) > 0.001f)
            changed = true;
        else if (changed)
            returned = true;
        for (int ch = 0; ch < channels; ++ch)
            for (int sample = 0; sample < count; ++sample)
            {
                const float actual = buffers[0].getSample(ch, offset + sample);
                const float reference = buffers[1].getSample(ch, offset + sample);
                const float control = buffers[2].getSample(ch, offset + sample);
                require(std::isfinite(actual) && std::isfinite(reference), "Non-finite DSP output");
                error = std::max(error, (double)std::abs(actual - reference));
                response = std::max(response, (double)std::abs(reference - control));
            }
    }
    require(changed && returned, "Automation must change and return to its initial value");
    require(response > 0.00001, "Fixture did not produce an audible parameter response");
    require(error < 0.0002, "Automated/manual audio mismatch: " + std::to_string(error));
    require(!f.edit->getUndoManager().canUndo(), "Playback automation added an Undo action");
}

struct MidiEvent
{
    int status, note;
    double time;
};

void testMidi(te::Engine &engine, const Case &test, double rate = 48000, int blockSize = 256, bool rendering = true)
{
    Fixture f(engine, test, rate, blockSize);
    auto automatedParameter = Fixture::parameter(*f.plugins[0], test.parameter);
    auto referenceParameter = Fixture::parameter(*f.plugins[1], test.parameter);
    std::array<std::vector<MidiEvent>, 3> events;
    for (int position = 0; position < (int)(2 * rate); position += blockSize)
    {
        const auto start = tracktion::TimePosition::fromSeconds(position / rate);
        referenceParameter->setParameter(automatedParameter->getCurve().getValueAt(start, test.initial), juce::dontSendNotification);
        for (size_t i = 0; i < events.size(); ++i)
        {
            te::MidiMessageArray midi;
            if (position == 0)
                for (int note : {60, 64, 67})
                    midi.addMidiMessage(juce::MidiMessage::noteOn(1, note, (juce::uint8)96), 0, te::MPESourceID{});
            te::PluginRenderContext context(nullptr, 0, blockSize, &midi, 0,
                {start, tracktion::TimePosition::fromSeconds((position + blockSize) / rate)}, true, false, rendering, false);
            f.plugins[i]->applyToBufferWithAutomation(context);
            for (const auto &message : midi)
                if (message.isNoteOn() || message.isNoteOff())
                    events[i].push_back({message.isNoteOn() ? 1 : 0, message.getNoteNumber(),
                                         position / rate + message.getTimeStamp()});
        }
    }
    const auto same = [](const auto &a, const auto &b)
    {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i].status != b[i].status || a[i].note != b[i].note || std::abs(a[i].time - b[i].time) > 0.000001)
                return false;
        return true;
    };
    require(!events[1].empty() && !same(events[1], events[2]), "Fixture did not change the MIDI output");
    require(same(events[0], events[1]), "Automated/manual MIDI mismatch");
    require(!f.edit->getUndoManager().canUndo(), "MIDI automation added an Undo action");
}

void testStateAndBypass(te::Engine &engine, const Case &test)
{
    Fixture f(engine, test, 48000, 256);
    const auto xml = f.plugins[0]->state.createXml();
    const auto parsed = juce::XmlDocument::parse(xml->toString());
    require(parsed != nullptr, "Failed to parse serialized plugin state");
    const auto saved = juce::ValueTree::fromXml(*parsed);
    auto loadedEdit = te::Edit::createSingleTrackEdit(engine);
    auto loaded = loadedEdit->getPluginCache().createNewPlugin(saved);
    require(loaded != nullptr, "Failed to reload plugin state");
    for (const auto &original : f.plugins[0]->getAutomatableParameters())
    {
        auto copy = loaded->getAutomatableParameterByID(original->paramID);
        require(copy != nullptr, "Reload lost a parameter ID");
        require(std::abs(original->getCurrentValue() - copy->getCurrentValue()) < 0.0001f,
                "Reload changed a parameter value");
        require(original->getCurve().getNumPoints() == copy->getCurve().getNumPoints(),
                "Reload lost automation points");
        for (int i = 0; i < original->getCurve().getNumPoints(); ++i)
        {
            require(original->getCurve().getPointTime(i) == copy->getCurve().getPointTime(i),
                    "Reload changed an automation time");
            require(original->getCurve().getPointValue(i) == copy->getCurve().getPointValue(i),
                    "Reload changed an automation value");
        }
    }

    // Restore through the production preset/state API, not by publishing a DSP
    // snapshot from a ValueTree callback. Init/reset/process must pick it up.
    auto preset = saved.createCopy();
    preset.setProperty(test.parameter, test.changed, nullptr);
    loaded->restorePluginStateFromValueTree(preset);
    require(std::abs(Fixture::parameter(*loaded, test.parameter)->getCurrentValue() - test.changed) < 0.001f,
            "Preset restore did not update the live parameter");
    loaded->baseClassInitialise({{}, 48000, 256});
    loaded->reset();
    loaded->setEnabled(false);
    juce::AudioBuffer<float> buffer(2, 37);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 37; ++i)
            buffer.setSample(ch, i, 0.25f);
    te::MidiMessageArray midi;
    te::PluginRenderContext context(&buffer, 3, 32, &midi, 0,
        {tracktion::TimePosition(), tracktion::TimePosition::fromSeconds(32.0 / 48000)},
        true, false, false, true);
    // MIDI-only bypass is owned by the host, not Arpeggiator::applyToBuffer.
    if (std::string(test.type) != ArpeggiatorPlugin::xmlTypeName)
    {
        loaded->applyToBuffer(context);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 37; ++i)
                require(buffer.getSample(ch, i) == (loaded->isSynth() && i >= 3 && i < 35 ? 0 : 0.25f),
                        "Bypass changed the established effect/instrument behavior");
    }
    loaded->baseClassDeinitialise();
}

std::vector<Case> audioCases()
{
    return {
        {"next_filter", "frequency", 200, 8000}, {"next_filter", "resonance", 0.3f, 3},
        {"next_filter", "mode", 0, 1}, {"next_filter", "slope", 0, 3},
        {"next_delay", "mode", 0, 2}, {"next_delay", "syncEnabled", 0, 1},
        {"next_delay", "syncDivision", 5, 4, {{"syncEnabled", 1}}},
        {"next_delay", "timeMs", 40, 140}, {"next_delay", "feedback", 0.1f, 0.8f},
        {"next_delay", "mix", 0, 1}, {"next_delay", "stereoOffsetMs", 0, 80, {{"mode", 1}}},
        {"next_delay", "pingPongAmount", 0, 1, {{"mode", 2}}},
        {"next_delay", "hpCutoff", 20, 1000}, {"next_delay", "lpCutoff", 18000, 800},
        {"next_chorus", "depthMs", 1, 12}, {"next_chorus", "speedHz", 0.5f, 4},
        {"next_chorus", "width", 0.1f, 0.9f}, {"next_chorus", "mixProportion", 0, 1},
        {"next_phaser", "depth", 0.1f, 0.9f}, {"next_phaser", "rate", 0.5f, 5},
        {"next_phaser", "feedback", 0.1f, 0.8f}, {"next_phaser", "mixProportion", 0, 1},
        {"next_saturation", "input", -12, 12}, {"next_saturation", "drive", 0, 24},
        {"next_saturation", "mix", 0, 1}, {"next_saturation", "output", -12, 0},
        {"next_saturation", "tone", 0.2f, 0.9f}, {"next_saturation", "bias", -0.4f, 0.4f},
        {"next_saturation", "mode", 0, 2}, {"next_saturation", "quality", 0, 2},
        {"peak_limiter", "inputGainDb", 0, 12}, {"peak_limiter", "ceilingDb", -0.3f, -12},
        {"peak_limiter", "releaseMs", 5, 500}, {"peak_limiter", "linkChannels", 0, 1},
        {"simple_synth", "level", -30, -6}, {"simple_synth", "coarseTune", 0, 12},
        {"simple_synth", "fineTune", 0, 90}, {"simple_synth", "wave", 0, 2},
        {"simple_synth", "attack", 0.001f, 0.08f}, {"simple_synth", "decay", 0.001f, 0.15f},
        {"simple_synth", "sustain", 0.2f, 0.9f}, {"simple_synth", "release", 0.005f, 0.15f},
        {"simple_synth", "unisonOrder", 1, 3},
        {"simple_synth", "unisonDetune", 0, 45, {{"unisonOrder", 3}}},
        {"simple_synth", "unisonSpread", 0, 100, {{"unisonOrder", 3}, {"unisonDetune", 30}}},
        {"simple_synth", "retrigger", 0, 1}, {"simple_synth", "voiceMode", 0, 1},
        {"simple_synth", "glideMode", 0, 1, {{"voiceMode", 1}, {"glideTime", 0.1f}}},
        {"simple_synth", "glideTime", 0, 0.15f, {{"voiceMode", 1}, {"glideMode", 1}}},
        {"simple_synth", "filterType", 0, 1}, {"simple_synth", "cutoff", 200, 8000},
        {"simple_synth", "resonance", 0, 0.8f}, {"simple_synth", "drive", 1, 5},
        {"simple_synth", "filterEnvAmount", 0, 70}, {"simple_synth", "filterAttack", 0.001f, 0.08f},
        {"simple_synth", "filterDecay", 0.001f, 0.1f}, {"simple_synth", "filterSustain", 0.2f, 0.9f},
        {"simple_synth", "filterRelease", 0.005f, 0.15f, {{"release", 0.4f}}},
        {"simple_synth", "osc2Enabled", 0, 1},
        {"simple_synth", "osc2Wave", 0, 2, {{"osc2Enabled", 1}}},
        {"simple_synth", "osc2Coarse", 0, 12, {{"osc2Enabled", 1}}},
        {"simple_synth", "osc2Fine", 0, 90, {{"osc2Enabled", 1}}},
        {"simple_synth", "osc2Level", 0.1f, 0.8f, {{"osc2Enabled", 1}}},
        {"simple_synth", "mixMode", 0, 1, {{"osc2Enabled", 1}, {"crossModAmount", 0.8f}}},
        {"simple_synth", "crossModAmount", 0, 0.8f, {{"osc2Enabled", 1}, {"mixMode", 2}}}
    };
}

template<typename Fn>
void check(const std::string &name, Fn fn)
{
    ++checks;
    try
    {
        fn();
        std::cout << "PASS: " << name << '\n';
    }
    catch (const std::exception &error)
    {
        ++failures;
        std::cerr << "FAIL: " << name << ": " << error.what() << '\n';
    }
}
} // namespace

int runArpeggiatorTests(tracktion_engine::Engine &engine);

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    te::Engine engine("NextStudioPluginAutomationTests");
    engine.getPluginManager().createBuiltInType<NextFilterPlugin>();
    engine.getPluginManager().createBuiltInType<NextDelayPlugin>();
    engine.getPluginManager().createBuiltInType<NextChorusPlugin>();
    engine.getPluginManager().createBuiltInType<NextPhaserPlugin>();
    engine.getPluginManager().createBuiltInType<NextSaturationPlugin>();
    engine.getPluginManager().createBuiltInType<PeakLimiterPlugin>();
    engine.getPluginManager().createBuiltInType<SimpleSynthPlugin>();
    engine.getPluginManager().createBuiltInType<ArpeggiatorPlugin>();
    if (argc == 2 && std::string(argv[1]) == "--arpeggiator")
        return runArpeggiatorTests(engine);

    const auto cases = audioCases();
    for (const auto &test : cases)
        check(std::string(test.type) + "/" + test.parameter, [&] { testAudio(engine, test); });
    for (const auto &test : std::vector<Case>{{"arpeggiator", "mode", 0, 1}, {"arpeggiator", "rate", 4, 5},
                                            {"arpeggiator", "octave", 0, 2}, {"arpeggiator", "gate", 0.8f, 0.2f}})
        check(std::string(test.type) + "/" + test.parameter, [&] { testMidi(engine, test); });

    // Additional sample rates, block sizes and mono processing for every effect.
    for (const char *type : {"next_filter", "next_delay", "next_chorus", "next_phaser", "next_saturation", "peak_limiter"})
    {
        const auto it = std::find_if(cases.begin(), cases.end(), [type](const auto &c) { return std::string(c.type) == type; });
        for (int channels : {1, 2})
            check(std::string(type) + "/44100/127/ch" + std::to_string(channels),
                  [&] { testAudio(engine, *it, 44100, 127, channels); });
    }
    for (const char *type : {"next_filter", "next_delay", "next_chorus", "next_phaser", "next_saturation",
                             "peak_limiter", "simple_synth", "arpeggiator"})
    {
        const Case arp{"arpeggiator", "mode", 0, 1};
        const bool midiOnly = std::string(type) == ArpeggiatorPlugin::xmlTypeName;
        const auto it = std::find_if(cases.begin(), cases.end(), [type](const auto &c) { return std::string(c.type) == type; });
        const auto &test = midiOnly ? arp : *it;
        check(std::string(type) + "/state-reset-bypass", [&] { testStateAndBypass(engine, test); });
        check(std::string(type) + "/realtime", [&]
        {
            if (midiOnly)
                testMidi(engine, test, 44100, 127, false);
            else
                testAudio(engine, test, 44100, 1024, 2, false);
        });
    }
    for (const Case &test : {Case{"next_filter", "slope", 1, 2},
                             Case{"next_saturation", "mode", 1, 2},
                             Case{"next_saturation", "quality", 1, 2}})
        check(std::string(test.type) + "/additional-choice/" + test.parameter, [&] { testAudio(engine, test); });

    std::cout << checks - failures << '/' << checks << " plugin automation checks passed\n";
    return failures == 0 ? 0 : 1;
}
