#!/usr/bin/env python3
"""Clockwork Dash performance experiments (Milestone 3, Part 1C), run on the game itself.

    python3 game/clockwork_dash/bench_experiments.py --compare encoding
    python3 game/clockwork_dash/bench_experiments.py --compare delta --reps 5 --iterations 100000

It builds an optimized clockwork_dash (build-release/), then, for both sides of
the comparison, runs three experiments on the real race:

    moving    the course + 10, 100, 500 moving platforms   (2 clients)
    static    the course + 10, 100, 500 static ledges      (2 clients)
    clients   1, 2, 4 clients on the unmodified course

The course itself has 9 moving objects (5 platforms, 4 saws) and 13 static
platforms (4 decks, 9 ledges); added objects are built by the course's own code.

One run = a fresh `clockwork_dash bench-server` and its scripted
`bench-client`s. The server times --iterations race ticks after --warmup untimed
ones. Each tick is clockwork::Step at 1/120 s, and every second tick encodes and
publishes the snapshot, exactly as in a real race, minus the 120 Hz sleep.
Every condition runs --reps times, with the two sides alternating run by run so
any drift in the machine's speed affects both alike.

Comparisons (the other setting held at the game's default):

    encoding   --encoding text  vs  --encoding binary   (delta off)
    delta      --delta off      vs  --delta on          (binary)

Output in --out (default results/clockwork/):

    <compare>_runs.csv          every run, every number the server printed, and
                                the clients' means
    <compare>_summary.csv       per condition and side: mean, variance, standard
                                deviation, min and max of the loop time, and the
                                means of the other measurements
    <compare>_<exp>.svg         loop time, mean with one standard deviation
    <compare>_<exp>_bytes.svg   the size of each snapshot
"""
import argparse
import csv
import math
import pathlib
import shlex
import statistics
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "engine" / "tools"))
import net_experiments as shared  # the engine runner's RESULT parsing, CSV writing and SVG charts

GAME = ROOT / "build-release" / "clockwork_dash"

COMPARISONS = {
    "encoding": ("text", ["--encoding", "text"], "binary", ["--encoding", "binary"], ["--delta", "off"]),
    "delta": ("full", ["--delta", "off"], "delta", ["--delta", "on"], ["--encoding", "binary"]),
}

EXPERIMENTS = {
    "moving": ("moving platforms added to the course", "--moving", [10, 100, 500], {"--clients": 2}),
    "static": ("static ledges added to the course", "--static", [10, 100, 500], {"--clients": 2}),
    "clients": ("clients, on the unmodified course", "--clients", [1, 2, 4], {}),
}

CLIENT_KEYS = ("decode_us", "latency_ms", "latency_p95_ms", "snapshots_in", "decoded", "skipped")


def build():
    print("building an optimized clockwork_dash ...", flush=True)
    subprocess.run(["cmake", "-S", str(ROOT), "-B", str(ROOT / "build-release"), "-DCMAKE_BUILD_TYPE=Release"],
                   check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["cmake", "--build", str(ROOT / "build-release"), "--target", "clockwork_dash", "-j", "8"],
                   check=True, stdout=subprocess.DEVNULL)


def run_once(args, port, timeout):
    """One run: a bench server and its clients. Returns the server's RESULT and the clients'."""
    common = args + ["--port-base", str(port)]
    clients = int(common[common.index("--clients") + 1])
    server, procs = None, []
    try:
        server = subprocess.Popen([str(GAME), "bench-server"] + common, stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL, text=True)
        time.sleep(0.3)
        for _ in range(clients):
            procs.append(subprocess.Popen([str(GAME), "bench-client"] + common, stdout=subprocess.PIPE,
                                          stderr=subprocess.DEVNULL, text=True))
        out, _ = server.communicate(timeout=timeout)
        others = []
        for p in procs:
            o, _ = p.communicate(timeout=30)
            others += [shared.parse_result(l) for l in o.splitlines() if l.startswith("RESULT")]
        mine = [shared.parse_result(l) for l in out.splitlines() if l.startswith("RESULT")]
        return (mine[0] if mine else None), others
    except subprocess.TimeoutExpired:
        return None, []
    finally:
        for p in procs + ([server] if server else []):
            if p.poll() is None:
                p.kill()
                p.wait()


def summarize(exp_name, flag, value, side, iterations, mains, others):
    times = [m["seconds"] for m in mains]
    mean = statistics.fmean(times) if times else float("nan")
    var = statistics.variance(times) if len(times) > 1 else 0.0
    sd = math.sqrt(var)
    return {
        "experiment": exp_name, "variable": flag.lstrip("-"), "value": value, "side": side,
        "runs": len(times), "iterations": iterations,
        "mean_s": mean, "variance_s2": var, "stdev_s": sd,
        "cv_percent": 100 * sd / mean if times else float("nan"),
        "min_s": min(times) if times else float("nan"), "max_s": max(times) if times else float("nan"),
        "us_per_iter": mean * 1e6 / iterations if times else float("nan"),
        "objects": shared.mean_of(mains, "objects"),
        "moving_objects": shared.mean_of(mains, "moving_objects"),
        "static_objects": shared.mean_of(mains, "static_objects"),
        "snapshot_bytes": shared.mean_of(mains, "snapshot_bytes"),
        "encode_us": shared.mean_of(mains, "encode_us"),
        "mb_out": shared.mean_of(mains, "mb_out"),
        "upstream_decode_us": shared.mean_of(mains, "decode_us"),
        "respawns": shared.mean_of(mains, "respawns"),
        "client_decode_us": shared.mean_of(others, "decode_us"),
        "client_latency_ms": shared.mean_of(others, "latency_ms"),
        "client_skipped": shared.mean_of(others, "skipped"),
    }


def label(exp_name, value):
    return str(value) if exp_name == "clients" else f"+{value}"


def draw_charts(out_dir, compare, exp_name, rows):
    title, _, values, _ = EXPERIMENTS[exp_name]
    name_a, _, name_b, _, _ = COMPARISONS[compare]
    iterations = int(float(rows[0]["iterations"])) if rows else 0

    def column(side, key, sd_key=None):
        out = []
        for v in values:
            row = next((r for r in rows if r["side"] == side and int(float(r["value"])) == v), None)
            out.append((float(row[key]), float(row[sd_key]) if sd_key else 0.0) if row else (float("nan"), 0.0))
        return out

    categories = [label(exp_name, v) for v in values]
    shared.bar_chart(out_dir / f"{compare}_{exp_name}.svg",
                     f"Clockwork Dash: {iterations:,} server loop iterations, {name_a} vs {name_b}",
                     "seconds (mean, error bar = 1 standard deviation)", categories,
                     [(name_a, column(name_a, "mean_s", "stdev_s")), (name_b, column(name_b, "mean_s", "stdev_s"))],
                     title)
    shared.bar_chart(out_dir / f"{compare}_{exp_name}_bytes.svg",
                     f"Clockwork Dash: size of each snapshot, {name_a} vs {name_b}", "bytes", categories,
                     [(name_a, column(name_a, "snapshot_bytes")), (name_b, column(name_b, "snapshot_bytes"))], title)


def read_csv(path):
    with path.open(newline="") as f:
        return list(csv.DictReader(f))


def merge(out_dir, compare):
    """<compare>_runs.csv and <compare>_summary.csv from every experiment saved so far."""
    for kind in ("runs", "summary"):
        rows = []
        for exp_name in EXPERIMENTS:
            part = out_dir / f"{compare}_{exp_name}_{kind}.csv"
            if part.exists():
                rows += read_csv(part)
        if rows:
            shared.write_csv(out_dir / f"{compare}_{kind}.csv", rows)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--compare", choices=sorted(COMPARISONS), default="encoding")
    ap.add_argument("--experiments", default="moving,static,clients")
    ap.add_argument("--reps", type=int, default=5)
    ap.add_argument("--iterations", type=int, default=100000)
    ap.add_argument("--warmup", type=int, default=500)
    ap.add_argument("--base", default="", help="extra flags for every run, replacing the held setting")
    ap.add_argument("--out", default=str(ROOT / "results" / "clockwork"))
    ap.add_argument("--port-base", type=int, default=9700)
    ap.add_argument("--no-build", action="store_true")
    ap.add_argument("--charts-only", action="store_true", help="redraw the charts from the saved summary CSVs")
    a = ap.parse_args()
    out_dir = pathlib.Path(a.out)
    name_a, flags_a, name_b, flags_b, held = COMPARISONS[a.compare]

    if a.charts_only:
        for exp_name in a.experiments.split(","):
            part = out_dir / f"{a.compare}_{exp_name}_summary.csv"
            if part.exists():
                draw_charts(out_dir, a.compare, exp_name, read_csv(part))
                print(f"redrew {a.compare}_{exp_name}.svg and {a.compare}_{exp_name}_bytes.svg")
        return 0

    if not a.no_build:
        build()
    out_dir.mkdir(parents=True, exist_ok=True)
    base = (shlex.split(a.base) if a.base else held) + ["--iterations", str(a.iterations), "--warmup", str(a.warmup)]
    timeout = 120 + a.iterations / 200
    sides = ((name_a, flags_a), (name_b, flags_b))

    summary, run_index = [], 0
    for exp_name in a.experiments.split(","):
        _, flag, values, fixed = EXPERIMENTS[exp_name]
        exp_runs, exp_summary = [], []
        for value in values:
            cond = {"--clients": 2, "--moving": 0, "--static": 0, **fixed, flag: value}
            mains = {side: [] for side, _ in sides}
            others = {side: [] for side, _ in sides}
            for rep in range(a.reps):
                for side, side_flags in sides:
                    run_index += 1
                    args = base + side_flags + [x for k, v in cond.items() for x in (k, str(v))]
                    port = a.port_base + 10 * (run_index % 10)  # clients use port+100.., clear of these
                    main_result, other_results = run_once(args, port, timeout)
                    if not main_result:
                        print(f"  {exp_name}={value:<4} {side:<7} rep {rep + 1}: FAILED", flush=True)
                        continue
                    mains[side].append(main_result)
                    others[side] += other_results
                    row = {"experiment": exp_name, "variable": flag.lstrip("-"), "value": value, "side": side,
                           "rep": rep + 1, **main_result}
                    for key in CLIENT_KEYS:
                        row["clients_" + key] = shared.mean_of(other_results, key)
                    exp_runs.append(row)
                    print(f"  {exp_name}={value:<4} {side:<7} rep {rep + 1}: {main_result['seconds']:.4f} s "
                          f"({main_result['us_per_iter']:.1f} us/iter, {main_result['snapshot_bytes']:,.0f} B)",
                          flush=True)
            for side, _ in sides:
                exp_summary.append(summarize(exp_name, flag, value, side, a.iterations, mains[side], others[side]))
        draw_charts(out_dir, a.compare, exp_name, exp_summary)
        # Saved as each experiment ends, so a run cut short keeps what it finished.
        shared.write_csv(out_dir / f"{a.compare}_{exp_name}_runs.csv", exp_runs)
        shared.write_csv(out_dir / f"{a.compare}_{exp_name}_summary.csv", exp_summary)
        merge(out_dir, a.compare)
        summary += exp_summary

    print(f"\n{'experiment':<9} {'value':>5}  {'side':<7} {'runs':>4} {'mean s':>9} {'variance':>10} {'stdev s':>8}"
          f" {'us/iter':>8} {'bytes':>8}  {name_a}/{name_b}")
    for i, s in enumerate(summary):
        ratio = ""
        if s["side"] == name_b and i > 0 and summary[i - 1]["mean_s"] == summary[i - 1]["mean_s"]:
            ratio = f"{summary[i - 1]['mean_s'] / s['mean_s']:.2f}x"
        print(f"{s['experiment']:<9} {label(s['experiment'], s['value']):>5}  {s['side']:<7} {s['runs']:>4} "
              f"{s['mean_s']:>9.4f} {s['variance_s2']:>10.2e} {s['stdev_s']:>8.4f} {s['us_per_iter']:>8.1f} "
              f"{s['snapshot_bytes']:>8.0f}  {ratio}")
    print(f"\nwrote {out_dir}/{a.compare}_runs.csv, {a.compare}_summary.csv and the charts")
    return 0 if all(s["runs"] == a.reps for s in summary) else 1


if __name__ == "__main__":
    sys.exit(main())
