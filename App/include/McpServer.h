#pragma once

#include "DebugAppController.h"

namespace NextStudio::Mcp
{
/** Implements the stateful MCP/JSON-RPC endpoint. Every call must run on the
    JUCE message thread because tool execution reaches the live application. */
class Server final
{
public:
    explicit Server(NextStudio::Debug::DebugHost &debugHost);

    /** Handles one physical stdio message. Returns an empty string for
        notifications that require no response. */
    juce::String handleMessage(const juce::String &message);

    static bool isValidRequestId(const juce::var &id);

    /** Shared, stateless envelope validation for dispatch and the stdin worker.
        On failure, error contains the response (empty for invalid notifications). */
    static bool parseRequest(const juce::String &message, juce::var &request, juce::String &error);
    static juce::String oversizedInputResponse();
    static juce::String parseErrorResponse();

    /** Stateless overload response; safe on the stdin worker. Invalid IDs must
        never be echoed as if they were valid request IDs. */
    static juce::String queueOverflowResponse(const juce::String &message);

    static constexpr size_t maximumInputBytes = 1024 * 1024;
    static constexpr size_t maximumOutputBytes = 64 * 1024 * 1024;
    static constexpr const char *protocolVersion = "2025-11-25";

private:
    enum class State
    {
        awaitingInitialize,
        awaitingInitialized,
        ready
    };

    juce::var handleRequest(const juce::DynamicObject &request, const juce::var &id, bool hasId);
    juce::var handleInitialize(const juce::DynamicObject &request, const juce::var &id);
    juce::var handleToolsList(const juce::var &id) const;
    juce::var handleToolsCall(const juce::DynamicObject &request, const juce::var &id);

    NextStudio::Debug::DebugAppController m_controller;
    State m_state{State::awaitingInitialize};
};
} // namespace NextStudio::Mcp
