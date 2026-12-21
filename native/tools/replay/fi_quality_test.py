"""FSR3 generated frame against the truth, on synthetic scenes (no console, no capture).

Each scene is rendered at three times - real frame A, real frame B, and the true picture half way - with exact motion
vectors and depth, as the game gives them: the shadows are NOT in the motion vectors. replay.cpp runs the module's own
passes (fi_mv_prep, scatter, fi_resolve) on A and B; the result is compared with the truth.

  err    - mean |generated - truth| in the region (0..255 units)
  repeat - of the region's pixels that truly differ from both real frames, the share that shows real frame A's or B's
           pixel instead: the "repeated frame" artifact
  light  - of the road around the own car's shadow, the share whose light (13 px mean, so without the texture) is wrong
           by more than 0.4 of the shadow's depth: lit holes in the shadow, or pieces of it beside it. Two numbers: all
           of it, the bottom 260 rows

run_fi_quality_test.sh builds everything and runs it with --check (exit 1 over a limit); --motion: MOTION's resolve
(mvfg.comp) on the same scenes, against its own limits.
usage: fi_quality_test.py <replay-binary> <spv-dir>[,<spv-dir>...] <work-dir> [--check] [--motion]
"""
import os
import subprocess
import sys

import numpy as np

W, H, RW, RH = 3840, 2160, 1920, 1080
F = 1990.0            # focal length, 4K px
HOR = 930.0           # the horizon's row
CAM = 1.75            # camera height, m
NEAR = 0.05
FAR = 1e5
# what the console sends by default (fsr3.inc): fill_fix, stilltext, shadow_edge, shadow_hold, car_relight, car_road
FLAGS = 0x40000 | 0x8000 | 0x200000 | 0x8000000 | 0x10000000 | 0x20000000
MOTION = "--motion" in sys.argv  # MOTION (mvfg.comp) instead of FSR3, against MOTION_LIMITS


def noise(u, v, seed):
    """value noise, one cell a unit"""
    iu, iv = np.floor(u).astype(np.int64), np.floor(v).astype(np.int64)
    fu, fv = (u - iu).astype(np.float32), (v - iv).astype(np.float32)
    fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)

    def h(a, b):
        x = (a * 73856093) ^ (b * 19349663) ^ (seed * 83492791)
        x = (x ^ (x >> 13)) * 1274126177
        return (((x ^ (x >> 16)) & 0xFFFF) / 65535.0).astype(np.float32)

    return ((h(iu, iv) * (1 - fu) + h(iu + 1, iv) * fu) * (1 - fv) +
            (h(iu, iv + 1) * (1 - fu) + h(iu + 1, iv + 1) * fu) * fv)


def soft(x, lo, hi, w):
    """1 inside lo..hi with edges w wide"""
    return np.clip((x - lo) / w + 0.5, 0, 1) * np.clip((hi - x) / w + 0.5, 0, 1)


class Scene:
    """camz / cars: positions as functions of time. cars: car()'s dicts, z(t) ahead of the camera. dark: how much a car's
    shadow takes off the road; front: how far it reaches towards the camera, m; panel: a HUD panel (x0, y0, x1, y1, 4K px), still on the
    screen, with its UI mask"""

    def __init__(self, camz, cars, trees=True, dark=34.0, front=1.1, panel=None):
        self.camz, self.cars, self.trees, self.dark, self.front, self.panel = camz, cars, trees, dark, front, panel

    def render(self, t, w=W, h=H):
        """rgb (h, w, 3) in 0..255, depth in m, owner (-1 sky, 0 ground, 1.. cars), shadow (0..1 car shadow)"""
        k = W / w
        x = ((np.arange(w, dtype=np.float32) + 0.5) * k - W / 2)[None, :].repeat(h, 0)
        y = ((np.arange(h, dtype=np.float32) + 0.5) * k - HOR)[:, None].repeat(w, 1)
        cz = self.camz(t)
        ground = y > 4.0
        z = np.where(ground, CAM * F / np.maximum(y, 4.0), FAR).astype(np.float32)
        gx, gz = x * z / F, z + cz
        foot = np.maximum(z / F * 1.5, z * z / (CAM * F) * 1.5)  # a pixel's size on the road
        rgb = np.empty((h, w, 3), np.float32)
        v = np.full((h, w), 98.0, np.float32)
        for cell, amp, seed in ((0.06, 16.0, 1), (0.25, 14.0, 2), (1.1, 12.0, 3)):
            a = amp * np.clip(cell / foot - 0.5, 0, 1)
            v += a * (noise(gx / cell, gz / cell, seed) * 2 - 1)
        lane = sum(soft(gx, c - 0.08, c + 0.08, np.maximum(foot, 0.02)) for c in (-1.8, 1.8)) * \
            soft(np.mod(gz, 6.0), 1.0, 4.0, np.maximum(foot, 0.05))
        v = v + lane * 45.0
        if self.trees:
            blot = np.clip((noise(gx / 1.7, gz / 1.7, 9) - 0.62) * 9.0, 0, 1) * np.clip(40.0 / z, 0, 1)
            v = v - 26.0 * blot
        shadow = np.zeros((h, w), np.float32)
        contact = np.zeros((h, w), np.float32)
        for c in self.cars:
            zc = c["z"](t)
            s = soft(gx, c["x0"] - c["sx"][0], c["x1"] + c["sx"][1], 0.10) * soft(z, zc - self.front, zc + 4.6, 0.12)
            shadow = np.maximum(shadow, np.where(ground, s, 0))
            if c["tyres"]:  # darker where each tyre stands
                for a, b in tyre_x(c):
                    s = soft(gx, a - 0.05, b + 0.05, 0.08) * soft(z, zc - 0.10, zc + 0.6, 0.10)
                    contact = np.maximum(contact, np.where(ground, s, 0))
        v = v - self.dark * shadow - 24.0 * contact
        sky = 120.0 + 25.0 * np.clip((HOR - (y + HOR)) / HOR, 0, 1)
        v = np.where(ground, v, sky)
        rgb[...] = v[..., None]
        rgb[..., 2] += np.where(ground, 2.0, 8.0)
        own = np.where(ground, 0, -1).astype(np.int32)
        for i, c in sorted(enumerate(self.cars), key=lambda e: -e[1]["z"](t)):
            zc = c["z"](t)
            if zc < 1.0:
                continue
            u, q = x * zc / F, CAM - y * zc / F  # the rear's plane: metres across, metres above the road
            if c["tyres"]:  # on the road, under the body; the tread turns (not in the vectors)
                m = sum((u > a) & (u < b) for a, b in tyre_x(c)).astype(bool) & (q > 0.0) & (q < 0.40) & (zc < z)
                tread = 26.0 + 9.0 * (noise(u / 0.03, (q + cz) / 0.02, 40 + i) * 2 - 1)
                rgb = np.where(m[..., None], tread[..., None], rgb)
                z, own, shadow = np.where(m, zc, z), np.where(m, i + 1, own), np.where(m, 0, shadow)
            q = q - c["bob"](t)  # the body on its springs
            m = (u > c["x0"]) & (u < c["x1"]) & (q > c["y0"]) & (q < c["y1"]) & (zc < z + 0.01)
            fx = (u - c["x0"]) / (c["x1"] - c["x0"])
            body = c["col"] + 10.0 * (noise(u / 0.05, q / 0.05, 20 + i) * 2 - 1)
            body = body + np.where((q > 0.95) & (np.abs(fx - 0.5) < 0.38), -28.0, 0.0)  # the window
            body = body + np.where((q > 0.42) & (q < 0.56) & (np.abs(fx - 0.5) < 0.16), 55.0, 0.0)  # the plate
            if c["low"] is not None:  # a dark diffuser under the plate
                body = np.where(q < 0.40, c["low"], body)
            red = (q > 0.66) & (q < 0.84) & (np.abs(fx - 0.5) > 0.34)
            for ch in range(3):
                col = np.where(red, (168.0, 30.0, 26.0)[ch], body)
                rgb[..., ch] = np.where(m, col, rgb[..., ch])
            z = np.where(m, zc, z)
            own = np.where(m, i + 1, own)
            shadow = np.where(m, 0, shadow)
        if self.panel is not None:
            rgb = np.where(self.ui(w, h)[..., None], np.float32([196.0, 198.0, 206.0]), rgb)
        return np.clip(rgb, 0, 255), z, own, shadow

    def ui(self, w=W, h=H):
        k = W / w
        x0, y0, x1, y1 = (v / k for v in self.panel)
        xs, ys = np.arange(w)[None, :] + 0.5, np.arange(h)[:, None] + 0.5
        return (xs > x0) & (xs < x1) & (ys > y0) & (ys < y1)

    def motion(self, t, tprev):
        """render-size motion (where each pixel was at tprev, minus where it is), in render px, and depth"""
        _, z, own, _ = self.render(t, RW, RH)
        k = W / RW
        x = ((np.arange(RW, dtype=np.float32) + 0.5) * k - W / 2)[None, :]
        y = ((np.arange(RH, dtype=np.float32) + 0.5) * k - HOR)[:, None]
        dz = np.zeros((RH, RW), np.float32)
        dz[:] = self.camz(t) - self.camz(tprev)  # the world: farther from the camera before
        dy = np.zeros((RH, RW), np.float32)
        for i, c in enumerate(self.cars):
            dz = np.where(own == i + 1, c["z"](tprev) - c["z"](t), dz)
            body = (own == i + 1) & (CAM - y * z / F > c["y0"] + c["bob"](t))
            dy = np.where(body, (c["bob"](t) - c["bob"](tprev)) * F / np.maximum(z, 0.1), dy)
        s = np.where(own < 0, 1.0, z / (z + dz))
        mv = np.stack([x * (s - 1), y * (s - 1) + dy], -1) / k
        d = np.where(z >= FAR, 0.0, NEAR / z)
        return mv.astype(np.float16), d.astype(np.float32)


class SunScene(Scene):
    """the same drive in HDR sun: the lit road itself is brighter than many lights"""

    def render(self, t, w=W, h=H):
        rgb, z, own, shadow = super().render(t, w, h)
        return np.clip(rgb * 1.55, 0, 255), z, own, shadow


class SkyShadowScene(SunScene):
    """the sun's drive with the car shadows lit by the sky alone: bluer than the road in the sun"""

    def render(self, t, w=W, h=H):
        rgb, z, own, shadow = Scene.render(self, t, w, h)
        rgb = rgb + (self.dark * shadow * (own == 0))[..., None] * np.float32([-0.15, 0.0, 0.45])
        return np.clip(rgb * 1.55, 0, 255), z, own, shadow


class NightScene(Scene):
    """the same drive at night: street lamps and their glow (they move with the world), the own headlights' pool on the
    road (it stays on the screen: not in the vectors), lit tail lights"""

    def render(self, t, w=W, h=H):
        rgb, z, own, shadow = super().render(t, w, h)
        rgb = rgb * 0.42
        k = W / w
        x = ((np.arange(w, dtype=np.float32) + 0.5) * k - W / 2)[None, :]
        y = ((np.arange(h, dtype=np.float32) + 0.5) * k - HOR)[:, None]
        pool = np.exp(-((x / 900.0) ** 2) - ((y - 420.0) / 260.0) ** 2) * (own == 0)
        rgb = rgb + (pool * 46.0)[..., None]
        lit = np.zeros((h, w), np.float32)
        cz = self.camz(t)
        for i in range(int(cz // 22), int(cz // 22) + 8):
            for sx in (-7.5, 7.5):
                zl = i * 22.0 + 9.0 - cz
                if zl < 3.0:
                    continue
                dx, dy = x - sx * F / zl, y + 4.2 * F / zl
                r = 0.28 * F / zl
                d = np.sqrt(dx * dx + dy * dy)
                lamp = np.clip((r - d) / 2.0 + 0.5, 0, 1) * (zl < z)
                for ch, c in enumerate((222.0, 205.0, 170.0)):
                    rgb[..., ch] = rgb[..., ch] * (1 - lamp) + c * lamp
                z = np.where(lamp > 0.5, zl, z)
                own = np.where(lamp > 0.5, 0, own)
                lit = np.maximum(lit, (d < r + 60.0).astype(np.float32))
        for i, c in enumerate(self.cars):
            if i:
                rgb[..., 0] = np.where((own == i + 1) & (rgb[..., 0] > 1.6 * rgb[..., 1] + 10), 215.0, rgb[..., 0])
        self.lit = lit > 0
        return np.clip(rgb, 0, 255), z, own, shadow


class StillScene(Scene):
    """the camera stands; a shadow slides over the ground (sx(t) px): no motion in the vectors at all"""

    def __init__(self, sx):
        super().__init__(lambda t: 0.0, [])
        self.sx = sx

    def render(self, t, w=W, h=H):
        rgb, z, own, _ = super().render(t, w, h)
        k = W / w
        x = ((np.arange(w, dtype=np.float32) + 0.5) * k)[None, :]
        y = ((np.arange(h, dtype=np.float32) + 0.5) * k)[:, None]
        s = soft(x, self.sx(t), self.sx(t) + 620.0, 14.0) * soft(y, 1030.0, 1120.0, 14.0)
        return np.clip(rgb - (self.depth * s)[..., None], 0, 255), z, own, s

    depth = 46.0


def words10(rgb):
    v = np.clip(rgb * 4.0 + 0.5, 0, 1023).astype(np.uint32)
    return v[..., 0] | (v[..., 1] << 10) | (v[..., 2] << 20) | (3 << 30)


def rgb10(w):
    return np.stack([((w >> s) & 1023).astype(np.float32) / 4.0 for s in (0, 10, 20)], -1)


def grow(m, r):
    """a mask dilated by r px (box)"""
    for ax in (0, 1):
        c = np.cumsum(np.insert(m.astype(np.int32), 0, 0, axis=ax), axis=ax)
        n = m.shape[ax]
        hi, lo = np.minimum(np.arange(n) + r + 1, n), np.maximum(np.arange(n) - r, 0)
        m = (np.take(c, hi, ax) - np.take(c, lo, ax)) > 0
    return m


def mean13(v, m):
    """the mean of v over the pixels of m in the 13x13 px around each"""
    def box(a):
        for ax in (0, 1):
            c, n = np.cumsum(np.insert(a.astype(np.float64), 0, 0, axis=ax), axis=ax), a.shape[ax]
            a = np.take(c, np.minimum(np.arange(n) + 7, n), ax) - np.take(c, np.maximum(np.arange(n) - 6, 0), ax)
        return a
    return box(np.where(m, v, 0)) / np.maximum(box(m), 1)


def same3(a, b):
    """the 3x3 pixels around all alike in both (one alike by chance is no copy)"""
    n = np.abs(a - b).max(-1) >= 1.5
    return ~grow(n, 1)


def car(x0, x1, z, col, y0=0.22, y1=1.42, tyres=False, bob=lambda t: 0.0, sx=(0.35, 0.45), low=None):
    """tyres: stand on the road under the body, with their own contact shadow; bob(t): the body's height, m; sx: how far
    the shadow reaches past the body's left / right, m"""
    return dict(x0=x0, x1=x1, y0=y0, y1=y1, z=z, col=col, tyres=tyres, bob=bob, sx=sx, low=low)


def tyre_x(c):
    return (c["x0"] + 0.06, c["x0"] + 0.32), (c["x1"] - 0.32, c["x1"] - 0.06)


def scenes():
    """name -> (scene, frame interval before A, interval A -> B, optical flow field or None)"""
    def drive(v, rel, cls=Scene, **kw):
        own = car(-0.95, 0.95, lambda t: 4.6, kw.pop("col", 74.0), **kw)
        lead = car(2.3, 4.2, lambda t: 13.0 - rel * t, 112.0)
        onco = car(-4.6, -2.8, lambda t: 24.0 - (v + 18.0) * t, 92.0)
        return cls(lambda t: 100.0 + v * t, [own, lead, onco])

    def own_shadow(v, dark, front=1.1, drift=0.0, cls=Scene, trees=False):
        """the own car alone; v < 0: the camera looks back at the car's front; drift: the car comes closer, m/s"""
        return cls(lambda t: 100.0 + v * t, [car(-0.95, 0.95, lambda t: 4.6 - drift * t, 74.0, y0=0.27)], trees, dark, front)

    out = {
        "drive 40 fps steady": (drive(33.0, 6.0), 1 / 40, 1 / 40, None),
        "drive base 55 -> 38": (drive(33.0, 6.0), 1 / 55, 1 / 38, None),
        "drive base 38 -> 55": (drive(33.0, 6.0), 1 / 38, 1 / 55, None),
        "slow 40 fps": (drive(11.0, 3.0), 1 / 40, 1 / 40, None),
        "sun 40 fps": (drive(26.0, 5.0, SunScene), 1 / 40, 1 / 40, None),
        "night 40 fps": (drive(26.0, 5.0, NightScene), 1 / 40, 1 / 40, None),
    }
    tyres = dict(tyres=True, y0=0.27, bob=lambda t: 0.008 * np.sin(50.0 * t))
    out["tyres 40 fps"] = (drive(33.0, 6.0, col=120.0, **tyres), 1 / 40, 1 / 40, None)
    out["tyres sun 34 fps"] = (drive(26.0, 5.0, SunScene, col=130.0, **tyres), 1 / 34, 1 / 34, None)
    out["front camera"] = (own_shadow(-26.0, 34.0), 1 / 40, 1 / 40, None)
    out["front camera dusk"] = (own_shadow(-26.0, 22.0), 1 / 40, 1 / 40, None)
    out["front camera sun"] = (own_shadow(-26.0, 34.0, cls=SunScene), 1 / 40, 1 / 40, None)
    out["front camera drift"] = (own_shadow(-26.0, 28.0, drift=2.5), 1 / 40, 1 / 40, None)
    out["front camera slow"] = (own_shadow(-9.0, 28.0), 1 / 40, 1 / 40, None)
    out["shadow to the bottom"] = (own_shadow(26.0, 34.0, front=1.95), 1 / 40, 1 / 40, None)
    out["shadow to the bottom slow"] = (own_shadow(9.0, 28.0, front=1.95), 1 / 40, 1 / 40, None)
    out["shadow ends above the bottom"] = (own_shadow(36.0, 34.0, front=1.35), 1 / 40, 1 / 40, None)
    out["shadow ends above the bottom, sun"] = (own_shadow(30.0, 34.0, front=1.45, cls=SunScene), 1 / 34, 1 / 34, None)
    out["dusk tree shadows"] = (own_shadow(26.0, 22.0, trees=True), 1 / 40, 1 / 40, None)
    # the camera tilted up: the car low on the screen, right above the band whose road has left the screen in B
    # (2026-12-21: a copy of the bumper in that band, under a straight edge, in both generators)
    for v in (30.0, 40.0):
        out[f"camera tilted up {v:.0f}"] = (Scene(lambda t, v=v: 100.0 + v * t, [car(-0.95, 0.95, lambda t: 3.2, 74.0, y0=0.27, low=16.0)],
                                                False, 34.0, 1.35), 1 / 30, 1 / 30, None)
    # the phone's message beside the own car's shadow (2026-12-21: a light halo in blocks around it)
    out["hud panel by the shadow"] = (Scene(lambda t: 100.0 + 26.0 * t, [car(-0.95, 0.95, lambda t: 4.6, 74.0, y0=0.27)],
                                            False, 34.0, 1.35, panel=(2300.0, 1640.0, 2900.0, 1980.0)), 1 / 31, 1 / 31, None)
    # a bike: a narrow shadow, broken by a re-light wider than it (2026-12-21)
    out["bike"] = (Scene(lambda t: 100.0 + 20.0 * t, [car(-0.25, 0.25, lambda t: 4.6, 60.0, y0=0.30, y1=1.60, sx=(0.05, 0.25))],
                         False, 34.0, 1.1), 1 / 31, 1 / 31, None)
    # a car passing close by: its shadow moves with it, not with the road
    out["passing car shadow"] = (Scene(lambda t: 100.0 + 26.0 * t, [car(1.6, 3.4, lambda t: 7.0 - 9.0 * t, 92.0, y0=0.27)],
                                       False, 34.0, 1.1), 1 / 31, 1 / 31, None)
    # the owner's HDR clips (2026-12-21 20:34, 21:03): a car low on the screen at 30 fps, its shadow sky-lit and ending
    # ~140 px above the bottom; the bottom band takes the shadow's road from A, re-lit: by its luma a bluish box, then
    # per channel but at most 80 a darker one. As deep as the game's (R 103, G 90, B 49 below the sunlit road; ~86)
    out["sky-lit shadow, car low, 30 fps"] = (SkyShadowScene(lambda t: 100.0 + 30.0 * t,
                                                             [car(-0.95, 0.95, lambda t: 3.6, 150.0, y0=0.27)],
                                                             False, 58.0, 0.35), 1 / 30, 1 / 30, None)
    px = 64.0
    of = np.zeros((34, 60, 2), np.float16)
    of[14:19, 21:37, 0] = -px / 8.0  # the flow the pyramid finds on the sliding shadow: 270p px, B's place -> A's
    out["still camera, moving shadow"] = (StillScene(lambda t: 1500.0 + px * 40.0 * t), 1 / 40, 1 / 40, of)
    return out


def render_inputs(d, sc, dtp, dt, of):
    os.makedirs(d, exist_ok=True)
    fr = {"A": 0.0, "B": dt}
    pics = {}
    for n, t in fr.items():
        rgb, _, _, _ = sc.render(t)
        w = words10(rgb)
        pics[n] = rgb10(w)
        w.astype(np.uint32).tofile(f"{d}/{n}.words")
        mv, dep = sc.motion(t, t - (dtp if n == "A" else dt))
        mv.tofile(f"{d}/{n}.mv")
        dep.tofile(f"{d}/{n}.depth")
    open(f"{d}/params.txt", "w").write(f"{RW} {RH} {RW} {RH} 7 1\n")
    if os.path.exists(f"{d}/of.half2"):
        os.remove(f"{d}/of.half2")
    if of is not None:
        of.astype(np.float16).tofile(f"{d}/of.half2")
    if os.path.exists(f"{d}/ui.bits"):
        os.remove(f"{d}/ui.bits")
    if sc.panel is not None:
        np.packbits(sc.ui(), axis=1, bitorder="little").tofile(f"{d}/ui.bits")
    truth, z, own, sh = sc.render(dt / 2)
    return pics, rgb10(words10(truth)), z, own, sh


def generate(replay, spv, d, of, extra=0, out="gen.raw"):
    if MOTION:  # mvfg.comp: extra goes into its hud_mask; replay.cpp sets the exact UI masks' bit itself (ui.bits)
        flags, nots = f"m{extra:x}", "0"
    else:
        extra |= 0x1000 if os.path.exists(f"{d}/ui.bits") else 0  # the exact UI masks
        flags, nots = f"{FLAGS | extra:x}", "100" if of is not None else "0"
    r = subprocess.run([replay, d, spv, f"{d}/{out}", flags, nots], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr)
    return np.fromfile(f"{d}/{out}", np.uint32).reshape(H, W)


def regions(sc, own, sh, z):
    """around the other cars' rears (their outline + 70 px, the car itself left out), the car shadows, the near road"""
    cars = [i + 1 for i, c in enumerate(sc.cars)]
    rest = own == 0
    if not cars:
        return {"shadow": grow(sh > 0.02, 40) & rest, "road": rest & (sh < 0.01)}
    near = grow(np.isin(own, cars), 70) & rest
    shd = grow((sh > 0.02) & (sh < 0.98), 24) & rest
    out = {"rear": near, "shadow": shd, "road": rest & ~near & ~shd & (z < 60)}
    if sc.panel is not None:  # the road beside the panel: a halo of the panel's light
        ui = sc.ui()
        out = {k: v & ~ui for k, v in out.items()}
        out["ui ring"] = grow(ui, 48) & ~ui & rest
    if isinstance(sc, NightScene):
        out["lights"] = sc.lit
    if sc.cars[0]["tyres"]:  # the own car's lower edge, both sides of it: the road there, the car there
        low = np.arange(H)[:, None] > HOR + (CAM - 0.60) * F / sc.cars[0]["z"](0)
        out["contact"] = grow(own == 1, 40) & rest & low
        out["body"] = grow(own == 0, 40) & (own == 1) & low
    if sc.cars[0]["low"] is not None:  # the road below the own car, across its width: a copy of its diffuser (2026-12-21)
        o1 = own == 1
        out["under the car"] = rest & o1.any(0)[None, :] & (np.arange(H)[:, None] > np.nonzero(o1.any(1))[0].max())
    return out


def measure(pics, truth, gen, regs, light=None):
    g = rgb10(gen)
    e = np.abs(g - truth).max(-1)
    res = {}
    da, db = (np.abs(truth - pics[k]).max(-1) for k in "AB")
    moved = (da > 14) & (db > 14)
    rep = moved & (same3(g, pics["A"]) | same3(g, pics["B"]))
    for n, m in regs.items():
        res[n] = (float(e[m].mean()), float(rep[m].sum() / max(1, moved[m].sum())) * 100.0)
    if light is not None:
        m, depth = light
        bad = np.abs(mean13((g - truth).mean(-1), m)) > 0.4 * depth
        low = m & (np.arange(H)[:, None] > H - 260)
        res["light"] = (float(bad[m].mean()) * 100.0, float(bad[low].mean()) * 100.0 if low.any() else 0.0)
    return res


def main():
    replay, spv_dirs, work = sys.argv[1], sys.argv[2].split(","), sys.argv[3]
    check = "--check" in sys.argv
    fail = 0
    for name, (sc, dtp, dt, of) in scenes().items():
        d = os.path.join(work, name.replace(" ", "_").replace(",", "").replace(">", ""))
        pics, truth, z, own, sh = render_inputs(d, sc, dtp, dt, of)
        regs = regions(sc, own, sh, z)
        light = None
        if len(sc.cars) == 1:
            near = grow(sh > 0.02, 160) & (own == 0) & (z < 12) & ~(sc.ui() if sc.panel is not None else np.zeros_like(sh, bool))
            light = (near, sc.dark * (1.55 if isinstance(sc, SunScene) else 1.0))
        print(name)
        for spv in spv_dirs:
            m = measure(pics, truth, generate(replay, spv, d, of), regs, light)
            print(f"  {os.path.basename(spv):10s} " +
                  "  ".join(f"light: wrong {v[0]:4.1f}% bottom {v[1]:4.1f}%" if k == "light" else
                            f"{k}: err {v[0]:5.2f} repeat {v[1]:5.1f}%" for k, v in m.items()), flush=True)
            if check:
                for k, v in m.items():
                    lim = (MOTION_LIMITS if MOTION else LIMITS)[name][k]
                    if v[0] > lim[0] or v[1] > lim[1]:
                        fail += 1
                        print(f"  FAIL {k}: {v[0]:.2f} (limit {lim[0]}), {v[1]:.1f}% (limit {lim[1]})")
    if check:
        print("FAILED" if fail else "OK")
    sys.exit(1 if fail else 0)


# scene -> region -> (err, repeat %): the resolve of 2026-12-18 plus a margin. 7981759's fails 11 of them, 209b382's the
# car's body beside its tyres, 7b073b6's the light in every "front camera" and "ends above" scene, 99d7d58's the ui ring
# (the HUD panel's halo), 2171dc1's "under the car" with the camera tilted up (a copy of the bumper in the bottom band),
# c02f644's the sky-lit shadow (its road re-lit by luma in the bottom band: a bluish box under the car).
# (body: hardly any of its pixels move, so its repeat says nothing.)
LIMITS = {
    "drive 40 fps steady": {"rear": (3.7, 4.8), "shadow": (7.8, 6.5), "road": (5.6, 4.0)},
    "drive base 55 -> 38": {"rear": (3.7, 5.4), "shadow": (8.2, 6.5), "road": (6.0, 4.0)},
    "drive base 38 -> 55": {"rear": (2.9, 5.0), "shadow": (6.0, 8.7), "road": (3.5, 4.2)},
    "slow 40 fps": {"rear": (1.6, 2.9), "shadow": (4.4, 8.7), "road": (1.5, 6.6)},
    "sun 40 fps": {"rear": (4.6, 2.0), "shadow": (11.3, 2.7), "road": (6.3, 1.9)},
    "night 40 fps": {"rear": (1.7, 32.0), "shadow": (3.7, 1.0), "road": (1.9, 5.2), "lights": (0.3, 4.4)},
    "tyres 40 fps": {"rear": (4.4, 3.5), "shadow": (7.8, 6.5), "road": (5.6, 4.0), "contact": (8.2, 5.0), "body": (1.8, 100.0)},
    "tyres sun 34 fps": {"rear": (6.4, 2.0), "shadow": (12.8, 2.0), "road": (8.0, 1.7), "contact": (11.9, 1.7),
                         "body": (2.7, 100.0)},
    "front camera": {"rear": (3.4, 2.8), "shadow": (6.8, 4.1), "road": (4.0, 2.4), "light": (6.5, 18.9)},
    "front camera dusk": {"rear": (3.4, 2.8), "shadow": (7.1, 4.6), "road": (4.1, 2.7), "light": (16.4, 41.6)},
    "front camera sun": {"rear": (5.6, 2.1), "shadow": (10.8, 1.8), "road": (6.6, 1.4), "light": (6.7, 19.2)},
    "front camera drift": {"rear": (3.8, 2.1), "shadow": (7.5, 3.4), "road": (4.0, 2.4), "light": (10.8, 28.8)},
    "front camera slow": {"rear": (0.8, 4.5), "shadow": (3.1, 1.3), "road": (0.7, 1.0), "light": (0.7, 2.5)},
    "shadow to the bottom": {"rear": (2.2, 2.9), "shadow": (4.4, 1.6), "road": (3.5, 1.4), "light": (2.2, 5.5)},
    "shadow to the bottom slow": {"rear": (0.8, 3.8), "shadow": (0.8, 1.1), "road": (0.7, 1.0), "light": (0.1, 1.0)},
    "shadow ends above the bottom": {"rear": (3.2, 2.4), "shadow": (8.9, 4.3), "road": (5.6, 2.3), "light": (11.5, 23.8)},
    "shadow ends above the bottom, sun": {"rear": (5.1, 1.9), "shadow": (13.4, 2.4), "road": (8.5, 1.4), "light": (11.0, 22.2)},
    "dusk tree shadows": {"rear": (2.3, 3.1), "shadow": (6.3, 2.9), "road": (3.7, 1.6), "light": (14.0, 32.6)},
    "hud panel by the shadow": {"rear": (3.4, 5.2), "shadow": (9.3, 9.0), "road": (5.3, 5.6), "ui ring": (10.7, 3.5),
                                "light": (13.2, 27.7)},
    "bike": {"rear": (1.9, 2.3), "shadow": (5.6, 1.7), "road": (3.4, 1.4), "light": (3.1, 9.9)},
    "passing car shadow": {"rear": (2.0, 1.0), "shadow": (8.1, 1.4), "road": (5.0, 2.0), "light": (4.1, 1.0)},
    "camera tilted up 30": {"rear": (5.5, 5.1), "shadow": (8.5, 4.6), "road": (5.8, 4.1), "under the car": (8.2, 14.5),
                            "light": (12.2, 15.9)},
    "camera tilted up 40": {"rear": (6.5, 5.1), "shadow": (10.4, 6.4), "road": (7.4, 9.0), "under the car": (11.0, 36.4),
                            "light": (22.6, 27.2)},
    "still camera, moving shadow": {"shadow": (0.7, 2.0), "road": (0.1, 1.0)},
    "sky-lit shadow, car low, 30 fps": {"rear": (8.25, 3.4), "shadow": (17.4, 2.2), "road": (9.35, 2.4),
                                        "light": (4.3, 5.2)},
}

# --motion: MOTION's resolve (mvfg.comp at 926e6c9, t = 0.5) - the worse of two runs plus a margin (err 0.3, repeat
# and light 2.4 points: twice the runs' spread). Its repeat is high by design: with both samples good it draws B's alone.
MOTION_LIMITS = {
    "drive 40 fps steady": {"rear": (3.7, 11.5), "shadow": (8.6, 16.9), "road": (5.8, 14.1)},
    "drive base 55 -> 38": {"rear": (3.8, 12.5), "shadow": (10.2, 11.7), "road": (6.1, 12.6)},
    "drive base 38 -> 55": {"rear": (2.9, 16.7), "shadow": (6.8, 18.3), "road": (4.1, 15.4)},
    "slow 40 fps": {"rear": (2.0, 14.0), "shadow": (5.4, 18.4), "road": (2.2, 15.8)},
    "sun 40 fps": {"rear": (4.6, 7.4), "shadow": (10.3, 6.7), "road": (6.4, 6.0)},
    "night 40 fps": {"rear": (2.7, 64.5), "shadow": (4.6, 100.0), "road": (2.9, 49.5), "lights": (0.7, 13.0)},
    "tyres 40 fps": {"rear": (4.4, 11.8), "shadow": (8.7, 16.6), "road": (5.8, 14.1), "contact": (8.4, 16.2),
                     "body": (2.5, 100.0)},
    "tyres sun 34 fps": {"rear": (6.3, 5.0), "shadow": (11.4, 6.7), "road": (7.8, 5.9), "contact": (12.5, 5.6),
                         "body": (3.5, 80.7)},
    "front camera": {"rear": (4.1, 15.2), "shadow": (9.9, 25.5), "road": (5.1, 14.8), "light": (13.8, 34.5)},
    "front camera dusk": {"rear": (4.1, 15.2), "shadow": (9.1, 27.8), "road": (5.0, 14.8), "light": (22.4, 52.0)},
    "front camera sun": {"rear": (6.1, 6.7), "shadow": (14.2, 8.7), "road": (7.9, 6.5), "light": (13.0, 29.8)},
    "front camera drift": {"rear": (4.3, 13.4), "shadow": (9.7, 22.4), "road": (5.1, 14.8), "light": (18.8, 44.9)},
    "front camera slow": {"rear": (2.0, 20.4), "shadow": (6.7, 27.5), "road": (2.0, 17.5), "light": (6.8, 14.9)},
    "shadow to the bottom": {"rear": (3.1, 19.2), "shadow": (5.0, 23.0), "road": (4.1, 14.4), "light": (4.1, 5.7)},
    "shadow to the bottom slow": {"rear": (1.9, 20.8), "shadow": (2.3, 36.3), "road": (1.9, 17.9), "light": (3.0, 3.5)},
    "shadow ends above the bottom": {"rear": (3.9, 13.5), "shadow": (11.3, 22.4), "road": (6.2, 14.9),
                                     "light": (19.2, 37.6)},
    "shadow ends above the bottom, sun": {"rear": (5.7, 6.8), "shadow": (15.3, 9.3), "road": (8.8, 5.9),
                                          "light": (15.6, 32.0)},
    "dusk tree shadows": {"rear": (3.2, 17.8), "shadow": (7.4, 15.5), "road": (4.5, 13.6), "light": (18.2, 29.5)},
    "camera tilted up 30": {"rear": (5.6, 18.3), "shadow": (8.1, 22.0), "road": (5.9, 15.9),
                            "under the car": (7.7, 30.5), "light": (11.4, 13.6)},
    "camera tilted up 40": {"rear": (6.7, 17.7), "shadow": (9.7, 22.2), "road": (7.4, 18.7),
                            "under the car": (10.2, 42.8), "light": (21.5, 25.2)},
    "hud panel by the shadow": {"rear": (3.7, 16.4), "shadow": (9.5, 29.9), "road": (5.8, 17.4), "ui ring": (8.5, 14.4),
                                "light": (17.5, 33.1)},
    "bike": {"rear": (2.7, 11.4), "shadow": (6.9, 15.4), "road": (4.1, 13.9), "light": (7.1, 10.7)},
    "passing car shadow": {"rear": (2.7, 5.9), "shadow": (8.7, 6.1), "road": (5.3, 16.2), "light": (6.4, 2.4)},
    "still camera, moving shadow": {"shadow": (2.4, 100.0), "road": (0.4, 2.4)},
    "sky-lit shadow, car low, 30 fps": {"rear": (8.1, 10.1), "shadow": (25.1, 10.5), "road": (11.2, 6.2),
                                        "light": (14.7, 22.8)},
}

if __name__ == "__main__":
    main()
