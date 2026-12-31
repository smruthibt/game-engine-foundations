#!/usr/bin/env python3
"""Exercise actual ZeroMQ processes; no Python dependencies beyond the stdlib."""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
parser.add_argument("--binary", default="build/game/towerfall")
parser.add_argument("--mode", choices=["all", "client", "hybrid", "peer"], default="all")
parser.add_argument("--combat", action="store_true")
parser.add_argument("--long-round", action="store_true", help="Check survival and networking beyond two minutes without combat")
parser.add_argument("--roster", action="store_true", help="Clients join and leave mid-match (client and hybrid modes)")
parser.add_argument("--render", action="store_true", help="Use SDL dummy windows instead of headless clients")
parser.add_argument("--output", default="/private/tmp/towerfall-network")
args = parser.parse_args()
if args.long_round and (args.combat or args.roster):
    parser.error("--long-round requires the timing scenario")
binary = str(Path(args.binary).resolve())
root = Path(args.output)
root.mkdir(parents=True, exist_ok=True)


@contextmanager
def session(directory, port, common=()):
    """Yields launch(name, flags, seconds), the processes it started and when; stops them all at the end."""
    directory.mkdir(exist_ok=True)
    children = []
    logs = []
    started = {}
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")

    def launch(name, flags, seconds):
        log = open(directory / (name + ".log"), "w")
        logs.append(log)
        command = [binary, "--port", str(port), *common, "--seconds", str(seconds)] + flags
        started[name] = time.monotonic()
        children.append(subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT, env=env))

    try:
        yield launch, children, started
    finally:
        for child in children:
            if child.poll() is None:
                child.terminate()
        for child in children:
            try:
                child.wait(timeout=3)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait()
        for log in logs:
            log.close()


def launch_server(launch, children, mode, seconds):
    launch("server", ["--mode", "server"] + (["--hybrid"] if mode == "hybrid" else []), seconds)
    time.sleep(.4)
    assert children[0].poll() is None, "server failed to start (check local TCP permissions)"


def finish(children, seconds):
    deadline = time.monotonic() + seconds
    while any(p.poll() is None for p in children):
        assert time.monotonic() < deadline, "process shutdown timed out"
        time.sleep(.2)
    assert all(p.returncode == 0 for p in children), "a process failed"


def read_report(directory, name):
    return [json.loads(line) for line in (directory / f"{name}.jsonl").read_text().splitlines()]


def check_combat(processes, starts):
    """Every process must agree on each game decided, or on the one still being fought. Returns how many were decided.

    When a game is decided is up to the bots, and the processes quit one after another at the end, which
    changes the match for those left. So only what happened while all of them were running is compared, less
    the last two seconds, in which some may not have reported a result yet.
    """
    clocked = [[(start + r["elapsed"], r) for r in rows] for rows, start in zip(processes, starts)]
    opened = max(rows[0][0] for rows in clocked) + 2
    closed = min(rows[-1][0] for rows in clocked) - 2
    results = {}
    seen = []
    for rows in clocked:
        # Phase 4 (complete) means the game's one round was decided: by unanimous vote, or by the server.
        shown = [(at, r["round"], (r["resultHash"], tuple(r["scores"]))) for at, r in rows if r["resultHash"] != "0" and r["phase"] == 4]
        for at, number, result in shown:
            results.setdefault(number, set()).add(result)
        seen.append({number: at for at, number, _ in reversed(shown)})  # when each was first shown
    assert all(len(found) == 1 for found in results.values()), "clients/observer recorded different outcomes"
    settled = {number for first in seen for number, at in first.items() if at < closed}
    for number in settled:
        # Players saw every game. The late observer need only have seen those decided once it was running.
        early = min(first[number] for first in seen if number in first) < opened
        assert all(number in first for first in (seen[:-1] if early else seen)), "a process missed a decided game"
    last = [[r for at, r in rows if at < closed][-1] for rows in clocked]
    if not settled:
        # Without a timed hazard, bots need not finish within this test's duration. Deterministic rule
        # tests cover winning and consensus.
        assert all(r["phase"] in (2, 3) and r["tick"] > 4000 for r in last), "unfinished combat stopped progressing"
        probes = {r["probe"] for r in last}
        assert len(probes) == 1 and "0" not in probes, "combat history did not converge"
    return len(settled)


def run(mode, port):
    directory = root / (mode + ("-combat" if args.combat else "-timing"))
    duration = 136 if args.long_round else 48 if args.combat else 14
    with session(directory, port, ["--players", "3"]) as (launch, children, started):
        if mode != "peer":
            launch_server(launch, children, mode, duration + 4)
        for identity, speed in enumerate([.5, 1, 2]):
            flags = ["--mode", mode, "--bot", "--report", str(directory / f"p{identity}.jsonl")]
            if not args.render:
                flags += ["--headless"]
            if mode == "peer":
                flags += ["--id", str(identity)]
            if not args.combat:
                flags += ["--passive", "--scale", str(speed)]
                if identity == 0:
                    flags += ["--pause-at", "8"]
            if args.render and identity == 0:
                flags += ["--capture", str(directory / "arena.bmp"), "--capture-at", "130" if args.long_round else "6", "--telemetry"]
            launch(f"p{identity}", flags, duration)
            time.sleep(.3)
        time.sleep(4)
        assert all(p.poll() is None for p in children), "a process exited early"
        observer_flags = ["--mode", mode, "--spectator", "--headless", "--report", str(directory / "observer.jsonl")]
        if mode == "peer":
            observer_flags += ["--id", "3"]
        launch("observer", observer_flags, duration - 6)
        finish(children, duration + 8)
        for path in directory.glob("*.log"):
            assert "ThreadSanitizer" not in path.read_text(), f"thread sanitizer diagnostic in {path}"
        reports = [read_report(directory, f"p{i}") for i in range(3)]
        observer = read_report(directory, "observer")
        assert all(len(rows) > 10 for rows in reports), "missing client reports: inspect logs"
        assert len(observer) > 5, "late observer did not synchronize"
        assert all(any(r["connected"] and r["phase"] >= 2 for r in rows) for rows in reports), "game did not start"
        if args.combat:
            for rows in reports:
                # Archers fought. Whether an arrow lands is up to the bots' aim; that
                # a hit eliminates is checked deterministically by the rule tests.
                assert max(r["shots"] for r in rows) > 0, "no arrow was fired"
            decided = check_combat(reports + [observer], [started[f"p{i}"] for i in range(3)] + [started["observer"]])
            what = f"{decided} agreed result hashes/scores" if decided else "ongoing combat without a forced timeout, common replay hash"
            print(mode, f"PASS: {what}, late reconstruction", flush=True)
        else:
            if args.long_round:
                for rows in reports:
                    late = [r for r in rows if 125 < r["elapsed"] < 130]
                    assert late and all(r["alive"] and r["phase"] == 2 and r["round"] == 0 for r in late), "a timed hazard ended the round"
                    assert late[-1]["tick"] > 12000 and late[-1]["tick"] > late[0]["tick"], "long round stopped advancing"
            probes = []
            rates = []
            for rows in reports + [observer]:
                steady = [r for r in rows if r["probe"] != "0"]
                assert steady, "missing historical hash"
                probes.append(steady[-1]["probe"])
            assert len(set(probes)) == 1, f"historical replay differs: {probes}"
            for rows, expected in zip(reports, [15, 30, 60]):
                rates.append(statistics.median(r["tx"] for r in rows if 4 < r["elapsed"] < 7.5))
                assert abs(rates[-1] - expected) <= 5, f"expected {expected} updates/s, got {rates[-1]}"
                assert rows[-1]["workers"] > rows[2]["workers"] and rows[-1]["loops"] > rows[2]["loops"], "both loops must progress"
            if mode in ("client", "hybrid"):
                # With a server, commands travel only inside the scheduled state
                # messages; the one exception is the single message a pause sends.
                assert all(rows[-1]["batched"] > 0 for rows in reports), "commands did not travel in scheduled messages"
                assert reports[0][-1]["flushes"] == 1, f"expected one pause message, got {reports[0][-1]['flushes']}"
                assert all(rows[-1]["flushes"] == 0 for rows in reports[1:]), "an unpaused client sent outside its schedule"
            paused = [r for r in reports[0] if r["elapsed"] > 10]
            assert len({r["personal"] for r in paused}) == 1, "personal timeline did not freeze"
            assert len({(r["x"], r["y"], r["playerTime"]) for r in paused}) == 1, "paused player moved"
            assert all(r["tx"] == 0 for r in paused), "paused client kept scheduled updates running"
            assert paused[-1]["tick"] > paused[0]["tick"] + 100, "world stopped with paused client"
            for rows in reports[1:]:
                assert rows[-1]["playerTime"] > rows[-5]["playerTime"], "other player slowed/stopped"
            if mode in ("peer", "hybrid"):
                assert all(rows[-1]["rx"] > 100 for rows in reports), "direct player data not received"
            if mode == "peer":
                assert len({rows[-1]["epoch"] for rows in reports + [observer]}) == 1, "shared epoch did not converge"
            print(mode, f"PASS: state rates {rates}, pause isolation, three processes, late observer, common replay hash {probes[0]}", flush=True)


def roster(mode, port):
    """Section 2: clients start and quit at any time, and nobody waits for anybody."""
    directory = root / (mode + "-roster")
    with session(directory, port) as (launch, children, _):
        def client(name, seconds):
            launch(name, ["--mode", mode, "--bot", "--headless", "--report", str(directory / f"{name}.jsonl")], seconds)

        launch_server(launch, children, mode, 62)
        client("first", 58)   # alone for the first eight seconds
        time.sleep(8)
        client("second", 46)  # joins mid-match
        time.sleep(6)
        client("third", 8)    # joins, then quits at about 22 s
        time.sleep(16)
        client("fourth", 20)  # starts later and takes the freed archer
        finish(children, 40)
        first, second, third, fourth = (read_report(directory, n) for n in ("first", "second", "third", "fourth"))
        alone = [r for r in first if r["elapsed"] < 7 and r["phase"] == 2]
        assert alone and all(sum(r["archers"]) == 1 for r in alone), "a lone client could not start playing"
        assert len({(r["x"], r["y"]) for r in alone}) > 1, "the lone archer never moved"
        assert max(sum(r["archers"]) for r in first) >= 3, "three archers never shared the arena"
        for late in (second, third, fourth):
            assert any(r["id"] >= 0 and r["archers"][r["id"]] for r in late), "a late client got no archer"
        left = max(r["elapsed"] for r in third) + 14  # "third" started 14 s after "first"
        # A decided game keeps its archers on the winner screen; the next one starts without the departed.
        after = [r for r in first if left + 2 < r["elapsed"] < left + 7 and r["phase"] in (1, 2)]
        assert after and all(sum(r["archers"]) == 2 for r in after), "a departed client's archer stayed in the arena"
        assert any(r["commits"] for r in first if r["elapsed"] < 8), "the lone archer's game was never decided"
        # How soon the bots finish later games varies, so check that play goes on rather than that one ends.
        before = [r for r in first if r["elapsed"] < left][-1]
        assert first[-1]["round"] > before["round"] or first[-1]["tick"] > before["tick"] + 1500, "play stopped after a client left"
        print(mode, f"PASS: lone start, late joins, departure, {first[-1]['commits']} games decided", flush=True)


# Each mode has its own ports, so different modes can be tested at the same time.
ports = {"client": 0, "hybrid": 100, "peer": 200}
for mode in ports if args.mode == "all" else [args.mode]:
    if not args.roster:
        run(mode, 23400 + ports[mode] + (1000 if args.combat else 0))
    elif mode != "peer":
        roster(mode, 25400 + ports[mode])
print("Reports:", root)
