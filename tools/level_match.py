#!/usr/bin/env python3
"""Find a Volume for each factory preset so its output RMS matches the input RMS.

Renders a mixed drum/bass/chord test signal through the engine (LlamaCrusherRender) and
bisects the Volume slot. Prints suggested values; nothing is written back automatically.

    python3 -I tools/level_match.py [--build build] [--target-db 0]
"""
import argparse
import os
import subprocess
import tempfile

import numpy as np

SR = 48000
SECONDS = 4.0
SETTLE = 0.25
VOLUME_SLOT = 11


def test_signal():
    rng = np.random.default_rng(3)
    n = int(SR * SECONDS)
    t = np.arange(n) / SR
    out = np.zeros(n)
    beat = int(SR * 0.5)
    for start in range(0, n, beat):                      # kick on every beat
        k = np.arange(min(int(SR * 0.3), n - start)) / SR
        out[start:start + len(k)] += 0.8 * np.exp(-k * 12) * np.sin(2 * np.pi * (50 + 110 * np.exp(-k * 30)) * k)
    for start in range(beat // 2, n, beat):              # noise snare on the off-beats
        k = np.arange(min(int(SR * 0.2), n - start)) / SR
        out[start:start + len(k)] += 0.35 * np.exp(-k * 25) * rng.standard_normal(len(k))
    out += 0.25 * np.sin(2 * np.pi * 55 * t)             # bass
    for f in (220.0, 277.18, 329.63):                    # sawtooth-ish chord
        out += 0.08 * (2 * ((t * f) % 1.0) - 1)
    out = np.clip(out, -1, 1)
    return np.stack([out, out], 1).astype("<f4")


def rms_db(x):
    return 20 * np.log10(np.sqrt(np.mean(x.astype(np.float64) ** 2)) + 1e-20)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(os.path.dirname(__file__), "..", "build"))
    ap.add_argument("--target-db", type=float, default=0.0, help="output level relative to input")
    args = ap.parse_args()

    renderer = os.path.join(args.build, "LlamaCrusherRender")
    listing = subprocess.run([renderer, "--list-factory"], capture_output=True, text=True, check=True).stdout
    presets = [(line.split("|")[0], [float(v) for v in line.split("|")[1].split(",")])
               for line in listing.strip().splitlines()]

    with tempfile.TemporaryDirectory() as tmp:
        src, dst = os.path.join(tmp, "in.f32"), os.path.join(tmp, "out.f32")
        sig = test_signal()
        sig.tofile(src)
        skip = int(SR * SETTLE) * 2
        target = rms_db(sig[int(SR * SETTLE):]) + args.target_db

        def level(values, volume):
            v = list(values)
            v[VOLUME_SLOT] = volume
            subprocess.run([renderer, str(SR), "512", ",".join(f"{x:.9g}" for x in v), src, dst], check=True)
            return rms_db(np.fromfile(dst, "<f4")[skip:])

        print(f"input RMS {target - args.target_db:.1f} dBFS, target {target:.1f} dBFS\n")
        print(f"{'preset':18s} {'old vol':>8s} {'new vol':>8s} {'level':>8s}")
        for name, values in presets:
            lo, hi = 0.02, 1.0
            if level(values, hi) <= target:
                best = hi
            else:
                for _ in range(18):
                    mid = 0.5 * (lo + hi)
                    lo, hi = (mid, hi) if level(values, mid) < target else (lo, mid)
                best = 0.5 * (lo + hi)
            best = round(best / 0.005) * 0.005
            print(f"{name:18s} {values[VOLUME_SLOT]:8.3f} {best:8.3f} {level(values, best):8.1f}")


if __name__ == "__main__":
    main()
