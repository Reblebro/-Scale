#!/usr/bin/env python3
"""Measure stripe concentration in native before/after water-only captures.

Coordinates are authored for the fixed Shore Station and default trail QA
cameras in 1280x720. Never retarget if the native camera changes: author a new
water-only crop first. Requires NumPy; no image decoder or pixel thresholds.
"""
import argparse
from pathlib import Path

import numpy as np


ROI = {
    # Two disjoint water-only rectangles, away from bank, center crosshair,
    # horizon and notification. Coordinates are (left, top, right, bottom).
    "shore_inner": (534, 164, 939, 320),
    "shore_outer": (605, 392, 1062, 551),
    "trail_bay": (464, 371, 554, 393),
    "trail_open": (693, 357, 779, 385),
}


def read_ppm(path):
    with path.open("rb") as f:
        assert f.readline().strip() == b"P6", path
        w, h = map(int, f.readline().split())
        assert (w, h) == (1280, 720), (w, h, path)
        assert f.readline().strip() == b"255", path
        pixels = np.frombuffer(f.read(), np.uint8)
        return pixels.reshape((h, w, 3))


def spectral_concentration(image, rect):
    l, t, r, b = rect
    gray = image[t:b, l:r, :] @ np.array([.2126, .7152, .0722])
    h, w = gray.shape
    y, x = np.mgrid[-1:1:complex(0, h), -1:1:complex(0, w)]
    trend = np.array([np.ones_like(x), x, y, x*x, x*y, y*y]).reshape(6, -1).T
    residual = gray.ravel() - trend @ np.linalg.lstsq(trend, gray.ravel(), rcond=None)[0]
    windowed = residual.reshape(h, w) * np.hanning(h)[:, None] * np.hanning(w)[None, :]
    power = abs(np.fft.fft2(windowed, s=(4*h, 4*w)))**2
    fx = np.fft.fftfreq(4*w)[None, :]
    fy = np.fft.fftfreq(4*h)[:, None]
    # Reject near-DC gradients and Nyquist noise; 5 px to .85 of the
    # smaller crop dimension ensures each ROI samples a full wavelength.
    radius = np.hypot(fx, fy)
    keep = (radius >= 1/(min(h, w)*.85)) & (radius <= .20)
    angle = (np.arctan2(fy, fx) % np.pi)[keep]
    heat, _ = np.histogram(angle, bins=36, range=(0, np.pi), weights=power[keep])
    if heat.sum() <= 0:
        raise ValueError("Water crop has no measurable spectral power.")
    # Peak sliding 25-degree sector, independent of baseline stripe angle.
    # 1.0 = perfectly one-directional; 25/180 = isotropic.
    wedge = sum(np.roll(heat, i) for i in range(5)).max() / heat.sum()
    return wedge, float(residual.std())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    for scene, stem in (("shore", "field.shore-polish-"), ("trail", "frame-trail-")):
        low = [root/(stem+"low.ppm") for root in (args.before, args.after)]
        low_before, low_after = map(read_ppm, low)
        if scene == "shore":
            assert low[0].read_bytes() == low[1].read_bytes(), "shore Low changed"
            print("PASS shore: byte-exact Low")
        else:
            for name, (l, t, r, b) in ROI.items():
                if name.startswith("trail"):
                    assert np.array_equal(low_before[t:b, l:r], low_after[t:b, l:r]), name
            delta = np.abs(low_before.astype(np.int16)-low_after)
            changed = int(np.count_nonzero(np.any(delta, axis=2)))
            print(f"PASS trail Low: byte-exact water ROIs; whole-image differences "
                  f"{changed}/{low_before.shape[0]*low_before.shape[1]} pixels, "
                  f"maximum channel delta {delta.max()} (whole image not required to match)")
        for preset in ("high", "ultra"):
            before, after = [read_ppm(root/(stem+preset+".ppm"))
                             for root in (args.before, args.after)]
            changes = []
            for name, rect in ROI.items():
                if not name.startswith(scene):
                    continue
                base, base_contrast = spectral_concentration(before, rect)
                new, new_contrast = spectral_concentration(after, rect)
                changes.append((base, new))
                print(f"{name} {preset}: 25-degree sector {base:.3f} -> {new:.3f}; "
                      f"detrended luma RMS {base_contrast:.2f} -> {new_contrast:.2f}")
            base, new = np.mean(changes, axis=0)
            assert new < base, f"{scene} {preset}: no stripe concentration reduction"


if __name__ == "__main__":
    main()
