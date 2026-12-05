#!/usr/bin/env python3
"""Linux real-process regressions for MCP envelopes, backpressure and disconnects.

Run from the repository root with xvfb-run -a. All profiles are disposable;
--output retains results and stderr without touching the developer's settings.
"""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import select
import shutil
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BINARY = ROOT / "autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio"


def require(condition, message):
    if not condition:
        raise AssertionError(message)


class Peer:
    def __init__(self, binary, home, log):
        self.process = subprocess.Popen([str(binary), "--mcp"], cwd=ROOT, stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, stderr=log, bufsize=0,
                                        env={**os.environ, "HOME": str(home),
                                             "XDG_CONFIG_HOME": str(home / ".config")})
        os.set_blocking(self.process.stdin.fileno(), False)
        self.pending = b""
        self.sandbox = None
        self.next_id = 100

    def send(self, message):
        self.send_bytes((json.dumps(message) + "\n").encode())

    def send_bytes(self, data):
        deadline = time.monotonic() + 10
        while data:
            require(select.select([], [self.process.stdin], [], max(0, deadline - time.monotonic()))[1],
                    "Timed out sending MCP input")
            try:
                written = os.write(self.process.stdin.fileno(), data)
                data = data[written:]
            except BlockingIOError:
                continue

    def receive(self):
        deadline = time.monotonic() + 10
        while b"\n" not in self.pending:
            require(select.select([self.process.stdout], [], [], max(0, deadline - time.monotonic()))[0],
                    "Timed out waiting for an MCP response")
            chunk = os.read(self.process.stdout.fileno(), 65536)
            require(chunk, "Unexpected stdout EOF")
            self.pending += chunk
        line, self.pending = self.pending.split(b"\n", 1)
        response = json.loads(line)
        require(response.get("jsonrpc") == "2.0", "Non-MCP output on stdout")
        return response

    def request(self, method, params=None):
        self.next_id += 1
        self.send({"jsonrpc": "2.0", "id": self.next_id, "method": method,
                   **({"params": params} if params is not None else {})})
        response = self.receive()
        require(response.get("id") == self.next_id, f"Unexpected response: {response}")
        return response

    def tool(self, name, arguments=None):
        result = self.request("tools/call", {"name": name, "arguments": arguments or {}}).get("result", {})
        require(result.get("isError") is False, f"Tool failed: {result}")
        return result["structuredContent"]

    def initialize(self):
        params = {"protocolVersion": "2025-11-25", "capabilities": {},
                  "clientInfo": {"name": "transport-regression", "version": "1"}}
        require("result" in self.request("initialize", params), "Initialization failed")
        self.send({"jsonrpc": "2.0", "method": "notifications/initialized"})
        deadline = time.monotonic() + 20
        while True:
            state = self.tool("get_system_state")
            if state["readyForPlayback"]:
                break
            require(time.monotonic() < deadline, "Application did not become ready")
            time.sleep(0.1)
        self.sandbox = Path(state["settingsPath"]).parent.parent
        require(self.sandbox.parent.name == "mcp" and self.sandbox.name.startswith("session-"),
                "Refusing non-MCP sandbox")

    def block_output(self):
        fcntl.fcntl(self.process.stdout, fcntl.F_SETPIPE_SZ, 4096)
        self.send({"jsonrpc": "2.0", "id": "blocked-screenshot", "method": "tools/call",
                   "params": {"name": "capture_screenshot", "arguments": {"maxWidth": 640}}})
        require(select.select([self.process.stdout], [], [], 10)[0], "Screenshot did not start")

    def clean_exit(self):
        require(self.process.wait(timeout=5) == 0, f"Unexpected exit: {self.process.returncode}")
        require(not self.sandbox.exists(), "MCP sandbox was not removed")

    def close(self):
        if self.process.poll() is None:
            self.process.kill()
            self.process.wait()
        for stream in (self.process.stdin, self.process.stdout):
            if not stream.closed:
                stream.close()
        # Failure cleanup only, never evidence of successful application cleanup.
        if self.sandbox is not None and self.sandbox.exists():
            shutil.rmtree(self.sandbox)


def envelopes(peer):
    before = peer.tool("get_state")["state"]["edit"]["tracks"]
    mutation = json.dumps({"jsonrpc": "2.0", "id": "bad-frame", "method": "tools/call", "params": {
        "name": "ensure_track", "arguments": {"type": "midi", "name": "Must not exist"}}}).encode()
    for suffix in (b" trailing text", b" {}", b"\x00", b"\xff"):
        peer.send_bytes(mutation + suffix + b"\n")
        rejected = peer.receive()
        require(rejected.get("error", {}).get("code") == -32700 and rejected["id"] is None,
                "Invalid physical frame was accepted")
    peer.send({"jsonrpc": 2.0, "id": "invalid-envelope", "method": "tools/call",
               "params": {"name": "ensure_track", "arguments": {"type": "midi", "name": "Must not exist"}}})
    rejected = peer.receive()
    require(rejected.get("error", {}).get("code") == -32600 and rejected.get("id") is None,
            "Numeric jsonrpc envelope was accepted")
    for method in ("notifications/initialized", "notifications/cancelled"):
        response = peer.request(method, {"requestId": "unused"})
        require(response.get("error", {}).get("code") == -32600,
                "Notification method with request ID was not rejected")
    require(before == peer.tool("get_state")["state"]["edit"]["tracks"],
            "Invalid envelope changed the real model")
    tools = peer.request("tools/list")["result"]["tools"]
    by_name = {tool["name"]: tool for tool in tools}
    for name in ("play", "stop", "show_project_save_as"):
        require(by_name[name]["annotations"]["idempotentHint"] is False,
                f"Incorrect idempotency annotation: {name}")
    peer.tool("quit")
    peer.clean_exit()


def blocked_eof(peer):
    peer.block_output()
    peer.process.stdin.close()
    peer.clean_exit()


def blocked_quit(peer):
    peer.block_output()
    peer.send({"jsonrpc": "2.0", "id": "quit", "method": "tools/call", "params": {"name": "quit"}})
    peer.clean_exit()


def broken_output(peer):
    peer.process.stdout.close()
    peer.send({"jsonrpc": "2.0", "id": "broken-pipe", "method": "ping"})
    peer.clean_exit()


def input_overload(peer):
    # Stop all application threads, then submit one atomic pipe write. The
    # transport admits a read batch before dispatch, so cancellation is queued
    # deterministically without relying on a blocked JUCE/output thread.
    os.kill(peer.process.pid, signal.SIGSTOP)
    os.waitpid(peer.process.pid, os.WUNTRACED)
    messages = [
        {"jsonrpc": "2.0", "id": "cancel-me", "method": "tools/call", "params": {
            "name": "ensure_track", "arguments": {"type": "midi", "name": "Cancelled track"}}},
        {"jsonrpc": "2.0", "method": "notifications/cancelled", "params": {"requestId": "cancel-me"}},
        {"jsonrpc": "2.0", "id": "keep-me", "method": "tools/call", "params": {
            "name": "ensure_track", "arguments": {"type": "midi", "name": "Survives invalid cancellation"}}},
        {"jsonrpc": 2.0, "method": "notifications/cancelled", "params": {"requestId": "keep-me"}},
        {"jsonrpc": "2.0", "id": "invalid-cancel", "method": "notifications/cancelled",
         "params": {"requestId": "keep-me"}},
        *[{"jsonrpc": "2.0", "id": i, "method": "ping"} for i in range(40)],
    ]
    payload = b"".join((json.dumps(m) + "\n").encode() for m in messages)
    require(len(payload) <= 4096, "Batch must fit in one atomic read/write")
    try:
        peer.send_bytes(payload)
    finally:
        os.kill(peer.process.pid, signal.SIGCONT)
    replies = [peer.receive() for _ in range(43)]
    require({reply.get("id") for reply in replies} == {*range(40), "keep-me", "invalid-cancel", None},
            "Cancelled call executed or invalid cancellation had an effect")
    require(next(reply for reply in replies if reply.get("id") == "keep-me")["result"]["isError"] is False,
            "Invalid cancellation discarded a valid call")
    require(all(reply.get("error", {}).get("code") == -32600 for reply in replies
                if reply.get("id") in (None, "invalid-cancel")), "Missing invalid-cancellation error")
    require(any(reply.get("error", {}).get("code") == -32000 for reply in replies),
            "Request queue bound was not exercised")
    tracks = peer.tool("get_state")["state"]["edit"]["tracks"]
    require(all(track["name"] != "Cancelled track" for track in tracks), "Cancelled call changed model")
    require(sum(track["name"] == "Survives invalid cancellation" for track in tracks) == 1,
            "Invalid cancellation changed the real model")
    # Oversized input must use the bounded output path, not unbounded GUI posts.
    peer.send_bytes(b" " * (1024 * 1024 + 1) + b"\n")
    require(peer.receive().get("error", {}).get("code") == -32600, "Missing input-size rejection")
    peer.tool("quit")
    peer.clean_exit()


def output_overload(peer):
    peer.block_output()
    # The writer is stalled in a real PNG. Small responses exhaust the bounded
    # output queue without requiring large fixtures or unbounded memory.
    try:
        peer.send_bytes(b"".join((json.dumps({"jsonrpc": "2.0", "id": i, "method": "ping"}) + "\n").encode()
                                  for i in range(1000)))
    except BrokenPipeError:
        pass
    peer.clean_exit()


CASES = {function.__name__: function for function in
         (envelopes, blocked_eof, blocked_quit, broken_output, input_overload, output_overload)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=DEFAULT_BINARY)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--case", choices=CASES)
    args = parser.parse_args()
    binary = args.binary.resolve()
    require(binary.is_file(), "Build NextStudio first")
    output = args.output.resolve() if args.output else Path(tempfile.mkdtemp(prefix="nextstudio-mcp-transport-"))
    if args.output:
        output.mkdir(parents=True, exist_ok=False)
    results = {"binary": str(binary), "binarySha256": hashlib.sha256(binary.read_bytes()).hexdigest(), "cases": {}}
    for name, check in CASES.items():
        if args.case and name != args.case:
            continue
        with tempfile.TemporaryDirectory(prefix="nextstudio-transport-profile-") as temporary:
            home = Path(temporary)
            profile = home / ".config/NextStudio"
            profile.mkdir(parents=True)
            markers = [profile / filename for filename in ("AppSettings.xml", "Settings.xml")]
            for marker in markers:
                marker.write_text('<PROPERTIES><VALUE name="marker" val="preserve-me"/></PROPERTIES>')
            before = [(m.read_bytes(), m.stat().st_mtime_ns) for m in markers]
            with (output / (name + ".stderr")).open("wb") as log:
                peer = Peer(binary, home, log)
                try:
                    peer.initialize()
                    check(peer)
                    require(before == [(m.read_bytes(), m.stat().st_mtime_ns) for m in markers], "Normal profile changed")
                    results["cases"][name] = {"passed": True}
                except Exception as error:
                    results["cases"][name] = {"passed": False, "error": str(error)}
                finally:
                    peer.close()
    results["passed"] = all(case["passed"] for case in results["cases"].values())
    (output / "results.json").write_text(json.dumps(results, indent=2) + "\n")
    print(json.dumps(results, indent=2))
    print(f"Evidence: {output}")
    return 0 if results["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
