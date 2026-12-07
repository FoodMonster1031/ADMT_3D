#!/usr/bin/env python3
"""Write data/mock/admt300_elevation.csv: ground-surface heights for the mock survey.

Two sources, as a field crew would combine them:
  * one RTK GPS height per survey station (6 lines x 31 stations, 5 m / 20 m spacing);
  * a 12.5 m DEM export over the land around the survey, reaching MARGIN metres past
    it on every side, so the map shows the ground the survey sits in.
The ground has a gentle slope, a hill to the north-east, a lower knoll to the
south-west and a small stream valley running through. Deterministic, no dependencies.

Usage: python scripts/generate_mock_elevation.py [--out PATH]
"""
import argparse
import math
import os

LINES, STATIONS, STATION_SPACING, LINE_SPACING = 6, 31, 5.0, 20.0
SURVEY_X, SURVEY_Y = (STATIONS - 1) * STATION_SPACING, (LINES - 1) * LINE_SPACING  # 150 x 100 m
MARGIN, DEM_SPACING = 75.0, 12.5
BASE = 420.0  # metres above sea level at the origin


def elevation(x, y):
    slope = 0.08 * x + 0.03 * y
    hill = 14.0 * math.exp(-((x - 115.0) ** 2 + (y - 75.0) ** 2) / (2 * 32.0 ** 2))
    knoll = 7.0 * math.exp(-((x + 35.0) ** 2 + (y + 30.0) ** 2) / (2 * 28.0 ** 2))
    # stream valley along the line y = 0.45 x + 10
    dist = abs(y - (0.45 * x + 10.0)) / math.sqrt(1 + 0.45 ** 2)
    valley = -5.0 * math.exp(-dist ** 2 / (2 * 9.0 ** 2))
    return BASE + slope + hill + knoll + valley


def inside_survey(x, y):
    return 0.0 <= x <= SURVEY_X and 0.0 <= y <= SURVEY_Y


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", default=os.path.join(root, "data", "mock", "admt300_elevation.csv"))
    args = ap.parse_args()
    rows = []
    for line in range(LINES):  # GPS at the stations
        for st in range(STATIONS):
            rows.append((st * STATION_SPACING, line * LINE_SPACING))
    n = int(round((SURVEY_X + 2 * MARGIN) / DEM_SPACING))
    m = int(round((SURVEY_Y + 2 * MARGIN) / DEM_SPACING))
    for j in range(m + 1):  # DEM around the survey (the stations are better inside it)
        for i in range(n + 1):
            x, y = -MARGIN + i * DEM_SPACING, -MARGIN + j * DEM_SPACING
            if not inside_survey(x, y):
                rows.append((x, y))
    with open(args.out, "w", newline="\n") as f:
        f.write("x,y,elevation\n")
        for x, y in rows:
            f.write("%g,%g,%.2f\n" % (x, y, elevation(x, y)))
    print("wrote", args.out, len(rows), "points")


if __name__ == "__main__":
    main()
