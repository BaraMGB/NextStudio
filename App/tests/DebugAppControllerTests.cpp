#include "DebugAppController.h"

#include <iostream>

namespace
{
int failures = 0;
#define REQUIRE(condition) \
    do { if (! (condition)) { std::cerr << "FAIL: " << #condition << " (line " << __LINE__ << ")\n"; ++failures; } } while (false)

struct TempDirectory
{
    TempDirectory()
        : file(juce::File::getSpecialLocation(juce::File::tempDirectory)
                   .getNonexistentChildFile("nextstudio-controller-test", {}, false))
    {
        file.createDirectory();
    }
    ~TempDirectory() { file.deleteRecursively(); }
    juce::File file;
};

class FakeHost final : public NextStudio::Debug::DebugHost
{
public:
    explicit FakeHost(const juce::File &root)
        : state(root.getChildFile("settings/AppSettings.xml")), artifacts(root.getChildFile("artifacts"))
    {
        artifacts.createDirectory();
    }

    bool isDebugMode() const override { return true; }
    bool isProjectWorkflowActive() const override { return projectWorkflowActive; }
    const ApplicationViewState &getApplicationState() const override { return state; }
    tracktion_engine::Edit *getCurrentEdit() const override { return nullptr; }
    EditViewState *getEditViewState() const override { return nullptr; }
    bool hasEditComponent() const override { return false; }
    bool hasHeaderComponent() const override { return false; }
    bool hasLowerRangeComponent() const override { return false; }
    juce::Rectangle<int> getScreenBounds() const override { return {0, 0, 100, 80}; }
    juce::Rectangle<int> getLocalBounds() const override { return {0, 0, 100, 80}; }
    juce::Image createSnapshot(const juce::Rectangle<int> &, float) const override { return {}; }
    juce::File getDebugArtifactsDirectory() const override { return artifacts; }
    juce::File writeStateDump() const override { return stateDumpResult; }
    juce::File captureSnapshot(int maxWidth) const override
    {
        lastSnapshotWidth = maxWidth;
        return screenshotResult;
    }
    bool play() override { return playResult; }
    bool stop() override { return stopResult; }
    bool showProjectSaveAs() override
    {
        projectSaveAsRequested = true;
        return projectSaveAsResult;
    }
    tracktion_engine::AudioTrack *createAudioTrack(bool, const juce::String &) override { return nullptr; }
    void requestQuit() override { quitRequested = true; }

    ApplicationViewState state;
    juce::File artifacts;
    mutable juce::File stateDumpResult;
    mutable juce::File screenshotResult;
    mutable int lastSnapshotWidth = 0;
    bool projectWorkflowActive = false;
    bool playResult = false;
    bool stopResult = false;
    bool projectSaveAsResult = false;
    bool projectSaveAsRequested = false;
    bool quitRequested = false;
};

NextStudio::Debug::Command command(NextStudio::Debug::CommandType type, juce::var arguments = {})
{
    return {type, arguments};
}

juce::var arguments(std::initializer_list<std::pair<const char *, juce::var>> values)
{
    auto *object = new juce::DynamicObject();
    for (const auto &[name, value] : values)
        object->setProperty(name, value);
    return object;
}

NextStudio::Debug::Result execute(FakeHost &host, const NextStudio::Debug::Command &value)
{
    NextStudio::Debug::DebugAppController controller(host);
    return controller.execute(value);
}

void testValidationAndErrors()
{
    const TempDirectory temp;
    FakeHost host(temp.file);

    using enum NextStudio::Debug::CommandType;

    REQUIRE(execute(host, command(screenshot, arguments({{"maxWidth", "12px"}}))).code == "invalid-argument");
    REQUIRE(execute(host, command(screenshot, arguments({{"maxWidth", 0}}))).code == "invalid-argument");
    REQUIRE(execute(host, command(screenshot, arguments({{"maxWidth", 8193}}))).code == "invalid-argument");
    REQUIRE(execute(host, command(ensureTrack, arguments({{"type", "other"}, {"name", "x"}}))).code == "invalid-argument");
    REQUIRE(execute(host, command(selectTrack, arguments({{"trackId", "missing"}}))).code == "not-ready");
    REQUIRE(execute(host, command(transportState)).code == "not-ready");
    REQUIRE(execute(host, command(play)).code == "not-ready");
}

void testArtifactSuccessAndFailure()
{
    const TempDirectory temp;
    FakeHost host(temp.file);

    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::screenshot)).code == "io-error");
    const auto screenshot = temp.file.getChildFile("screenshot.png");
    screenshot.replaceWithText("non-empty test artifact");
    host.screenshotResult = screenshot;
    const auto screenshotResult = execute(host, command(NextStudio::Debug::CommandType::screenshot, arguments({{"maxWidth", 800}})));
    REQUIRE(screenshotResult.ok);
    REQUIRE(host.lastSnapshotWidth == 800);
    REQUIRE(screenshotResult.fields["path"].toString() == screenshot.getFullPathName());

    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::stateDump)).code == "io-error");
    const auto dump = temp.file.getChildFile("state.json");
    dump.replaceWithText("{}");
    host.stateDumpResult = dump;
    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::stateDump)).ok);
}

void testWorkflowCommandGuard()
{
    const TempDirectory temp;
    FakeHost host(temp.file);
    host.projectSaveAsResult = true;
    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::projectSaveAs)).ok);
    REQUIRE(host.projectSaveAsRequested);

    host.projectSaveAsRequested = false;
    host.projectWorkflowActive = true;
    host.playResult = true;
    host.stopResult = true;

    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::play)).code == "busy");
    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::projectSaveAs)).code == "busy");
    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::ensureTrack, arguments({{"type", "audio"}, {"name", "Blocked"}}))).code == "busy");
    REQUIRE(!host.projectSaveAsRequested);
    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::stop)).ok);
    REQUIRE(execute(host, command(NextStudio::Debug::CommandType::systemState)).fields["projectWorkflowActive"].equalsWithSameType(juce::var(true)));
}

void testQuitAndJsonResponse()
{
    const TempDirectory temp;
    FakeHost host(temp.file);
    host.projectWorkflowActive = true;
    const auto result = execute(host, command(NextStudio::Debug::CommandType::quit));
    REQUIRE(result.ok);
    REQUIRE(host.quitRequested);
    REQUIRE(result.fields["quitting"].equalsWithSameType(juce::var(true)));
}
} // namespace

int main()
{
    testValidationAndErrors();
    testArtifactSuccessAndFailure();
    testWorkflowCommandGuard();
    testQuitAndJsonResponse();

    if (failures != 0)
    {
        std::cerr << failures << " controller test(s) failed.\n";
        return 1;
    }
    std::cout << "All debug app controller tests passed.\n";
    return 0;
}
