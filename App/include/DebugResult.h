#pragma once

#include "../JuceLibraryCode/JuceHeader.h"

namespace NextStudio::Debug
{
struct Result
{
    bool ok{false};
    juce::String code;
    juce::String message;
    juce::NamedValueSet fields;

    static Result success(const juce::String &code = "ok", const juce::String &message = {})
    {
        Result result;
        result.ok = true;
        result.code = code;
        result.message = message;
        return result;
    }

    static Result failure(const juce::String &code, const juce::String &message)
    {
        Result result;
        result.ok = false;
        result.code = code;
        result.message = message;
        return result;
    }
};
} // namespace NextStudio::Debug
