#ifndef ADMT_MAINWINDOW_H
#define ADMT_MAINWINDOW_H

#include "ColorMap.h"
#include "Contours.h"
#include "IdwInterpolator.h"
#include "IsoSurface.h"
#include "OrbitCamera.h"
#include "Picking.h"
#include "SceneBuilder.h"
#include "SurveyArea.h"
#include "SurveyDataset.h"
#include "TerrainSurface.h"
#include "ThresholdFilter.h"
#include "VoxelGrid.h"
#include <QMainWindow>
#include <QPair>
#include <limits>

class CollapsibleSection;
class GLView;
class LegendWidget;
class QAction;
class QActionGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QMenu;
class QMimeData;
class QSettings;
class QSlider;
class QSpinBox;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    // Colour range: full data min/max, 2nd-98th percentile (ignores spikes), or user values.
    enum RangeMode { RangeFull = 0, RangeRobust, RangeCustom };
    // Value (resistivity) filter goals. Presets use data percentiles, so they work in any unit.
    enum FilterPreset { FilterOff = 0, FilterCustom, FilterLowest, FilterHighest, FilterMiddle };
    enum FilterOutside { OutsideHide = 0, OutsideDim };
    // How the ground surface is filled: coloured by elevation band (topographic map) or one plain colour.
    enum TerrainStyle { TerrainBands = 0, TerrainPlain };

    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Loads one or more CSV files (long or wide format) and rebuilds the scene.
    // Ground-elevation files (x, y, elevation) among them are loaded as the terrain.
    // interactive=false never shows dialogs (used by tests / command line).
    bool loadFiles(const QStringList &paths, bool interactive = true);

    // Real ground surface: x, y, elevation CSV(s). Survey depths are then measured down
    // from it, and contour lines are drawn on it. Kept when a new survey is loaded.
    bool loadTerrain(const QStringList &paths, bool interactive = true);
    bool loadTerrain(const QString &path, bool interactive = true) { return loadTerrain(QStringList() << path, interactive); }
    void clearTerrain();
    const TerrainSurface &terrain() const { return m_terrain; }
    const ContourSet &contours() const { return m_contours; }
    void setContourInterval(double metres);  // 0 = automatic

    // Area of interest: the ground is opened over this rectangle and only the volume
    // under it is drawn (surface elsewhere). Cut to the survey; false if it misses it.
    bool setArea(const SurveyArea &area);
    void clearArea();
    const SurveyArea &area() const { return m_area; }
    // Box dragged on the view (normalized device corners) -> area on the ground.
    void selectAreaFromView(const QPointF &ndcA, const QPointF &ndcB);
    // The volume being drawn: the selected area's part of the grid, or the whole grid.
    const VoxelGrid &viewGrid() const { return m_area.isValid() ? m_areaGrid : m_grid; }
    void setTerrainStyle(TerrainStyle style);
    TerrainStyle terrainStyle() const;
    void setTerrainOpacity(int percent);  // 0..100
    int terrainOpacity() const;

    // Programmatic control (also used by tests). Fractions are 0..1 of the colour range.
    void setThreshold(ThresholdFilter::Mode mode, double fraction);  // open-ended filter (command line)
    void setFilterPreset(FilterPreset preset);
    void setViewPreset(OrbitCamera::ViewPreset preset);  // camera and toolbar button
    void setFilterRange(double lo, double hi);    // data units, +-inf = open end; -> FilterCustom
    void setFilterOutside(FilterOutside mode);
    QPair<double, double> filterRange() const { return qMakePair(m_filterLo, m_filterHi); }
    bool filterActive() const;
    int bandVertexCount() const;
    void setIsoFraction(double fraction);
    void showIsoSurface(double fraction);   // tick the checkbox + set value
    void setColorScale(ColorMap::Scale scale);
    void setClassBreaks(const QVector<double> &breaks);  // edges for the Classes scale (data units)
    void setColorRange(double minValue, double maxValue);  // switches to RangeCustom
    void setRangeMode(RangeMode mode);
    void setAutoRange() { setRangeMode(RangeFull); }
    ColorMap colorMap() const { return currentColorMap(); }
    double thresholdValue() const;
    bool saveScreenshot(const QString &path);
    // 3D view + control panel (legend) composed into one image.
    bool saveWindowScreenshot(const QString &path);

    // Mouse probe at a view position in normalized device coordinates (-1..1, y up).
    PickResult probeAt(const QPointF &ndc);
    QString probeText() const { return m_probeText; }
    void clearProbe();

    const SurveyDataset &dataset() const { return m_data; }
    const VoxelGrid &grid() const { return m_grid; }
    GLView *view() const { return m_view; }
    QStringList recentFiles() const { return m_recent; }
    int visiblePointCount() const;
    int isoTriangleCount() const { return m_iso.triangleCount(); }
    int solidVertexCount() const;
    QString lastError() const { return m_lastError; }
    QString legendTitle() const;

protected:
    void closeEvent(QCloseEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private slots:
    void openFiles();
    void openFolder();
    void openMockData();
    void openTerrain();
    void rebuildContours();
    void updateTerrainLayers();
    void applyAreaEdits();
    void onSelectAreaToggled(bool on);
    void exportScreenshot();
    void rebuildGrid();
    void updateColors();
    void applyRangeEdits();
    void onScaleChanged();
    void applyBreaksEdit();
    void onRangeModeChanged(int mode);
    void updateFilter();
    void onFilterPresetChanged(int preset);
    void onFilterSliderMoved();
    void applyFilterEdits();
    void updateSlices();
    void updateSolid();
    void updateIso();
    void updateVisibility();
    void updateTransform();
    void onHover(const QPoint &pos);
    void toggleTheme();
    void showShortcuts();
    void about();

private:
    void buildUi();
    void buildActions();
    void buildMenus();
    void buildToolBar();
    void restoreSettings();
    void saveSettings();
    void applyTheme(int mode);
    void fitFormLabels();  // label column wide enough for every label in the current font
    void rememberFiles(const QStringList &paths);
    void updateRecentMenu();
    void updateStats();
    void autoGridResolution();
    void rebuildTerrainSurface();  // m_terrain + m_contours from the elevation points and survey extent
    void updateTerrainInfo();
    void updateElevationLegend();
    void resetSliceRanges();     // section sliders over viewGrid(), centred
    void syncAreaWidgets();
    static bool isElevationFile(const QString &path);
    void rangeFor(RangeMode mode, double *mn, double *mx) const;
    double sliderToValue(int pos) const;
    float isoValue() const;
    QString formatValue(double v) const;
    void computeIso();
    ColorMap currentColorMap() const;
    WorldTransform transform() const;
    void refreshAll();
    void fillRangeEdits(double mn, double mx);
    void presetRange(FilterPreset preset, double *lo, double *hi) const;
    void syncFilterWidgets();
    int filterValueToSlider(double v, bool isFrom) const;
    double filterSliderToValue(int pos, bool isFrom) const;
    static QStringList csvPathsFrom(const QMimeData *mime);
    static QStringList csvFilesInFolder(const QString &dir);  // sorted by name

    SurveyDataset m_data;
    VoxelGrid m_grid;
    TriangleMesh m_iso;
    QVector<int> m_visiblePoints;
    QVector<int> m_visibleVoxels;
    QString m_lastError;
    QString m_currentFile;
    QString m_probeText;
    QStringList m_recent;
    QVector<ElevationPoint> m_elevationPoints;
    QString m_terrainFile;
    TerrainSurface m_terrain;
    ContourSet m_contours;
    SurveyArea m_area;
    VoxelGrid m_areaGrid;
    QSettings *m_settings = nullptr;
    double m_robustMin = 0.0, m_robustMax = 1.0;
    double m_customMin = 0.0, m_customMax = 1.0;
    int m_shownRangeMode = RangeRobust;
    qint64 m_gridMs = 0;

    GLView *m_view = nullptr;
    LegendWidget *m_legend = nullptr;
    QMenu *m_recentMenu = nullptr;
    QAction *m_actOpen = nullptr, *m_actMock = nullptr, *m_actShot = nullptr, *m_actReset = nullptr;
    QAction *m_actOpenFolder = nullptr;
    QAction *m_actTerrain = nullptr, *m_actClearTerrain = nullptr;
    QAction *m_actSelectArea = nullptr, *m_actClearArea = nullptr;
    QAction *m_actTheme = nullptr;
    QAction *m_actView[4] = {nullptr, nullptr, nullptr, nullptr};
    QActionGroup *m_viewGroup = nullptr;
    QLabel *m_statsLabel = nullptr;
    QLabel *m_probeLabel = nullptr;

    QComboBox *m_colorMap = nullptr;
    QComboBox *m_scale = nullptr;
    QLabel *m_breaksLabel = nullptr;
    QLineEdit *m_breaksEdit = nullptr;   // class edges for the Classes scale
    ColorMap m_cmapBase;                 // carries the equal-count distribution + class breaks
    QComboBox *m_rangeMode = nullptr;
    QLineEdit *m_rangeMin = nullptr, *m_rangeMax = nullptr;
    QCheckBox *m_showPoints = nullptr, *m_showVoxels = nullptr, *m_showSlices = nullptr;
    QCheckBox *m_showIso = nullptr, *m_showBox = nullptr;
    QCheckBox *m_showSolid = nullptr, *m_cutaway = nullptr;
    QSpinBox *m_pointSize = nullptr;
    QDoubleSpinBox *m_exaggeration = nullptr;
    QCheckBox *m_showContours = nullptr, *m_showTerrain = nullptr;
    QDoubleSpinBox *m_contourInterval = nullptr;
    QComboBox *m_terrainStyle = nullptr;
    QSlider *m_terrainOpacity = nullptr;
    QLabel *m_terrainInfo = nullptr;
    QDoubleSpinBox *m_areaEdit[4] = {nullptr, nullptr, nullptr, nullptr};  // min x, max x, min y, max y
    QLabel *m_areaInfo = nullptr;
    class QToolButton *m_areaButton = nullptr;
    QComboBox *m_filterPreset = nullptr;
    QComboBox *m_filterOutside = nullptr;
    QSlider *m_filterFrom = nullptr, *m_filterTo = nullptr;
    QLineEdit *m_filterFromEdit = nullptr, *m_filterToEdit = nullptr;
    QLabel *m_filterStats = nullptr;
    double m_filterLo = -std::numeric_limits<double>::infinity();
    double m_filterHi = std::numeric_limits<double>::infinity();
    QCheckBox *m_sliceOn[3] = {nullptr, nullptr, nullptr};
    QSlider *m_slice[3] = {nullptr, nullptr, nullptr};
    QLabel *m_sliceLabel[3] = {nullptr, nullptr, nullptr};
    QSlider *m_isoSlider = nullptr;
    QLabel *m_isoLabel = nullptr;
    QSpinBox *m_res[3] = {nullptr, nullptr, nullptr};
    QDoubleSpinBox *m_idwPower = nullptr;
    QSpinBox *m_idwNeighbors = nullptr;
    QLabel *m_info = nullptr;
};

#endif
