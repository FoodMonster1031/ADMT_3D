#!/usr/bin/env python3
"""Write data/mock/admt300_elevation.csv: ground-surface heights for the mock survey.

One height per survey station (13 lines x 61 stations, 5 m / 20 m spacing, a
300 m x 240 m site), as an RTK GPS would record them, so the ground covers exactly
the area of the 3D data. The land has a gentle slope, a hill to the north-east, a
lower knoll to the south-west and a small stream valley crossing the lines.
Deterministic, no dependencies.

Usage: python scripts/generate_mock_elevation.py [--out PATH]
"""
import argparse
import math
import os

LINES, STATIONS, STATION_SPACING, LINE_SPACING = 13, 61, 5.0, 20.0
BASE = 414.0  # metres above sea level at the origin


def elevation(x, y):
    slope = 0.08 * x + 0.03 * y
    hill = 14.0 * math.exp(-((x - 205.0) ** 2 + (y - 160.0) ** 2) / (2 * 38.0 ** 2))
    knoll = 7.0 * math.exp(-((x - 45.0) ** 2 + (y - 45.0) ** 2) / (2 * 30.0 ** 2))
    # stream valley along the line y = 0.45 x + 50
    dist = abs(y - (0.45 * x + 50.0)) / math.sqrt(1 + 0.45 ** 2)
    valley = -5.0 * math.exp(-dist ** 2 / (2 * 10.0 ** 2))
    return BASE + slope + hill + knoll + valley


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
    print("wrote", args.out, LINES * STATIONS, "points")


if __name__ == "__main__":
    main()
