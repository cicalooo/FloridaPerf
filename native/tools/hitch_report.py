"""Summarise the hitch recorder (native/m3b3/hitch.inc) for an A/B run: holds, real frames on screen, game lateness,
and the module's own mode changes, from /data/ps5-fg/logs over FTP (read-only) or from local copies.
The recorder runs while Tuning > Frame time graph is on (or /data/ps5-fg/switches/fliptimes).

usage: python -I hitch_report.py [--from S] [--to S] [--host <console-ip>] [--port 2121] [--hitches FILE] [--worker FILE]
  --from / --to: seconds on the recorder's clock (the first column), to cut one run out of a session
"""
import argparse
import ftplib
import io
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # localcfg is next to this script (-I leaves it off sys.path)
import localcfg  # noqa: E402 - console address: env PS5_HOST or native/tools/local.json (not in git)

SEC = re.compile(
    r"^\s*(?P<t>[\d.]+) s \|\s*(?P<blocks>\d+) blocks \| holds (?P<holds>\d+) \|.*?"
    r"\| frame (?P<fr>[\d.]+) / (?P<frmax>[\d.]+) \| block (?P<bl>[\d.]+) / (?P<blmax>[\d.]+) \|.*?"
    r"\| late (?P<late>\d+) \|.*?\| shown sd (?P<ssd>[\d.]+) max (?P<smax>[\d.]+)(?P<rest>.*)$")
HOLD = re.compile(r"^HOLD \d+ at (?P<t>[\d.]+) s: .*?(?P<late>[+-][\d.]+) ms, (?P<refr>\d+) refreshes late")
MODE = re.compile(r"\| mode(?P<hold2> hold2)? period (?P<vb>\d+) vb(?P<floor> floor)?")


def pct(v, p):
    if not v:
        return 0.0
    v = sorted(v)
    return v[min(len(v) - 1, int(round(p / 100.0 * (len(v) - 1))))]


def parse(hitch_lines, t0=None, t1=None):
    """the per-second lines and HOLD dumps between t0 and t1 (seconds) -> a summary dict"""
    secs, holds_t, refr = [], [], {}
    for l in hitch_lines:
        m = SEC.match(l)
        if m:
            t = float(m["t"])
            if (t0 is None or t >= t0) and (t1 is None or t <= t1):
                md = MODE.search(m["rest"])
                secs.append({"t": t, "blocks": int(m["blocks"]), "holds": int(m["holds"]), "late": int(m["late"]),
                             "fr": float(m["fr"]), "frmax": float(m["frmax"]), "bl": float(m["bl"]),
                             "blmax": float(m["blmax"]), "ssd": float(m["ssd"]), "smax": float(m["smax"]),
                             "mode": (("hold2 " if md["hold2"] else "") + md["vb"] + "vb" + (" floor" if md["floor"] else ""))
                             if md else "?"})
            continue
        m = HOLD.match(l)
        if m and (t0 is None or float(m["t"]) >= t0) and (t1 is None or float(m["t"]) <= t1):
            holds_t.append(float(m["t"]))
            refr[int(m["refr"])] = refr.get(int(m["refr"]), 0) + 1
    n = len(secs)
    blocks = sum(s["blocks"] for s in secs)
    holds = sum(s["holds"] for s in secs)
    modes = {}
    for s in secs:
        modes[s["mode"]] = modes.get(s["mode"], 0) + 1
    return {
        "seconds": n, "blocks": blocks, "holds": holds, "holds_per_min": holds * 60.0 / n if n else 0.0,
        "secs_with_holds": sum(1 for s in secs if s["holds"]),
        "late_pct": 100.0 * sum(s["late"] for s in secs) / blocks if blocks else 0.0,
        "shown_max_p50": pct([s["smax"] for s in secs], 50), "shown_max_p95": pct([s["smax"] for s in secs], 95),
        "shown_max": max((s["smax"] for s in secs), default=0.0),
        "shown_sd_avg": sum(s["ssd"] for s in secs) / n if n else 0.0,
        "frame_avg": sum(s["fr"] for s in secs) / n if n else 0.0, "frame_max": max((s["frmax"] for s in secs), default=0.0),
        "block_avg": sum(s["bl"] for s in secs) / n if n else 0.0, "block_max": max((s["blmax"] for s in secs), default=0.0),
        "modes": modes, "dumps": len(holds_t), "dump_refreshes_late": dict(sorted(refr.items())),
    }


def worker_events(lines):
    """the module's own pacing changes: adaptive fallback, the 30 -> 60 hold, Mode changes"""
    keys = ("adaptive base fallback", "30 -> 60 at 120 Hz", "Mode changed", "frame step")
    return [l for l in lines if l.startswith("live:") or any(k in l for k in keys)]


def fetch(host, name, port=2121):
    f = ftplib.FTP()
    f.connect(host, port, timeout=30)
    f.login()
    f.set_pasv(True)
    buf = io.BytesIO()
    try:
        f.retrbinary("RETR /data/ps5-fg/logs/" + name, buf.write)
    finally:
        f.quit()
    return buf.getvalue().decode("utf-8", "replace").splitlines()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--from", dest="t0", type=float)
    ap.add_argument("--to", dest="t1", type=float)
    ap.add_argument("--host")
    ap.add_argument("--port", type=int, default=2121, help="the FTP server's port (default 2121)")
    ap.add_argument("--hitches", help="a local copy of ps5-fg-hitches.txt (no FTP)")
    ap.add_argument("--worker", help="a local copy of ps5-worker.txt (no FTP)")
    a = ap.parse_args()
    if a.hitches:
        hl = open(a.hitches, encoding="utf-8", errors="replace").read().splitlines()
        wl = open(a.worker, encoding="utf-8", errors="replace").read().splitlines() if a.worker else []
    else:
        host = localcfg.require_host(a.host)
        hl, wl = fetch(host, "ps5-fg-hitches.txt", a.port), fetch(host, "ps5-worker.txt", a.port)
    s = parse(hl, a.t0, a.t1)
    if not s["seconds"]:
        sys.exit("no per-second lines in that range: is Tuning > Frame time graph on, and frame generation running?")
    print(f"{s['seconds']} s, {s['blocks']} blocks | holds {s['holds']} ({s['holds_per_min']:.1f}/min, "
          f"{s['secs_with_holds']} s with holds) | late {s['late_pct']:.1f} % of frames")
    print(f"real frames on screen: per-second max p50 {s['shown_max_p50']:.1f} p95 {s['shown_max_p95']:.1f} "
          f"max {s['shown_max']:.1f} ms, sd avg {s['shown_sd_avg']:.2f}")
    print(f"frame (released -> done) avg {s['frame_avg']:.1f} max {s['frame_max']:.1f} ms | "
          f"block avg {s['block_avg']:.1f} max {s['block_max']:.1f} ms")
    print(f"modes (seconds): {s['modes']} | hold dumps {s['dumps']}, refreshes late: {s['dump_refreshes_late']}")
    ev = worker_events(wl)
    if ev:
        print(f"module events ({len(ev)}, last 12):")
        for l in ev[-12:]:
            print("  " + l[:160])


if __name__ == "__main__":
    main()
