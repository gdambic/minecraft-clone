"""
analyze_perf_session.py
=======================

Analiza snimke performansi igre (Docs/PLAN_PerfRecorder.md). Snimka nastaje sama dok
se igra (voxel.perf.record 1) i zapise se na kraju igre u Saved/PerfSessions.

    python Scripts/analyze_perf_session.py              # zadnja snimka
    python Scripts/analyze_perf_session.py <frames.csv>

Ispise: FPS i trajanje frameova, sto ogranicava frame (game thread, render thread, GPU),
razdoblja niskog FPS-a s polozajem, pogledom i stanjem svijeta, najgore trzaje s
dogadajima oko njih i FPS po broju draw callova, visini, nagibu pogleda i kretanju.
"""

import csv
import glob
import os
import sys

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SESSIONS = os.path.join(PROJECT_DIR, "Saved", "PerfSessions")
LOW_FPS = 40.0


def load(path):
    with open(path, newline="", encoding="utf-8") as handle:
        rows = list(csv.DictReader(handle))
    frames = [{k: float(v) for k, v in row.items()} for row in rows]
    events = []
    events_path = path.replace("_frames.csv", "_events.csv")
    if os.path.isfile(events_path):
        with open(events_path, newline="", encoding="utf-8") as handle:
            events = [dict(row, time=float(row["time"])) for row in csv.DictReader(handle)]
    return frames, events


def pct(values, p):
    ordered = sorted(values)
    return ordered[min(int(p * len(ordered)), len(ordered) - 1)] if ordered else 0.0


def avg(rows, key):
    return sum(r[key] for r in rows) / len(rows) if rows else 0.0


def bound(frame):
    parts = {"game": frame["game_ms"], "render": frame["render_ms"], "gpu": frame["gpu_ms"]}
    return max(parts, key=parts.get)


def describe(rows):
    flags = [name for name in ("flying", "falling", "swimming", "underwater", "mining") if avg(rows, name) > 0.5]
    return ("poz ({:.0f},{:.0f},{:.0f}) yaw {:.0f} pitch {:.0f} brzina {:.0f} {}\n"
            "      game {:.1f} render {:.1f} rhi {:.1f} gpu {:.1f} ms | draw {:.0f} prim {:.0f}k | instanci {:.0f}k\n"
            "      svijet {:.2f} ms (vizuali {:.2f}, streaming {:.2f}, tickovi {:.2f}, svjetlo {:.2f}, cestice {:.2f}, voda {:.2f})\n"
            "      chunkova izgradeno {:.0f}, podzemlja {:.0f}, ceka vizual {:.0f}, generira se {:.0f}, stvorenja {:.0f}, dropova {:.0f}").format(
        avg(rows, "x"), avg(rows, "y"), avg(rows, "z"), avg(rows, "yaw"), avg(rows, "pitch"), avg(rows, "speed"),
        ",".join(flags) or "-", avg(rows, "game_ms"), avg(rows, "render_ms"), avg(rows, "rhi_ms"), avg(rows, "gpu_ms"),
        avg(rows, "draw_calls"), avg(rows, "primitives") / 1000, avg(rows, "instances") / 1000,
        avg(rows, "world_tick_ms"), avg(rows, "visuals_ms"), avg(rows, "streaming_ms"), avg(rows, "block_ticks_ms"),
        avg(rows, "light_ms"), avg(rows, "particles_ms"), avg(rows, "water_ms"),
        sum(r["chunks_applied"] for r in rows), sum(r["deep_built"] for r in rows), avg(rows, "chunks_awaiting_visuals"),
        avg(rows, "chunks_generating"), avg(rows, "creatures"), avg(rows, "drops"))


def bucket_table(title, frames, key, edges):
    print("\n" + title)
    for low, high in zip(edges, edges[1:]):
        rows = [f for f in frames if low <= f[key] < high]
        if rows:
            ms = avg(rows, "delta_ms")
            print("  {:>8} .. {:<8} {:6d} frameova  {:5.1f} FPS  game {:5.1f} render {:5.1f} gpu {:5.1f}".format(
                low, high, len(rows), 1000 / ms if ms else 0, avg(rows, "game_ms"), avg(rows, "render_ms"), avg(rows, "gpu_ms")))


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else max(glob.glob(os.path.join(SESSIONS, "*_frames.csv")), key=os.path.getmtime)
    frames, events = load(path)
    frames = [f for f in frames if f["time"] > 5.0] or frames   # prvih 5 s je ucitavanje svijeta
    deltas = [f["delta_ms"] for f in frames]
    duration = frames[-1]["time"] - frames[0]["time"]
    print("Snimka: {}\n{:.0f} s, {} frameova, prosjek {:.1f} FPS".format(path, duration, len(frames), len(frames) / max(duration, 1e-6)))
    print("Frame ms: p50 {:.1f}  p90 {:.1f}  p99 {:.1f}  max {:.1f};  sporijih od 33 ms {:.1f} %, od 50 ms {:.1f} %".format(
        pct(deltas, .5), pct(deltas, .9), pct(deltas, .99), max(deltas),
        100 * sum(d > 33.3 for d in deltas) / len(deltas), 100 * sum(d > 50 for d in deltas) / len(deltas)))
    slow = [f for f in frames if f["delta_ms"] > 25]
    counts = {}
    for f in slow:
        counts[bound(f)] = counts.get(bound(f), 0) + 1
    print("Ogranicava sporiji frame (>25 ms): " + ", ".join("{} {}".format(k, v) for k, v in sorted(counts.items(), key=lambda p: -p[1])))
    print("Prosjek svih: " + describe(frames))

    # Razdoblja niskog FPS-a: prozori od 1 s s prosjekom ispod LOW_FPS, spojeni
    windows = []
    start = 0
    for end in range(len(frames)):
        while frames[end]["time"] - frames[start]["time"] > 1.0:
            start += 1
        span = frames[end]["time"] - frames[start]["time"]
        if span > 0.5 and (end - start) / span < LOW_FPS:
            if windows and frames[start]["time"] <= windows[-1][1] + 0.5:
                windows[-1][1] = frames[end]["time"]
            else:
                windows.append([frames[start]["time"], frames[end]["time"]])
    print("\nRazdoblja ispod {:.0f} FPS: {} (ukupno {:.0f} s)".format(LOW_FPS, len(windows), sum(b - a for a, b in windows)))
    for a, b in sorted(windows, key=lambda w: w[0] - w[1])[:15]:
        rows = [f for f in frames if a <= f["time"] <= b]
        kinds = {}
        for e in events:
            if a <= e["time"] <= b:
                kinds[e["kind"]] = kinds.get(e["kind"], 0) + 1
        print("  {:7.1f}-{:7.1f} s ({:.1f} s) {:.0f} FPS, ogranicava {}: {}\n      dogadaji: {}".format(
            a, b, b - a, len(rows) / max(b - a, 1e-6), max(("game", "render", "gpu"), key=lambda k: avg(rows, k + "_ms")),
            describe(rows), ", ".join("{} {}".format(k, v) for k, v in kinds.items()) or "-"))

    print("\nNajgori trzaji:")
    for f in sorted(frames, key=lambda f: -f["delta_ms"])[:10]:
        near = [e for e in events if abs(e["time"] - f["time"]) < 0.15 and e["kind"] != "vizual"]
        built = [e for e in events if abs(e["time"] - f["time"]) < 0.05 and e["kind"] == "vizual"]
        print("  t {:7.2f} {:6.1f} ms (game {:.1f} render {:.1f} gpu {:.1f}) svijet {:.1f} ms vizuali {:.1f} streaming {:.1f}; {}{}".format(
            f["time"], f["delta_ms"], f["game_ms"], f["render_ms"], f["gpu_ms"], f["world_tick_ms"], f["visuals_ms"],
            f["streaming_ms"], "; ".join(e["kind"] + " " + e["detail"] for e in near[:4]),
            (" | vizual: " + "; ".join(e["detail"] for e in built[:3])) if built else ""))

    bucket_table("FPS po broju draw callova:", frames, "draw_calls", [0, 500, 1000, 2000, 3000, 4000, 6000, 10000, 100000])
    bucket_table("FPS po visini igraca (Z u blokovima):", frames, "z", [-200, -60, -20, 0, 20, 40, 80, 400])
    bucket_table("FPS po nagibu pogleda (pitch, + gore):", frames, "pitch", [-91, -45, -15, 15, 45, 91])
    bucket_table("FPS po brzini (UU/s):", frames, "speed", [0, 1, 500, 1200, 2500, 100000])
    bucket_table("FPS po broju instanci:", frames, "instances", [0, 50000, 100000, 200000, 300000, 500000, 10000000])


if __name__ == "__main__":
    main()
