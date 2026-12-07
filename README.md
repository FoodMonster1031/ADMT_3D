# ADMT 300 – 3D Geological Visualization

Qt 5.7 / OpenGL desktop application for visualising survey data from
**ADMT-300** natural-electric-field groundwater detectors in 3D.

## Features
- Load ADMT CSV data. **Long** format has one row per measurement. **Wide** format is the ADMT app's `Point,10m,20m,…` table per survey line. You can merge several files.
- **Solid volume** (default view): the interpolated model drawn as a lit, smoothly coloured 3D block. Colours are looked up per pixel, so gradients are continuous. A **cut-away corner** at the X / Y / Depth section sliders exposes the interior.
- **Point cloud** of measurements, coloured by resistivity (or potential), with a colour legend.
- **Custom colour scale** (Colour → Scale):
  - **Linear**: equal value steps get equal colour steps.
  - **Logarithmic**: each decade gets an equal share. Chosen automatically when the data spans 3 or more decades (e.g. 0.0001–200 Ω·m).
  - **Equal-count**: each colour covers the same number of readings (histogram equalisation), so subtle differences in the bulk of the data become visible. Colours are relative to the loaded survey.
  - **Classes**: one solid colour per class between your own edges (Class edges box, default `1, 10, 100` Ω·m → <1, 1–10, 10–100, >100). The edges are remembered between sessions.
  - The range can be **Robust** (2nd–98th percentile; the default, so spikes and instrument limits don't wash out the colours), Full data, or Custom min/max. Filter, threshold and iso sliders follow the chosen scale. An Equal-count or Classes choice is kept when new data is loaded.
- **IDW interpolation** into a voxel grid, with movable **X / Y / depth cross-sections**.
- **Resistivity filter** to show only a value range, e.g. 0.01–1 Ω·m, or open-ended ≤ / ≥:
  - Goal presets: *Lowest 15 % (conductive / water)*, *Highest 15 % (resistive / dry rock)*, *Middle 50 %*. They use the data's percentiles, so they work in any unit.
  - Set the range with From / To sliders or by typing exact values.
  - **Hide** removes everything outside the range per pixel and draws the matching zones as **closed 3D bodies**.
  - **Dim** greys out-of-range values on the volume faces.
  - The range is shaded on both colour bars, and a readout shows the share of points and of the volume. The hover probe sees through hidden values.
- **Iso-surface** using marching tetrahedra with smooth, gradient-based shading. Turn off the solid volume to see it in full.
- **Real ground surface with contour lines**: load an `x,y,elevation` file (station GPS / RTK heights or a DEM export) and the whole model hangs from the real terrain. Depths are measured down from the ground at each spot, and elevation contour lines are drawn on a see-through ground surface. Every 5th line is stronger and labelled. The interval is automatic or set by you, and the surface opacity is adjustable (Ground surface section, File → Load ground elevation, Ctrl+E).
  - **Fill**: *Elevation bands* (default) colours the ground by height between the contour lines, like a topographic map: green low ground, tan and brown slopes, pale high ground, with an **Elevation (m)** key in the view. *Plain* draws one neutral colour.
- **Look underground in one area**: click **Select area** (toolbar, key A), drag a box on the map, and the ground opens there. Only the 3D volume under that box is drawn, down to full depth, while the rest of the survey stays as the ground surface (bands and contour lines). You can also type exact X / Y ranges in the **Area** section, and **Show whole survey** (Shift+A) goes back. Sections, cut-away, filter, iso-surface and the hover probe all work inside the selected block.
- Orbit camera: left-drag to orbit, right-drag to pan, wheel to zoom, double-click to reset.
- **View presets** on the toolbar and keys 1–4: 3D, Top (plan), Front (X/depth section), Side (Y/depth section).
- **Hover probe**: point at the volume to read the value and its x / y / depth, honouring the cut-away.
- **In-view colour bar and axis gizmo**, so screenshots explain themselves.
- **Modern dark and light themes** (Ctrl+T), with collapsible control-panel sections.
- **Drag and drop** CSV files onto the window, plus a **recent files** list. Theme, palette, window layout and recent files are remembered between sessions.
- Choice of colour map, depth stretch, and PNG/JPG screenshot export. F1 lists all shortcuts.

## Data format

### ADMT export: one CSV per depth level
The usual input is the instrument export. Each depth level is its own file, with the depth on a line above the `x,y,resistivity` header, and there is no z column:

```
Depth: 50m
x,y,resistivity
0,0,0.00052
5,0,0.00061
```

- Select all the files with **File → Open** (multi-select), use **File → Open folder** (Ctrl+Shift+O), or drag the files or the whole folder onto the window. They are stacked into one 3D survey.
- Accepted depth lines include `Depth: 50m`, `depth=50`, `Depth,50`, `# depth 50 m`, `Z: 50`, `Depth (m): 50` and `深度：50m`.
- If a file has no depth line, the depth is taken from its name, e.g. `survey_50m.csv`, `admt_z050m.csv` or `depth_50.csv`. Otherwise you get a clear error.

### Single combined file
One row per measurement:

```
x,y,z,resistivity
0,0,10,120
5,0,10,150
10,0,10,180
0,0,20,80
```

| Column | Meaning |
|---|---|
| `x` | Metres along the survey line |
| `y` | Metres across lines (line offset) |
| `z` | **Depth below surface in metres, positive down** |
| `resistivity` | Ω·m. The legend, threshold and iso labels show this unit |

- Column names are case-insensitive, may be in any order, and may be separated by `,` `;` or tab.
- Without a `line_id` column, survey lines are grouped by `y` (`Y0`, `Y20`, …).
- Accepted alternatives:
  - `x_m`, `y_m`
  - `depth`, `depth_m`
  - `rho`, `resistivity_ohmm`
  - `potential_mv` (shown in mV)
  - ADMT app `Point,10m,20m,…` line tables

### Ground elevation (contour lines)
One row per height sample. Separators and column order work as for survey files:

```
x,y,elevation
0,0,417.01
5,0,418.09
```

| Column | Also accepted | Meaning |
|---|---|---|
| `x` | `x_m`, `easting`, `east` | Same local metres as the survey |
| `y` | `y_m`, `northing`, `north` | Same local metres as the survey |
| `elevation` | `elev`, `altitude`, `alt`, `height`, `surface`, `topo`, `z` | Ground height in metres, positive up (e.g. above sea level) |

- Load it with **File → Load ground elevation** (Ctrl+E), the **Load elevation…** button, `--terrain file.csv`, or just open or drop it together with the survey files. It is recognised by its header and kept when you load another survey.
- The heights are interpolated (inverse distance) onto a grid over the survey area, so scattered GPS points and dense DEM exports both work. The x / y values must use the survey's local coordinates.
- The ground is drawn exactly over the 3D data, so the surface and the volume always cover the same area and any box you select has an underground. Heights measured outside the survey still shape the surface near its edges.
- Without an elevation file the ground is flat, as before.

### Mock data
`scripts/generate_mock_data.py` writes the survey in both formats:
- `data/mock/layers/admt300_z010m.csv` … `z300m.csv`: one file per depth, like the ADMT export. **Demo (Ctrl+M)** loads these.
- `data/mock/admt300_survey.csv`: the same values in one combined file. A test checks that the two match exactly.
- `data/mock/anomalies.json`: the ground truth (see below).
- `data/mock/admt300_elevation.csv`: RTK-style ground heights at the 793 stations, written by `scripts/generate_mock_elevation.py` (414–448 m: a gentle slope, a hill to the north-east, a knoll to the south-west and a stream valley). **Demo** loads it too.

 The survey covers a 300 m × 240 m site: 13 lines 20 m apart × 61 stations at 5 m spacing, depths 10–300 m, and 23,790 rows. Values run from about 0.0002 to 200 Ω·m, like the field data.

The data comes from a geological earth model, modelled in log10(resistivity):

| Layer | Contact depth (m, undulating) | ~Ω·m |
|---|---|---|
| Clay / soil cover | 15 ± 4 | 0.0005 |
| Weathered zone | 60 ± 12 | 0.01 |
| Saturated gravel aquifer | 110 ± 14 | 0.2 |
| Fractured bedrock | 180 ± 16 | 6 |
| Fresh bedrock | – | 90–200 |

The model also includes:
- **Normal fault** dipping about 70°. The east block (the side the fault leans over) is dropped 30 m, and the fault core is a conductive water-bearing zone.
- **Water-filled karst cavity** beside the fault at 200 m.
- **Resistive dolerite dike** cutting through the cover and the aquifer.
- **Resistive granite boss** in the north-east, around 100–185 m deep.
- **Conductive clay lens** in the weathered zone in the north-west.
- **Natural variation within each layer** that is similar at neighbouring points, as in real rock. The similarity extends further sideways than vertically.

Measurement effects come from `--seed`; the geology stays fixed:
- Noise that grows with depth.
- A small constant offset per survey line.
- Rare spikes.
- Clipping to the instrument range of 0.0001–200.

The ground truth is in `data/mock/anomalies.json`. It lists the layers and the fault, and for each target its background value without the target.

To fetch real exports, run `python scripts/fetch_mock_data.py --url <csv-url>`. It saves to `data/raw/` after validating the header.

### Command line
```powershell
ADMT3D.exe survey.csv                          # open interactively
ADMT3D.exe --log --range 0.0001,200 survey.csv  # fixed log colour range
ADMT3D.exe --equal-count survey.csv             # colours by number of readings
ADMT3D.exe --classes 1,10,100 survey.csv        # solid classes <1, 1-10, 10-100, >100
ADMT3D.exe --window-screenshot out.png survey.csv   # render view + legend, then exit
ADMT3D.exe --terrain elevation.csv survey.csv       # real ground surface with contour lines
ADMT3D.exe --contour-interval 5 --view top --terrain elevation.csv survey.csv  # 5 m contours, plan view
ADMT3D.exe --terrain-style plain --terrain-opacity 40 --terrain elevation.csv survey.csv  # plain, more see-through
ADMT3D.exe --area 40,110,20,75 --terrain elevation.csv survey.csv  # underground only for x 40-110, y 20-75 m
```

## Build, test, package (local CI/CD)
Requirements: Qt 5.7.0 MinGW 5.3 (`C:\Qt\Qt5.7.0`) and Python 3.

```powershell
powershell -ExecutionPolicy Bypass -File ci\build_and_test.ps1          # full pipeline
powershell -ExecutionPolicy Bypass -File ci\build_and_test.ps1 -SkipPackage
powershell -ExecutionPolicy Bypass -File ci\install_hooks.ps1           # run CI on git push
```

The pipeline stages are Environment → Data (generator and Python tests) → Build (qmake and mingw32-make) →
Test (15 QtTest suites, with xUnit XML in `build/test-results`) → Package (windeployqt and a zip in `dist/`).

### Hosted CI (GitHub Actions)
`.github/workflows/ci.yml` runs on every push and pull request (Ubuntu, Qt 5 from the distribution packages):
it checks that the mock elevation file matches its generator, builds everything, runs all QtTest suites headless
(xUnit XML uploaded as an artifact) and renders the demo with the ground surface to a screenshot under a virtual display.
The code stays compatible with Qt 5.7 / MinGW 5.3 for the Windows package.

## Layout
| Path | Contents |
|---|---|
| `core/` | Static library with no GL code: CSV loader, dataset, colour maps, IDW, voxel grid, threshold, iso-surface, ground surface (`TerrainSurface`), contour lines (`Contours`), camera, scene builder |
| `app/` | Qt Widgets UI: `MainWindow`, `GLView` (QOpenGLWidget), legend, wide-format import dialog |
| `tests/` | QtTest suites (unit, integration on mock data, GUI smoke) and CSV fixtures |
| `scripts/` | Mock data generator, fetch script, Python tests |
| `ci/` | Pipeline script and git hook installer |
