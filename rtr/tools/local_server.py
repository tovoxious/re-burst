#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""A newserv of our own on this PC, for the co-op tests: only 127.0.0.1 can reach it, and it runs in a copied folder.

    python rtr/tools/local_server.py --newserv <newserv-windows.exe> [--work ../rtr-pc-run/server] [--port 9103]

The newserv folder it is given is only read. The copy keeps its accounts between runs. Drops stay the client's: the
leader's game makes them, as in the offline game. Ctrl+C stops it.
"""
import argparse
import os
import re
import shutil
import socket
import subprocess
import sys
import time

START_SECONDS = 120
MADE = ("players", "licenses", "teams")
HERE = os.path.dirname(os.path.abspath(__file__))
RUN = os.path.normpath(os.path.join(HERE, "..", "..", "..", "rtr-pc-run"))


def config_text(text, port, name):
    """newserv's own config, which has one top-level key a line at two spaces, with everything on 127.0.0.1."""
    values = {
        "ServerName": f'"{name}"',
        "LocalAddress": '"127.0.0.1"',
        "ExternalAddress": '"127.0.0.1"',
        "DNSServerPort": "0",
        "IPStackListen": "[]",
        "PPPStackListen": "[]",
        "PPPRawListen": "[]",
        "HTTPListen": "[]",
        "AllowUnregisteredUsers": "true",
        "DefaultDropModeV3Normal": '"CLIENT"',
    }
    ports = f'  "PortConfiguration": {{"gc-us3": [["127.0.0.1", {port}], "gc", "game_server"]}},'
    text, count = re.subn(r'^  "PortConfiguration": \{.*?^  \},', lambda _: ports, text, flags=re.M | re.S)
    missing = [] if count == 1 else ["PortConfiguration"]
    for key, value in values.items():
        text, count = re.subn(rf'^  "{key}": .*$', lambda _: f'  "{key}": {value},', text, flags=re.M)
        if count != 1:
            missing.append(key)
    if missing:
        raise RuntimeError("newserv's config has not exactly one line for " + ", ".join(missing))
    return text


class LocalServer:
    def __init__(self, newserv, work, port, name="Return to Ragol test"):
        self.newserv, self.work, self.port, self.name = os.path.abspath(newserv), os.path.abspath(work), port, name
        self.log_path = os.path.join(self.work, "newserv.log")
        self.process = None

    def prepare(self):
        source = os.path.join(os.path.dirname(self.newserv), "system")
        system = os.path.join(self.work, "system")
        for entry in os.listdir(source):
            target = os.path.join(system, entry)
            if entry in MADE or entry.startswith("config") or os.path.exists(target):
                continue
            copy = shutil.copytree if os.path.isdir(os.path.join(source, entry)) else shutil.copy2
            os.makedirs(system, exist_ok=True)
            copy(os.path.join(source, entry), target)
        for entry in MADE:
            os.makedirs(os.path.join(system, entry), exist_ok=True)
        with open(os.path.join(source, "config.json"), encoding="utf-8") as file:
            text = config_text(file.read(), self.port, self.name)
        with open(os.path.join(system, "config.json"), "w", encoding="utf-8") as file:
            file.write(text)

    def start(self):
        self.prepare()
        with socket.socket() as probe:
            if probe.connect_ex(("127.0.0.1", self.port)) == 0:
                raise RuntimeError(f"something already listens on 127.0.0.1:{self.port}")
        with open(self.log_path, "w", encoding="utf-8") as log:
            self.process = subprocess.Popen(
                [self.newserv, "--config=" + os.path.join(self.work, "system", "config.json")], cwd=self.work,
                stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT)
        deadline = time.monotonic() + START_SECONDS
        while time.monotonic() < deadline:
            if self.process.poll() is not None:
                raise RuntimeError(f"newserv stopped at once ({self.process.returncode}): see {self.log_path}")
            with socket.socket() as probe:
                probe.settimeout(1)
                if probe.connect_ex(("127.0.0.1", self.port)) == 0:
                    return self
            time.sleep(0.25)
        self.stop()
        raise RuntimeError(f"newserv did not listen in {START_SECONDS} s: see {self.log_path}")

    def stop(self):
        if self.process is not None:
            self.process.stdin.close()  # the end of its commands, which shuts it down as "exit" does
            try:
                self.process.wait(20)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
            self.process = None

    def log(self):
        with open(self.log_path, encoding="utf-8", errors="replace") as file:
            return file.read()

    __enter__ = start

    def __exit__(self, *_):
        self.stop()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--newserv", required=True)
    parser.add_argument("--work", default=os.path.join(RUN, "server"))
    parser.add_argument("--port", type=int, default=9103)
    args = parser.parse_args()
    with LocalServer(args.newserv, args.work, args.port) as server:
        print(f"The server is ready on 127.0.0.1:{args.port}. Close this window or press Ctrl+C to stop it.", flush=True)
        try:
            return server.process.wait()
        except KeyboardInterrupt:
            return 0


if __name__ == "__main__":
    sys.exit(main())
