#include "DebugLaunchDiagnostics.h"

#include "Logging.h"

namespace NextStudio::Debug::LaunchDiagnostics
{
juce::File getDiagnosticsDirectory()
{
    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                   .getChildFile(ProjectInfo::projectName)
                   .getChildFile("debug")
                   .getChildFile("launch-rejections");
    dir.createDirectory();
    return dir;
}

juce::File getMcpSingleInstanceRejectionFile()
{
    return getDiagnosticsDirectory().getChildFile("mcp-last-rejection.json");
}

bool recordMcpSingleInstanceRejection(const juce::String &commandLine, const juce::String &requestId)
{
    auto *object = new juce::DynamicObject();
    object->setProperty("reason", "single-instance-conflict");
    object->setProperty("application", ProjectInfo::projectName);
    object->setProperty("version", ProjectInfo::versionString);
    object->setProperty("commandLine", commandLine);
    object->setProperty("requestId", requestId);
    object->setProperty("timestamp", juce::Time::getCurrentTime().toISO8601(true));
    object->setProperty("unixMs", juce::var(static_cast<juce::int64>(juce::Time::currentTimeMillis())));

    const auto file = getMcpSingleInstanceRejectionFile();
    if (!file.replaceWithText(juce::JSON::toString(juce::var(object), true)))
    {
        NS_LOG_ERROR(app, "failed to write MCP single-instance rejection marker: " + file.getFullPathName());
        return false;
    }

    NS_LOG_WARN(app, "MCP single-instance rejection marker written: " + file.getFullPathName());
    return true;
}
} // namespace NextStudio::Debug::LaunchDiagnostics
