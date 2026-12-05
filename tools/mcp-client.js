#!/usr/bin/env node

const assert = require('node:assert/strict');
const { spawnSync } = require('node:child_process');
const crypto = require('node:crypto');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { Client } = require('@modelcontextprotocol/sdk/client/index.js');
const { StdioClientTransport } = require('@modelcontextprotocol/sdk/client/stdio.js');
const { McpProcessTransport } = require('./mcp-process-transport.js');

const defaultBinaryPath = path.resolve(process.env.NEXTSTUDIO_MCP_BINARY || path.join(process.cwd(), 'autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio'));
const mcpSingleInstanceRejectionFile = path.resolve(os.tmpdir(), 'NextStudio', 'debug', 'launch-rejections', 'mcp-last-rejection.json');

function sleep(ms) { return new Promise((resolve) => setTimeout(resolve, ms)); }

function detectLikelySingleInstanceConflict(binaryPath, ownPid = null) {
  if (process.platform === 'win32') return null;
  const processName = path.basename(binaryPath);
  const pgrep = spawnSync('pgrep', ['-a', '-x', processName], { encoding: 'utf8' });
  const runningProcesses = !pgrep.error
    ? pgrep.stdout.split(/\r?\n/).map((line) => line.trim()).filter((line) => line && !line.includes('<defunct>') && Number(line.split(/\s+/, 1)[0]) !== ownPid)
    : [];
  return runningProcesses.length ? { processName, runningProcesses } : null;
}

function readMatchingRejection(requestId, startTimeMs) {
  if (!fs.existsSync(mcpSingleInstanceRejectionFile)) return null;
  try {
    const marker = JSON.parse(fs.readFileSync(mcpSingleInstanceRejectionFile, 'utf8'));
    if (marker.reason === 'single-instance-conflict' && marker.requestId === requestId && Number(marker.unixMs) >= startTimeMs - 5000)
      return marker;
  } catch {}
  return null;
}

function jsonCommand(command, argumentsObject = {}) {
  return JSON.stringify({ command, arguments: argumentsObject });
}

function snapshotFile(filePath) {
  if (!fs.existsSync(filePath)) return { exists: false };
  const data = fs.readFileSync(filePath);
  const stat = fs.statSync(filePath);
  return { exists: true, size: stat.size, modifiedMs: stat.mtimeMs, sha256: crypto.createHash('sha256').update(data).digest('hex') };
}

function readPngMetadata(filePath, context) {
  const data = fs.readFileSync(filePath);
  if (data.length < 24 || data.subarray(0, 8).toString('hex') !== '89504e470d0a1a0a')
    throw new Error(`${context}: not a valid PNG`);
  return { width: data.readUInt32BE(16), height: data.readUInt32BE(20), size: data.length };
}

function requireOkResponse(response, context) {
  if (response.parsed.status !== 'ok') throw new Error(`${context}: ${response.parsed.message || response.responseLine}`);
  return response.parsed;
}

function requireErrorCode(response, key, context) {
  if (response.parsed.status !== 'error' || response.parsed.code !== key)
    throw new Error(`${context}: expected ${key}, got ${response.responseLine}`);
}

function requireBooleanField(response, key, context) {
  const value = response.parsed.fields[key];
  if (typeof value !== 'boolean') throw new Error(`${context}: ${key} is not boolean`);
  return value;
}

function requireNumberField(response, key, context) {
  const value = response.parsed.fields[key];
  if (typeof value !== 'number' || !Number.isFinite(value)) throw new Error(`${context}: ${key} is not numeric`);
  return value;
}

const legacyToTool = {
  ping: 'get_app_info',
  'system-state': 'get_system_state',
  system_state: 'get_system_state',
  'transport-state': 'get_transport_state',
  transport_state: 'get_transport_state',
  'state-dump': 'get_state',
  state_dump: 'get_state',
  screenshot: 'capture_screenshot',
  play: 'play',
  stop: 'stop',
  'project-save-as': 'show_project_save_as',
  'ensure-track': 'ensure_track',
  'select-track': 'select_track',
  'ensure-midi-clip': 'ensure_midi_clip',
  'ensure-midi-note': 'ensure_midi_note',
  'set-plugin-parameter': 'set_plugin_parameter',
  quit: 'quit',
  exit: 'quit',
};

class NextStudioMcpClient {
  constructor(options = {}) {
    this.binaryPath = path.resolve(options.binaryPath || defaultBinaryPath);
    this.cwd = path.resolve(options.cwd || process.cwd());
    this.args = options.args || [];
    this.defaultTimeoutMs = options.timeoutMs || 10000;
    this.transport = null;
    this.client = null;
    this.process = null;
    this.lines = [];
    this.exitCode = null;
    this.exitSignal = null;
    this.exited = false;
  }

  async start(timeoutMs = 30000) {
    if (this.client) throw new Error('MCP client already started; await stop() before restarting');
    if (!fs.existsSync(this.binaryPath)) throw new Error(`NextStudio binary not found: ${this.binaryPath}`);
    const requestId = `${Date.now()}-${crypto.randomBytes(4).toString('hex')}`;
    const startTimeMs = Date.now();
    this.process = null;
    this.exited = false;
    this.exitCode = null;
    this.exitSignal = null;
    this.transport = new McpProcessTransport({
      command: this.binaryPath,
      args: [...this.args, '--mcp', `--mcp-request-id=${requestId}`],
      cwd: this.cwd,
      env: Object.fromEntries(Object.entries(process.env).filter(([, value]) => typeof value === 'string')),
      maxBufferSize: 64 * 1024 * 1024 + 1,
    });
    if (this.transport.stderr) {
      let pending = '';
      this.transport.stderr.on('data', (chunk) => {
        pending += chunk.toString();
        const parts = pending.split(/\r?\n/);
        pending = parts.pop().slice(-16384);
        this.lines.push(...parts.map((line) => `[stderr] ${line.slice(-16384)}`));
        if (this.lines.length > 500) this.lines.splice(0, this.lines.length - 500);
      });
    }
    this.transport.onspawn = (child) => {
      this.process = child;
      child.once('close', (code, signal) => {
        this.exited = true;
        this.exitCode = code;
        this.exitSignal = signal;
      });
    };
    const client = new Client({ name: 'nextstudio-maintained-client', version: '1.0.0' }, { capabilities: {} });
    this.client = client;
    try {
      await client.connect(this.transport, { timeout: timeoutMs });
    } catch (error) {
      const conflict = readMatchingRejection(requestId, startTimeMs) || detectLikelySingleInstanceConflict(this.binaryPath, this.process?.pid);
      if (this.client === client) await this.stop(true);
      if (conflict)
        throw new Error('NextStudio MCP launch was rejected because another NextStudio instance is already running.');
      throw error;
    }
    return JSON.stringify({ status: 'ok', code: 'ready', message: 'MCP initialized' });
  }

  async waitForSystemReady(timeoutMs = 30000, pollIntervalMs = 200) {
    const start = Date.now();
    while (Date.now() - start < timeoutMs) {
      const response = await this.command('system-state', Math.max(1000, timeoutMs - (Date.now() - start)));
      if (response.parsed.fields.readyForPlayback === true) return response;
      await sleep(pollIntervalMs);
    }
    throw new Error(`Timed out after ${timeoutMs} ms waiting for readyForPlayback=true`);
  }

  parseLegacyCommand(commandLine) {
    if (typeof commandLine !== 'string') throw new Error('Command must be a string');
    const trimmed = commandLine.trim();
    if (trimmed.startsWith('{')) {
      const request = JSON.parse(trimmed);
      return { name: legacyToTool[request.command], arguments: request.arguments || {}, legacyName: request.command };
    }
    const [legacyName, ...rest] = trimmed.split(/\s+/);
    const argumentsObject = {};
    if (legacyName === 'screenshot' && rest.length) argumentsObject.maxWidth = Number(rest[0]);
    return { name: legacyToTool[legacyName], arguments: argumentsObject, legacyName };
  }

  async command(commandLine, timeoutMs = this.defaultTimeoutMs) {
    if (!this.client) throw new Error('MCP client is not connected');
    const request = this.parseLegacyCommand(commandLine);
    if (!request.name) return this.compatibilityResponse(commandLine, { isError: true, structuredContent: { code: 'unknown-command', message: 'Unknown command' } });
    try {
      const result = await this.client.callTool({ name: request.name, arguments: request.arguments }, undefined, { timeout: timeoutMs });
      return this.compatibilityResponse(commandLine, result);
    } catch (error) {
      return this.compatibilityResponse(commandLine, { isError: true, structuredContent: { code: 'protocol-error', message: error.message } });
    }
  }

  compatibilityResponse(commandLine, result) {
    const structured = result.structuredContent || {};
    const isError = result.isError === true;
    const fields = { ...structured };
    delete fields.ok;
    delete fields.code;
    delete fields.message;
    const parsed = {
      raw: '',
      status: isError ? 'error' : 'ok',
      code: isError ? (structured.code || 'tool-error') : 'ok',
      ...(structured.message ? { message: structured.message } : {}),
      fields,
      content: result.content || [],
    };
    const responseLine = JSON.stringify(parsed);
    parsed.raw = responseLine;
    return { command: commandLine, responseLine, parsed, newLines: [] };
  }

  async stop(force = false) {
    const client = this.client;
    if (!client) return;
    if (force && this.process && !this.exited && this.process.exitCode === null && this.process.signalCode === null)
      this.process.kill('SIGKILL');
    await client.close().catch(() => {});
    await this.waitForExit(5000);
    if (this.client === client) {
      this.client = null;
      this.transport = null;
    }
  }

  // A quit acknowledgement precedes application shutdown. Do not close the
  // SDK transport (which may send signals) until the child has really exited.
  async finishSession(mode = 'quit', timeoutMs = 10000) {
    const state = requireOkResponse(await this.command('system-state'), 'get sandbox before shutdown');
    const settings = state.fields.settingsPath;
    if (typeof settings !== 'string' || !path.isAbsolute(settings))
      throw new Error('Missing absolute sandbox settings path');
    const sandbox = path.dirname(path.dirname(settings));
    if (path.basename(path.dirname(sandbox)) !== 'mcp' || !path.basename(sandbox).startsWith('session-') ||
        !fs.existsSync(sandbox))
      throw new Error(`Invalid MCP sandbox: ${sandbox}`);

    let quit;
    if (mode === 'eof') {
      this.process.stdin.end();
    } else {
      quit = await this.command('quit', timeoutMs);
      requireOkResponse(quit, 'quit');
    }
    const { code, signal } = await this.waitForExit(timeoutMs);
    if (code !== 0 || signal || fs.existsSync(sandbox))
      throw new Error(`Unclean MCP shutdown: exit=${code}, signal=${signal}, sandbox=${sandbox}, remains=${fs.existsSync(sandbox)}`);
    return quit;
  }

  async closeInput() {
    if (this.process?.stdin?.writable) this.process.stdin.end();
    await this.waitForExit(5000);
  }

  waitForExit(timeoutMs = 5000) {
    const child = this.process;
    if (!child || this.exited)
      return Promise.resolve({ code: child?.exitCode ?? this.exitCode, signal: child?.signalCode ?? this.exitSignal });
    return new Promise((resolve, reject) => {
      const cleanup = () => {
        clearTimeout(timeout);
        child.removeListener('close', onClose);
      };
      const onClose = (code, signal) => { cleanup(); resolve({ code, signal }); };
      const timeout = setTimeout(() => {
        cleanup();
        reject(new Error(`Timed out after ${timeoutMs} ms waiting for process exit`));
      }, timeoutMs);
      child.once('close', onClose);
    });
  }

  copyFile(sourcePath, destinationPath) {
    fs.mkdirSync(path.dirname(destinationPath), { recursive: true });
    fs.copyFileSync(sourcePath, destinationPath);
    return destinationPath;
  }

  getRecentLines(count = 20) { return this.lines.slice(-count); }
  sleep(ms) { return sleep(ms); }
}

async function runTransportSmokeTest(options = {}) {
  const client = new NextStudioMcpClient(options);
  const screenshotCopyPath = path.resolve(options.screenshotCopyPath || '/tmp/nextstudio-mcp-transport-smoke.png');
  const requireAudioClock = options.requireAudioClock ?? process.env.NEXTSTUDIO_REQUIRE_AUDIO_CLOCK !== '0';
  try {
    const readyLine = await client.start(options.startTimeoutMs || 30000);
    const systemState = await client.waitForSystemReady(options.readyTimeoutMs || 30000);
    const before = await client.command('transport-state');
    const play = await client.command('play');
    requireOkResponse(play, 'play');
    await sleep(options.playDurationMs || 3000);
    const during = await client.command('transport-state');
    const screenshot = await client.command('screenshot 640');
    client.copyFile(screenshot.parsed.fields.path, screenshotCopyPath);
    const replay = await client.command('play');
    requireOkResponse(replay, 'repeat play');
    const restarted = await client.command('transport-state');
    const stop = await client.command('stop');
    requireOkResponse(stop, 'stop');
    const after = await client.command('transport-state');
    const quit = await client.finishSession();

    requireOkResponse(systemState, 'system state');
    const beforePlaying = requireBooleanField(before, 'playing', 'before');
    const duringPlaying = requireBooleanField(during, 'playing', 'during');
    const afterPlaying = requireBooleanField(after, 'playing', 'after');
    if (beforePlaying || afterPlaying) throw new Error('Unexpected transport playing state');
    if (requireAudioClock && !duringPlaying) throw new Error('Transport did not remain playing');
    const beforePosition = requireNumberField(before, 'positionSeconds', 'before');
    const duringPosition = requireNumberField(during, 'positionSeconds', 'during');
    if (requireAudioClock && duringPosition <= beforePosition + 0.25) throw new Error('Transport position did not advance');
    const restartedPosition = requireNumberField(restarted, 'positionSeconds', 'repeat play');
    if (requireAudioClock && restartedPosition >= duringPosition - 0.25)
      throw new Error('Repeated play did not exhibit its documented non-idempotent restart');
    const imageContent = screenshot.parsed.content.find((item) => item.type === 'image');
    if (!imageContent || imageContent.mimeType !== 'image/png') throw new Error('MCP screenshot did not include image/png content');
    assert.ok(Buffer.from(imageContent.data, 'base64').equals(fs.readFileSync(screenshotCopyPath)),
      'Direct MCP image content must match the real PNG artifact');
    return { readyLine, systemState, before, play, during, screenshot, screenshotCopyPath, replay, restarted, stop, after, quit, screenshotPng: readPngMetadata(screenshotCopyPath, 'screenshot'), exitCode: client.exitCode, recentLines: client.getRecentLines(30) };
  } finally { await client.stop(true).catch(() => {}); }
}

async function runCommandErrorSmokeTest(options = {}) {
  const client = new NextStudioMcpClient(options);
  try {
    await client.start(options.startTimeoutMs || 30000);
    const zero = await client.command('screenshot 0');
    const unknown = await client.command('definitely-not-a-command');
    requireErrorCode(zero, 'invalid-argument', 'zero-width screenshot');
    requireErrorCode(unknown, 'unknown-command', 'unknown command compatibility');
    let unknownToolError = null;
    try { await client.client.callTool({ name: 'missing_tool', arguments: {} }); } catch (error) { unknownToolError = error.message; }
    if (!unknownToolError) throw new Error('Unknown MCP tool did not produce a protocol error');
    const quit = await client.finishSession();
    return { zero, unknown, unknownToolError, quit };
  } finally { await client.stop(true).catch(() => {}); }
}

async function runStateDumpSmokeTest(options = {}) {
  const client = new NextStudioMcpClient(options);
  try {
    await client.start(options.startTimeoutMs || 30000);
    await client.waitForSystemReady();
    const stateDump = await client.command('state-dump');
    requireOkResponse(stateDump, 'state dump');
    const pathName = stateDump.parsed.fields.path;
    const state = stateDump.parsed.fields.state;
    if (!pathName || !fs.existsSync(pathName) || !state || typeof state !== 'object') throw new Error('State result lacks file or structured state');
    const snapshot = snapshotFile(pathName);
    const quit = await client.finishSession();
    return { stateDump, snapshot, quit };
  } finally { await client.stop(true).catch(() => {}); }
}

async function runEditingSmokeTest(options = {}) {
  const client = new NextStudioMcpClient(options);
  try {
    await client.start(options.startTimeoutMs || 30000);
    await client.waitForSystemReady();
    const baseline = requireOkResponse(await client.command('state-dump'), 'editing baseline').fields.state;
    const trackArgs = { type: 'midi', name: 'MCP MIDI' };
    const createdTrack = await client.command(jsonCommand('ensure-track', trackArgs));
    const trackId = createdTrack.parsed.fields.trackId;
    const existingTrack = await client.command(jsonCommand('ensure-track', trackArgs));
    const selectedTrack = await client.command(jsonCommand('select-track', { trackId }));
    const clipArgs = { trackId, name: 'MCP Clip', startSeconds: 0, lengthSeconds: 4 };
    const createdClip = await client.command(jsonCommand('ensure-midi-clip', clipArgs));
    const clipId = createdClip.parsed.fields.clipId;
    const existingClip = await client.command(jsonCommand('ensure-midi-clip', clipArgs));
    const noteArgs = { clipId, noteNumber: 60, startBeats: 0, lengthBeats: 1, velocity: 90 };
    const createdNote = await client.command(jsonCommand('ensure-midi-note', noteArgs));
    const updatedNote = await client.command(jsonCommand('ensure-midi-note', { ...noteArgs, velocity: 110 }));
    if (!createdTrack.parsed.fields.created || existingTrack.parsed.fields.created || !createdClip.parsed.fields.created || existingClip.parsed.fields.created || !createdNote.parsed.fields.created || updatedNote.parsed.fields.created)
      throw new Error('Deterministic ensure behavior failed');
    const state = await client.command('state-dump');
    for (const [label, response] of Object.entries({ createdTrack, existingTrack, selectedTrack, createdClip, existingClip, createdNote, updatedNote, state }))
      requireOkResponse(response, label);
    if (typeof trackId !== 'string' || typeof clipId !== 'string' ||
        selectedTrack.parsed.fields.selected !== true || updatedNote.parsed.fields.velocity !== 110)
      throw new Error('Editing result lost its typed ID, selection or velocity');
    assert.equal(existingTrack.parsed.fields.trackId, trackId, 'ensure_track must reuse the stable ID');
    assert.equal(existingClip.parsed.fields.clipId, clipId, 'ensure_midi_clip must reuse the stable ID');
    const tracks = state.parsed.fields.state.edit.tracks;
    assert.equal(tracks.length, baseline.edit.tracks.length + 1, 'ensure_track must not duplicate tracks');
    const matches = tracks.filter((track) => track.name === trackArgs.name);
    assert.equal(matches.length, 1);
    const track = matches[0];
    assert.equal(track.id, trackId);
    assert.equal(track.type, 'midi');
    assert.deepEqual(tracks.filter((candidate) => candidate.selected).map((candidate) => candidate.id), [trackId]);
    assert.equal(track.clips.length, 1, 'ensure_midi_clip must not duplicate clips');
    const clip = track.clips[0];
    assert.equal(clip.id, clipId);
    assert.equal(clip.name, clipArgs.name);
    assert.equal(clip.startSeconds, clipArgs.startSeconds);
    assert.equal(clip.lengthSeconds, clipArgs.lengthSeconds);
    assert.equal(clip.noteCount, 1, 'ensure_midi_note must not duplicate notes');
    assert.equal(clip.notes.length, 1);
    assert.equal(clip.notes[0].noteNumber, noteArgs.noteNumber);
    assert.equal(clip.notes[0].startBeats, noteArgs.startBeats);
    assert.equal(clip.notes[0].lengthBeats, noteArgs.lengthBeats);
    assert.equal(clip.notes[0].velocity, 110, 'velocity update must reach the production model');

    const parameters = track.plugins.flatMap((plugin) => plugin.parameters.map((parameter) => ({ plugin, parameter })));
    assert.ok(parameters.length > 0, 'Fixture must exercise real plugin parameters');
    for (const { parameter } of parameters) {
      assert.ok(Number.isFinite(parameter.minimum) && Number.isFinite(parameter.maximum));
      assert.ok(parameter.minimum <= parameter.value && parameter.value <= parameter.maximum);
    }
    const { plugin, parameter } = parameters.find(({ parameter: p }) => p.minimum < p.maximum);
    const value = Math.fround(parameter.minimum + (parameter.maximum - parameter.minimum) * 0.25);
    const changedParameter = await client.command(jsonCommand('set-plugin-parameter', {
      pluginId: plugin.id, parameterId: parameter.id, value,
    }));
    requireOkResponse(changedParameter, 'set native-range plugin parameter');
    const afterParameter = requireOkResponse(await client.command('state-dump'), 'parameter model state').fields.state;
    const actual = afterParameter.edit.tracks.find((t) => t.id === trackId).plugins
      .find((p) => p.id === plugin.id).parameters.find((p) => p.id === parameter.id);
    assert.ok(Math.abs(actual.value - value) < 1e-6, 'native parameter mutation must reach the model');
    const quit = await client.finishSession();
    return { createdTrack, existingTrack, selectedTrack, createdClip, existingClip, createdNote, updatedNote, state, changedParameter, quit };
  } finally { await client.stop(true).catch(() => {}); }
}

async function runBasicMcpSmokeTest(options = {}) {
  const client = new NextStudioMcpClient(options);
  try {
    const readyLine = await client.start(options.startTimeoutMs || 30000);
    const tools = await client.client.listTools();
    const responses = [];
    for (let i = 0; i < 3; ++i) {
      responses.push(await client.command('ping'));
      requireOkResponse(responses[i], 'get_app_info');
    }
    const quit = await client.finishSession();
    return { readyLine, toolCount: tools.tools.length, responses, quit };
  } finally { await client.stop(true).catch(() => {}); }
}

async function runEofSmokeTest(options = {}) {
  const client = new NextStudioMcpClient(options);
  try {
    await client.start(options.startTimeoutMs || 30000);
    const ping = await client.command('ping');
    requireOkResponse(ping, 'get_app_info before EOF');
    await client.finishSession('eof');
    return { ping, exitCode: client.exitCode, exitSignal: client.exitSignal };
  } finally { await client.stop(true).catch(() => {}); }
}

async function runSettingsIsolationSmokeTest(options = {}) {
  const client = new NextStudioMcpClient(options);
  try {
    await client.start(options.startTimeoutMs || 30000);
    const system = await client.waitForSystemReady();
    const settingsPath = system.parsed.fields.settingsPath;
    if (!settingsPath.split(path.sep).includes('mcp')) throw new Error(`Refusing non-MCP sandbox settings: ${settingsPath}`);
    const quit = await client.finishSession();
    return { system, settingsPath, quit };
  } finally { await client.stop(true).catch(() => {}); }
}

async function runSdkProtocolRegressionTest(options = {}) {
  // Independent interoperability check using the unmodified official stdio
  // transport, not our child-lifecycle wrapper or legacy fixture aliases.
  const client = new Client({ name: 'nextstudio-official-sdk-smoke', version: '1' }, { capabilities: {} });
  const transport = new StdioClientTransport({
    command: path.resolve(options.binaryPath || defaultBinaryPath),
    args: [...(options.args || []), '--mcp'], cwd: options.cwd || process.cwd(),
    env: Object.fromEntries(Object.entries(process.env).filter(([, value]) => typeof value === 'string')),
    stderr: 'pipe', maxBufferSize: 64 * 1024 * 1024 + 1,
  });
  transport.stderr.resume();
  let notifyClosed;
  const closed = new Promise((resolve) => { notifyClosed = resolve; });
  client.onclose = () => notifyClosed();
  try {
    await client.connect(transport, { timeout: options.startTimeoutMs || 30000 });
    const tools = await client.listTools();
    if (tools.tools.length !== 14) throw new Error(`Expected 14 tools, got ${tools.tools.length}`);
    const screenshotTool = tools.tools.find((tool) => tool.name === 'capture_screenshot');
    if (!screenshotTool?.inputSchema || screenshotTool.inputSchema.additionalProperties !== false) throw new Error('Screenshot input schema is missing');
    const info = await client.callTool({ name: 'get_app_info', arguments: {} });
    if (info.structuredContent?.mode !== 'mcp') throw new Error('Official SDK did not receive MCP app info');
    const system = await client.callTool({ name: 'get_system_state', arguments: {} });
    assert.equal(system.isError, false);
    const sandbox = path.dirname(path.dirname(system.structuredContent.settingsPath));
    assert.equal(path.basename(path.dirname(sandbox)), 'mcp');
    const quit = await client.callTool({ name: 'quit', arguments: {} });
    assert.equal(quit.isError, false);
    await new Promise((resolve, reject) => {
      const timeout = setTimeout(() => reject(new Error('Official SDK child did not close after quit')), 10000);
      closed.then(() => { clearTimeout(timeout); resolve(); });
    });
    assert.equal(fs.existsSync(sandbox), false, 'Official SDK session must clean up');
    return { toolNames: tools.tools.map((tool) => tool.name), info, quit };
  } finally { await client.close(); }
}

async function runAllSmokeTests(options = {}) {
  return {
    transport: await runTransportSmokeTest(options),
    commandErrors: await runCommandErrorSmokeTest(options),
    state: await runStateDumpSmokeTest(options),
    settings: await runSettingsIsolationSmokeTest(options),
    eof: await runEofSmokeTest(options),
    editing: await runEditingSmokeTest(options),
    sdkProtocol: await runSdkProtocolRegressionTest(options),
  };
}

module.exports = {
  NextStudioMcpClient,
  jsonCommand,
  runTransportSmokeTest,
  runCommandErrorSmokeTest,
  runStateDumpSmokeTest,
  runEditingSmokeTest,
  runBasicMcpSmokeTest,
  runEofSmokeTest,
  runSettingsIsolationSmokeTest,
  runSdkProtocolRegressionTest,
  runAllSmokeTests,
};

if (require.main === module) {
  const command = process.argv[2] || 'smoke-transport';
  const runners = {
    'smoke-transport': runTransportSmokeTest,
    'smoke-errors': runCommandErrorSmokeTest,
    'smoke-state': runStateDumpSmokeTest,
    'smoke-basic': runBasicMcpSmokeTest,
    'smoke-eof': runEofSmokeTest,
    'smoke-editing': runEditingSmokeTest,
    'smoke-settings': runSettingsIsolationSmokeTest,
    'smoke-protocol': runSdkProtocolRegressionTest,
    'smoke-all': runAllSmokeTests,
  };
  const runner = runners[command];
  if (!runner) {
    console.error(`Unknown command: ${command}`);
    process.exitCode = 1;
  } else {
    runner().then((result) => console.log(JSON.stringify(result, null, 2))).catch((error) => {
      console.error(error.stack || String(error));
      process.exitCode = 1;
    });
  }
}
