// Repository-owned child lifecycle implementing the official MCP Transport
// interface. Framing/validation remain in the SDK; no private SDK fields are used.
const { spawn } = require('node:child_process');
const { PassThrough } = require('node:stream');
const { ReadBuffer, serializeMessage } = require('@modelcontextprotocol/sdk/shared/stdio.js');

class McpProcessTransport {
  constructor(options) {
    this.options = options;
    this.process = null;
    this.stderr = new PassThrough();
    this.buffer = new ReadBuffer({ maxBufferSize: options.maxBufferSize });
    this.closed = null;
    this.closing = null;
    this.exited = false;
  }

  async start() {
    if (this.process || this.closing) throw new Error('MCP process transport already started or closed');
    const child = spawn(this.options.command, this.options.args, {
      cwd: this.options.cwd, env: this.options.env,
      stdio: ['pipe', 'pipe', 'pipe'], shell: false, windowsHide: true,
    });
    this.process = child;
    this.closed = new Promise((resolve) => {
      child.once('close', () => {
        this.exited = true;
        this.buffer.clear();
        this.onclose?.();
        resolve();
      });
    });
    child.stdin.on('error', (error) => this.onerror?.(error));
    child.stdout.on('error', (error) => { this.onerror?.(error); this.close().catch(() => {}); });
    child.stdout.on('data', (chunk) => {
      try {
        this.buffer.append(chunk);
        for (let message; (message = this.buffer.readMessage()) !== null;)
          this.onmessage?.(message);
      } catch (error) {
        this.onerror?.(error);
        this.close().catch(() => {});
      }
    });
    child.stderr.pipe(this.stderr);
    // Observe the child before a failed spawn/handshake can close the transport.
    this.onspawn?.(child);
    await new Promise((resolve, reject) => {
      child.once('spawn', resolve);
      child.once('error', (error) => { this.onerror?.(error); reject(error); });
    });
  }

  send(message) {
    const input = this.process?.stdin;
    if (!input || input.destroyed || input.writableEnded || this.exited)
      return Promise.reject(new Error('MCP process is not writable'));
    // The write callback handles both backpressure and write errors without
    // retaining a drain listener when the pipe closes before it drains.
    return new Promise((resolve, reject) => {
      input.write(serializeMessage(message), (error) => error ? reject(error) : resolve());
    });
  }

  async waitClosed(timeoutMs) {
    if (!this.closed || this.exited) return true;
    return new Promise((resolve) => {
      const timeout = setTimeout(() => resolve(false), timeoutMs);
      this.closed.then(() => { clearTimeout(timeout); resolve(true); });
    });
  }

  close() {
    if (!this.closing) this.closing = this.closeChild();
    return this.closing;
  }

  async closeChild() {
    const child = this.process;
    if (!child || this.exited) return;
    if (!child.stdin.destroyed && !child.stdin.writableEnded) child.stdin.end();
    if (await this.waitClosed(1500)) return;
    child.kill('SIGTERM');
    if (await this.waitClosed(500)) return;
    child.kill('SIGKILL');
    if (!await this.waitClosed(1000)) throw new Error('MCP child did not exit after SIGKILL');
  }
}

module.exports = { McpProcessTransport };
