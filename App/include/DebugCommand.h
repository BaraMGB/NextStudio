#pragma once

#include "../JuceLibraryCode/JuceHeader.h"

namespace NextStudio::Debug
{
enum class CommandType
{
    ping,
    systemState,
    transportState,
    stateDump,
    play,
    stop,
    screenshot,
    projectSaveAs,
    ensureTrack,
    selectTrack,
    ensureMidiClip,
    ensureMidiNote,
    setPluginParameter,
    quit,
    unknown
};

struct Command
{
    CommandType type{CommandType::unknown};
    juce::var arguments;
};
} // namespace NextStudio::Debug
