#pragma once

#include "McpServer.h"

#include <memory>
#include <thread>

namespace NextStudio::Mcp
{
/** Reserves the original stdout pipe for MCP and redirects ordinary process
    stdout to stderr. Call before application or engine startup logging. */
bool reserveProtocolStdout();

/** Owns the standard MCP stdio transport. Input/output use separate workers;
    only application requests execute serially on the JUCE message thread.
    Output is bounded and shutdown never waits indefinitely for a reader. */
class StdioServer final
{
public:
    explicit StdioServer(NextStudio::Debug::DebugHost &debugHost);
    ~StdioServer();

    void start();
    void stop();

    struct InputState;
    void handleLine(const juce::String &line);
    void handleInputClosed();

private:
    Server m_server;
    std::shared_ptr<InputState> m_inputState;
    std::thread m_inputThread;
    std::thread m_outputThread;
};
} // namespace NextStudio::Mcp
