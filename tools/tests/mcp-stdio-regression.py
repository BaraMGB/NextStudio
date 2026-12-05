#!/usr/bin/env python3
"""Exercise Linux MCP stdio, schema validation and profile isolation.

Run from the repository root on an isolated display, for example:
xvfb-run -a python3 tools/tests/mcp-stdio-regression.py
Normal-profile comparisons use generated home directories.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import queue
import subprocess
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BINARY = ROOT / "autobuild/RelWithDebInfo/App/NextStudio_artefacts/RelWithDebInfo/NextStudio"
INVALID_IDS = (None, True, False, [], {"invalid": "object-id"}, 1.5)


def require(condition, message):
    if not condition:
        raise AssertionError(message)


class Connection:
    def __init__(self, binary, stderr, env):
        self.process = subprocess.Popen([str(binary), "--mcp"], cwd=ROOT, stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, stderr=stderr, env=env)
        self.messages = queue.Queue()
        self.next_id = 100
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        try:
            for line in self.process.stdout:
                message = json.loads(line)
                self.messages.put(message)
        except Exception as error:
            self.messages.put(error)
        finally:
            self.messages.put(None)

    def send(self, message):
        self.process.stdin.write((json.dumps(message, ensure_ascii=False) + "\n").encode("utf-8"))
        self.process.stdin.flush()

    def receive(self):
        response = self.messages.get(timeout=30)
        if isinstance(response, Exception):
            raise response
        require(response is not None, "Unexpected MCP stdout EOF")
        require(response.get("jsonrpc") == "2.0", "Invalid JSON-RPC response on stdout")
        return response

    def request(self, method, params=None, *, id):
        message = {"jsonrpc": "2.0", "id": id, "method": method}
        if params is not None:
            message["params"] = params
        self.send(message)
        return self.receive()

    def tool(self, name, arguments=None):
        self.next_id += 1
        response = self.request("tools/call", {"name": name, "arguments": arguments or {}}, id=self.next_id)
        require(response.get("id") == self.next_id, "Mismatched response ID")
        result = response.get("result", {})
        require(result.get("isError") is False, f"Tool {name} failed: {response}")
        return result["structuredContent"]

    def close(self):
        if self.process.poll() is None:
            self.process.stdin.close()
            try:
                self.process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
        if not self.process.stdin.closed:
            self.process.stdin.close()
        self.process.stdout.close()


def invalid_response(response):
    require(response.get("error", {}).get("code") == -32600, f"Invalid ID was accepted: {response}")
    require("id" in response and response["id"] is None, "Invalid ID must not be echoed")


def check_unknown_cancel(c):
    c.send({"jsonrpc": "2.0", "method": "notifications/cancelled", "params": {"requestId": "not-queued"}})
    info = c.request("tools/call", {"name": "get_app_info"}, id="not-queued")
    require(info["result"]["structuredContent"]["mode"] == "mcp", "Unknown cancellation persisted")


def run(binary, output, home, seeded, shutdown, full):
    # These are disposable model profiles, never the developer's real files.
    config = home / ".config"
    profile = config / "NextStudio"
    profile.mkdir(parents=True)
    env = {**os.environ, "HOME": str(home), "XDG_CONFIG_HOME": str(config)}
    files = [profile / name for name in ("AppSettings.xml", "Settings.xml")]
    if seeded:
        for file in files:
            file.write_text('<PROPERTIES><VALUE name="marker" val="preserve-me"/></PROPERTIES>')
    def snapshot():
        return [(f.read_bytes(), f.stat().st_mtime_ns) if f.exists() else None for f in files]
    baseline = snapshot()
    checks = []
    with (output / "server-stderr.log").open("wb") as log:
        connection = Connection(binary, log, env)
        try:
            init_params = {"protocolVersion": "2025-11-25", "capabilities": {},
                           "clientInfo": {"name": "nextstudio-stdio-regression", "version": "1"}}
            for invalid in INVALID_IDS:
                invalid_response(connection.request("initialize", init_params, id=invalid))
            bad_init = connection.request("initialize", {**init_params, "clientInfo": {}}, id="bad-info")
            require(bad_init.get("error", {}).get("code") == -32602 and bad_init["id"] == "bad-info",
                    "Incomplete clientInfo was accepted")
            initialized = connection.request("initialize", init_params, id=1)
            require("result" in initialized, "Invalid initialization request changed lifecycle state")
            connection.send({"jsonrpc": "2.0", "method": "notifications/initialized"})
            checks.append("invalid initialization IDs and incomplete clientInfo leave initialization retryable")

            deadline = time.monotonic() + 30
            while True:
                system = connection.tool("get_system_state")
                if system["readyForPlayback"] is True:
                    break
                require(time.monotonic() < deadline, "Application did not become ready")
                time.sleep(0.2)
            sandbox = Path(system["settingsPath"]).parent.parent
            require("mcp" in sandbox.parts, "Refusing a non-MCP sandbox")
            require(f"Settings file: {sandbox / 'engine/Settings.xml'}" in
                    (output / "server-stderr.log").read_text(errors="replace"),
                    "Tracktion did not open its in-session property store")
            if not full:
                if shutdown == "quit":
                    connection.tool("quit")
                else:
                    connection.process.stdin.close()
                require(connection.process.wait(timeout=10) == 0 and not sandbox.exists(), "Unclean shutdown")
                require(snapshot() == baseline, "Normal settings changed")
                return [f"{shutdown}: {'seeded' if seeded else 'empty'} profile unchanged; sandbox removed"]

            before = connection.tool("get_state")["state"]
            check_unknown_cancel(connection)
            for width, expected_error in [(640.0, False), (None, True)]:
                reply = connection.request("tools/call", {"name": "capture_screenshot",
                                           "arguments": {"maxWidth": width}}, id=f"width-{width}")
                require(reply["result"]["isError"] is expected_error, "JSON Schema integer/null mismatch")
            invalid_track = connection.request("tools/call", {"name": "ensure_track", "arguments": {
                "type": "MIDI", "name": "Invalid enum must not create this"}}, id="enum")
            require(invalid_track["result"]["isError"] is True, "Invalid enum was accepted")
            checks.append("unknown cancellation, integer/null and enum validation")
            (output / "before.json").write_text(json.dumps(before, indent=2) + "\n")

            for invalid in INVALID_IDS:
                response = connection.request("tools/call", {
                    "name": "ensure_track", "arguments": {"type": "midi", "name": "Invalid ID must not create this"},
                }, id=invalid)
                invalid_response(response)
            after = connection.tool("get_state")["state"]
            (output / "after.json").write_text(json.dumps(after, indent=2) + "\n")
            require(before["edit"]["tracks"] == after["edit"]["tracks"], "Invalid IDs changed the live model")
            checks.append("invalid mutation IDs return -32600 and leave actual tracks unchanged")

            for valid in ("string-request", 0, -7, 42.0, 2147483648):
                response = connection.request("ping", id=valid)
                require("result" in response and response.get("id") == valid, "Valid ID was rejected or altered")
            checks.append("string, zero, negative, integral-float and int64 IDs work")

            second = subprocess.run(["node", "tools/mcp-client.js", "smoke-basic"], cwd=ROOT,
                                    env={**env, "NEXTSTUDIO_MCP_BINARY": str(binary)},
                                    capture_output=True, text=True, timeout=10)
            (output / "second-instance.log").write_text(second.stdout + second.stderr)
            require(second.returncode != 0, "Second instance unexpectedly connected")
            require("another NextStudio instance is already running" in second.stderr,
                    "Single-instance rejection diagnostic is missing")
            require(connection.tool("get_app_info")["mode"] == "mcp", "Second-instance cleanup killed the first session")
            checks.append("second-instance client exits without timeout and preserves first session")

            connection.tool("quit")
            require(connection.process.wait(timeout=10) == 0, "Application did not exit cleanly")
            require(not sandbox.exists(), "Disposable MCP sandbox was not deleted")
            require(snapshot() == baseline, "Normal settings changed")
            checks.append("normal quit removes sandbox and preserves seeded profile")
        finally:
            connection.close()
    return checks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=DEFAULT_BINARY)
    parser.add_argument("--output", type=Path, help="New directory for retained evidence")
    args = parser.parse_args()
    binary = args.binary.resolve()
    if not binary.is_file():
        parser.error("Build NextStudio first")
    output = args.output.resolve() if args.output else Path(tempfile.mkdtemp(prefix="nextstudio-mcp-stdio-"))
    if args.output:
        output.mkdir(parents=True, exist_ok=False)
    result = {"binary": str(binary), "binarySha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
              "passed": False, "checks": []}
    try:
        with tempfile.TemporaryDirectory(prefix="nextstudio-test-profiles-") as profiles:
            for seeded, shutdown in [(True, "quit"), (False, "quit"), (False, "eof"), (True, "eof")]:
                label = f"{'seeded' if seeded else 'empty'}-{shutdown}"
                evidence = output / label
                evidence.mkdir()
                result["checks"].extend(run(binary, evidence, Path(profiles) / label, seeded, shutdown,
                                            full=seeded and shutdown == "quit"))
        result["passed"] = True
    except Exception as error:
        result["error"] = str(error)
    (output / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))
    print(f"Evidence: {output}")
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
