#!/usr/bin/env python3
"""Write the mock ADMT-300 survey: data/mock/layers/*.csv, admt300_survey.csv, anomalies.json.

A geological earth model (layers, a normal fault with a water-bearing core, a karst
cavity, a dolerite dike, a granite boss and a clay lens), sampled like an ADMT-300
survey: LINES lines x STATIONS stations, one reading every DEPTH_STEP m down to
MAX_DEPTH m. Values are resistivity in the instrument's units, modelled in log10.

The geology is fixed (GEOLOGY_SEED); --seed only changes the measurement effects:
noise growing with depth, a small offset per line, rare spikes, instrument clipping.
anomalies.json records the model and, for each target, the anomaly-free background
and the expected value at its centre, which tests/tst_integration checks.

Deterministic, no dependencies.
Usage: python scripts/generate_mock_data.py [--seed N] [--out DIR]
"""
import argparse
import json
import math
import os
import random

LINES, STATIONS = 13, 61
STATION_SPACING, LINE_SPACING = 5.0, 20.0  # survey 300 m x 240 m
DEPTH_STEP, MAX_DEPTH = 10, 300
GEOLOGY_SEED = 2024
NOISE, NOISE_AT_MAX_DEPTH, LINE_STATIC, SPIKE_RATE = 0.02, 0.07, 0.03, 0.003
INSTRUMENT_MIN, INSTRUMENT_MAX = 0.0001, 200.0

LAYERS = [  # base depth (m), undulation (m), log10 resistivity
    {"name": "clay_soil_cover", "base": 15.0, "undulation": 4.0, "log10_rho": -3.3},
    {"name": "weathered_zone", "base": 60.0, "undulation": 12.0, "log10_rho": -2.0},
    {"name": "saturated_gravel_aquifer", "base": 110.0, "undulation": 14.0, "log10_rho": -0.7},
    {"name": "fractured_bedrock", "base": 180.0, "undulation": 16.0, "log10_rho": 0.8},
    {"name": "fresh_bedrock", "base": None, "undulation": 0.0, "log10_rho": 1.95, "log10_per_m": 0.001},
]
# Normal fault: plane x = x0 + dip_dx * depth + strike_dx * y; the block east of it
# (the hanging wall) is dropped by `throw`; its core is conductive between core_depth.
FAULT = {"name": "normal_fault", "x0": 119.5, "dip_dx": 0.36, "strike_dx": 0.05, "throw": 30.0,
         "core_width": 5.0, "core_log10_drop": 1.0, "core_depth": [40.0, 280.0]}
KARST = {"name": "karst_cavity", "kind": "low", "center": [185.0, 110.0, 200.0], "radii": [14.0, 14.0, 10.0],
         "log10_rho": -1.0, "description": "water-filled karst cavity beside the fault"}
DIKE = {"name": "dolerite_dike", "kind": "high", "center": [100.0, 110.0, 70.0], "half_width": 4.0,
        "y_start": 75.0, "y_end": 145.0, "top": 25.0, "log10_rho": 2.0, "description": "resistive dike, strikes along y"}
BOSS = {"name": "granite_boss", "kind": "high", "center": [245.0, 190.0, 140.0], "radii": [28.0, 24.0, 45.0],
        "log10_rho": 2.2, "description": "resistive granite intrusion in the north-east"}
LENS = {"name": "clay_lens", "kind": "low", "center": [55.0, 195.0, 38.0], "radii": [26.0, 18.0, 9.0],
        "log10_rho": -3.3, "description": "conductive clay lens in the weathered zone, north-west"}


def smoothstep(t):
    """Logistic 0..1 step, t in units of the transition width."""
    if t > 40:
        return 1.0
    if t < -40:
        return 0.0
    return 1.0 / (1.0 + math.exp(-t))


class Geology:
    def __init__(self, seed):
        rnd = random.Random(seed)
        # contact undulation: two waves per contact, random phases
        self.phase = [(rnd.uniform(0, 2 * math.pi), rnd.uniform(0, 2 * math.pi)) for _ in LAYERS]
        # natural variation inside layers: a few smooth waves, longer sideways than down
        self.waves = []
        for _ in range(6):
            self.waves.append((rnd.uniform(60, 160), rnd.uniform(60, 160), rnd.uniform(25, 60),
                               rnd.uniform(0, 2 * math.pi), rnd.uniform(0.04, 0.08)))

    def fault_x(self, y, d):
        return FAULT["x0"] + FAULT["dip_dx"] * d + FAULT["strike_dx"] * y

    def contact(self, i, x, y):
        layer = LAYERS[i]
        p, q = self.phase[i]
        return layer["base"] + layer["undulation"] * (0.6 * math.sin(2 * math.pi * x / 170 + p)
                                                      + 0.4 * math.cos(2 * math.pi * y / 130 + q))

    def layered(self, x, y, d):
        """log10 rho of the layer sequence, with the fault offset, without targets."""
        hanging = smoothstep((x - self.fault_x(y, d)) / 1.5)  # 1 east of the fault
        shift = FAULT["throw"] * hanging
        bottom = LAYERS[-1]
        v = bottom["log10_rho"] + bottom.get("log10_per_m", 0.0) * max(0.0, d - 180.0)
        for i in range(len(LAYERS) - 2, -1, -1):
            s = smoothstep((self.contact(i, x, y) + shift - d) / 2.0)  # 1 above the contact
            v = s * LAYERS[i]["log10_rho"] + (1 - s) * v
        for (lx, ly, lz, ph, amp) in self.waves:
            v += amp * math.sin(2 * math.pi * (x / lx + y / ly + d / lz) + ph)
        return v

    def core_weight(self, x, y, d):
        lo, hi = FAULT["core_depth"]
        across = math.exp(-((x - self.fault_x(y, d)) / FAULT["core_width"]) ** 2)
        return across * smoothstep((d - lo) / 4.0) * smoothstep((hi - d) / 4.0)

    def background(self, x, y, d):
        return self.layered(x, y, d)

    def model(self, x, y, d):
        v = self.layered(x, y, d) - FAULT["core_log10_drop"] * self.core_weight(x, y, d)
        for body in (KARST, BOSS, LENS):
            cx, cy, cz = body["center"]
            rx, ry, rz = body["radii"]
            r = math.sqrt(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 + ((d - cz) / rz) ** 2)
            w = smoothstep((1.0 - r) / 0.12)
            v = (1 - w) * v + w * body["log10_rho"]
        cx = DIKE["center"][0]
        w = (smoothstep((DIKE["half_width"] - abs(x - cx)) / 0.8) * smoothstep((y - DIKE["y_start"]) / 2.0)
             * smoothstep((DIKE["y_end"] - y) / 2.0) * smoothstep((d - DIKE["top"]) / 2.0))
        return (1 - w) * v + w * DIKE["log10_rho"]


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--seed", type=int, default=42, help="measurement noise seed (geology is fixed)")
    ap.add_argument("--out", default=os.path.join(root, "data", "mock"))
    args = ap.parse_args()
    geo = Geology(GEOLOGY_SEED)
    rnd = random.Random(args.seed)
    line_offset = [rnd.gauss(0.0, LINE_STATIC) for _ in range(LINES)]
    depths = list(range(DEPTH_STEP, MAX_DEPTH + 1, DEPTH_STEP))
    rows = {d: [] for d in depths}
    for line in range(LINES):
        y = line * LINE_SPACING
        for st in range(STATIONS):
            x = st * STATION_SPACING
            for d in depths:
                v = geo.model(x, y, d)
                sigma = NOISE + (NOISE_AT_MAX_DEPTH - NOISE) * d / MAX_DEPTH
                v += (rnd.gauss(0.0, sigma) + line_offset[line]) / math.log(10)
                if rnd.random() < SPIKE_RATE:
                    v += rnd.choice((-1, 1)) * rnd.uniform(0.5, 1.0)
                rho = min(INSTRUMENT_MAX, max(INSTRUMENT_MIN, 10 ** v))
                rows[d].append((x, y, float("%.4g" % rho)))

    layer_dir = os.path.join(args.out, "layers")
    os.makedirs(layer_dir, exist_ok=True)
    for d in depths:
        with open(os.path.join(layer_dir, "admt300_z%03dm.csv" % d), "w", newline="\n") as f:
            f.write("Depth: %dm\nx,y,resistivity\n" % d)
            for x, y, rho in rows[d]:
                f.write("%g,%g,%.4g\n" % (x, y, rho))
    with open(os.path.join(args.out, "admt300_survey.csv"), "w", newline="\n") as f:
        f.write("x,y,z,resistivity\n")
        for line in range(LINES):  # line by line, station by station, top to bottom
            for st in range(STATIONS):
                for d in depths:
                    x, y, rho = rows[d][line * STATIONS + st]
                    f.write("%g,%g,%d,%.4g\n" % (x, y, d, rho))

    # ground truth: each target's centre with and without it
    water_y, water_d = 130.0, 150.0
    water = {"name": "fault_water_zone", "kind": "low",
             "center": [geo.fault_x(water_y, water_d), water_y, water_d],
             "description": "water-bearing fault core (gouge + fractures)"}
    anomalies = []
    for a in (water, KARST, DIKE, BOSS, LENS):
        a = dict(a)
        x, y, d = a["center"]
        a["background"] = 10 ** geo.background(x, y, d)
        a["expected"] = 10 ** geo.model(x, y, d)
        anomalies.append(a)
    truth = {
        "description": "Mock ADMT-300 resistivity survey ground truth (generated earth model)",
        "columns": {"x": "m along line", "y": "m across lines", "z": "depth m (positive down)",
                    "resistivity": "ohm-m"},
        "seed": args.seed,
        "config": {"lines": LINES, "stations": STATIONS, "station_spacing": STATION_SPACING,
                   "line_spacing": LINE_SPACING, "depth_step": DEPTH_STEP, "max_depth": MAX_DEPTH,
                   "geology_seed": GEOLOGY_SEED, "noise": NOISE, "noise_at_max_depth": NOISE_AT_MAX_DEPTH,
                   "line_static": LINE_STATIC, "spike_rate": SPIKE_RATE,
                   "instrument_min": INSTRUMENT_MIN, "instrument_max": INSTRUMENT_MAX},
        "layers": LAYERS,
        "fault": FAULT,
        "anomalies": anomalies,
    }
    with open(os.path.join(args.out, "anomalies.json"), "w", newline="\n") as f:
        json.dump(truth, f, indent=2)
        f.write("\n")
    n = LINES * STATIONS * len(depths)
    print("wrote %d readings (%d lines x %d stations x %d depths) to %s" % (n, LINES, STATIONS, len(depths), args.out))


if __name__ == "__main__":
    main()
