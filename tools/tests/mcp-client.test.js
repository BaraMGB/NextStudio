#!/usr/bin/env node
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const { NextStudioMcpClient } = require('../mcp-client.js');
const { McpProcessTransport } = require('../mcp-process-transport.js');

async function worker(scenario, binaryPath, cwd) {
  if (scenario === 'transport-oversize') {
    const transport = new McpProcessTransport({
      command: binaryPath, args: [path.join(__dirname, 'fixtures/mcp-client-server.js')], cwd,
      env: process.env, maxBufferSize: 512,
    });
    const error = new Promise((resolve) => { transport.onerror = resolve; });
    try {
      await transport.start();
      await transport.send({ jsonrpc: '2.0', id: 1, method: 'ping' });
      assert.match((await error).message, /exceeded maximum size/);
      await transport.close();
      assert.equal(transport.exited, true);
      await assert.rejects(transport.send({ jsonrpc: '2.0', id: 2, method: 'ping' }), /not writable/);
    } finally { await transport.close(); }
    return;
  }
  const client = new NextStudioMcpClient({ binaryPath, cwd, args: [path.join(__dirname, 'fixtures/mcp-client-server.js')] });
  try {
    if (scenario === 'no-child') {
      assert.deepEqual(await client.waitForExit(30), { code: null, signal: null });
      return;
    }
    if (['exit', 'timeout', 'spawn-failure', 'bad-json'].includes(scenario)) {
      await assert.rejects(client.start(scenario === 'timeout' ? 500 : 3000));
      assert.equal(client.client, null, 'failed startup must clean up the SDK client itself');
      await client.waitForExit(2000);
      if (scenario === 'exit') assert.equal(client.exitCode, 7);
      return;
    }
    const started = client.start(3000);
    if (scenario === 'double-start') {
      await assert.rejects(client.start(3000), /already started/);
      await started;
      const first = client.process;
      await assert.rejects(client.start(3000), /already started/);
      assert.equal(client.process, first);
      assert.equal((await client.command('ping')).parsed.fields.mode, 'mcp');
      const stopping = client.stop();
      await assert.rejects(client.start(3000), /already started/);
      await stopping;
      assert.equal(first.exitCode, 0);
      await client.start(3000);
      assert.notEqual(client.process, first);
      await client.stop();
      return;
    }
    await started;
    const info = (await client.command('ping')).parsed.fields;
    assert.equal(info.mode, 'mcp');
    if (scenario === 'fragmented') assert.equal(info.description, 'Grüße 🎹');
    if (scenario === 'wait-timeout') {
      const listenerCount = client.process.listenerCount('close');
      await assert.rejects(client.waitForExit(30), /Timed out/);
      assert.equal(client.process.listenerCount('close'), listenerCount, 'timeout must remove its listener');
      assert.equal(client.exited, false);
    }
    if (scenario === 'delayed-quit') {
      await client.finishSession();
      assert.equal(client.exitCode, 0);
    } else if (scenario === 'hung-quit') {
      await assert.rejects(client.finishSession('quit', 500), /Timed out.*process exit/);
      assert.equal(client.exited, false);
    } else if (scenario === 'eof') {
      await client.closeInput();
      assert.equal(client.exitCode, 0);
      await assert.rejects(client.transport.send({ jsonrpc: '2.0', id: 99, method: 'ping' }), /not writable/);
    } else {
      await client.stop(scenario === 'force-stop');
      assert.equal(client.exited, true);
      if (scenario === 'normal-stop' || scenario === 'wait-timeout') assert.equal(client.exitCode, 0);
    }
  } finally {
    await client.stop(true);
  }
}

if (process.argv[2] === 'worker') {
  worker(...process.argv.slice(3)).catch((error) => { console.error(error); process.exitCode = 1; });
} else {
  const { test } = require('node:test');
  for (const scenario of ['no-child', 'exit', 'timeout', 'spawn-failure', 'bad-json', 'fragmented', 'transport-oversize', 'double-start', 'normal-stop', 'force-stop', 'eof', 'wait-timeout', 'delayed-quit', 'hung-quit']) {
    test(`MCP client lifecycle: ${scenario}`, () => {
      const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'nextstudio-client-lifecycle-'));
      const pidFile = path.join(directory, 'pid');
      // Spawn Node directly on every platform: no shell wrapper/process tree.
      const launcher = process.execPath;
      try {
        const result = spawnSync(process.execPath, [__filename, 'worker', scenario, launcher,
          scenario === 'spawn-failure' ? path.join(directory, 'missing-directory') : directory], {
          encoding: 'utf8', timeout: 8000,
          env: { ...process.env, MCP_CLIENT_TEST_MODE: scenario, MCP_CLIENT_TEST_PID: pidFile },
        });
        assert.equal(result.error, undefined, result.error?.message + '\n' + result.stderr);
        assert.equal(result.status, 0, result.stderr);
        if (fs.existsSync(pidFile)) {
          const pid = Number(fs.readFileSync(pidFile, 'utf8'));
          assert.throws(() => process.kill(pid, 0), { code: 'ESRCH' }, 'server child must not outlive the client');
        }
      } finally {
        // Bound failed regressions too: do not leave a deliberately hanging child.
        if (fs.existsSync(pidFile)) {
          try { process.kill(Number(fs.readFileSync(pidFile, 'utf8')), 'SIGKILL'); } catch {}
        }
        fs.rmSync(directory, { recursive: true, force: true });
      }
    });
  }
}
