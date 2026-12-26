#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Two hidden copies of the game on this PC, played by scripts: one makes a room, the other joins it.

    python rtr/tools/two_copies.py --newserv <newserv-windows.exe> --out <new folder> [--base-port 9120]
                                   [--link [--delay-ms 40] [--loss 1] [--cut]] [--forest] [--pickups 10]

It starts a server of its own (local_server.py), and with --link both ends of rtr-link, the friend's game on the far one.
Each copy has its own new character and folders in <out>. The host's copy makes room "A" and the friend's joins it. With
--pickups each drops and takes an item that many times and the times are printed, in Pioneer 2 or, with --forest, in
Forest 1, where each copy takes its player as a quest would.
With --cut the link is ended while both stand in the room, and the friend presses START at what the game shows then.
The runs keep the console's time, so the whole takes about 5 minutes. Ports: the base and the two after it.
"""
import argparse
import os
import re
import statistics
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tests"))
import online_split_test as presses  # noqa: E402  the presses of pre:burst's own online tests
from local_server import LocalServer  # noqa: E402

RUN = os.path.normpath(os.path.join(REPO, "..", "rtr-pc-run"))
IN_LOBBY = 8700  # retraces: the scripts' own times, two retraces a tick
ROOM_MADE = IN_LOBBY + 2200
FRIEND_AT_COUNTER = ROOM_MADE + 300


CUT = FRIEND_AT_COUNTER + 2200
AFTER_CUT = 3000  # what follows it: up to 15 s until the link's other end knows, and the game's own message


def script(friend, cut):
    events = presses.events_1p_create_to_lobby()
    if friend:
        events += presses.events_lobby_join_room_a(FRIEND_AT_COUNTER)
    else:
        events += presses.events_lobby_create_room_a(IN_LOBBY)
    if cut and friend:
        for at in range(CUT + 1300, CUT + AFTER_CUT - 300, 300):
            events += presses.tap(at, 0, "start")
    return presses.render_script([], events)


class Copy:
    def __init__(self, name, out, package, server, ticks, forest, pickups, cut):
        self.name, self.log_path = name, os.path.join(out, name + ".log")
        presses_path = os.path.join(out, name + ".txt")
        with open(presses_path, "w", encoding="utf-8") as file:
            file.write(script(name == "friend", cut))
        user = os.path.join(out, name)
        os.makedirs(user)
        command = [os.path.join(REPO, "build", "preburst_port.exe"), "--package", package, "--headless", "--network",
                   "--user-dir", user, "--ticks", str(ticks), "--input-script", presses_path, "--set",
                   "port.online.server=" + server]
        if pickups:
            command += ["--rtr-pickup-check", f"{pickups}:{1 if forest else 0}"]
        with open(self.log_path, "w", encoding="utf-8") as log:
            self.process = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                            env=dict(os.environ, SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy"))

    def log(self):
        with open(self.log_path, encoding="utf-8", errors="replace") as file:
            return file.read()


def start_link(out, role, *options):
    with open(os.path.join(out, f"link-{role}.log"), "w", encoding="utf-8") as log:
        return subprocess.Popen([os.path.join(REPO, "build", "rtr-link.exe"), role, *options], stdin=subprocess.DEVNULL,
                                stdout=log, stderr=subprocess.STDOUT)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--newserv", required=True)
    parser.add_argument("--base-port", type=int, default=9120)
    parser.add_argument("--link", action="store_true")
    parser.add_argument("--delay-ms", type=int, default=0)
    parser.add_argument("--loss", type=float, default=0)
    parser.add_argument("--cut", action="store_true")
    parser.add_argument("--out", required=True)
    parser.add_argument("--package", default=os.path.join(RUN, "link.pkg"))
    parser.add_argument("--forest", action="store_true")
    parser.add_argument("--pickups", type=int, default=0)
    parser.add_argument("--ticks", type=int)
    args = parser.parse_args()
    if args.forest and not args.pickups:
        parser.error("--forest goes with --pickups")
    os.makedirs(args.out)
    retraces = FRIEND_AT_COUNTER + (CUT + AFTER_CUT - FRIEND_AT_COUNTER if args.cut else 2400 if args.forest else 1400)
    ticks = args.ticks or retraces // 2 + args.pickups * 180
    host_server = f"127.0.0.1:{args.base_port}"
    friend_server = f"127.0.0.1:{args.base_port + 1}" if args.link else host_server
    copies, links = [], []
    with LocalServer(args.newserv, os.path.join(args.out, "server"), args.base_port):
        try:
            if args.link:
                udp = f"127.0.0.1:{args.base_port + 2}"
                both = ["--key", "two copies", "--delay-ms", str(args.delay_ms), "--loss", str(args.loss)]
                links = [start_link(args.out, "host", "--server", host_server, "--udp", udp, *both),
                         start_link(args.out, "join", "--listen", friend_server, "--udp", "127.0.0.1:0", "--peer", udp, *both)]
            for name, server in ("host", host_server), ("friend", friend_server):
                copies.append(Copy(name, args.out, args.package, server, ticks, args.forest, args.pickups, args.cut))
            started = time.monotonic()
            while any(copy.process.poll() is None for copy in copies):
                time.sleep(0.5)
                if args.cut and links and time.monotonic() - started > CUT / 60:
                    links.pop(0).kill()  # the host's end, with no goodbye, as when its PC loses its network
                    args.cut = False
                    print(f"the link was cut after {time.monotonic() - started:.0f} s", flush=True)
        finally:
            for process in links + [copy.process for copy in copies]:
                if process.poll() is None:
                    process.kill()
    good = True
    for copy in copies:
        text = copy.log()
        lines = re.findall(r"^(?:preburst_(?:online|players|floor|player)|rtr_pickup_check|rtr_online): .*", text, re.M)
        print(f"{copy.name}: exit {copy.process.returncode}")
        for line in lines:
            print("   " + line)
        if (phases := re.search(r"phases ([0-9 ]+) hash", text)):
            print("   phases " + phases.group(1))
        good &= copy.process.returncode == 0
        if args.pickups:
            times = [float(value) for value in re.findall(r"^rtr_pickup: [0-9A-F]+ ([0-9.]+)", text, re.M)]
            good &= len(times) == args.pickups
            if times:
                print(f"   pickups {len(times)}: middle {statistics.median(times):.0f} ms, {min(times):.0f} to "
                      f"{max(times):.0f}  {' '.join(f'{value:.0f}' for value in times)}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
