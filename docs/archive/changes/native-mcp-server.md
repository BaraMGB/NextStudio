# Native MCP server migration

- Type: historical implementation proposal
- Audience: contributors and maintainer
- Status: implemented; manual acceptance confirmed by the maintainer on 2026-12-06
- Current references: [Native MCP agent control](../../agent-debug.md), [Testing](../../development/testing.md)
- Scope: replace the agent debug-shell protocol with a native stdio MCP server

## Outcome

With the checkouts at `e60af62`, Linux passed `smoke-all` and both stdio/transport regression suites. Native macOS and Windows passed `smoke-basic` and `smoke-eof`; Windows used the CI package for that revision. Overload tests were run on Linux only. These automated results are distinct from the maintainer's subsequent acceptance. The following sections preserve the original proposal.

## Problem and scope

NextStudio's agent-control path currently uses a private JSON-lines debug shell plus custom Pi and Node.js adapters. The application already separates transport from live application access through `DebugAppController` and `DebugHost`, but clients cannot connect through the standard Model Context Protocol.

This change adds an MCP server inside the NextStudio process, starts it with `NextStudio --mcp`, migrates maintained clients, native fixtures and CI, and removes the private shell transport. MCP sessions retain the disposable settings, workspace, recovery and artifact sandbox used by agent-controlled runs.

## Constraints and non-goals

- The first transport is MCP over stdio. Streamable HTTP, ports, authentication and remote access are outside scope.
- The MCP client starts a separate visible NextStudio process. It cannot attach to or control an existing user instance.
- JUCE single-instance protection remains active.
- GUI and engine operations remain on the JUCE message thread; MCP work never runs on the audio thread.
- Normal application startup, project formats, DSP and user workflows remain unchanged.
- Prompts, resources, sampling and MCP tasks are outside the initial server capability set.
- The server supports MCP protocol version `2025-11-25` and advertises only implemented capabilities.

## Proposed approach

Add a native JSON-RPC/MCP layer with explicit lifecycle state, stdio transport and a static tool registry. Reuse `DebugAppController`, `DebugHost`, snapshot capture and state-dump production for application behavior, while replacing legacy command parsing and string-only wire responses.

The initial tools cover application information, system and transport state, structured state snapshots, PNG screenshots, playback control, project Save As presentation, deterministic track/clip/note creation, track selection, plugin parameter changes and sandbox shutdown. Tool inputs use JSON Schema. Results use native booleans/numbers, `structuredContent`, compatible text content and MCP image content for screenshots. Application failures are tool errors; malformed JSON-RPC and unknown protocol methods/tools are protocol errors.

The stdio path reserves stdout for newline-delimited MCP messages and sends diagnostics to stderr. Separate workers read input and write a bounded output queue; neither the JUCE message thread nor stdin processing waits on a slow stdout reader. Pipe failures and exhausted output capacity close the disposable session. Shutdown uses a bounded output-drain budget and cancellable worker I/O. Shared strict envelope validation runs before dispatch, cancellation handling and overload replies. Requests are dispatched serially to the message thread. EOF closes the disposable session; cancellation can discard queued work but does not pretend to undo work already committed.

Review hardening also makes playback/workflow idempotency annotations explicit, exposes native parameter bounds in state snapshots, and gives the maintained SDK client its own child-process transport using public APIs. An independent smoke retains the unmodified official SDK stdio transport as the interoperability reference. Actual model assertions and native stalled/broken-pipe tests gate these contracts; new project-open/save/export/undo tools remain outside this batch.

## Implementation batches

1. Implement and unit-test MCP JSON-RPC lifecycle, tool definitions, typed result conversion and stdio transport.
2. Add `--mcp` startup, sandbox and single-instance diagnostics; deprecate `--debug-shell` without starting a normal user session.
3. Migrate the maintained Node.js client, native regression bridge, Pi integration, CI and relevant fixture terminology.
4. Remove the old shell transport/protocol, update current documentation and validate the complete application and native integration.

## Acceptance criteria and validation

- A standard MCP client completes initialization, lists tools and invokes them without a custom protocol adapter.
- Existing agent-control behaviors remain available and enforce project-workflow locks and argument ranges.
- State is returned as structured JSON and screenshots as valid `image/png` MCP content.
- stdout contains only valid MCP messages in MCP mode.
- Normal settings and recovery data remain untouched; single-instance rejection is explicit.
- Repeated `ensure_*` calls preserve IDs and object counts; selection, velocity updates and native-range parameter mutations are verified through production state snapshots.
- Stalled-reader EOF/quit and broken output pipes exit cleanly and remove the sandbox without changing a seeded normal profile; output overload cannot grow memory indefinitely.
- Invalid envelopes and notification request IDs cannot advance lifecycle or mutate the model; all advertised annotations match existing application behavior.
- Maintained native fixtures and CI no longer depend on `--debug-shell` or its response format.
- `BUILD_JOBS=12 ./build.sh rd`, `BUILD_JOBS=12 ./test.sh rd`, documentation checks and focused MCP/native smoke tests pass.
- The tested binary is delivered through `BUILD_JOBS=12 ./build_and_copy_shared.sh` for maintainer acceptance.

Manual software acceptance is separate from build, test and delivery checks.
