#!/usr/bin/env python3
"""Compare projected water grid recurrence in fixed native campaign captures.

A checkerboard has two distinct repeated spatial frequencies, not just
two broadly aligned directions. This gate integrates energy in compact
frequency neighborhoods around the two strongest separated directions.
A tapered quadratic detrend removes the broad sky/reflection gradient.
The projected trail and shore cameras are scored separately.
"""
import argparse
from pathlib import Path

import numpy as np

from verify_ocean_chop import ROI, read_ppm


def repetitions(rgb, rect):
    left, top, right, bottom = rect
    lum = rgb[top:bottom, left:right] @ np.array([.2126, .7152, .0722])
    h, w = lum.shape
    y, x = np.mgrid[-1:1:complex(0, h), -1:1:complex(0, w)]
    design = np.array([np.ones_like(x), x, y, x*x, x*y, y*y]).reshape(6, -1).T
    field = (lum.ravel()-design@np.linalg.lstsq(design, lum.ravel(), rcond=None)[0]).reshape(h, w)
    field *= np.hanning(h)[:, None]*np.hanning(w)[None, :]
    # Zero-padding interpolates the spectrum without cyclic image wrap.
    p = abs(np.fft.fft2(field, s=(4*h, 4*w)))**2
    fx, fy = np.fft.fftfreq(4*w)[None, :], np.fft.fftfreq(4*h)[:, None]
    radius = np.hypot(fx, fy)
    # More than one wavelength across the shorter side; ignore Nyquist.
    band = (fy > 0) & (radius >= 1./(min(h, w)*.76)) & (radius <= .20)
    power = np.where(band, p, 0.)
    total = power.sum()
    if total <= 0:
        raise ValueError("chosen water rectangle has no dynamic range")
    angle = np.arctan2(fy, fx)
    primary = np.unravel_index(np.argmax(power), p.shape)
    # A full 33-degree angular separation rules out counting the same
    # broad crest twice. Require nearby frequency AND direction.
    separate = abs(np.sin(angle-angle[primary])) >= .55
    secondary = np.unravel_index(np.argmax(np.where(separate, power, 0.)), p.shape)
    def local(loc, exclusive):
        row, col = loc
        mask = (abs(fx-fx[0, col]) <= 1.50/w) & (abs(fy-fy[row, 0]) <= 1.25/h)
        if exclusive:
            mask &= separate
        return float(power[mask].sum()/total)
    first, second = local(primary, False), local(secondary, True)
    return first, min(first, second), float(np.std(lum))


def image(root, scene, preset):
    if scene == "shore":
        return read_ppm(root/"world"/f"field.ppm.shore-polish-{preset}.ppm")
    return read_ppm(root/"art"/f"frame-trail-{preset}.ppm")


def self_check():
    """Both diagnostic patterns have similar contrast but different grids."""
    yy, xx = np.mgrid[:192, :224]
    sharp = 130 + 22*np.sin(xx*.24) + 22*np.sin(yy*.24)
    organic = 130 + 22*np.sin(xx*.24 + 3*np.sin(yy*.093 + xx*.028))
    organic += 22*np.sin(yy*.24 + 3*np.sin(xx*.077 - yy*.034))
    dimensions = (0, 0, xx.shape[1], xx.shape[0])
    first = repetitions(np.repeat(sharp[...,None], 3, axis=2), dimensions)
    second = repetitions(np.repeat(organic[...,None], 3, axis=2), dimensions)
    assert second[1] < first[1]*.65 and second[2] > first[2]*.85
    print(f"PASS synthetic repeated lattice vs. warped control: secondary "
          f"frequency lobe {first[1]:.3f}->{second[1]:.3f}; contrast retained")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    self_check()
    for scene in ("shore", "trail"):
        a, b = (image(root, scene, "low") for root in (args.before, args.after))
        delta = np.abs(a.astype(np.int16)-b.astype(np.int16))
        print(f"{scene} Low whole-frame pixels changed: {np.count_nonzero(np.any(delta, axis=2))}")
        for preset in ("high", "ultra"):
            a, b = (image(root, scene, preset) for root in (args.before, args.after))
            for name, rect in ROI.items():
                if not name.startswith(scene):
                    continue
                old, new = repetitions(a, rect), repetitions(b, rect)
                print(f"{name:12} {preset:5} principal lobe {old[0]:.4f}->{new[0]:.4f}; "
                      f"secondary lobe {old[1]:.4f}->{new[1]:.4f}; "
                      f"luma std {old[2]:.2f}->{new[2]:.2f}")


if __name__ == "__main__":
    main()
