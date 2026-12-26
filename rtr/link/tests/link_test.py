# SPDX-License-Identifier: GPL-3.0-or-later
"""rtr-link end to end: both programs on 127.0.0.1, with an echo server in the game server's place.

    python -m pytest rtr/link/tests/link_test.py -q      (after the build; RTR_LINK names another program)
"""
import os
import re
import socket
import struct
import subprocess
import threading
import time

import pytest

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
PROGRAM = os.environ.get("RTR_LINK", os.path.join(REPO, "build", "rtr-link.exe"))
MEGABYTE = bytes(os.urandom(1 << 20))


class Echo:
    """A server that sends back what it gets, and counts its connections."""

    def __init__(self):
        self.socket = socket.create_server(("127.0.0.1", 0))
        self.address = "127.0.0.1:%d" % self.socket.getsockname()[1]
        self.connections = 0
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        while True:
            try:
                connection, _ = self.socket.accept()
            except OSError:
                return
            self.connections += 1
            threading.Thread(target=self.serve, args=(connection,), daemon=True).start()

    @staticmethod
    def serve(connection):
        with connection:
            try:
                while data := connection.recv(65536):
                    connection.sendall(data)
            except OSError:
                pass


class Program:
    def __init__(self, *options):
        self.process = subprocess.Popen([PROGRAM, *options], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, text=True, bufsize=1)
        self.lines = []
        self.news = threading.Condition()
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        for line in self.process.stdout:
            with self.news:
                self.lines.append(line.rstrip())
                self.news.notify_all()

    def wait_for(self, pattern, seconds=10):
        def found():
            return next((m for line in self.lines if (m := re.search(pattern, line))), None)

        with self.news:
            self.news.wait_for(found, seconds)
            return found()

    def type(self, line):
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()

    def kill(self):
        self.process.kill()
        self.process.wait()


class Pair:
    def __init__(self, server, key="one", other=None, options=()):
        self.server, self.options = server, options
        self.host = Program("host", "--server", server, "--udp", "127.0.0.1:0", "--key", key, *options)
        self.udp = self.host.wait_for(r"udp (127\.0\.0\.1:\d+)").group(1)
        self.start_join(other or key)

    def start_join(self, key):
        self.join = Program("join", "--listen", "127.0.0.1:0", "--udp", "127.0.0.1:0", "--key", key, "--peer", self.udp,
                            *self.options)
        host, port = self.join.wait_for(r"listening on (127\.0\.0\.1:\d+)").group(1).split(":")
        self.address = (host, int(port))

    def linked(self, seconds=10):
        return self.join.wait_for(r"^rtr-link: linked", seconds) is not None

    def connect(self):
        connection = socket.create_connection(self.address, timeout=30)
        return connection

    def close(self):
        self.host.kill()
        self.join.kill()


@pytest.fixture
def echo():
    server = Echo()
    yield server
    server.socket.close()


@pytest.fixture
def link(echo):
    pairs = []

    def make(delay=0, loss=0, **more):
        options = ("--delay-ms", str(delay), "--loss", str(loss))
        pairs.append(Pair(more.pop("server", echo.address), options=options, **more))
        return pairs[-1]

    yield make
    for pair in pairs:
        pair.close()


def send(connection, data):
    """data there and back."""
    threading.Thread(target=connection.sendall, args=(data,), daemon=True).start()
    back = bytearray()
    while len(back) < len(data):
        part = connection.recv(65536)
        if not part:
            break
        back += part
    return bytes(back)


def closed(connection, within):
    connection.settimeout(within)
    try:
        return connection.recv(1) == b""
    except (ConnectionResetError, ConnectionAbortedError):
        return True
    except TimeoutError:
        return False


def test_bytes_arrive_whole_and_in_order(link):
    pair = link()
    assert pair.linked()
    with pair.connect() as game:
        assert send(game, MEGABYTE) == MEGABYTE


def test_survives_loss_and_delay(link):
    pair = link(loss=5, delay=60)
    assert pair.linked()
    with pair.connect() as game:
        assert send(game, MEGABYTE) == MEGABYTE


def test_a_small_message_waits_for_one_round_trip_only(link):
    pair = link(delay=40)
    assert pair.linked()
    with pair.connect() as game:
        send(game, b"first")
        times = []
        for _ in range(20):
            start = time.perf_counter()
            assert send(game, b"touch") == b"touch"
            times.append(time.perf_counter() - start)
    assert 0.079 < sorted(times)[10] < 0.095


def test_nothing_is_sent_twice_when_nothing_is_lost(link):
    pair = link(delay=100)
    assert pair.linked()
    with pair.connect() as game:
        for _ in range(5):
            assert send(game, b"touch") == b"touch"
    for program in (pair.host, pair.join):
        closed_line = program.wait_for(r"closed: .* (\d+) messages sent again, (\d+) ms there and back")
        assert int(closed_line.group(1)) == 0
        assert 195 <= int(closed_line.group(2)) <= 230


def test_two_connections_do_not_mix(link, echo):
    pair = link(loss=2, delay=5)
    assert pair.linked()
    parts = [bytes([i]) * 200_000 for i in range(4)]
    games = [pair.connect() for _ in parts]
    back = [None] * len(parts)
    threads = [threading.Thread(target=lambda i=i: back.__setitem__(i, send(games[i], parts[i]))) for i in range(4)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join(60)
    for game in games:
        game.close()
    assert back == parts
    assert echo.connections == 4


def test_a_closed_connection_closes_the_other_end_after_its_last_bytes(link):
    server = socket.create_server(("127.0.0.1", 0))
    pair = link(server="127.0.0.1:%d" % server.getsockname()[1], loss=5, delay=10)
    assert pair.linked()
    game = pair.connect()
    side, _ = server.accept()
    side.sendall(MEGABYTE[:300_000])
    side.close()
    got = bytearray()
    game.settimeout(20)
    while part := game.recv(65536):
        got += part
    assert bytes(got) == MEGABYTE[:300_000]
    server.close()


def test_a_server_that_does_not_answer_closes_the_game_connection(link):
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        nobody = "127.0.0.1:%d" % probe.getsockname()[1]
    pair = link(server=nobody)
    assert pair.linked()
    with pair.connect() as game:
        assert closed(game, 10)


def test_wrong_key_is_refused(link, echo):
    pair = link(key="one", other="two")
    assert not pair.linked(3)
    with pair.connect() as game:
        assert closed(game, 5)
    assert echo.connections == 0
    assert pair.host.wait_for(r"^rtr-link: linked", 0.1) is None


def test_strangers_packets_change_nothing(link):
    pair = link()
    assert pair.linked()
    host, port = pair.udp.split(":")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as stranger, pair.connect() as game:
        for size in (0, 1, 8, 9, 25, 64, 65, 66, 200, 1400):
            for first in b"HD":
                stranger.sendto(bytes([first]) + os.urandom(size), (host, int(port)))
        assert send(game, MEGABYTE[:100_000]) == MEGABYTE[:100_000]


def test_dead_peer_closes_the_game_connection(link):
    pair = link()
    assert pair.linked()
    with pair.connect() as game:
        send(game, b"hello")
        pair.host.kill()
        assert closed(game, 25)


def test_a_friend_who_starts_again_links_again(link):
    pair = link()
    assert pair.linked()
    pair.join.kill()
    pair.start_join("one")
    assert pair.linked()
    with pair.connect() as game:
        assert send(game, b"back") == b"back"


class AddressService(threading.Thread):
    """STUN's one question and answer (RFC 8489): the address the asker is seen at."""

    def __init__(self):
        super().__init__(daemon=True)
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind(("127.0.0.1", 0))
        self.address = "127.0.0.1:%d" % self.socket.getsockname()[1]
        self.seen = []

    def run(self):
        while True:
            try:
                data, (host, port) = self.socket.recvfrom(2048)
            except ConnectionResetError:
                continue
            except OSError:
                return
            kind, length, cookie = struct.unpack(">HHI", data[:8])
            assert (kind, length, cookie, len(data)) == (1, 0, 0x2112A442, 20)
            self.seen.append(port)
            address = struct.unpack(">I", socket.inet_aton(host))[0] ^ cookie
            answer = struct.pack(">HHBBHI", 0x20, 8, 0, 1, port ^ (cookie >> 16), address)
            self.socket.sendto(struct.pack(">HHI", 0x101, len(answer), cookie) + data[8:20] + answer, (host, port))


def test_two_friends_link_by_pasting_each_others_line(echo):
    service = AddressService()
    service.start()
    here = ("--udp", "127.0.0.1:0", "--stun", service.address)
    host = Program("host", "--server", echo.address, *here)
    join = Program("join", "--listen", "127.0.0.1:0", *here)
    try:
        lines = [program.wait_for(r"^(rtr1\S+)$").group(1) for program in (host, join)]
        assert lines[0] != lines[1] and all(len(line) < 80 for line in lines)
        host.type("not a line")
        assert host.wait_for("not a line from rtr-link")
        host.type(lines[0])
        assert host.wait_for("your own line")
        host.type("  " + lines[1] + "  ")
        join.type(lines[0])
        assert join.wait_for(r"^rtr-link: linked") and host.wait_for(r"^rtr-link: linked")
        address, port = join.wait_for(r"listening on (\S+)").group(1).split(":")
        with socket.create_connection((address, int(port)), timeout=20) as game:
            assert send(game, b"together") == b"together"
        assert len(set(service.seen)) == 2
    finally:
        host.kill()
        join.kill()
        service.socket.close()
