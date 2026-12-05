#include "McpServer.h"
#include "McpJsonSyntax.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace NextStudio::Mcp
{
namespace
{
using NextStudio::Debug::Command;
using NextStudio::Debug::CommandType;
using NextStudio::Debug::Result;

juce::var object(std::initializer_list<std::pair<const char *, juce::var>> properties)
{
    auto *value = new juce::DynamicObject();
    for (const auto &[name, property] : properties)
        value->setProperty(name, property);
    return value;
}

juce::var array(std::initializer_list<juce::var> values)
{
    juce::Array<juce::var> result;
    for (const auto &value : values)
        result.add(value);
    return result;
}

juce::var response(const juce::var &id, const juce::var &result) { return object({{"jsonrpc", "2.0"}, {"id", id}, {"result", result}}); }

juce::var errorResponse(const juce::var &id, int code, const juce::String &message, const juce::var &data = {})
{
    auto error = object({{"code", code}, {"message", message}});
    if (!data.isVoid())
        error.getDynamicObject()->setProperty("data", data);
    return object({{"jsonrpc", "2.0"}, {"id", id}, {"error", error}});
}

juce::var emptyObjectSchema() { return object({{"type", "object"}, {"additionalProperties", false}}); }

// All free-text arguments are single-line names/IDs containing a non-space.
constexpr const char *singleLineText = R"(^(?![\s\S]*[\r\n])(?=[\s\S]*\S))";

juce::var stringProperty(const char *description)
{
    return object({{"type", "string"}, {"description", description}, {"minLength", 1}, {"maxLength", 200}, {"pattern", singleLineText}});
}

juce::var numberProperty(const char *description, double minimum, double maximum) { return object({{"type", "number"}, {"description", description}, {"minimum", minimum}, {"maximum", maximum}}); }

juce::var integerProperty(const char *description, int minimum, int maximum) { return object({{"type", "integer"}, {"description", description}, {"minimum", minimum}, {"maximum", maximum}}); }

juce::var schema(juce::var properties, std::initializer_list<const char *> required = {})
{
    auto value = object({{"type", "object"}, {"properties", properties}, {"additionalProperties", false}});
    if (required.size() > 0)
    {
        juce::Array<juce::var> names;
        for (const auto *name : required)
            names.add(name);
        value.getDynamicObject()->setProperty("required", names);
    }
    return value;
}

juce::var annotations(bool readOnly, bool destructive, bool idempotent) { return object({{"readOnlyHint", readOnly}, {"destructiveHint", destructive}, {"idempotentHint", idempotent}, {"openWorldHint", false}}); }

struct Tool
{
    CommandType command;
    juce::var descriptor;
};

Tool tool(CommandType command, const char *name, const char *description, juce::var inputSchema,
          bool readOnly, bool destructive = false, bool idempotent = true)
{
    return {command, object({{"name", name}, {"description", description}, {"inputSchema", inputSchema},
                             {"annotations", annotations(readOnly, destructive, idempotent)}})};
}

std::vector<Tool> makeRegistry()
{
    auto captureProperties = object({{"maxWidth", integerProperty("Maximum PNG width in pixels", 1, 8192)}});
    auto trackProperties = object({{"type", object({{"type", "string"}, {"enum", array({"midi", "audio"})}})}, {"name", stringProperty("Non-empty track name")}});
    auto selectProperties = object({{"trackId", stringProperty("Stable Tracktion track item ID")}});
    auto clipProperties = object({{"trackId", stringProperty("Stable MIDI track item ID")}, {"name", stringProperty("Non-empty clip name")}, {"startSeconds", numberProperty("Clip start in seconds", 0.0, 86400.0)}, {"lengthSeconds", numberProperty("Positive clip length in seconds", 0.000001, 86400.0)}});
    auto noteProperties = object({{"clipId", stringProperty("Stable MIDI clip item ID")}, {"noteNumber", integerProperty("MIDI note number", 0, 127)}, {"startBeats", numberProperty("Note start within the clip in beats", 0.0, 1000000.0)}, {"lengthBeats", numberProperty("Positive note length in beats", 0.000001, 1000000.0)}, {"velocity", integerProperty("MIDI velocity", 1, 127)}});
    auto parameterProperties = object({{"pluginId", stringProperty("Stable Tracktion plugin item ID")}, {"parameterId", stringProperty("Stable native parameter ID")}, {"value", object({{"type", "number"}, {"description", "Native-range parameter value"}})}});

    std::vector<Tool> tools;
    tools.push_back(tool(CommandType::ping, "get_app_info", "Return NextStudio name, version and MCP mode.", emptyObjectSchema(), true));
    tools.push_back(tool(CommandType::systemState, "get_system_state", "Return sandbox paths, project-workflow state and component readiness.", emptyObjectSchema(), true));
    tools.push_back(tool(CommandType::transportState, "get_transport_state", "Return playback, recording, loop and position state.", emptyObjectSchema(), true));
    tools.push_back(tool(CommandType::stateDump, "get_state", "Return a structured snapshot of the current application and edit state.", emptyObjectSchema(), true));
    tools.push_back(tool(CommandType::screenshot, "capture_screenshot", "Capture the NextStudio window and return an image/png content block.", schema(captureProperties), true));
    tools.push_back(tool(CommandType::play, "play", "Start playback; calling again during playback restarts from the play-head start position.", emptyObjectSchema(), false, false, false));
    tools.push_back(tool(CommandType::stop, "stop", "Stop playback; calling again while stopped resets the play head and Song Editor view.", emptyObjectSchema(), false, false, false));
    tools.push_back(tool(CommandType::projectSaveAs, "show_project_save_as", "Open the existing project Save As workflow.", emptyObjectSchema(), false, false, false));
    tools.push_back(tool(CommandType::ensureTrack, "ensure_track", "Find or create a same-name MIDI or audio track.", schema(trackProperties, {"type", "name"}), false));
    tools.push_back(tool(CommandType::selectTrack, "select_track", "Select exactly one track by stable ID.", schema(selectProperties, {"trackId"}), false));
    tools.push_back(tool(CommandType::ensureMidiClip, "ensure_midi_clip", "Find or create a same-name MIDI clip at an exact time range.", schema(clipProperties, {"trackId", "name", "startSeconds", "lengthSeconds"}), false));
    tools.push_back(tool(CommandType::ensureMidiNote, "ensure_midi_note", "Find or create a MIDI note and set its velocity.", schema(noteProperties, {"clipId", "noteNumber", "startBeats", "lengthBeats", "velocity"}), false));
    tools.push_back(tool(CommandType::setPluginParameter, "set_plugin_parameter", "Set a plugin parameter using its native range.", schema(parameterProperties, {"pluginId", "parameterId", "value"}), false));
    tools.push_back(tool(CommandType::quit, "quit", "Terminate only this disposable MCP-controlled NextStudio session.", emptyObjectSchema(), false, true));
    return tools;
}

const std::vector<Tool> &registry()
{
    static const auto tools = makeRegistry();
    return tools;
}

// Interpret only the schema keywords emitted by the registry above.
bool validateArguments(const juce::var &schema, const juce::DynamicObject &arguments)
{
    if (const auto *required = schema.getProperty("required", {}).getArray())
        for (const auto &name : *required)
            if (!arguments.hasProperty(name.toString()))
                return false;

    const auto properties = schema.getProperty("properties", {});
    for (const auto &[name, value] : arguments.getProperties())
    {
        const auto definition = properties.getProperty(name, {});
        const auto type = definition.getProperty("type", {}).toString();
        if (type == "string")
        {
            if (!value.isString())
                return false;
            const auto text = value.toString();
            const auto min = definition.getProperty("minLength", {});
            const auto max = definition.getProperty("maxLength", {});
            if ((!min.isVoid() && text.length() < static_cast<int>(min))
                || (!max.isVoid() && text.length() > static_cast<int>(max)))
                return false;
            if (definition.getProperty("pattern", {}).toString() == singleLineText
                && (text.trim().isEmpty() || text.containsAnyOf("\r\n")))
                return false;
            if (const auto *choices = definition.getProperty("enum", {}).getArray(); choices && !choices->contains(value))
                return false;
        }
        else if (type == "integer" || type == "number")
        {
            if (!value.isInt() && !value.isInt64() && !value.isDouble())
                return false;
            const auto number = static_cast<double>(value);
            const auto min = definition.getProperty("minimum", {});
            const auto max = definition.getProperty("maximum", {});
            if (!std::isfinite(number) || (type == "integer" && std::trunc(number) != number)
                || (!min.isVoid() && number < static_cast<double>(min))
                || (!max.isVoid() && number > static_cast<double>(max)))
                return false;
        }
        else
            return false; // unknown property (additionalProperties: false)
    }
    return true;
}

juce::var toolError(const Result &result)
{
    const auto structured = object({{"ok", false}, {"code", result.code}, {"message", result.message}});
    return object({{"content", array({object({{"type", "text"}, {"text", juce::JSON::toString(structured, true)}})})}, {"structuredContent", structured}, {"isError", true}});
}

juce::var normalToolResult(const Result &result)
{
    auto structured = object({});
    structured.getDynamicObject()->getProperties() = result.fields;
    structured.getDynamicObject()->setProperty("ok", true);
    const auto text = juce::JSON::toString(structured, true);
    return object({{"content", array({object({{"type", "text"}, {"text", text}})})}, {"structuredContent", structured}, {"isError", false}});
}

juce::var stateToolResult(const Result &result)
{
    const auto path = result.fields["path"].toString();
    juce::var state;
    const auto parseResult = juce::JSON::parse(juce::File(path).loadFileAsString(), state);
    if (parseResult.failed() || state.isVoid())
        return toolError(Result::failure("io-error", "Failed to read the generated state snapshot"));

    const auto structured = object({{"ok", true}, {"path", path}, {"state", state}});
    return object({{"content", array({object({{"type", "text"}, {"text", juce::JSON::toString(structured, true)}})})}, {"structuredContent", structured}, {"isError", false}});
}

juce::var screenshotToolResult(const Result &result)
{
    const auto path = result.fields["path"].toString();
    juce::MemoryBlock png;
    const auto file = juce::File(path);
    if (!file.loadFileAsData(png) || png.isEmpty())
        return toolError(Result::failure("io-error", "Failed to read the captured PNG screenshot"));

    const auto structured = object({{"ok", true}, {"path", path}, {"mimeType", "image/png"}});
    return object({{"content", array({object({{"type", "text"}, {"text", juce::JSON::toString(structured, true)}}), object({{"type", "image"}, {"data", juce::Base64::toBase64(png.getData(), png.getSize())}, {"mimeType", "image/png"}})})}, {"structuredContent", structured}, {"isError", false}});
}

} // namespace

bool Server::isValidRequestId(const juce::var &id)
{
    if (id.isString() || id.isInt() || id.isInt64())
        return true;
    if (!id.isDouble())
        return false;
    const auto value = static_cast<double>(id);
    return std::isfinite(value) && std::trunc(value) == value;
}

Server::Server(NextStudio::Debug::DebugHost &debugHost)
    : m_controller(debugHost)
{
}

juce::String Server::oversizedInputResponse()
{
    return juce::JSON::toString(errorResponse({}, -32600, "MCP message exceeds the 1 MiB input limit"), true);
}

juce::String Server::parseErrorResponse()
{
    return juce::JSON::toString(errorResponse({}, -32700, "Parse error"), true);
}

bool Server::parseRequest(const juce::String &message, juce::var &parsed, juce::String &error)
{
    error.clear();
    auto reject = [&](const juce::var &id, int code, const char *description)
    {
        error = juce::JSON::toString(errorResponse(id, code, description), true);
        return false;
    };
    if (message.getNumBytesAsUTF8() > maximumInputBytes)
    {
        error = oversizedInputResponse();
        return false;
    }
    const std::string_view input(message.toRawUTF8(), message.getNumBytesAsUTF8());
    if (!JsonSyntax(input).complete())
    {
        error = parseErrorResponse();
        return false;
    }
    if (input[input.find_first_not_of(" \t\r\n")] != '{')
        return reject({}, -32600, "Invalid JSON-RPC request");
    if (juce::JSON::parse(message, parsed).failed())
    {
        error = parseErrorResponse();
        return false;
    }
    const auto *request = parsed.getDynamicObject();
    if (request == nullptr || !request->getProperty("jsonrpc").equalsWithSameType(juce::var("2.0")))
        return reject({}, -32600, "Invalid JSON-RPC request");

    const auto hasId = request->hasProperty("id");
    const auto id = request->getProperty("id");
    if (hasId && !isValidRequestId(id))
        return reject({}, -32600, "Request id must be a string or integer");
    const auto method = request->getProperty("method");
    if (!method.isString() || method.toString().isEmpty())
        return reject({}, -32600, "Request method must be a non-empty string");
    if (hasId && method.toString().startsWith("notifications/"))
        return reject(id, -32600, "Notifications must not have a request id");
    if (request->hasProperty("params") && request->getProperty("params").getDynamicObject() == nullptr)
    {
        if (hasId)
            return reject(id, -32602, "MCP parameters must be an object");
        return false;
    }
    return true;
}

juce::String Server::queueOverflowResponse(const juce::String &message)
{
    juce::var parsed;
    juce::String error;
    if (!parseRequest(message, parsed, error))
        return error;
    const auto *request = parsed.getDynamicObject();
    if (!request->hasProperty("id"))
        return {};
    return juce::JSON::toString(errorResponse(request->getProperty("id"), -32000, "MCP request queue is full"), true);
}

juce::String Server::handleMessage(const juce::String &message)
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());

    juce::var parsed;
    juce::String error;
    if (!parseRequest(message, parsed, error))
        return error;
    const auto *request = parsed.getDynamicObject();
    const auto hasId = request->hasProperty("id");
    const auto id = request->getProperty("id");
    const auto result = handleRequest(*request, id, hasId);
    if (result.isVoid())
        return {};
    const auto encoded = juce::JSON::toString(result, true);
    if (encoded.getNumBytesAsUTF8() <= maximumOutputBytes)
        return encoded;
    return juce::JSON::toString(errorResponse(hasId ? id : juce::var(), -32603, "MCP response exceeds the 64 MiB output limit"), true);
}

juce::var Server::handleRequest(const juce::DynamicObject &request, const juce::var &id, bool hasId)
{
    const auto method = request.getProperty("method").toString();

    if (method == "initialize")
    {
        if (!hasId)
            return {};
        return handleInitialize(request, id);
    }

    if (method == "notifications/initialized")
    {
        if (m_state == State::awaitingInitialized)
            m_state = State::ready;
        return {};
    }

    if (method == "notifications/cancelled")
        return {};

    if (method == "ping")
        return hasId ? response(id, object({})) : juce::var{};

    if (!hasId)
        return {};

    if (m_state != State::ready)
        return errorResponse(id, -32002, "Server is not initialized");
    if (method == "tools/list")
        return handleToolsList(id);
    if (method == "tools/call")
        return handleToolsCall(request, id);
    return errorResponse(id, -32601, "Method not found");
}

juce::var Server::handleInitialize(const juce::DynamicObject &request, const juce::var &id)
{
    if (m_state != State::awaitingInitialize)
        return errorResponse(id, -32600, "Server has already been initialized");

    auto *params = request.getProperty("params").getDynamicObject();
    const auto *clientInfo = params != nullptr ? params->getProperty("clientInfo").getDynamicObject() : nullptr;
    if (clientInfo == nullptr || !clientInfo->getProperty("name").isString() || !clientInfo->getProperty("version").isString()
        || !params->getProperty("protocolVersion").isString() || params->getProperty("capabilities").getDynamicObject() == nullptr)
        return errorResponse(id, -32602, "Invalid initialize parameters");

    m_state = State::awaitingInitialized;
    const auto capabilities = object({{"tools", object({})}});
    const auto serverInfo = object({{"name", "nextstudio"}, {"title", "NextStudio"}, {"version", ProjectInfo::versionString}, {"description", "Isolated native control of a visible NextStudio session"}});
    return response(id, object({{"protocolVersion", protocolVersion}, {"capabilities", capabilities}, {"serverInfo", serverInfo}, {"instructions", "Use get_system_state before edit-dependent tools. This server controls only its disposable MCP session."}}));
}

juce::var Server::handleToolsList(const juce::var &id) const
{
    juce::Array<juce::var> list;
    for (const auto &tool : registry())
        list.add(tool.descriptor);
    return response(id, object({{"tools", list}}));
}

juce::var Server::handleToolsCall(const juce::DynamicObject &request, const juce::var &id)
{
    auto *params = request.getProperty("params").getDynamicObject();
    if (params == nullptr || !params->getProperty("name").isString())
        return errorResponse(id, -32602, "tools/call requires a tool name");

    const auto name = params->getProperty("name").toString();
    const auto &tools = registry();
    const auto entry = std::find_if(tools.begin(), tools.end(), [&](const Tool &t) { return t.descriptor.getProperty("name", {}).toString() == name; });
    if (entry == tools.end())
        return errorResponse(id, -32602, "Unknown tool: " + name);

    auto arguments = params->getProperty("arguments");
    if (!params->hasProperty("arguments"))
        arguments = object({});
    auto *argumentObject = arguments.getDynamicObject();
    if (argumentObject == nullptr)
        return errorResponse(id, -32602, "Tool arguments must be an object");

    if (!validateArguments(entry->descriptor.getProperty("inputSchema", {}), *argumentObject))
    {
        auto invalid = Result::failure("invalid-argument", "Arguments do not match the tool input schema");
        return response(id, toolError(invalid));
    }

    const auto result = m_controller.execute(Command{entry->command, arguments});
    if (!result.ok)
        return response(id, toolError(result));
    if (entry->command == CommandType::stateDump)
        return response(id, stateToolResult(result));
    if (entry->command == CommandType::screenshot)
        return response(id, screenshotToolResult(result));
    return response(id, normalToolResult(result));
}
} // namespace NextStudio::Mcp
