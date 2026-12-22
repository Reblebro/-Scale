#!/usr/bin/env python3
"""Check dimensions and non-solid RGB readback against a captured-scene archive."""
import argparse
import struct
from collections import Counter
from pathlib import Path


def validate(archive: Path, image: Path) -> tuple[int, int, int]:
    with archive.open("rb") as stream:
        head = stream.read(16)
    if len(head) != 16 or head[:8] not in (b"SCDXRP01", b"SCDXRP02", b"SCDXRP03", b"SCDXRP04", b"SCDXRP05", b"SCDXRP06", b"SCDXRP07"):
        raise ValueError("missing or invalid replay header")
    width, height = struct.unpack("<II", head[8:])
    if not 1 <= width <= 4096 or not 1 <= height <= 4096:
        raise ValueError("invalid replay capture dimensions")
    return validate_ppm(image, width, height)


def validate_ppm(image: Path, width: int, height: int) -> tuple[int, int, int]:
    if not 1 <= width <= 4096 or not 1 <= height <= 4096:
        raise ValueError("invalid readback dimensions")
    with image.open("rb") as stream:
        header = f"P6\n{width} {height}\n255\n".encode("ascii")
        if stream.read(len(header)) != header:
            raise ValueError("DX12 PPM dimensions differ from the archived view")
        pixel_count = width * height
        color = stream.read(pixel_count * 3 + 1)
    if len(color) != pixel_count * 3:
        raise ValueError("DX12 RGB readback is truncated or oversized")
    # Sparse sampling bounds the histogram while checking all color channels,
    # and rejects flat clears. This does not certify geometry or art parity.
    stride = max(1, pixel_count // 65_536)
    samples = Counter(color[i:i+3] for i in range(0, len(color), 3 * stride))
    if len(samples) < 12 or samples.total() - max(samples.values()) < samples.total() // 100:
        raise ValueError("DX12 RGB readback lacks meaningful rendered variation")
    return width, height, len(samples)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    try:
        w, h, colors = validate(args.archive, args.image)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"FAIL DX12 replay: {exc}\n")
    print(f"PASS DX12 submitted-scene readback: {w}x{h}, {colors} sampled RGB colors")


if __name__ == "__main__":
    main()
