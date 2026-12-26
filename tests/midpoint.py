# SPDX-License-Identifier: GPL-3.0-only
"""Check full and midpoint output on both Vulkan banks using motion.py's synthetic input.

python -B tests/midpoint.py build/ff4-replay /path/to/Lossless.dll --gpu=0 --paired-flow
Additional replay flags are passed to every run. Pin the pyramid to original (default)
or tiled so separate sessions do not select different preprocessing paths.
"""
import argparse
import csv
import subprocess
import tempfile
from pathlib import Path

import motion


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("replay")
    parser.add_argument("model")
    parser.add_argument("options", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if "--alternate-midpoint" in args.options or "--pyramid=auto" in args.options:
        parser.error("The test controls midpoint selection and requires a fixed pyramid")
    if not any(flag.startswith("--pyramid=") for flag in args.options):
        args.options.append("--pyramid=original")

    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "input.rgba"
        motion.make(source)

        def run(factor, switch=False):
            dest = Path(folder) / f"{factor}x-{'switch' if switch else 'full'}.rgba"
            cmd = [args.replay, args.model, str(source), str(dest), str(motion.WIDTH),
                   str(motion.HEIGHT), str(factor), "100", *args.options]
            if switch:
                cmd.append("--alternate-midpoint")
            result = subprocess.run(cmd, check=True, stdout=subprocess.PIPE, text=True)
            rows = csv.DictReader(result.stdout.splitlines())
            counts = [(int(r["input"]), int(r["intermediates"])) for r in rows]
            expected = [(0, 0)] + [(i, 1 if switch and i % 4 >= 2 else factor - 1)
                                   for i in range(1, motion.FRAMES)]
            if counts != expected or dest.stat().st_size != sum(n for _, n in expected) * motion.BYTES:
                raise ValueError(f"Unexpected output counts for {dest.name}: {counts}")
            if not switch:
                motion.check(dest, factor)
            data = dest.read_bytes()
            return [data[i:i + motion.BYTES] for i in range(0, len(data), motion.BYTES)]

        full = run(4)
        midpoints = full[1::3]
        for factor, reference in ((4, full), (3, run(3)), (2, midpoints)):
            switched = run(factor, switch=True)
            pos = 0
            for pair in range(motion.FRAMES - 1):
                # The 3x session's native phases are thirds. Its midpoint comes from 4x.
                start = pair * (factor - 1)
                expected = reference[start:start + factor - 1]
                if pair % 4 in (1, 2):
                    expected = [midpoints[pair]]
                for frame in expected:
                    if switched[pos] != frame:
                        bank = (pair + 1) % 2
                        raise ValueError(f"{factor}x input {pair + 1}, bank {bank}, output {pos} differs")
                    pos += 1
            print(f"{factor}x: {pos} switched RGBA frames matched across both banks")


if __name__ == "__main__":
    main()
