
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

    It contains the basic startup code for a JUCE application.

  ==============================================================================
*/

#include "../JuceLibraryCode/JuceHeader.h"
#include "ApplicationViewState.h"
#include "DebugLaunchDiagnostics.h"
#include "DebugSessionEnvironment.h"
#include "Logging.h"
#include "McpStdioServer.h"
#include "MainComponent.h"
#include "MainComponentDebugHost.h"
#include "WineRendererFallback.h"

//==============================================================================
class NextStudioApplication : public juce::JUCEApplication
{
public:
    struct LaunchOptions
    {
        bool mcp{false};
        bool deprecatedDebugShell{false};
        juce::String mcpRequestId;
    };

    //==============================================================================
    NextStudioApplication() {}

    const juce::String getApplicationName() override { return ProjectInfo::projectName; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }
    bool moreThanOneInstanceAllowed() override
    {
        m_launchOptions = parseLaunchOptions(getCommandLineParameters());
        return false;
    }

    //==============================================================================
    void initialise(const juce::String &commandLine) override
    {
        m_initialiseEntered = true;
        m_launchOptions = parseLaunchOptions(commandLine);
        if (m_launchOptions.deprecatedDebugShell)
        {
            std::cerr << "NextStudio --debug-shell has been removed; configure the native MCP server with NextStudio --mcp.\n";
            quit();
            return;
        }
        if (m_launchOptions.mcp && !NextStudio::Mcp::reserveProtocolStdout())
        {
            std::cerr << "NextStudio failed to reserve stdout for MCP protocol output.\n";
            quit();
            return;
        }
        NS_LOG_INFO(app, "Welcome to " + getApplicationName() + " v" + getApplicationVersion());
        m_wineRendererFallback.start();

        if (m_launchOptions.mcp)
        {
            m_debugSessionDirectory = NextStudio::Debug::SessionEnvironment::createMcpSessionTempDirectory();
            if (m_debugSessionDirectory == juce::File())
            {
                NS_LOG_ERROR(app, "failed to create MCP session directory");
                setApplicationReturnValue(1);
                quit();
                return;
            }

            const auto workspace = m_debugSessionDirectory.getChildFile("workspace");
            if (workspace.createDirectory().failed())
            {
                std::cerr << "Failed to create MCP workspace.\n";
                setApplicationReturnValue(1);
                quit();
                return;
            }
            m_applicationState = std::make_unique<ApplicationViewState>(m_debugSessionDirectory.getChildFile("settings/AppSettings.xml"));
            m_applicationState->setRootFolder(workspace);
            m_applicationState->m_setupComplete = true;
            m_applicationState->saveState();
            if (!m_applicationState->getSettingsFile().existsAsFile())
            {
                std::cerr << "Failed to initialise MCP settings.\n";
                setApplicationReturnValue(1);
                quit();
                return;
            }
        }
        else
        {
            m_applicationState = std::make_unique<ApplicationViewState>();
        }

        const auto scale = juce::jlimit(0.2f, 3.0f, (float)m_applicationState->m_appScale.get());
        juce::Desktop::getInstance().setGlobalScaleFactor(scale);

        try
        {
            mainWindow.reset(new MainWindow(getApplicationName(), *m_applicationState, m_launchOptions.mcp, m_debugSessionDirectory, m_wineRendererFallback));
        }
        catch (const std::exception &error)
        {
            if (!m_launchOptions.mcp)
                throw;
            std::cerr << "MCP startup failed: " << error.what() << '\n';
            setApplicationReturnValue(1);
            quit();
            return;
        }

        if (m_launchOptions.mcp)
        {
            if (auto *mainComponent = mainWindow->getMainComponent())
            {
                m_debugHost = std::make_unique<NextStudio::Debug::MainComponentDebugHost>(*mainComponent);
                m_mcpServer = std::make_unique<NextStudio::Mcp::StdioServer>(*m_debugHost);
                m_mcpServer->start();
            }
            else
            {
                NS_LOG_ERROR(app, "MCP server requested but MainComponent is unavailable");
            }
        }
    }

    void shutdown() override
    {
        if (!m_initialiseEntered && m_launchOptions.mcp && m_launchOptions.mcpRequestId.isNotEmpty())
            NextStudio::Debug::LaunchDiagnostics::recordMcpSingleInstanceRejection(getCommandLineParameters(), m_launchOptions.mcpRequestId);

        m_mcpServer = nullptr;
        m_debugHost = nullptr;
        m_wineRendererFallback.stop();
        mainWindow = nullptr;
        m_applicationState = nullptr;

        if (m_debugSessionDirectory != juce::File())
        {
            m_debugSessionDirectory.deleteRecursively();
            m_debugSessionDirectory = juce::File();
        }
    }

    void systemRequestedQuit() override
    {
        if (mainWindow != nullptr)
        {
            if (auto *mc = dynamic_cast<MainComponent *>(mainWindow->getContentComponent()))
            {
                mc->requestApplicationQuit();
                return;
            }
        }

        quit();
    }

    void anotherInstanceStarted(const juce::String &commandLine) override
    {
        if (parseLaunchOptions(commandLine).mcp)
            NS_LOG_WARN(app, "MCP launch rejected because another NextStudio instance is already running");
    }

    static LaunchOptions parseLaunchOptions(const juce::String &commandLine)
    {
        LaunchOptions options;
        auto args = juce::StringArray::fromTokens(commandLine, true);
        args.trim();
        args.removeEmptyStrings();

        for (const auto &arg : args)
        {
            if (arg == "--mcp")
                options.mcp = true;
            else if (arg == "--debug-shell")
                options.deprecatedDebugShell = true;
            else if (arg.startsWith("--mcp-request-id="))
                options.mcpRequestId = arg.fromFirstOccurrenceOf("=", false, false).trim();
        }

        return options;
    }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow(juce::String name, ApplicationViewState &applicationSettings, bool mcpModeEnabled, const juce::File &debugSessionDirectory, NextStudio::WineRendererFallback &wineRendererFallback)
            : DocumentWindow(name, juce::Desktop::getInstance().getDefaultLookAndFeel().findColour(ResizableWindow::backgroundColourId), DocumentWindow::allButtons),
              m_applicationState(applicationSettings),
              m_mcpModeEnabled(mcpModeEnabled),
              m_debugSessionDirectory(debugSessionDirectory)
        {
            setUsingNativeTitleBar(true);

            auto *mc = new MainComponent(m_applicationState, wineRendererFallback, m_mcpModeEnabled, m_debugSessionDirectory);
            setContentOwned(mc, false);

#if JUCE_IOS || JUCE_ANDROID
            setFullScreen(true);
#else
            setResizable(true, true);

            const juce::Rectangle<int> savedBounds(m_applicationState.m_windowXpos, m_applicationState.m_windowYpos, m_applicationState.m_windowWidth, m_applicationState.m_windowHeight);
            if (juce::String(m_applicationState.m_windowGeometry).isEmpty() || !restoreWindowStateFromString(m_applicationState.m_windowGeometry))
                setBounds(constrainToCurrentDisplays(savedBounds));
            else if (!isFullScreen())
                setBounds(constrainToCurrentDisplays(getBounds()));
#endif
            wineRendererFallback.applyTo(*this);
            setVisible(true);

#if !JUCE_IOS && !JUCE_ANDROID
            // X11 window-manager decorations may only be available after mapping the
            // native window. Recheck once all platforms know their final frame size.
            juce::Component::SafePointer<MainWindow> safeThis(this);
            juce::MessageManager::callAsync(
                [safeThis]
                {
                    if (safeThis != nullptr && !safeThis->isFullScreen())
                        safeThis->setBounds(safeThis->constrainToCurrentDisplays(safeThis->getBounds()));
                });
#endif
        }

        MainComponent *getMainComponent() const { return dynamic_cast<MainComponent *>(getContentComponent()); }

        void closeButtonPressed() override
        {
            if (m_mcpModeEnabled)
                JUCEApplication::getInstance()->quit();
            else
                JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        juce::Rectangle<int> constrainToCurrentDisplays(juce::Rectangle<int> bounds) const
        {
            auto framedBounds = bounds;
            juce::ComponentPeer::OptionalBorderSize frameSize;

            if (auto *peer = getPeer())
                frameSize = peer->getFrameSizeIfPresent();

            if (frameSize)
                frameSize->addTo(framedBounds);

            const auto &displays = juce::Desktop::getInstance().getDisplays();
            const auto *display = displays.getDisplayForRect(framedBounds);

            if (display == nullptr)
                display = displays.getPrimaryDisplay();

            if (display == nullptr || display->userArea.isEmpty())
                return bounds;

            const auto area = display->userArea;
            framedBounds.setSize(juce::jmin(area.getWidth(), juce::jmax(640, framedBounds.getWidth())),
                                 juce::jmin(area.getHeight(), juce::jmax(480, framedBounds.getHeight())));
            framedBounds = framedBounds.constrainedWithin(area);

            if (frameSize)
                frameSize->subtractFrom(framedBounds);

            return framedBounds;
        }

        ApplicationViewState &m_applicationState;
        bool m_mcpModeEnabled{false};
        juce::File m_debugSessionDirectory;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

private:
    std::unique_ptr<ApplicationViewState> m_applicationState;
    juce::File m_debugSessionDirectory;
    LaunchOptions m_launchOptions;
    bool m_initialiseEntered{false};
    NextStudio::WineRendererFallback m_wineRendererFallback;
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<NextStudio::Debug::DebugHost> m_debugHost;
    std::unique_ptr<NextStudio::Mcp::StdioServer> m_mcpServer;
};

//==============================================================================
// This macro generates the main() routine that launches the app.
START_JUCE_APPLICATION(NextStudioApplication)
