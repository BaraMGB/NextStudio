#pragma once

#include "../JuceLibraryCode/JuceHeader.h"

namespace NextStudio::Debug::LaunchDiagnostics
{
juce::File getDiagnosticsDirectory();
juce::File getMcpSingleInstanceRejectionFile();
bool recordMcpSingleInstanceRejection(const juce::String &commandLine, const juce::String &requestId);
} // namespace NextStudio::Debug::LaunchDiagnostics
