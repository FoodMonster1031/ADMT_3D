#!/usr/bin/env python3
"""Write data/mock/admt300_elevation.csv: ground-surface heights for the mock survey.

One height per station (6 lines x 31 stations, 5 m / 20 m spacing), as an RTK GPS
would record them: a gentle slope, a hill to the north-east and a small stream
valley crossing the lines. Deterministic, no dependencies.

Usage: python scripts/generate_mock_elevation.py [--out PATH]
"""
import argparse
import math
import os

LINES, STATIONS, STATION_SPACING, LINE_SPACING = 6, 31, 5.0, 20.0
BASE = 420.0  # metres above sea level at the origin


def elevation(x, y):
    slope = 0.08 * x + 0.03 * y
    hill = 14.0 * math.exp(-((x - 115.0) ** 2 + (y - 75.0) ** 2) / (2 * 32.0 ** 2))
    # stream valley along the line y = 0.45 x + 10
    dist = abs(y - (0.45 * x + 10.0)) / math.sqrt(1 + 0.45 ** 2)
    valley = -5.0 * math.exp(-dist ** 2 / (2 * 9.0 ** 2))
    return BASE + slope + hill + valley


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", default=os.path.join(root, "data", "mock", "admt300_elevation.csv"))
    args = ap.parse_args()
    with open(args.out, "w", newline="\n") as f:
        f.write("x,y,elevation\n")
        for line in range(LINES):
            for st in range(STATIONS):
                x, y = st * STATION_SPACING, line * LINE_SPACING
                f.write("%g,%g,%.2f\n" % (x, y, elevation(x, y)))
    print("wrote", args.out)


if __name__ == "__main__":
    main()
