# SPDX-License-Identifier: GPL-3.0-only
"""Generate a deterministic moving target and check raw ff4-replay output (stdlib only)."""
import argparse
import statistics
from pathlib import Path

WIDTH, HEIGHT, FRAMES = 512, 320, 9
BYTES = WIDTH * HEIGHT * 4
VELOCITY = 16
SIDE = 96


def make(path):
    background = bytearray()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            level = 36 + 12 * ((x // 36 + y // 24) % 2)
            background.extend((level, level + 12, level + 29, 255))
    with path.open("xb") as out:
        for n in range(FRAMES):
            frame = background.copy()
            for y in range(SIDE):
                start = 4 * (WIDTH * (y + 112) + 96 + n * VELOCITY)
                for x in range(SIDE):
                    i = start + 4*x
                    frame[i:i+4] = bytes((235, 36 + (x % 24)*3, 16 + (y % 16)*4, 255))
            out.write(frame)


def position(frame):
    xsum = area = 0
    for i in range(0, BYTES, 4):
        if frame[i] > 150 and frame[i] > frame[i + 1] + 60:
            xsum += (i // 4) % WIDTH
            area += 1
    if area < SIDE**2 * .65:
        raise ValueError("Moving target missing")
    return xsum / area


def check(path, factor):
    if path.stat().st_size != (FRAMES - 1) * (factor - 1) * BYTES:
        raise ValueError("Unexpected output frame count")
    errors = []
    with path.open("rb") as stream:
        for pair in range(FRAMES-1):
            left = 96 + (SIDE-1)/2 + pair*VELOCITY
            prev = left
            for phase in range(1, factor):
                x = position(stream.read(BYTES))
                if not prev < x < left + VELOCITY:
                    raise ValueError(f"Non-intermediate position in pair {pair}, phase {phase}: {x}")
                errors.append(abs(x - (left + phase*VELOCITY/factor)))
                prev = x
    print(f"{factor}x: {len(errors)} intermediates, median position error {statistics.median(errors):.3f} px")
    if statistics.median(errors) > 2.0:
        raise ValueError("Motion deviates from the expected translation")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=["make","check"])
    parser.add_argument("path", type=Path)
    parser.add_argument("factor", type=int, nargs="?", choices=[2,3,4])
    args = parser.parse_args()
    if args.operation == "make":
        make(args.path)
    elif args.factor:
        check(args.path, args.factor)
    else:
        parser.error("check requires a multiplier")