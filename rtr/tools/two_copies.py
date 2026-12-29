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
ATTACKS_FROM = FRIEND_AT_COUNTER + 2000  # both are on their way to the Forest
AFTER_CUT = 3000  # what follows it: up to 15 s until the link's other end knows, and the game's own message


def script(friend, cut, attacks, shots):
    events = presses.events_1p_create_to_lobby()
    if shots:
        events += presses.tap(3140, 0, "dpad-down")  # RANGER, who starts with a handgun
    if friend:
        events += presses.events_lobby_join_room_a(FRIEND_AT_COUNTER)
    else:
        events += presses.events_lobby_create_room_a(IN_LOBBY)
    if cut and friend:
        for at in range(CUT + 1300, CUT + AFTER_CUT - 300, 300):
            events += presses.tap(at, 0, "start")
    for at in range(ATTACKS_FROM, ATTACKS_FROM + (attacks * 60 + 1800 if attacks else 0), 50):
        events += presses.tap(at, 0, "south")  # A
    return presses.render_script([], events)


class Copy:
    def __init__(self, name, out, package, server, ticks, forest, pickups, cut, extra, attacks=0, shots=False):
        self.name, self.log_path = name, os.path.join(out, name + ".log")
        presses_path = os.path.join(out, name + ".txt")
        with open(presses_path, "w", encoding="utf-8") as file:
            file.write(script(name == "friend", cut, attacks, shots))
        user = os.path.join(out, name)
        os.makedirs(user)
        command = [os.environ.get("RTR_GAME", os.path.join(REPO, "build", "preburst_port.exe")), "--package", package, "--headless", "--network",
                   "--user-dir", user, "--ticks", str(ticks), "--input-script", presses_path, "--set",
                   "port.online.server=" + server]
        command += extra
        if pickups:
            command += ["--rtr-pickup-check", f"{pickups}:{1 if forest else 0}"]
        with open(self.log_path, "w", encoding="utf-8") as log:
            self.process = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                            env=dict(os.environ, SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy"))

    def log(self):
        with open(self.log_path, encoding="utf-8", errors="replace") as file:
            return file.read()


def compare_enemies(logs):
    """How far apart the same enemy stands in the two copies at the same moment, and whether both see the same target.
    The first two seconds of each enemy are left out: the second copy has not heard of it yet."""
    seen = []
    for text in logs:
        rows = {}
        for ms, enemy, x, z, target, kind in re.findall(
                r"^rtr_enemy: (\d+) (\w+) (\S+) \S+ (\S+) target (-?\d+) leader -?\d+ (.*?)\s*$", text, re.M):
            rows.setdefault((kind, enemy), []).append((int(ms), float(x), float(z), int(target)))
        seen.append(rows)
    gaps, same = {}, 0
    for key, friends in seen[1].items():
        hosts = seen[0].get(key, [])
        for ms, x, z, target in friends:
            # The host's place at that very moment, between its two prints around it.
            after = next((i for i, row in enumerate(hosts) if row[0] >= ms), 0)
            if after == 0 or hosts[after][0] - hosts[after - 1][0] > 400 or \
                    ms < max(friends[0][0], hosts[0][0]) + 2000:
                continue
            a, b = hosts[after - 1], hosts[after]
            part = (ms - a[0]) / max(1, b[0] - a[0])
            there = [a[i] + (b[i] - a[i]) * part for i in (1, 2)]
            gaps.setdefault(key[0], []).append(((there[0] - x) ** 2 + (there[1] - z) ** 2) ** 0.5)
            same += target in (a[3], b[3])
    if not gaps:
        print("enemies: nothing to compare")
        return False

    def show(name, values):
        values = sorted(values)
        most = values[len(values) * 95 // 100]
        print(f"enemies: {name}: compared {len(values)} times, apart: middle {values[len(values) // 2]:.1f}, "
              f"95 of 100 under {most:.1f}, most {values[-1]:.1f}")
        return most
    for kind, values in sorted(gaps.items()):
        show(kind, values)
    every = [value for values in gaps.values() for value in values]
    most = show("all", every)
    print(f"enemies: same target {100 * same // len(every)}%")
    return most < 15


STANDS = {0, 4, 5, 11, 16}  # a wolf's moves on the spot: resting, asleep, up, howling


def compare_moves(logs):
    """Whether each enemy is there in both copies and does the same in both, and how often a wolf slides: goes somewhere
    in a move on the spot."""
    seen = []
    for text in logs:
        moves = {(ms, enemy): int(move) for ms, enemy, move in
                 re.findall(r"^rtr_anim: (\d+) (\w+) (-?\d+)", text, re.M)}
        rows = {}
        for ms, enemy, x, z, kind in re.findall(
                r"^rtr_enemy: (\d+) (\w+) (\S+) \S+ (\S+) target -?\d+ leader -?\d+ (.*?)\s*$", text, re.M):
            if (ms, enemy) in moves:
                rows.setdefault((kind, enemy), []).append((int(ms), float(x), float(z), moves[ms, enemy]))
        seen.append(rows)
    ends = [max((row[-1][0] for row in rows.values()), default=0) for rows in seen]
    alone = 0
    for key in set(seen[0]) & set(seen[1]):
        last = [rows[key][-1][0] for rows in seen]
        gone = last.index(min(last))
        if last[1 - gone] > last[gone] + 3000 and ends[gone] > last[gone] + 3000:
            alone += 1
            print(f"there: {key[0]} {key[1]} is gone in the {('host', 'friend')[gone]}'s copy "
                  f"{(last[1 - gone] - last[gone]) / 1000:.0f} s before the other's")
    print(f"there: {alone} of {len(set(seen[0]) & set(seen[1]))} enemies left in one copy only")
    same, slides = {}, []
    for (kind, enemy), friends in seen[1].items():
        hosts = seen[0].get((kind, enemy), [])
        for ms, _, _, move in friends:
            after = next((i for i, row in enumerate(hosts) if row[0] >= ms), 0)
            if after and hosts[after][0] - hosts[after - 1][0] <= 400 and ms > max(friends[0][0], hosts[0][0]) + 2000:
                same.setdefault(kind, []).append(move in (hosts[after - 1][3], hosts[after][3]))
    for kind, values in sorted(same.items()):
        print(f"moves: {kind}: the same in both {100 * sum(values) // len(values)}% of {len(values)}")
    for rows in seen:
        went = slid = 0
        for (kind, _), places in rows.items():
            if "Wolf" not in kind:
                continue
            for a, b in zip(places, places[1:]):
                if 1.5 < ((a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2) ** 0.5 < 60 and b[0] - a[0] < 400:
                    went += 1
                    slid += a[3] in STANDS and b[3] in STANDS
        slides.append(f"{slid} of {went}")
    print(f"slides: wolves in a move on the spot: host {slides[0]}, friend {slides[1]}")
    return alone == 0


def compare_attacks(logs):
    """Whether each attack of an enemy was made in both copies, and whether both saw the same result of a player's."""
    strikes, known = [], []
    for text in logs:
        first = {}
        for ms, enemy in re.findall(r"^rtr_enemy: (\d+) (\w+)", text, re.M):
            first.setdefault(enemy, int(ms))
        known.append(first)
        rows = re.findall(r"^rtr_strike: (\d+) (\w+) (\d+) action (\d+) (\w+) (.*?)\s*$", text, re.M)
        strikes.append({(row[1], row[2], row[4]): (int(row[0]), row[3], row[5]) for row in rows})
    made, kinds = [], {}
    for mine, other, there_from in ((*strikes, known[1]), (*strikes[::-1], known[0])):
        for (enemy, number, part), (ms, action, kind) in mine.items():
            # A copy that comes later has not got the enemy before then.
            if part != "leads" or ms < there_from.get(enemy, ms) + 1000:
                continue
            there = other.get((enemy, number, "follows"))
            good = there is not None and there[1] == action
            kinds.setdefault(kind, []).append(good)
            if good:
                made.append(there[0] - ms)
    for kind, rows in sorted(kinds.items()):
        print(f"attacks: {kind}: {sum(rows)} of {len(rows)} the same in both")
    if made:
        made.sort()
        print(f"attacks: later by {made[len(made) // 2]} ms in the middle, {made[-1]} at most")
    hits = []
    for text in logs:
        rows = {}
        for attack, enemy, result in re.findall(r"^rtr_hit: (\d+ \d+) (\w+) (-?\d+)", text, re.M):
            rows.setdefault((attack, enemy), []).append(int(result))
        hits.append(rows)
    both = [key for key in hits[0] if key in hits[1]]
    same = sum(hits[0][key] == hits[1][key] for key in both)
    print(f"hits: {same} of {len(both)} the same in both, {sum(-1 in hits[0][key] for key in both)} of them misses; "
          f"{len(set(hits[0]) ^ set(hits[1]))} seen by one copy only")
    return bool(both) and same >= 0.95 * len(both)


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
    parser.add_argument("--enemies", type=int, default=0, help="compare enemies for so many seconds, 20 for each group")
    parser.add_argument("--hits", action="store_true", help="with --enemies: the players stand by the enemies and strike")
    parser.add_argument("--shots", type=int, default=0, help="as --hits, with handguns and from so far away (10 or more)")
    parser.add_argument("--flight", action="store_true", help="with --enemies: only the host's copy says a Rappy flees")
    parser.add_argument("--floor", type=int, default=1, help="where: Forest 1 or 2")
    parser.add_argument("--enemies-off", action="store_true", help="each copy moves them by itself, as in the original")
    parser.add_argument("--ticks", type=int)
    args = parser.parse_args()
    if args.forest and not args.pickups:
        parser.error("--forest goes with --pickups")
    os.makedirs(args.out)
    retraces = FRIEND_AT_COUNTER + (CUT + AFTER_CUT - FRIEND_AT_COUNTER if args.cut else 2400 if args.forest else 1400)
    ticks = args.ticks or retraces // 2 + args.pickups * 180 + (args.enemies * 30 + 900 if args.enemies else 0)
    extra = ["--rtr-enemy-check", f"{args.enemies * 30}:{args.floor}:{2 if args.flight else args.shots if args.shots else int(args.hits)}"] if args.enemies else []
    extra += ["--rtr-enemies-off"] if args.enemies_off else []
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
                copies.append(Copy(name, args.out, args.package, server, ticks, args.forest, args.pickups, args.cut, extra,
                                   args.enemies, args.shots))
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
    if args.enemies:
        logs = [copy.log() for copy in copies]
        good &= compare_enemies(logs)
        good &= compare_moves(logs)
        good &= compare_attacks(logs)
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
