# Native MCP agent control

- Type: development procedure and component reference
- Audience: contributors and automation clients
- Scope: current isolated agent-control behavior

## Purpose and boundaries

NextStudio exposes a native [Model Context Protocol](https://modelcontextprotocol.io/) server for deterministic application inspection and control. Start it with:

```bash
NextStudio --mcp
```

The MCP client launches a separate visible NextStudio process and communicates through standard input/output. The server does not open a network port and cannot attach to an already running user instance. JUCE single-instance protection remains active, so close any existing NextStudio instance before starting an MCP session.

The removed `--debug-shell` option prints a migration message and exits without opening a normal user workspace.

## Transport and lifecycle

The server implements MCP over stdio with newline-delimited UTF-8 JSON-RPC messages and supports protocol version `2025-11-25`.

Supported protocol methods are:

- `initialize`
- `notifications/initialized`
- `ping`
- `tools/list`
- `tools/call`
- `notifications/cancelled`

Each physical line must contain exactly one UTF-8 JSON object. Trailing non-whitespace, concatenated objects and malformed JSON receive `-32700` with a null ID before dispatch. The parser accepts up to 128 nested objects/arrays. During `initialize`, both `clientInfo.name` and `clientInfo.version` must be strings. Invalid initialization parameters receive `-32602` and the client can correct them and retry on the same connection.

The envelope requires the exact string `"jsonrpc": "2.0"`; numeric `2.0` is not accepted. Request IDs must be strings or integer-valued numbers; `null`, booleans, arrays, objects and fractional numbers are invalid. Invalid envelopes/IDs receive JSON-RPC `-32600` with a null response ID before initialization or tool execution can change application state. Notification methods must not carry a request ID; violations receive `-32600` with that valid ID. MCP `params`, when present, must be an object. The same shared envelope validator is used before dispatch, cancellation handling and queue-overflow replies. Cancellation request IDs follow the same string/integer contract; invalid cancellation notifications have no effect.

Only the `tools` server capability is advertised. Prompts, resources, sampling, tasks and Streamable HTTP are not implemented. Closing stdin ends the disposable application session. There is no custom ready line or custom shutdown protocol.

stdout is reserved for MCP messages. Application, JUCE and engine diagnostics are routed to stderr in MCP mode. A single input message is limited to 1 MiB, a response to 64 MiB, and at most 32 requests may be queued for or executing message-thread dispatch; excess requests receive a server-busy JSON-RPC error while output capacity remains available.

Input and output use separate workers. Only application access executes serially on the JUCE message thread; it never waits for the client to read stdout. The output queue is bounded to 128 messages and 64 MiB plus one framing newline, including the writer's in-flight message. Exhausting either output bound or losing the response pipe closes the disposable session instead of accumulating memory or blocking the GUI. A POSIX writer-local SIGPIPE mask turns a disconnected pipe into a handled write failure without changing signal handling on the audio thread. Signal-set APIs are called without a C++ namespace qualifier because macOS may expose them as expression macros rather than functions.

EOF and `quit` do not require a responsive stdout reader. Shutdown allows at most 500 ms to drain pending output, then abandons unread data and joins the workers. Windows synchronous pipe I/O is repeatedly cancelled after the applicable shutdown deadline to avoid a cancellation/start-I/O race. A client must keep reading until the responses it needs arrive; a disconnect or stalled-reader shutdown can truncate the final frame. Already applied edits are not rolled back. MCP processing never runs on the audio thread.

## Tools

| Tool | Arguments | Result and behavior |
|---|---|---|
| `get_app_info` | none | Application name, version and `mode: "mcp"` |
| `get_system_state` | none | Sandbox paths, project-workflow state, component readiness and transport summary |
| `get_transport_state` | none | Native booleans for playing/recording/looping and numeric position |
| `get_state` | none | Structured application/edit snapshot plus its temporary artifact path |
| `capture_screenshot` | optional `maxWidth` integer from 1 to 8192 | `image/png` MCP content and temporary artifact path |
| `play` | none | Starts transport; repeating during playback restarts from the play-head start position |
| `stop` | none | Stops transport; repeating while stopped resets the play head and Song Editor view |
| `show_project_save_as` | none | Opens the existing Save As workflow; it does not claim that a save completed |
| `ensure_track` | `type`, `name` | Reuses or creates a same-name MIDI/audio track |
| `select_track` | `trackId` | Selects exactly one stable Tracktion track ID |
| `ensure_midi_clip` | `trackId`, `name`, `startSeconds`, `lengthSeconds` | Reuses or creates an exact MIDI clip |
| `ensure_midi_note` | `clipId`, `noteNumber`, `startBeats`, `lengthBeats`, `velocity` | Reuses pitch/start/length and sets velocity |
| `set_plugin_parameter` | `pluginId`, `parameterId`, `value` | Sets a native-range plugin parameter |
| `quit` | none | Ends only the disposable MCP-controlled process |

`tools/list` supplies JSON Schemas with `additionalProperties: false`. Item IDs remain strings; booleans and numeric values are returned with native JSON types. `play`, `stop` and `show_project_save_as` advertise `idempotentHint: false`; clients must not assume retries are harmless. Other annotations describe application-model effects, not the creation of diagnostic artifact files.

Plugin parameters in `get_state` include numeric `minimum` and `maximum` native-range bounds alongside their ID, current value and normalized value. Use these bounds for `set_plugin_parameter`; its `value` is not a normalized 0–1 argument.

Successful tools provide `structuredContent`, a compatible JSON text content block and `isError: false`. Screenshots additionally provide an image content block. Application errors such as `busy`, `not-ready`, `not-found`, `wrong-type`, `invalid-argument`, `edit-error` and `io-error` are returned as tool results with `isError: true`. Malformed JSON-RPC, unknown methods and unknown tool names use JSON-RPC protocol errors.

## Project-workflow boundary

The MCP server observes the same project-workflow lock as the UI. While project loading, creation, recovery or save workflows own the application:

- read-only diagnostics and screenshots remain available;
- `stop` and disposable-session shutdown remain available;
- playback start and model-mutating tools return `busy`.

The MCP layer is not a security bypass and does not directly mutate private `MainComponent` state. `DebugHost` remains the narrow live-application adapter used by `DebugAppController`.

## Session isolation

Every `--mcp` process creates a session under a path similar to:

```text
/tmp/NextStudio/mcp/session-...
```

The session contains its own:

- `settings/AppSettings.xml` for NextStudio and `engine/Settings.xml` for Tracktion device and application preferences;
- workspace and Projects directory;
- Tracktion temporary files;
- recovery/autosave state;
- state snapshots and screenshots under `agent-debug/`.

MCP mode uses the session storage from engine construction onward. Neither the normal `NextStudio/AppSettings.xml` nor Tracktion’s `NextStudio/Settings.xml` is used as the session preferences file. Existing user settings are not repaired or migrated. It does not load or delete normal recovery data. The complete session directory is deleted during normal shutdown, so clients that need artifact files must copy them before `quit`. A `quit` response acknowledges the request; cleanup is complete only after process exit. Crashes or forced termination can leave session files behind. `get_state` and `capture_screenshot` also return their useful content directly through MCP.

## Pi configuration

The repository contains a disabled project-local server entry in `.pi/mcp.json`. It is disabled by default so opening a trusted repository does not automatically start a GUI application. Build NextStudio, then enable `nextstudio` through `/mcp` for the current project when an isolated session is required.

The configured command is the RelWithDebInfo artifact:

```text
./autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio --mcp
```

Pi's built-in MCP support exposes the server tools; the former custom Pi debug extension is no longer used. On Linux without a desktop session, start Pi and the server in a suitable private X11 environment such as Xvfb.

## Maintained client and smoke tests

Install the pinned official MCP SDK dependency:

```bash
npm ci --ignore-scripts
```

The maintained client is:

```text
tools/mcp-client.js
```

It uses `@modelcontextprotocol/sdk` for MCP and its public stdio framing/validation helpers. The small repository-owned `tools/mcp-process-transport.js` implements the SDK Transport interface with an explicitly owned Node child process; it does not inspect private SDK fields or monkey-patch SDK startup. It tracks child closure from startup (including failed handshakes), handles write failures and bounds response buffering. A client instance owns one session at a time: `start()` rejects a second call during connection, use or shutdown. Await `stop()` before reusing the instance. Closing the transport ends stdin first, then escalates to process termination only if graceful exit fails. Exit waits remove their timeout/listener on either completion or timeout; waiting without a child completes immediately.

`smoke-protocol` independently connects through the unmodified official SDK `StdioClientTransport`, without the maintained client's transport or fixture-command aliases. `smoke-editing` checks the real model's stable IDs, object counts, selection, note velocity and native-range parameter changes rather than relying only on successful responses. Available modes:

```bash
node tools/mcp-client.js smoke-transport
node tools/mcp-client.js smoke-errors
node tools/mcp-client.js smoke-state
node tools/mcp-client.js smoke-basic
node tools/mcp-client.js smoke-eof
node tools/mcp-client.js smoke-settings
node tools/mcp-client.js smoke-editing
node tools/mcp-client.js smoke-protocol
node tools/mcp-client.js smoke-all
```

Run the display-independent maintained-client lifecycle regressions and the Linux real-process regressions:

```bash
node --test tools/tests/mcp-client.test.js
xvfb-run -a python3 tools/tests/mcp-stdio-regression.py
xvfb-run -a python3 tools/tests/mcp-transport-regression.py
```

The Node command launches bounded fixture processes to check early exit, initialization timeout, spawn failure, malformed/oversized output, fragmented UTF-8 responses, graceful/forced shutdown, EOF and exit-wait cleanup. The stdio regression checks request IDs, schema validation, second-instance rejection and cleanup after both `quit` and EOF. It verifies the actual Tracktion settings path and compares empty and pre-populated normal profiles before and after each exit.

The transport regression checks malformed envelopes against real track snapshots, tool annotations, unread screenshot output followed by EOF/quit, a closed response pipe, input/output overload, oversized input and cancellation before dispatch. It uses an atomic input batch while the disposable process is temporarily stopped to make queued cancellation deterministic, not a deliberately blocked JUCE thread. Each case must exit cleanly, remove its own sandbox and preserve a seeded normal profile. Both Python procedures accept `--binary` and a new `--output` evidence directory; the transport procedure also accepts `--case`. They do not replace audio-output or native project-workflow tests. CI runs both native Python regressions on Linux. Windows and macOS run basic/EOF application smokes through the official-SDK client, verifying real initialization, repeated tool responses, quit/EOF process exit and sandbox cleanup; macOS launches the executable inside the built `.app` bundle. All platforms also run the display-independent client fixture tests. Basic/EOF smokes do not certify stalled or broken output pipes on Windows/macOS.

Typical isolated Linux run:

```bash
xvfb-run -a env \
  NEXTSTUDIO_MCP_BINARY="$PWD/autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio" \
  NEXTSTUDIO_REQUIRE_AUDIO_CLOCK=0 \
  node tools/mcp-client.js smoke-all
```

On macOS, run basic/EOF checks from a logged-in GUI session against the executable inside the bundle (not via `open`, which does not provide the required stdio pipes):

```bash
export NEXTSTUDIO_MCP_BINARY="$PWD/autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio.app/Contents/MacOS/NextStudio"
node tools/mcp-client.js smoke-basic
node tools/mcp-client.js smoke-eof
```

`NEXTSTUDIO_REQUIRE_AUDIO_CLOCK=0` is for hosted/headless runners without a functioning audio clock. Local audio validation must not use a successful `play` response as evidence of audible output; applicable fixtures record and inspect the real output path.

`tools/native-cursor-bridge.js` is a private JSON-lines bridge for the Python native-UI fixtures. It translates their compact fixture commands into real MCP tool calls through the maintained SDK client. This bridge is not an alternate application protocol and opens no network port.

## Source and tests

Primary implementation:

- `App/include/McpServer.h`
- `App/src/McpServer.cpp`
- `App/include/McpStdioServer.h`
- `App/src/McpStdioServer.cpp`
- `App/include/DebugAppController.h`
- `App/src/DebugAppController.cpp`
- `App/include/DebugHost.h`
- `App/include/MainComponentDebugHost.h`
- `App/src/MainComponentDebugHost.cpp`
- `App/src/Main.cpp`

Regression coverage:

- `App/tests/McpServerTests.cpp`
- `App/tests/DebugAppControllerTests.cpp`
- `tools/mcp-client.js`
- `tools/mcp-process-transport.js`
- `tools/tests/mcp-client.test.js`
- `tools/tests/mcp-stdio-regression.py`
- `tools/tests/mcp-transport-regression.py`
- `tools/native-cursor-bridge.js`
- native procedures in [Testing](development/testing.md)

## Limitations

- Only stdio transport is supported.
- One NextStudio process is supported because normal single-instance behavior is retained.
- The GUI must have a usable display server.
- Only admitted `tools/call` requests waiting for message-thread dispatch can be cancelled. Unknown and late cancellations have no effect and are not retained; running edits are not rolled back.
- Tool annotations are descriptive; server-side validation and application locks remain authoritative.
