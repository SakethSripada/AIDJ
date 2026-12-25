"""Drives the real spritz-dj-mcp and the real tools as an MCP client does, in both eras of the protocol.

    end_to_end.py <spritz_control_host> <spritz-dj-mcp> [--measure]
"""

import atexit
import json
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
import threading
import time
import uuid
import zipfile

HOST, BRIDGE = sys.argv[1:3]
TOOLS = ["status", "library", "track", "plan", "edit", "suggest", "audition", "review", "live", "wait", "requests", "session", "jobs", "help"]
NEW_META = {"io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientCapabilities": {},
            "io.modelcontextprotocol/clientInfo": {"name": "new-client", "version": "1"}}


class Host:
    def __init__(self, address, folder):
        self.process = subprocess.Popen([HOST, address, os.path.join(folder, "decisions.json")], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        atexit.register(self.process.kill)      # when a test fails
        assert self.process.stdout.readline() == "listening\n"

    def do(self, line):
        """What a person does in the window: 'perform' gives everyone that permission."""
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()
        assert self.process.stdout.readline() == "done\n"

    def stop(self):
        self.process.stdin.close()
        assert self.process.wait(20) == 0


class Client:
    """In the old era it introduces itself first; in the new one every request describes itself."""

    def __init__(self, address, folder, version="2025-11-25", name="claude", command=None):
        environment = dict(os.environ, SPRITZ_DJ_AGENT_KEYS=os.path.join(folder, "keys"), SPRITZ_DJ_SOCKET=address)
        self.process = subprocess.Popen(command or [BRIDGE, "--socket", address, "--as", name], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=environment)
        atexit.register(self.process.kill)
        self.last_id = 0
        self.progress = []
        self.meta = NEW_META if version == "2026-07-28" else {}
        if not self.meta:
            self.hello = self.request("initialize", protocolVersion=version, capabilities={}, clientInfo={"name": "old-client", "version": "1"})["result"]
            assert self.hello["protocolVersion"] == version
            assert len(self.hello["instructions"]) <= 512
            self.write({"jsonrpc": "2.0", "method": "notifications/initialized"})

    def write(self, message):
        self.process.stdin.write(json.dumps(message).encode() + b"\n")
        self.process.stdin.flush()

    def send(self, method, meta=None, **params):
        self.last_id += 1
        if self.meta or meta:
            params["_meta"] = {**self.meta, **(meta or {})}
        self.write({"jsonrpc": "2.0", "id": self.last_id, "method": method, "params": params})

    def receive(self):
        while True:
            reply = json.loads(self.process.stdout.readline())      # so anything else on stdout fails here
            if reply.get("method") != "notifications/progress":
                assert reply["id"] == self.last_id, reply
                return reply
            self.progress.append(reply["params"])

    def request(self, method, meta=None, **params):
        self.send(method, meta, **params)
        return self.receive()

    def result(self, tool, fails=False, meta=None, **arguments):
        result = self.request("tools/call", meta, name=tool, arguments=arguments)["result"]
        assert result.get("isError", False) == fails, result["content"][0]["text"]
        assert "structuredContent" not in result
        return result

    def call(self, tool, fails=False, **arguments):
        return self.result(tool, fails, **arguments)["content"][0]["text"]

    def close(self):
        self.process.stdin.close()
        rest = self.process.stdout.read()
        assert rest == b"", rest
        assert self.process.wait(5) == 0


def expect(part, text):
    assert part in text, f"expected {part!r} in:\n{text}"


def a_set(address, folder, version):
    host = Host(address, folder)
    client = Client(address, folder, version)
    tools = client.request("tools/list")["result"]["tools"]
    assert [t["name"] for t in tools] == TOOLS

    # Unknown until a person decides, and then remembered.
    status = client.call("status")
    expect("you: claude, observe", status)
    expect("needs the permission suggest", client.call("edit", fails=True, script="i9.gain = -1", label="Quieter"))
    host.do("perform")

    expect("r1 | ", status)
    expect("t90 \"Halcyon\"", client.call("library", q="halcyon", after="i9"))
    expect("mix in:", client.call("track", ref="t90"))
    expect("r2 | ", client.call("edit", script="a = add(t90, in=1)\nx = mix(i9, a, len=32, style='long blend')", label="Halcyon", why="Same key", base=1))
    expect("line 2: ", client.call("edit", fails=True, script="i9.gain = -1\ni99.gain = 2", label="Wrong"))

    heard = client.result("audition", what="i9")["content"]
    assert heard[1]["type"] == "image" and heard[1]["mimeType"] == "image/png" and heard[1]["data"].startswith("iVBORw0KGgo")
    expect("score", heard[0]["text"])

    client.call("session", script="control('take')")
    expect("ok, loop of 4 bars", client.call("live", script="loop(i7, len=4, times=2)", why="More of this"))
    expect("undone", client.call("session", script="undo()"))

    # A wait ends with the event, while a second program works on the same set.
    other = Client(address, folder, version, name="critic")
    expect("you: critic, observe", other.call("status"))
    client.send("tools/call", name="wait", arguments={"until": "request", "seconds": 20})
    expect("critic", other.call("status", show="agents"))
    host.do("request anything by Lune?")
    expect('request: "anything by Lune?"', client.receive()["result"]["content"][0]["text"])
    other.close()

    unknown = client.request("tools/call", name="nothing", arguments={})
    assert "error" in unknown or unknown["result"]["isError"]
    client.close()
    host.stop()


def test_old_era(address, folder):
    a_set(address, folder, "2025-11-25")


def test_older_era(address, folder):
    client = Client(address, folder, "2025-06-18")
    assert len(client.request("tools/list")["result"]["tools"]) == len(TOOLS)
    client.close()


def test_new_era(address, folder):
    client = Client(address, folder, "2026-07-28")
    found = client.request("server/discover")["result"]
    assert "2026-07-28" in found["supportedVersions"] and len(found["instructions"]) <= 512
    client.close()
    a_set(address, folder, "2026-07-28")


def test_starting_in_any_order(address, folder):
    client = Client(address, folder)
    assert len(client.request("tools/list")["result"]["tools"]) == len(TOOLS)
    expect("Spritz DJ", client.call("status", fails=True))

    host = Host(address, folder)
    expect("you: claude, observe", client.call("status"))
    host.do("perform")
    client.call("session", script="note('the floor likes piano')")

    # The application goes away in the middle of a call, then comes back and knows the agent again.
    threading.Timer(0.5, host.stop).start()
    client.call("wait", fails=True, until="request", seconds=20)
    host.process.wait(20)
    host = Host(address, folder)
    expect("you: claude, perform", client.call("status"))
    client.close()
    host.stop()


def test_piped_input(address, folder):
    """All input at once and then its end: everything is still answered."""
    host = Host(address, folder)
    lines = [json.dumps({"jsonrpc": "2.0", "id": i, "method": "tools/call",
                         "params": {"name": "help", "arguments": {"topic": "lanes"}, "_meta": NEW_META}}) for i in range(100)]
    lines.insert(0, "not json")
    environment = dict(os.environ, SPRITZ_DJ_AGENT_KEYS=os.path.join(folder, "keys"))
    done = subprocess.run([BRIDGE, "--socket", address], input="\n".join(lines), capture_output=True, text=True, timeout=30, env=environment)
    replies = [json.loads(line) for line in done.stdout.splitlines()]
    assert replies[0]["error"]["code"] == -32700
    assert [r["id"] for r in replies[1:]] == list(range(100))
    host.stop()


def test_extension_for_claude_desktop(address, folder):
    """The packed extension starts the bridge and passes on every byte, also of messages with large pictures."""
    node = shutil.which("node")
    if node is None:
        print("skipped, since there is no Node: ", end="")
        return

    connectors = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "connectors")
    package = os.path.join(folder, "spritz-dj.mcpb")
    subprocess.run([sys.executable, os.path.join(connectors, "pack.py"), package], check=True, stdout=subprocess.DEVNULL)
    with zipfile.ZipFile(package) as file:
        file.extractall(os.path.join(folder, "extension"))
    with open(os.path.join(folder, "extension", "manifest.json"), encoding="utf-8") as file:
        manifest = json.load(file)
    script = os.path.join(folder, "extension", *manifest["server"]["entry_point"].split("/"))
    assert manifest["version"] != "0.0.0" and os.path.exists(script)

    host = Host(address, folder)
    client = Client(address, folder, command=[node, script, BRIDGE])
    expect("you: claude-desktop, observe", client.call("status"))
    assert client.result("audition", what="x7")["content"][1]["type"] == "image"
    client.close()
    host.stop()


def measure(address, folder):
    host = Host(address, folder)
    client = Client(address, folder)
    client.call("status")
    host.do("perform")

    def timed(work, count):
        times = []
        for _ in range(count):
            start = time.perf_counter()
            work()
            times.append((time.perf_counter() - start) * 1000)
        times.sort()
        return f"median {statistics.median(times):.2f} ms, 95% under {times[int(count * .95)]:.2f} ms, longest {times[-1]:.2f} ms"

    tools = client.request("tools/list")["result"]["tools"]
    print("tool definitions:", len(json.dumps(tools, separators=(",", ":"), ensure_ascii=False)), "bytes")
    print("status:", timed(lambda: client.call("status"), 200), len(client.call("status")), "bytes")
    print("plan:", timed(lambda: client.call("plan"), 200), len(client.call("plan")), "bytes")
    print("edit:", timed(lambda: client.call("edit", label="Level", script="i9.gain -= 0.1"), 25))
    client.close()
    host.stop()


def new_address(folder):
    return rf"\\.\pipe\spritz-test-{uuid.uuid4()}" if os.name == "nt" else os.path.join(folder, "mcp.sock")


tests = [test_old_era, test_older_era, test_new_era, test_starting_in_any_order, test_piped_input,
         test_extension_for_claude_desktop] + ([measure] if "--measure" in sys.argv else [])

for test in tests:
    with tempfile.TemporaryDirectory() as folder:
        test(new_address(folder), folder)
        print("passed:", test.__name__)
