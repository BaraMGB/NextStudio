
/*

This file is part of NextStudio.
Copyright (c) Steffen Baranowsky 2019-2025.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published
by the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with this program.  If not, see https://www.gnu.org/licenses/.

==============================================================================
*/

/*
  ==============================================================================

    This file was auto-generated!

  ==============================================================================
*/

#include "MainComponent.h"
#include "ArpeggiatorPlugin.h"
#include "AudioClipPlayback.h"
#include "ClipOverwriteCommand.h"
#include "InitialContentSetup.h"
#include "NextChorusPlugin.h"
#include "NextDelayPlugin.h"
#include "NextFilterPlugin.h"
#include "NextPhaserPlugin.h"
#include "NextSaturationPlugin.h"
#include "PeakLimiterPlugin.h"
#include "ProjectsBrowser.h"
#include "SetupWizard.h"
#include "SidebarComponent.h"
#include "SimpleSynthPlugin.h"
#include "SoundFontPlugin.h"
#include "SpectrumAnalyzerPlugin.h"
#include "ThemeHelpers.h"
#include "TrackLaneComponent.h"
#include "Utilities.h"
#include "WineRendererFallback.h"

#include <stdexcept>

namespace
{
class SessionPropertyStorage final : public tracktion_engine::PropertyStorage
{
public:
    explicit SessionPropertyStorage(const juce::File &session)
        : PropertyStorage(ProjectInfo::projectName), folder(session.getChildFile("engine"))
    {
        if (!session.isDirectory() || folder.createDirectory().failed() || !folder.hasWriteAccess())
            throw std::runtime_error("MCP engine preferences directory is unavailable");
    }

    juce::File getAppPrefsFolder() override { return folder; }

private:
    // Tracktion also derives its default cache directory from getAppPrefsFolder().
    const juce::File folder;
};

std::unique_ptr<tracktion_engine::PropertyStorage> makePropertyStorage(bool isolated, const juce::File &session)
{
    if (isolated)
        return std::make_unique<SessionPropertyStorage>(session);
    return std::make_unique<tracktion_engine::PropertyStorage>(ProjectInfo::projectName);
}
} // namespace

MainComponent::MainComponent(ApplicationViewState &state, NextStudio::WineRendererFallback &, bool debugMode, const juce::File &debugSessionDirectory)
    : m_applicationState(state),
      m_nextLookAndFeel(state),
      m_engine(makePropertyStorage(debugMode, debugSessionDirectory), std::make_unique<ExtendedUIBehaviour>(), nullptr),
      m_sidebarSplitter(false),
      m_debugMode(debugMode)
{
    if (m_debugMode)
    {
        if (!m_engine.getTemporaryFileManager().setTempDirectory(debugSessionDirectory))
            throw std::runtime_error("MCP session temp directory is unavailable");
        NS_LOG_INFO(app, "MCP session temp directory: " + debugSessionDirectory.getFullPathName());
    }

    const auto configuredWorkDir = juce::File(m_applicationState.m_workDir.get());
    const auto defaultWorkDir = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("NextStudio");
    const bool configuredWorkDirExists = configuredWorkDir.exists() && configuredWorkDir.isDirectory();
    m_setupWizardRequired = !m_applicationState.m_setupComplete || !configuredWorkDirExists;

    // Keep the current UX goal: preselect the fallback path, but don't create it until setup is resolved.
    if (m_setupWizardRequired && !configuredWorkDirExists)
        m_applicationState.setRootFolder(defaultWorkDir);

    setWantsKeyboardFocus(true);
    m_computerMidiKeyboard.setLayout(ComputerMidiKeyboardLayout::loadFrom(m_applicationState));
    m_computerMidiKeyboard.attachTo(*this);
    if (auto *uiBehaviour = dynamic_cast<ExtendedUIBehaviour *>(&m_engine.getUIBehaviour()))
        uiBehaviour->setComputerMidiKeyboardController(&m_computerMidiKeyboard);

    juce::LookAndFeel::setDefaultLookAndFeel(&m_nextLookAndFeel);
    NextStudio::WineRendererFallback::configureFontFallback(m_nextLookAndFeel);
    updateTheme();

    if (!m_setupWizardRequired)
        ensureUserDirectoriesAndSamples();

    addAndMakeVisible(m_sidebarSplitter);
    addChildComponent(m_projectWorkflowOverlay);
    addChildComponent(m_setupWizardViewport);
    m_setupWizardViewport.setScrollBarsShown(true, false);
    m_setupWizardViewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
    m_setupWizardViewport.setName("Embedded setup wizard");
    m_projectWorkflowOverlay.onClickOutside = [this]
    {
        if (m_sideBarBrowser)
            m_sideBarBrowser->dismissProjectSaveAs();
    };
    m_sidebarSplitter.onMouseDown = [this]() { handleSidebarSplitterMouseDown(); };
    m_sidebarSplitter.onDrag = [this](int dragDistance) { handleSidebarSplitterDrag(dragDistance); };

    m_engine.getPluginManager().createBuiltInType<SimpleSynthPlugin>();
    m_engine.getPluginManager().createBuiltInType<ArpeggiatorPlugin>();
    m_engine.getPluginManager().createBuiltInType<SpectrumAnalyzerPlugin>();
    m_engine.getPluginManager().createBuiltInType<PeakLimiterPlugin>();
    m_engine.getPluginManager().createBuiltInType<NextDelayPlugin>();
    m_engine.getPluginManager().createBuiltInType<NextChorusPlugin>();
    m_engine.getPluginManager().createBuiltInType<NextPhaserPlugin>();
    m_engine.getPluginManager().createBuiltInType<NextSaturationPlugin>();
    m_engine.getPluginManager().createBuiltInType<NextFilterPlugin>();
    m_engine.getPluginManager().createBuiltInType<SoundFontPlugin>();

    // Always start with the Projects sidebar expanded at its default width.
    m_applicationState.m_sidebarWidth = SidebarLayout::defaultExpandedWidth;
    m_applicationState.m_sidebarCollapsed = false;
    // Recovery must be resolved in the Projects sidebar before setup: closing an
    // unfinished wizard must never delete a snapshot that was not offered.
    openValidStartEdit();

    m_commandManager.registerAllCommandsForTarget(this);
    m_commandManager.registerAllCommandsForTarget(m_editComponent.get());
    m_commandManager.registerAllCommandsForTarget(&m_editComponent->getTrackListView());
    m_commandManager.registerAllCommandsForTarget(&m_lowerRange->getPianoRollEditor());

    m_selectionManager.addChangeListener(this);
    m_engine.getDeviceManager().addChangeListener(this);
    m_applicationState.m_applicationStateValueTree.addListener(this);

    if (m_setupWizardRequired && !m_recoveryPromptActive)
    {
        NS_LOG_INFO(setup, "embedded setup wizard shown");
        showSetupWizard();
    }
}

void MainComponent::dragOperationEnded(const juce::DragAndDropTarget::SourceDetails &details)
{
    if (details.description == "WaveClip")
        if (auto *lane = dynamic_cast<TrackLaneComponent *>(details.sourceComponent.get()))
            lane->waveClipDragOperationEnded();
}

MainComponent::~MainComponent()
{
    if (m_header)
        m_header->clearSaveFeedback();
    setSetupWizardActive(false);
    setProjectWorkflowActive(false, false);
    m_setupWizardViewport.setViewedComponent(nullptr, false);
    m_setupWizard = nullptr;
    m_computerMidiKeyboard.setKeyboardState(nullptr);

    if (auto *uiBehaviour = dynamic_cast<ExtendedUIBehaviour *>(&m_engine.getUIBehaviour()))
    {
        uiBehaviour->setFocusedEdit(nullptr);
        uiBehaviour->setComputerMidiKeyboardController(nullptr);
    }

    m_applicationState.m_applicationStateValueTree.removeListener(this);
    m_engine.getDeviceManager().removeChangeListener(this);
    m_selectionManager.removeChangeListener(this);
    if (m_edit)
        m_edit->state.removeListener(this);

    if (m_header)
        m_header->removeAllChangeListeners();

    if (m_editComponent)
        m_editComponent->getSongEditor().clear();

    // Explicitly destroy UI components and then the Edit to ensure correct shutdown order
    m_editorContainer = nullptr;
    m_header = nullptr;
    m_editComponent = nullptr;
    m_lowerRange = nullptr;
    m_sideBarBrowser = nullptr;
    m_editViewState = nullptr;
    m_edit = nullptr;

    saveSettings();
    if (!m_debugMode && !m_preserveRecoveryOnShutdown)
        m_engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
    else if (m_preserveRecoveryOnShutdown)
        NS_LOG_INFO(autosave, "preserving restored crash snapshot for the next launch");
    m_computerMidiKeyboard.detachFrom(*this);
    setLookAndFeel(nullptr);
}

void MainComponent::paint(juce::Graphics &g)
{
    g.setColour(m_applicationState.getMainFrameColour());
    g.fillRect(getLocalBounds());
}

int MainComponent::getPreferredSidebarWidth() const
{
    return SidebarLayout::getPreferredWidth((int)m_applicationState.m_sidebarWidth);
}

int MainComponent::getMaximumLowerRangeHeight() const
{
    if (m_editViewState == nullptr)
        return LowerRangeLayout::defaultExpandedHeight;

    return LowerRangeLayout::getMaximumExpandedHeight(getHeight(), (int)m_editViewState->m_timeLineHeight);
}

void MainComponent::handleSidebarSplitterMouseDown()
{
    const bool collapsed = m_applicationState.m_sidebarCollapsed;
    m_sidebarWidthAtMousedown = getPreferredSidebarWidth();

    m_sidebarSplitterCollapseController.beginDrag(collapsed, SidebarLayout::getTransitionDistance(m_sidebarWidthAtMousedown, collapsed));
}

void MainComponent::handleSidebarSplitterDrag(int dragDistance)
{
    const bool collapsed = m_applicationState.m_sidebarCollapsed;

    if (m_interactionState.isProjectWorkflowActive())
    {
        const auto resizedWidth = SidebarLayout::getResizedWidth(m_sidebarWidthAtMousedown, dragDistance);
        if (resizedWidth != (int)m_applicationState.m_sidebarWidth)
        {
            m_applicationState.m_sidebarWidth = resizedWidth;
            resized();
        }
        return;
    }

    const bool requestedCollapsed = m_sidebarSplitterCollapseController.getCollapsedState(-dragDistance, collapsed);

    if (requestedCollapsed != collapsed)
    {
        m_applicationState.m_sidebarWidth = requestedCollapsed ? SidebarLayout::minimumExpandedWidth : m_sidebarWidthAtMousedown;
        m_applicationState.m_sidebarCollapsed = requestedCollapsed;
        resized();
        return;
    }

    if (m_sidebarSplitterCollapseController.startedCollapsed() || collapsed)
        return;

    const auto resizedWidth = SidebarLayout::getResizedWidth(m_sidebarWidthAtMousedown, dragDistance);
    if (resizedWidth != (int)m_applicationState.m_sidebarWidth)
    {
        m_applicationState.m_sidebarWidth = resizedWidth;
        resized();
    }
}

void MainComponent::resized()
{
    if (m_editComponent == nullptr || m_sideBarBrowser == nullptr || m_editorContainer == nullptr || m_lowerRange == nullptr)
        return;

    auto area = getLocalBounds();
    area.reduce(10, 10);

    auto &evs = m_editComponent->getEditViewState();
    auto lowerRangeHeight = LowerRangeComponent::collapsedHeight;
    if (!m_applicationState.m_lowerRangeCollapsed)
    {
        if (evs.getLowerRangeView() == LowerRangeView::midiEditor)
            lowerRangeHeight = LowerRangeLayout::clampExpandedHeight((int)evs.m_midiEditorHeight, getMaximumLowerRangeHeight());
        else if (evs.getLowerRangeView() == LowerRangeView::pluginRack || evs.getLowerRangeView() == LowerRangeView::mixer)
            lowerRangeHeight = LowerRangeComponent::defaultExpandedHeight;
    }

    auto lowerRange = area.removeFromBottom(lowerRangeHeight);
    const auto sidebarWidth = m_applicationState.m_sidebarCollapsed
                                ? SidebarLayout::collapsedWidth
                                : getPreferredSidebarWidth();
    m_sideBarBrowser->setBounds(area.removeFromLeft(sidebarWidth));
    m_sidebarSplitter.setBounds(area.removeFromLeft(10));
    m_editorContainer->setBounds(area);
    m_lowerRange->setBounds(lowerRange);

    m_projectWorkflowOverlay.setBounds(getLocalBounds());

    if (m_setupWizard != nullptr)
    {
        const auto wizardBounds = getLocalArea(m_editComponent.get(), m_editComponent->getLocalBounds());
        m_setupWizardViewport.setBounds(wizardBounds);
        const auto contentWidth = juce::jmax(1, wizardBounds.getWidth() - m_setupWizardViewport.getScrollBarThickness());
        const auto contentHeight = contentWidth < 900 ? 1450 : 1000;
        m_setupWizard->setSize(contentWidth, juce::jmax(wizardBounds.getHeight(), contentHeight));
    }

    updateInteractionLayerOrder();
}

void MainComponent::getAllCommands(juce::Array<juce::CommandID> &commands)
{
    juce::Array<juce::CommandID> ids{KeyPressCommandIDs::togglePlay, KeyPressCommandIDs::toggleRecord, KeyPressCommandIDs::play, KeyPressCommandIDs::stop,

                                     KeyPressCommandIDs::loopAroundSelection,
                                     // KeyPressCommandIDs::loopOn,
                                     // KeyPressCommandIDs::loopOff,
                                     KeyPressCommandIDs::loopAroundAll, KeyPressCommandIDs::loopToggle,

                                     // KeyPressCommandIDs::toggleSnap,
                                     KeyPressCommandIDs::toggleMetronome,
                                     // KeyPressCommandIDs::snapToBar,
                                     // KeyPressCommandIDs::snapToBeat,
                                     // KeyPressCommandIDs::snapToGrid,
                                     // KeyPressCommandIDs::snapToTime,
                                     // KeyPressCommandIDs::snapToOff,

                                     KeyPressCommandIDs::undo, KeyPressCommandIDs::redo,

                                     KeyPressCommandIDs::debugOutputEdit, KeyPressCommandIDs::saveProject,
                                     KeyPressCommandIDs::quitApplication};

    commands.addArray(ids);
}

void MainComponent::getCommandInfo(juce::CommandID commandID, juce::ApplicationCommandInfo &result)
{
    switch (commandID)
    {
    case KeyPressCommandIDs::togglePlay:
        result.setInfo("Play/Pause", "Toggle play", "Transport", 0);
        result.addDefaultKeypress(juce::KeyPress::spaceKey, 0);
        result.addDefaultKeypress(juce::KeyPress::numberPad0, 0);
        break;
    case KeyPressCommandIDs::play:
        result.setInfo("Play", "Play", "Transport", 0);
        result.addDefaultKeypress(juce::KeyPress::returnKey, 0);
        break;
    case KeyPressCommandIDs::toggleRecord:
        result.setInfo("Record", "Record", "Transport", 0);
        result.addDefaultKeypress(juce::KeyPress::numberPadMultiply, 0);
        break;
    case KeyPressCommandIDs::stop:
        result.setInfo("Stop", "Stop", "Transport", 0);
        result.addDefaultKeypress(juce::KeyPress::spaceKey, juce::ModifierKeys::shiftModifier);
        result.addDefaultKeypress(juce::KeyPress::numberPadDecimalPoint, 0);
        break;
    case KeyPressCommandIDs::loopToggle:
        result.setInfo("Loop", "Loop", "Transport", 0);
        result.addDefaultKeypress(juce::KeyPress::createFromDescription("l").getKeyCode(), juce::ModifierKeys::commandModifier);
        break;
    case KeyPressCommandIDs::loopAroundAll:
        result.setInfo("Loop around all", "Loop around all", "Transport", 0);
        result.addDefaultKeypress(juce::KeyPress::createFromDescription("l").getKeyCode(), juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier | juce::ModifierKeys::altModifier);
        break;
    case KeyPressCommandIDs::toggleMetronome:
        result.setInfo("Metronome", "Metronome", "Transport", 0);
        result.addDefaultKeypress(juce::KeyPress::createFromDescription("m").getKeyCode(), juce::ModifierKeys::commandModifier);
        break;
    case KeyPressCommandIDs::loopAroundSelection:
        result.setInfo("Loop around selection", "Loop around selection", "Selection", 0);
        result.addDefaultKeypress(juce::KeyPress::createFromDescription("l").getKeyCode(), juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
        break;
    case KeyPressCommandIDs::debugOutputEdit:
        result.setInfo("Debug output edit", "Debug output edit", "Debug", 0);
        result.addDefaultKeypress(juce::KeyPress::F10Key, 0);
        break;
    case KeyPressCommandIDs::undo:
        result.setInfo("Undo last action", "Undo", "Song Editor", 0);
        result.addDefaultKeypress(juce::KeyPress::createFromDescription("z").getKeyCode(), juce::ModifierKeys::commandModifier);
        break;
    case KeyPressCommandIDs::redo:
        result.setInfo("Redo last action", "Redo", "Song Editor", 0);
        result.addDefaultKeypress(juce::KeyPress::createFromDescription("z").getKeyCode(), juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
        break;
    case KeyPressCommandIDs::quitApplication:
        result.setInfo("Quit", "Quit NextStudio", "Project", 0);
        result.addDefaultKeypress('q', juce::ModifierKeys::commandModifier);
        break;
    case KeyPressCommandIDs::saveProject:
        result.setInfo("Save project", "Save the current project", "Project", 0);
        result.addDefaultKeypress(juce::KeyPress::createFromDescription("s").getKeyCode(), juce::ModifierKeys::commandModifier);
        break;
    default:
        break;
    }

    if (isMainInteractionLocked())
        result.setActive(false);
}

bool MainComponent::perform(const juce::ApplicationCommandTarget::InvocationInfo &info)
{
    if (isMainInteractionLocked())
        return false;

    NS_LOG_DEBUG(workflow, "command invoked: id=" + juce::String(static_cast<int>(info.commandID)));
    switch (info.commandID)
    {
    case KeyPressCommandIDs::togglePlay:
        EngineHelpers::togglePlay(m_editComponent->getEditViewState());
        break;
    case KeyPressCommandIDs::play:
        if (m_lowerRange == nullptr || !m_lowerRange->getPianoRollEditor().confirmPendingPasteIfActive())
            EngineHelpers::play(m_editComponent->getEditViewState());
        break;
    case KeyPressCommandIDs::stop:
        EngineHelpers::stopPlay(m_editComponent->getEditViewState());
        break;
    case KeyPressCommandIDs::toggleRecord:
        NS_LOG_INFO(transport, "toggle record requested");
        EngineHelpers::toggleRecord(m_editComponent->getEditViewState());
        break;
    case KeyPressCommandIDs::loopToggle:
        EngineHelpers::toggleLoop(*m_edit);
        break;
    case KeyPressCommandIDs::loopAroundSelection:
        EngineHelpers::loopAroundSelection(m_editComponent->getEditViewState());
        break;
    case KeyPressCommandIDs::loopOff:
        EngineHelpers::loopOff(*m_edit);
        break;
    case KeyPressCommandIDs::loopOn:
        EngineHelpers::loopOn(*m_edit);
        break;
    case KeyPressCommandIDs::loopAroundAll:
        EngineHelpers::loopAroundAll(*m_edit);
        break;
    case KeyPressCommandIDs::toggleSnap:
        EngineHelpers::toggleSnap(m_editComponent->getEditViewState());
        break;
    case KeyPressCommandIDs::toggleMetronome:
        EngineHelpers::toggleMetronome(*m_edit);
        break;
    case KeyPressCommandIDs::debugOutputEdit:
    {
        auto editString = m_edit->state.toXmlString();
        NS_LOG_DEBUG(edit, "edit state dump requested\n" + editString);

        break;
    }

    case KeyPressCommandIDs::undo:
        if (m_editComponent) m_editComponent->cancelGainEdits();
        m_edit->undo();
        break;
    case KeyPressCommandIDs::redo:
        if (m_editComponent) m_editComponent->cancelGainEdits();
        m_edit->redo();
        break;
    case KeyPressCommandIDs::quitApplication:
        requestApplicationQuit();
        break;
    case KeyPressCommandIDs::saveProject:
        saveCurrentProject();
        break;
    // case KeyPressCommandIDs::snapToBar:
    //     EngineHelpers::snapToBar(m_editComponent->getEditViewState());
    //     break;
    // case KeyPressCommandIDs::snapToBeat:
    //     EngineHelpers::snapToBeat(m_editComponent->getEditViewState());
    //     break;
    // case KeyPressCommandIDs::snapToGrid:
    //     EngineHelpers::snapToGrid(m_editComponent->getEditViewState());
    //     break;
    // case KeyPressCommandIDs::snapToTime:
    //     EngineHelpers::snapToTime(m_editComponent->getEditViewState());
    //     break;
    // case KeyPressCommandIDs::snapToOff:
    //     EngineHelpers::snapToOff(m_editComponent->getEditViewState());
    //     break;
    default:
        return false;
    }
    return true;
}

void MainComponent::valueTreePropertyChanged(juce::ValueTree &vt, const juce::Identifier &property)
{
    if (property == te::IDs::looping)
        m_header->loopButtonClicked();

    if (property == IDs::pianorollHeight || property == IDs::lowerRangeView || property == IDs::LowerRangeCollapsed
        || property == IDs::SidebarWidth || property == IDs::SidebarCollapsed)
        markAndUpdate(m_updateView);

    if (property == te::IDs::source || property == te::IDs::state)
        markAndUpdate(m_updateSource);

    if (vt.hasType(IDs::ThemeState))
        markAndUpdate(m_updateTheme);

    if (vt.hasType(IDs::ComputerMidiKeyboard))
        m_computerMidiKeyboard.setLayout(ComputerMidiKeyboardLayout::loadFrom(m_applicationState));

    if (property == IDs::ExclusiveMidiFocusEnabled && m_editViewState != nullptr)
    {
        // The setting controls the default hardware input only. The virtual PC
        // keyboard follows the selected MIDI track in both states.
        if (EngineHelpers::updateMidiInputFocusToSelection(*m_editViewState))
            m_editViewState->m_edit.restartPlayback();
    }

    if (property == te::IDs::lastSignificantChange)
        markAndUpdate(m_saveTemp);
}
void MainComponent::handleAsyncUpdate()
{
    if (compareAndReset(m_saveTemp) && !compareAndReset(m_updateSource))
        m_hasUnsavedTemp = true;

    if (compareAndReset(m_updateView))
        resized();

    if (compareAndReset(m_updateTheme))
        updateTheme();
}

void MainComponent::changeListenerCallback(juce::ChangeBroadcaster *source)
{
    if (m_editViewState == nullptr)
        return;

    const bool selectionChanged = source == &m_selectionManager;
    const bool midiDevicesChanged = source == &m_engine.getDeviceManager();
    if (!selectionChanged && !midiDevicesChanged)
        return;

    NS_LOG_DEBUG(selection, selectionChanged
                                ? "selection changed; updating MIDI input focus"
                                : "MIDI devices changed; reconciling MIDI input focus");
    const bool routingChanged = EngineHelpers::updateMidiInputFocusToSelection(*m_editViewState);

    if (routingChanged)
        m_editViewState->m_edit.restartPlayback();
}

void MainComponent::openValidStartEdit()
{
    m_tempDir = m_engine.getTemporaryFileManager().getTempDirectory();
    m_tempDir.createDirectory();

    const auto recoveryFile = Helpers::findRecentEdit(m_tempDir);
    if (recoveryFile.existsAsFile())
    {
        NS_LOG_WARN(autosave, "recovery file found: " + recoveryFile.getFullPathName());
        if (setupEdit(recoveryFile) && m_sideBarBrowser != nullptr)
        {
            m_recoveryPromptActive = true;
            m_sideBarBrowser->beginProjectRecovery();
            return;
        }

        m_tempDir.deleteRecursively();
        m_tempDir.createDirectory();
    }

    setupEdit(juce::File());
}

void MainComponent::setupSideBrowser()
{
    m_sideBarBrowser = std::make_unique<SidebarComponent>(*m_editViewState, m_commandManager);
    addAndMakeVisible(*m_sideBarBrowser);
    m_sideBarBrowser->updateParentsListener();
}

void MainComponent::ensureUserDirectoriesAndSamples() { InitialContentSetup::populateBundledContent(juce::File(m_applicationState.m_workDir.get())); }

void MainComponent::showSetupWizard()
{
    if (m_setupWizard != nullptr)
        return;

    m_setupWizard = std::make_unique<SetupWizard>(m_applicationState, m_engine);
    m_setupWizard->onFinished = [safeThis = juce::Component::SafePointer<MainComponent>(this)]
    {
        juce::MessageManager::callAsync(
            [safeThis]
            {
                if (safeThis != nullptr)
                    safeThis->completeSetupWizard();
            });
    };

    m_setupWizardViewport.setViewedComponent(m_setupWizard.get(), false);
    m_setupWizardViewport.setViewPosition(0, 0);
    m_setupWizardViewport.setVisible(true);
    setSetupWizardActive(true);
    resized();
}

void MainComponent::completeSetupWizard()
{
    if (m_setupWizard == nullptr || !m_setupWizard->isFinished())
        return;

    m_setupWizardViewport.setVisible(false);
    m_setupWizardViewport.setViewedComponent(nullptr, false);
    m_setupWizard = nullptr;

    handleContentPathChangedFromSettings();
    updateTheme();
    setSetupWizardActive(false);
    resized();
    grabKeyboardFocus();
}

void MainComponent::handleContentPathChangedFromSettings()
{
    ensureUserDirectoriesAndSamples();
    if (m_sideBarBrowser)
        m_sideBarBrowser->refreshBrowsersFromAppState();
    resized();
}

bool MainComponent::setupEdit(juce::File editFile, juce::String *errorMessage)
{
    const auto fail = [errorMessage](const juce::String &message)
    {
        if (errorMessage != nullptr)
            *errorMessage = message;
        NS_LOG_ERROR(project, message);
        return false;
    };
    m_tempDir.createDirectory();

    const bool isNewEdit = (editFile == juce::File());
    const bool isRecoveryEdit = !isNewEdit && editFile.getParentDirectory() == m_tempDir;

    if (!isNewEdit)
    {
        const auto loadStatus = ProjectLifecycle::inspectLoadFile(editFile, isRecoveryEdit);
        if (loadStatus != ProjectLifecycle::LoadFileStatus::valid)
        {
            juce::String reason;
            switch (loadStatus)
            {
            case ProjectLifecycle::LoadFileStatus::missing:
                reason = "The selected project file no longer exists.";
                break;
            case ProjectLifecycle::LoadFileStatus::unsupportedExtension:
                reason = "The selected file is not a supported project file.";
                break;
            case ProjectLifecycle::LoadFileStatus::empty:
                reason = "The selected project file is empty.";
                break;
            case ProjectLifecycle::LoadFileStatus::invalidData:
                reason = "The selected project file is damaged or invalid.";
                break;
            case ProjectLifecycle::LoadFileStatus::valid:
                break;
            }

            return fail(reason + "\n" + editFile.getFullPathName());
        }
    }

    if (isNewEdit)
        editFile = m_tempDir.getNonexistentChildFile("autosave", ".nextTemp", false);

    // Validate and construct the replacement before destroying the current project or its recovery file.
    std::unique_ptr<te::Edit> replacementEdit;
    try
    {
        replacementEdit = isNewEdit ? te::createEmptyEdit(m_engine, editFile) : te::loadEditFromFile(m_engine, editFile);
    }
    catch (const std::exception &e)
    {
        GUIHelpers::log("ERROR: Exception while loading project: " + juce::String(e.what()));
    }

    if (!replacementEdit)
        return fail("NextStudio could not read the selected project.\n" + editFile.getFullPathName());

    if (replacementEdit->clickTrackEmphasiseBars.isUsingDefault())
        replacementEdit->clickTrackEmphasiseBars = true;

    replacementEdit->setClickTrackVolume(juce::jlimit(0.2f, 1.0f, m_applicationState.m_metronomeVolume.get()));

    if (m_header)
        m_header->clearSaveFeedback();

    // Restore workflow-owned UI and engine state before replacing the old hierarchy.
    if (m_projectBrowserExpandedSidebar)
        setProjectBrowserWorkingMode(false);
    setProjectWorkflowActive(false, false);

    m_selectionManager.deselectAll();

    if (auto *uiBehaviour = dynamic_cast<ExtendedUIBehaviour *>(&m_engine.getUIBehaviour()))
        uiBehaviour->setFocusedEdit(nullptr);

    m_computerMidiKeyboard.setKeyboardState(nullptr);

    if (m_edit)
    {
        m_edit->state.removeListener(this);
        m_edit->getTransport().removeChangeListener(this);
    }

    // Destroy every object that refers to the old Edit before replacing it.
    m_editorContainer = nullptr;
    m_header = nullptr;
    m_editComponent = nullptr;
    m_lowerRange = nullptr;
    m_sideBarBrowser = nullptr;
    m_editViewState = nullptr;
    m_edit = nullptr;

    // A recovery project must keep its source file. For other switches, remove only old
    // recovery snapshots; the replacement Edit may already have created other temp resources.
    if (!isRecoveryEdit)
    {
        const auto oldRecoveryFiles = m_tempDir.findChildFiles(juce::File::findFiles, false, "*.nextTemp");
        for (const auto &oldRecoveryFile : oldRecoveryFiles)
            oldRecoveryFile.deleteFile();
    }
    m_tempDir.createDirectory();

    m_edit = std::move(replacementEdit);
    // Keep a loaded crash snapshot until the user either saves it, explicitly
    // discards it, or successfully replaces it with another project.
    m_preserveRecoveryOnShutdown = isRecoveryEdit;

    for (auto *track : te::getAudioTracks(*m_edit))
        if (ClipEditing::hasOverlaps(*track))
            GUIHelpers::log("WARNING: Loaded track contains overlapping clips: " + track->getName() + " (" + ClipEditing::describeOverlaps(*track) + ")");

    if (auto *uiBehaviour = dynamic_cast<ExtendedUIBehaviour *>(&m_engine.getUIBehaviour()))
        uiBehaviour->setFocusedEdit(m_edit.get());

    if (isNewEdit)
        clearAudioTracks();

    m_edit->setTempDirectory(m_tempDir);
    AudioClipPlayback::useDirectMp3Playback(*m_edit);

    if (auto *w = dynamic_cast<juce::DocumentWindow *>(getParentComponent()))
        w->setName(isNewEdit ? "Untitled" : editFile.getFileNameWithoutExtension());

    m_edit->playInStopEnabled = true;
    m_edit->getTransport().addChangeListener(this);

    createTracksAndAssignInputs();

    bindComputerMidiKeyboard(m_edit.get());

    if (!editFile.existsAsFile())
        te::EditFileOperations(*m_edit).writeToFile(editFile, true);

    m_editViewState = std::make_unique<EditViewState>(*m_edit, m_selectionManager, m_applicationState);
    if (EngineHelpers::initialiseMidiInputRouting(*m_editViewState))
        m_edit->restartPlayback();

    m_editComponent = std::make_unique<EditComponent>(*m_edit, *m_editViewState, m_applicationState, m_selectionManager, m_commandManager);

    // The editor establishes the initial selection. Do not rely on a later
    // selection notification to restore the routes cleared during startup.
    if (EngineHelpers::updateMidiInputFocusToSelection(*m_editViewState))
        m_edit->restartPlayback();

    m_lowerRange = std::make_unique<LowerRangeComponent>(*m_editViewState);
    m_editViewState->setLowerRangeView(LowerRangeView::mixer);

    m_edit->state.addListener(this);

    m_header = std::make_unique<HeaderComponent>(m_editComponent->getEditViewState(), m_applicationState, m_commandManager);
    m_editorContainer = std::make_unique<EditorContainer>(*m_header, *m_editComponent);

    addAndMakeVisible(*m_editorContainer);
    addAndMakeVisible(*m_lowerRange);

    setupSideBrowser();

    addKeyListener(m_commandManager.getKeyMappings());
    resized();

    // Startup housekeeping should not appear in the user's undo history.
    m_edit->getUndoManager().clearUndoHistory();
    m_edit->resetChangedStatus();
    return true;
}

void MainComponent::saveSettings()
{
    if (auto *window = dynamic_cast<juce::ResizableWindow *>(getTopLevelComponent()))
        m_applicationState.setWindowGeometry(window->getWindowStateAsString(), window->getBounds());
    else
        m_applicationState.setBounds(getScreenBounds());

    m_applicationState.saveState();
}

GUIHelpers::ProjectSaveResult MainComponent::saveCurrentProject(bool saveAs, bool preservePendingOperation)
{
    if (m_editComponent) m_editComponent->cancelGainEdits();
    if (m_header)
        m_header->clearSaveFeedback();
    if (!m_editViewState)
        return GUIHelpers::ProjectSaveResult::failed;

    const auto currentFile = m_edit->editFileRetriever ? m_edit->editFileRetriever() : juce::File{};
    if (ProjectLifecycle::shouldChooseSaveTarget(currentFile, saveAs))
    {
        if (m_sideBarBrowser)
            m_sideBarBrowser->beginProjectSaveAs(preservePendingOperation);
        return GUIHelpers::ProjectSaveResult::cancelled;
    }

    const auto result = saveCurrentProjectTo(currentFile);
    if (result == GUIHelpers::ProjectSaveResult::failed && m_sideBarBrowser)
        m_sideBarBrowser->showProjectError("NextStudio could not save the project.", currentFile);
    return result;
}

GUIHelpers::ProjectSaveResult MainComponent::saveCurrentProjectTo(const juce::File &targetFile)
{
    if (m_editComponent) m_editComponent->cancelGainEdits();
    if (m_header)
        m_header->clearSaveFeedback();
    if (!m_editViewState)
        return GUIHelpers::ProjectSaveResult::failed;

    const bool acquiredWorkflowLock = !m_interactionState.isProjectWorkflowActive();
    if (acquiredWorkflowLock)
        setProjectWorkflowActive(true);

    const auto result = GUIHelpers::saveEditToFile(*m_editViewState, targetFile);
    if (result != GUIHelpers::ProjectSaveResult::saved)
    {
        if (acquiredWorkflowLock)
            setProjectWorkflowActive(false);
        return result;
    }

    if (m_editComponent)
        m_editComponent->projectSaved();
    m_preserveRecoveryOnShutdown = false;

    const auto projectFile = m_edit->editFileRetriever ? m_edit->editFileRetriever() : juce::File{};
    if (auto *window = dynamic_cast<juce::DocumentWindow *>(getParentComponent()))
        window->setName(projectFile.getFileNameWithoutExtension());

    if (m_sideBarBrowser)
        m_sideBarBrowser->projectWasSaved(projectFile);
    if (m_header)
        m_header->projectSaved(projectFile);

    if (acquiredWorkflowLock)
        setProjectWorkflowActive(false);
    return result;
}

void MainComponent::requestProjectOperation(ProjectWorkflow::Operation operation)
{
    if (!operation.isValid() || m_sideBarBrowser == nullptr || isMainInteractionLocked())
        return;

    m_sideBarBrowser->beginProjectOperation(std::move(operation));
}

void MainComponent::executeProjectOperation(const ProjectWorkflow::Operation &operation, ProjectWorkflow::UnsavedResolution resolution)
{
    if (!operation.isValid() || !m_interactionState.isProjectWorkflowActive() || m_edit == nullptr)
        return;

    const ProjectWorkflow::ExecutionGuard executionGuard(
        m_edit.get(), m_edit->state.getProperty(te::IDs::lastSignificantChange));
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::MessageManager::callAsync(
        [safeThis, operation, resolution, executionGuard]
        {
            if (safeThis == nullptr || !safeThis->m_interactionState.isProjectWorkflowActive())
                return;

            if (safeThis->m_edit == nullptr
                || !executionGuard.matches(safeThis->m_edit.get(), safeThis->m_edit->state.getProperty(te::IDs::lastSignificantChange)))
            {
                if (safeThis->m_sideBarBrowser != nullptr)
                    safeThis->m_sideBarBrowser->completeProjectOperation(false, "The current project changed before the operation could complete.", operation.file);
                return;
            }

            if (operation.type == ProjectWorkflow::OperationType::quit)
            {
                if (resolution == ProjectWorkflow::UnsavedResolution::discarded)
                    safeThis->m_preserveRecoveryOnShutdown = false;
                if (auto *app = juce::JUCEApplication::getInstance())
                    app->quit();
                return;
            }

            juce::String errorMessage;
            const auto file = operation.type == ProjectWorkflow::OperationType::load ? operation.file : juce::File{};
            if (!safeThis->setupEdit(file, &errorMessage) && safeThis->m_sideBarBrowser != nullptr)
                safeThis->m_sideBarBrowser->completeProjectOperation(false, errorMessage, operation.file);
        });
}

void MainComponent::resolveRecovery(bool restore)
{
    if (!m_recoveryPromptActive)
        return;

    juce::MessageManager::callAsync(
        [safeThis = juce::Component::SafePointer<MainComponent>(this), restore]
        {
            if (safeThis == nullptr || !safeThis->m_recoveryPromptActive)
                return;

            if (restore)
            {
                // A recovered snapshot has no persistent project file. Treat it
                // as dirty so normal quit/new/load flows require an explicit save
                // or discard decision instead of silently deleting the snapshot.
                if (safeThis->m_edit != nullptr)
                    safeThis->m_edit->markAsChanged();
                safeThis->m_recoveryPromptActive = false;
                if (safeThis->m_sideBarBrowser != nullptr)
                    safeThis->m_sideBarBrowser->completeProjectOperation(true);
            }
            else
            {
                juce::String errorMessage;
                if (!safeThis->setupEdit(juce::File(), &errorMessage))
                {
                    if (safeThis->m_sideBarBrowser != nullptr)
                        safeThis->m_sideBarBrowser->beginProjectRecovery(errorMessage);
                    return;
                }
                safeThis->m_recoveryPromptActive = false;
            }

            if (safeThis->m_setupWizardRequired)
            {
                NS_LOG_INFO(setup, "embedded setup wizard shown after recovery choice");
                safeThis->showSetupWizard();
            }
        });
}

void MainComponent::requestApplicationQuit()
{
    if (m_interactionState.isSetupWizardActive())
    {
        if (auto *app = juce::JUCEApplication::getInstance())
            app->quit();
        return;
    }

    requestProjectOperation({ProjectWorkflow::OperationType::quit, {}});
}

void MainComponent::setProjectWorkflowActive(bool active, bool resumePlayback)
{
    if (m_interactionState.isProjectWorkflowActive() == active)
        return;

    m_interactionState.setProjectWorkflowActive(active);
    updateMainInteractionLock(resumePlayback);
}

void MainComponent::setSetupWizardActive(bool active)
{
    if (m_interactionState.isSetupWizardActive() == active)
        return;

    m_interactionState.setSetupWizardActive(active);
    updateMainInteractionLock(false);
}

void MainComponent::updateMainInteractionLock(bool resumePlayback)
{
    const auto shouldLock = isMainInteractionLocked();
    const auto lockChanged = m_mainInteractionLocked != shouldLock;
    m_mainInteractionLocked = shouldLock;

    if (lockChanged && shouldLock)
    {
        if (m_editComponent) m_editComponent->cancelGainEdits();
        if (m_edit != nullptr)
        {
            auto &transport = m_edit->getTransport();
            m_resumePlaybackAfterProjectWorkflow = transport.isPlaying() && !transport.isRecording();
            m_projectWorkflowTransportPosition = transport.getPosition();
            transport.stop(false, false);
            te::midiPanic(*m_edit, false);
            transport.freePlaybackContext();
            m_projectPlaybackContextReleased = true;
        }

        PluginWindow::setAllInteractionEnabled(false);
        m_computerMidiKeyboard.detachFrom(*this);
    }
    else if (lockChanged && !shouldLock)
    {
        if (m_edit != nullptr && m_projectPlaybackContextReleased)
        {
            auto &transport = m_edit->getTransport();
            transport.ensureContextAllocated();
            if (resumePlayback && m_resumePlaybackAfterProjectWorkflow)
            {
                transport.setPosition(m_projectWorkflowTransportPosition);
                transport.play(true);
            }
        }
        m_projectPlaybackContextReleased = false;
        m_resumePlaybackAfterProjectWorkflow = false;

        PluginWindow::setAllInteractionEnabled(true);
        m_computerMidiKeyboard.attachTo(*this);
    }

    if (m_editorContainer)
        m_editorContainer->setEnabled(!shouldLock);
    if (m_lowerRange)
        m_lowerRange->setEnabled(!shouldLock);
    if (m_sideBarBrowser)
        m_sideBarBrowser->setEnabled(!m_interactionState.isSetupWizardActive());
    m_sidebarSplitter.setEnabled(!m_interactionState.isSetupWizardActive());

    m_projectWorkflowOverlay.setVisible(shouldLock);
    if (shouldLock)
        m_projectWorkflowOverlay.setBounds(getLocalBounds());
    updateInteractionLayerOrder();

    m_commandManager.commandStatusChanged();
    if (m_sideBarBrowser)
        m_sideBarBrowser->repaint();
    // Start the display lifetime only after the existing unlock/engine work and
    // UI enablement have completed, not while Save As still owns the surface.
    if (m_header)
        m_header->setSaveFeedbackBlocked(shouldLock);
}

void MainComponent::updateInteractionLayerOrder()
{
    if (!isMainInteractionLocked())
        return;

    m_projectWorkflowOverlay.toFront(false);
    if (m_interactionState.getForeground() == MainInteractionState::Foreground::setupWizard)
    {
        if (m_setupWizardViewport.isVisible())
            m_setupWizardViewport.toFront(false);
        return;
    }

    m_sidebarSplitter.toFront(false);
    if (m_sideBarBrowser)
        m_sideBarBrowser->toFront(false);
}

void MainComponent::setProjectBrowserWorkingMode(bool enabled)
{
    constexpr int workingWidth = SidebarLayout::defaultExpandedWidth;
    if (enabled)
    {
        m_applicationState.m_sidebarCollapsed = false;
        if (m_projectBrowserExpandedSidebar)
        {
            resized();
            return;
        }

        m_sidebarWidthBeforeProjectBrowser = getPreferredSidebarWidth();
        if (m_sidebarWidthBeforeProjectBrowser < workingWidth)
        {
            m_applicationState.m_sidebarWidth = workingWidth;
            m_projectBrowserExpandedSidebar = true;
        }
        resized();
        return;
    }

    if (!m_projectBrowserExpandedSidebar)
        return;

    // Restore only if the user has not resized the sidebar during the operation.
    if ((int)m_applicationState.m_sidebarWidth == workingWidth && m_sidebarWidthBeforeProjectBrowser > 0)
        m_applicationState.m_sidebarWidth = m_sidebarWidthBeforeProjectBrowser;
    m_projectBrowserExpandedSidebar = false;
    m_sidebarWidthBeforeProjectBrowser = -1;
    resized();
}

void MainComponent::bindComputerMidiKeyboard(te::Edit *expectedEdit, int attemptsRemaining)
{
    if (expectedEdit == nullptr || m_edit.get() != expectedEdit)
        return;

    if (auto *virtualMidiInput = EngineHelpers::getVirtualMidiInputDevice(*expectedEdit))
    {
        m_computerMidiKeyboard.setKeyboardState(&virtualMidiInput->keyboardState);
        return;
    }

    m_engine.getDeviceManager().dispatchPendingUpdates();
    expectedEdit->dispatchPendingUpdatesSynchronously();

    if (auto *virtualMidiInput = EngineHelpers::getVirtualMidiInputDevice(*expectedEdit))
    {
        m_computerMidiKeyboard.setKeyboardState(&virtualMidiInput->keyboardState);
        return;
    }

    if (attemptsRemaining <= 0)
    {
        NS_LOG_ERROR(engine, "virtual MIDI input did not become available for the computer keyboard");
        return;
    }

    juce::Timer::callAfterDelay(50,
                                [safeThis = juce::Component::SafePointer<MainComponent>(this), expectedEdit, attemptsRemaining]
                                {
                                    if (safeThis != nullptr)
                                        safeThis->bindComputerMidiKeyboard(expectedEdit, attemptsRemaining - 1);
                                });
}

void MainComponent::createTracksAndAssignInputs()
{
    auto &dm = m_engine.getDeviceManager();

    for (int i = 0; i < dm.getNumWaveInDevices(); i++)
        if (auto wip = dm.getWaveInDevice(i))
            wip->setStereoPair(false);

    for (int i = 0; i < dm.getNumWaveInDevices(); i++)
        if (auto wip = dm.getWaveInDevice(i))
        {
            wip->setMonitorMode(te::InputDevice::MonitorMode::off);
            wip->setEnabled(false);
        }

    for (int i = 0; i < dm.getNumMidiInDevices(); i++)
        if (auto mip = dm.getMidiInDevice(i))
        {
            mip->setMonitorMode(te::InputDevice::MonitorMode::on);
            mip->setEnabled(true);
        }

    m_edit->getTransport().ensureContextAllocated();
    m_edit->restartPlayback();
}
