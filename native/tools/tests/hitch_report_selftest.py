"""Self-test for hitch_report.py's parser: lines in hitch.inc's exact formats (the per-second line and a HOLD dump).
usage: python -I native/tools/tests/hitch_report_selftest.py"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import hitch_report  # noqa: E402

SEC = ("%8.1f s | %2u blocks | holds %u | gen1 lead 2.1 / 4.0 / 6.2 | frame %.1f / %.1f | block 3.1 / 3.8 | "
       "to gen1 0.4 / 0.9 | q 0.50 | late %u | sim 30 ivl 33.3 sd 0.40 min 32.5 max 34.1 off 0 | out sd 0.30 max 33.9 | "
       "shown sd %.2f max %.1f%s | mode%s period %u vb%s")
lines = [
    "hitch recorder (V0.10 TEST 5c, 2026-12-15 holds): header",
    SEC % (10.0, 30, 0, 21.3, 24.0, 0, 0.10, 33.4, "", " hold2", 4, ""),
    SEC % (11.0, 29, 2, 26.0, 38.0, 3, 4.20, 50.1, "", " hold2", 4, ""),
    "HOLD 1 at 11.42 s: count 1234 (real of block 400) 50.1 ms after the real frame before it (period 33.4 ms: "
    "+16.7 ms, 2 refreshes late) | times from the refresh it was due at",
    "  block 399: hook in -1.0 due 0.0 out 0.1 | ...",
    SEC % (12.0, 40, 1, 20.0, 22.0, 1, 1.00, 33.4, " (late timing)", "", 3, " floor"),
    SEC % (30.0, 40, 9, 20.0, 22.0, 9, 1.00, 60.0, "", "", 3, ""),
]
s = hitch_report.parse(lines, 0, 20)
fails = 0


def check(c, what):
    global fails
    if not c:
        fails += 1
        print("FAIL:", what)


check(s["seconds"] == 3, f"3 seconds in range, got {s['seconds']}")
check(s["blocks"] == 99 and s["holds"] == 3, f"blocks 99 / holds 3, got {s['blocks']} / {s['holds']}")
check(abs(s["holds_per_min"] - 60.0) < 1e-6, f"holds/min 60, got {s['holds_per_min']}")
check(s["secs_with_holds"] == 2, "2 seconds with holds")
check(abs(s["late_pct"] - 400.0 / 99) < 1e-6, f"late % 4/99, got {s['late_pct']}")
check(s["shown_max"] == 50.1 and s["shown_max_p50"] == 33.4, f"shown max 50.1 / p50 33.4, got {s['shown_max']} / {s['shown_max_p50']}")
check(s["frame_max"] == 38.0, "frame max 38")
check(s["modes"] == {"hold2 4vb": 2, "3vb floor": 1}, f"modes, got {s['modes']}")
check(s["dumps"] == 1 and s["dump_refreshes_late"] == {2: 1}, f"one dump, 2 refreshes late, got {s['dump_refreshes_late']}")
check(hitch_report.parse(lines, 25, None)["holds"] == 9, "the --from cut")
check(hitch_report.worker_events(["live: adaptive base fallback ENGAGED (floor 4 vb)", "mvfg: x"]) ==
      ["live: adaptive base fallback ENGAGED (floor 4 vb)"], "worker events")
print("PASS" if not fails else f"FAIL ({fails})")
sys.exit(1 if fails else 0)
