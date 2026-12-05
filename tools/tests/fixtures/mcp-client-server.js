#!/usr/bin/env node
// A real stdio child for exercising the maintained client's lifecycle via the SDK.
const readline = require('node:readline');
const fs = require('node:fs');

if (process.env.MCP_CLIENT_TEST_PID) fs.writeFileSync(process.env.MCP_CLIENT_TEST_PID, String(process.pid));
if (process.env.MCP_CLIENT_TEST_MODE === 'exit') process.exit(7);

const path = require('node:path');
const sandbox = path.join(process.cwd(), 'mcp', 'session-fixture');
fs.mkdirSync(sandbox, { recursive: true });

const input = readline.createInterface({ input: process.stdin });
if (process.env.MCP_CLIENT_TEST_MODE === 'timeout') {
  // Deliberately ignore initialization; failed startup must terminate us.
  setInterval(() => {}, 1000);
} else {
  input.on('line', (line) => {
    const request = JSON.parse(line);
    if (!Object.hasOwn(request, 'id')) return;
    if (process.env.MCP_CLIENT_TEST_MODE === 'bad-json') {
      process.stdout.write('not-json\n');
      return;
    }
    const fields = request.params?.name === 'get_system_state'
      ? { settingsPath: path.join(sandbox, 'settings', 'AppSettings.xml') } : { mode: 'mcp', description: 'Grüße 🎹' };
    if (request.params?.name === 'quit' && process.env.MCP_CLIENT_TEST_MODE === 'delayed-quit')
      setTimeout(() => { fs.rmSync(sandbox, { recursive: true }); process.exit(0); }, 200);
    const result = request.method === 'initialize'
      ? { protocolVersion: request.params.protocolVersion, capabilities: { tools: {} }, serverInfo: { name: 'client-lifecycle-fixture', version: '1' } }
      : { content: [{ type: 'text', text: '{"mode":"mcp","ok":true}' }], structuredContent: { ...fields, ok: true }, isError: false };
    const response = JSON.stringify({ jsonrpc: '2.0', id: request.id, result }) + '\n';
    if (process.env.MCP_CLIENT_TEST_MODE === 'transport-oversize') {
      process.stdout.write(' '.repeat(1024));
    } else if (process.env.MCP_CLIENT_TEST_MODE === 'fragmented') {
      // Byte-wise writes include splits inside multibyte UTF-8 characters.
      const bytes = Buffer.from(response);
      let offset = 0;
      const next = () => {
        process.stdout.write(bytes.subarray(offset, ++offset));
        if (offset < bytes.length) setImmediate(next);
      };
      next();
    } else {
      process.stdout.write(response);
    }
  });
}
input.on('close', () => process.exit(0));
