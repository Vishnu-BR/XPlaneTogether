#!/usr/bin/env python3
"""Run both X-Plane session roles against an independent moving peer on this Mac."""

import argparse
import json
import queue
import subprocess
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path


def eventually(operation, timeout, label):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        result = operation()
        if result:
            return result
        time.sleep(0.2)
    raise RuntimeError(f"Timed out waiting for {label}")


class Simulator:
    def __init__(self, log_path, port):
        self.log_path = log_path
        self.root = f"http://127.0.0.1:{port}/api/v3"

    def api(self, path, body=None):
        req = urllib.request.Request(
            self.root + path,
            data=None if body is None else json.dumps(body).encode(),
            headers={"Content-Type": "application/json"},
        )
        with urllib.request.urlopen(req, timeout=8) as response:
            payload = response.read()
        return json.loads(payload) if payload else None

    def command(self, verb):
        self.activate(f"xplanetogether/{verb}")

    def activate(self, name):
        query = urllib.parse.urlencode({"filter[name]": name})
        command, = self.api(f"/commands?{query}")["data"]
        self.api(f"/command/{command['id']}/activate", {"duration": 0})

    def log_since(self, start):
        with self.log_path.open(encoding="utf-8", errors="replace") as log:
            log.seek(start)
            return log.read()


class FlightPeer:
    def __init__(self, binary, role, mode="flight"):
        self.proc = subprocess.Popen(
            [binary, f"{mode}-{role}"], stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
        )
        self.lines = queue.Queue()
        threading.Thread(target=self.read_output, daemon=True).start()

    def read_output(self):
        for line in self.proc.stdout:
            self.lines.put(line.strip())
        self.lines.put(None)

    def expect(self, prefix, timeout=35):
        deadline = time.monotonic() + timeout
        last_line = None
        try:
            while time.monotonic() < deadline:
                line = self.lines.get(timeout=max(0, deadline - time.monotonic()))
                if line is None:
                    break
                if line.startswith(prefix):
                    return line
                last_line = line
        except queue.Empty:
            pass
        raise RuntimeError(f"Peer did not report {prefix}. Last output: {last_line}")

    def submit(self, code):
        self.proc.stdin.write(code + "\n")
        self.proc.stdin.flush()

    def close(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            self.proc.wait(timeout=5)


def clipboard():
    return subprocess.check_output(["pbpaste"])


def put(text):
    subprocess.run(["pbcopy"], input=text, check=True)


def copy_code(simulator, previous):
    def try_copy():
        simulator.command("copy")
        contents = clipboard()
        if contents != previous and contents.startswith(b"XPT1:"):
            return contents.strip().decode("ascii")
        return None

    return eventually(try_copy, 25, "X-Plane to copy the full signaling code")


def smoke(simulator, binary, role, capture):
    start = simulator.log_path.stat().st_size
    original = clipboard()
    test_codes = set()
    peer = FlightPeer(binary, "join" if role == "host" else "host")
    try:
        if role == "host":
            simulator.command("create")
            invitation = copy_code(simulator, original)
            test_codes.add(invitation.encode())
            peer.submit(invitation)
            response = peer.expect("XPT1:")
            test_codes.add(response.encode())
            put(response.encode())
            simulator.command("apply_response")
        else:
            invitation = peer.expect("XPT1:")
            test_codes.add(invitation.encode())
            put(invitation.encode())
            simulator.command("join")
            response = copy_code(simulator, invitation.encode())
            test_codes.add(response.encode())
            peer.submit(response)

        peer.expect("FLIGHT_PEER_READY")
        aircraft = peer.expect("XPLANE_STATE_RECEIVED ").split()[-1]
        peer.expect("FLIGHT_TRAFFIC_STREAMING")
        eventually(lambda: "Remote XPMP2 aircraft instanced for C172" in simulator.log_since(start),
                   12, "an actual XPMP2 OBJ instance")
        if capture:
            simulator.activate("sim/view/forward_with_nothing")
            time.sleep(0.5)
            simulator.activate("sim/operation/screenshot")
            time.sleep(1.0)
            simulator.activate("sim/operation/screenshot")
        time.sleep(2)
        if role == "host":
            simulator.command("disconnect")
        else:
            peer.close()
        eventually(lambda: "Remote XPMP2 aircraft removed" in simulator.log_since(start),
                   10, "XPMP2 instance removal")
        time.sleep(0.5)
        final_log = simulator.log_since(start)
        removal = final_log.index("Remote XPMP2 aircraft removed")
        if "Remote XPMP2 aircraft instanced" in final_log[removal:]:
            raise RuntimeError("Remote aircraft reappeared after disconnect")
        print(f"PASS X-Plane {role}: {aircraft} received by peer, moving C172 instanced in X-Plane, removed on disconnect",
              flush=True)
    finally:
        try:
            peer.close()
            try:
                simulator.command("disconnect")
            except urllib.error.URLError:
                # The simulator may have exited during the test.
                pass
        finally:
            current = clipboard()
            if current in test_codes and current != original:
                put(original)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="Log.txt from a running X-Plane flight")
    parser.add_argument("tester", type=Path, help="path to XPlaneTogether-NetworkTester")
    parser.add_argument("--port", type=int, default=8086)
    parser.add_argument("--role", choices=("host", "join", "both"), default="both")
    parser.add_argument("--capture", action="store_true", help="capture two simulator screenshots during traffic")
    args = parser.parse_args()
    simulator = Simulator(args.log, args.port)
    roles = ("host", "join") if args.role == "both" else (args.role,)
    for role in roles:
        smoke(simulator, args.tester.resolve(), role, args.capture)
        time.sleep(0.4)


if __name__ == "__main__":
    main()
