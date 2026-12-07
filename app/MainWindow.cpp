#include "MainWindow.h"
#include "CollapsibleSection.h"
#include "CsvLoader.h"
#include "GLView.h"
#include "LegendWidget.h"
#include "RecentFiles.h"
#include "SceneBuilder.h"
#include "Theme.h"
#include "WideImportDialog.h"

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDoubleValidator>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>
#include <limits>
#include <initializer_list>
#include <algorithm>

static const int kSliderSteps = 1000;

namespace {

// Tests and portable setups can redirect settings with ADMT_SETTINGS_FILE=<ini path>.
QSettings *createSettings(QObject *parent)
{
    const QByteArray file = qgetenv("ADMT_SETTINGS_FILE");
    if (!file.isEmpty())
        return new QSettings(QString::fromLocal8Bit(file), QSettings::IniFormat, parent);
    return new QSettings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("ADMT"),
                         QStringLiteral("ADMT3D"), parent);
}

QFormLayout *newForm()
{
    auto *f = new QFormLayout;
    f->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    f->setHorizontalSpacing(10);
    f->setVerticalSpacing(7);
    return f;
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(tr("ADMT 3D"));
    setAcceptDrops(true);
    resize(1440, 900);
    m_settings = createSettings(this);
    buildUi();
    buildActions();
    buildMenus();
    buildToolBar();
    updateTerrainInfo();
    syncAreaWidgets();
    restoreSettings();
    statusBar()->showMessage(tr("Drop a CSV file onto the window, press Ctrl+O to open one, or Ctrl+M for the demo survey."));
}

MainWindow::~MainWindow() {}

// ---------------------------------------------------------------- UI setup
void MainWindow::buildUi()
{
    m_view = new GLView(this);
    setCentralWidget(m_view);
    connect(m_view, &GLView::hoverMoved, this, &MainWindow::onHover);
    connect(m_view, &GLView::hoverLeft, this, &MainWindow::clearProbe);
    connect(m_view, &GLView::cameraChanged, this, &MainWindow::clearProbe);

    auto *panel = new QWidget;
    panel->setObjectName("controlPanel");
    auto *vbox = new QVBoxLayout(panel);
    vbox->setContentsMargins(8, 8, 8, 8);
    vbox->setSpacing(8);

    auto addSection = [vbox](const QString &title, const char *name, QLayout *content,
                             bool expanded) -> CollapsibleSection * {
        auto *s = new CollapsibleSection(title);
        s->setObjectName(QLatin1String(name));
        s->setContentLayout(content);
        s->setExpanded(expanded);
        vbox->addWidget(s);
        return s;
    };

    // Dataset summary
    auto *dsl = new QVBoxLayout;
    m_info = new QLabel(tr("No data loaded."));
    m_info->setObjectName("muted");
    m_info->setWordWrap(true);
    m_info->setTextFormat(Qt::RichText);
    dsl->addWidget(m_info);
    addSection(tr("Dataset"), "datasetSection", dsl, true);

    // Display
    auto *df = newForm();
    m_showSolid = new QCheckBox(tr("Solid volume"));
    m_showSolid->setObjectName("showSolidCheck");
    m_showSolid->setChecked(true);
    m_showSolid->setToolTip(tr("Interpolated model as a smooth, lit 3D block."));
    m_cutaway = new QCheckBox(tr("Cut-away corner"));
    m_cutaway->setObjectName("cutawayCheck");
    m_cutaway->setChecked(true);
    m_cutaway->setToolTip(tr("Removes the top corner at the X / Y / Depth section positions to look inside."));
    m_showPoints = new QCheckBox(tr("Survey points"));
    m_showPoints->setObjectName("showPointsCheck");
    m_showVoxels = new QCheckBox(tr("Interpolated voxels"));
    m_showSlices = new QCheckBox(tr("Cross-section planes"));
    m_showIso = new QCheckBox(tr("Iso-surface"));
    m_showIso->setObjectName("showIsoCheck");
    m_showBox = new QCheckBox(tr("Bounding box && labels"));
    m_showBox->setChecked(true);
    connect(m_cutaway, &QCheckBox::toggled, this, &MainWindow::updateSolid);
    for (QCheckBox *c : {m_showSolid, m_showPoints, m_showVoxels, m_showSlices, m_showIso, m_showBox}) {
        df->addRow(c);
        connect(c, &QCheckBox::toggled, this, &MainWindow::updateVisibility);
        if (c == m_showSolid) {  // indented sub-option
            auto *row = new QHBoxLayout;
            row->setContentsMargins(22, 0, 0, 0);
            row->addWidget(m_cutaway);
            df->addRow(row);
            connect(m_showSolid, &QCheckBox::toggled, m_cutaway, &QWidget::setEnabled);
        }
    }
    m_pointSize = new QSpinBox;
    m_pointSize->setRange(1, 30);
    m_pointSize->setValue(6);
    m_pointSize->setSuffix(tr(" px"));
    df->addRow(tr("Point size"), m_pointSize);
    connect(m_pointSize, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this,
            [this](int v) { m_view->setPointSize(v); });
    m_exaggeration = new QDoubleSpinBox;
    m_exaggeration->setRange(0.1, 10.0);
    m_exaggeration->setSingleStep(0.1);
    m_exaggeration->setValue(1.0);
    m_exaggeration->setSuffix(tr(" ×"));
    m_exaggeration->setToolTip(tr("Stretch the depth axis to make thin layers easier to see."));
    df->addRow(tr("Depth stretch"), m_exaggeration);
    connect(m_exaggeration, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this,
            &MainWindow::updateTransform);
    addSection(tr("Display"), "displaySection", df, true);

    // Ground surface (terrain) and its elevation contours
    auto *gf = newForm();
    m_terrainInfo = new QLabel;
    m_terrainInfo->setObjectName("muted");
    m_terrainInfo->setWordWrap(true);
    gf->addRow(m_terrainInfo);
    m_showContours = new QCheckBox(tr("Contour lines"));
    m_showContours->setObjectName("showContoursCheck");
    m_showContours->setChecked(true);
    m_showContours->setToolTip(tr("Elevation contour lines of the real ground surface; every 5th line is stronger and labelled."));
    m_showTerrain = new QCheckBox(tr("Ground surface"));
    m_showTerrain->setObjectName("showTerrainCheck");
    m_showTerrain->setChecked(true);
    m_showTerrain->setToolTip(tr("The see-through ground surface the survey depths are measured from."));
    gf->addRow(m_showContours);
    gf->addRow(m_showTerrain);
    m_terrainStyle = new QComboBox;
    m_terrainStyle->setObjectName("terrainStyleCombo");
    m_terrainStyle->addItems(QStringList() << tr("Elevation bands") << tr("Plain"));
    m_terrainStyle->setToolTip(tr("Elevation bands: the ground is coloured by height between the contour lines, "
                                  "like a topographic map (green low, brown and pale high).\n"
                                  "Plain: one neutral colour."));
    gf->addRow(tr("Fill"), m_terrainStyle);
    connect(m_terrainStyle, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &MainWindow::updateTerrainLayers);
    connect(m_showContours, &QCheckBox::toggled, this, &MainWindow::updateVisibility);
    connect(m_showTerrain, &QCheckBox::toggled, this, &MainWindow::updateVisibility);
    m_contourInterval = new QDoubleSpinBox;
    m_contourInterval->setObjectName("contourIntervalSpin");
    m_contourInterval->setRange(0.0, 1000.0);
    m_contourInterval->setDecimals(1);
    m_contourInterval->setSingleStep(1.0);
    m_contourInterval->setSuffix(tr(" m"));
    m_contourInterval->setSpecialValueText(tr("auto"));
    m_contourInterval->setToolTip(tr("Height between contour lines; \"auto\" picks a round step for the relief."));
    gf->addRow(tr("Interval"), m_contourInterval);
    connect(m_contourInterval, static_cast<void (QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this,
            &MainWindow::rebuildContours);
    m_terrainOpacity = new QSlider(Qt::Horizontal);
    m_terrainOpacity->setObjectName("terrainOpacitySlider");
    m_terrainOpacity->setRange(0, 100);
    m_terrainOpacity->setValue(75);
    gf->addRow(tr("Opacity"), m_terrainOpacity);
    connect(m_terrainOpacity, &QSlider::valueChanged, this, [this](int v) { m_view->setTerrainOpacity(v / 100.0f); });
    m_view->setTerrainOpacity(m_terrainOpacity->value() / 100.0f);
    auto *terrainButtons = new QHBoxLayout;
    auto *loadTerrainBtn = new QPushButton(tr("Load elevation..."));
    loadTerrainBtn->setCursor(Qt::PointingHandCursor);
    connect(loadTerrainBtn, &QPushButton::clicked, this, &MainWindow::openTerrain);
    auto *clearTerrainBtn = new QPushButton(tr("Remove"));
    clearTerrainBtn->setObjectName("clearTerrainButton");
    clearTerrainBtn->setCursor(Qt::PointingHandCursor);
    connect(clearTerrainBtn, &QPushButton::clicked, this, &MainWindow::clearTerrain);
    terrainButtons->addWidget(loadTerrainBtn, 1);
    terrainButtons->addWidget(clearTerrainBtn);
    gf->addRow(terrainButtons);
    addSection(tr("Ground surface"), "terrainSection", gf, true);

    // Area of interest: open the ground over a rectangle and show the volume under it
    auto *af = newForm();
    m_areaInfo = new QLabel;
    m_areaInfo->setObjectName("muted");
    m_areaInfo->setWordWrap(true);
    af->addRow(m_areaInfo);
    m_areaButton = new QToolButton;
    m_areaButton->setObjectName("selectAreaButton");
    m_areaButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_areaButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    af->addRow(m_areaButton);
    const char *areaNames[4] = {"areaMinX", "areaMaxX", "areaMinY", "areaMaxY"};
    for (int k = 0; k < 4; ++k) {
        m_areaEdit[k] = new QDoubleSpinBox;
        m_areaEdit[k]->setObjectName(QLatin1String(areaNames[k]));
        m_areaEdit[k]->setRange(-1e7, 1e7);
        m_areaEdit[k]->setDecimals(1);
        m_areaEdit[k]->setSuffix(tr(" m"));
        m_areaEdit[k]->setKeyboardTracking(false);
        connect(m_areaEdit[k], &QDoubleSpinBox::editingFinished, this, &MainWindow::applyAreaEdits);
    }
    for (int axis = 0; axis < 2; ++axis) {
        auto *row = new QHBoxLayout;
        row->addWidget(m_areaEdit[axis * 2], 1);
        auto *dash = new QLabel(QStringLiteral("–"));
        row->addWidget(dash);
        row->addWidget(m_areaEdit[axis * 2 + 1], 1);
        af->addRow(axis == 0 ? tr("X") : tr("Y"), row);
    }
    auto *wholeBtn = new QPushButton(tr("Show whole survey"));
    wholeBtn->setObjectName("clearAreaButton");
    wholeBtn->setCursor(Qt::PointingHandCursor);
    connect(wholeBtn, &QPushButton::clicked, this, &MainWindow::clearArea);
    af->addRow(wholeBtn);
    addSection(tr("Area"), "areaSection", af, true);

    // Colour
    auto *cf = newForm();
    m_colorMap = new QComboBox;
    m_colorMap->setObjectName("colorMapCombo");
    m_colorMap->addItems(ColorMap::names());
    m_colorMap->setCurrentIndex(ColorMap::Jet);
    connect(m_colorMap, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &MainWindow::updateColors);
    cf->addRow(tr("Palette"), m_colorMap);
    m_scale = new QComboBox;
    m_scale->setObjectName("scaleCombo");
    m_scale->addItems(ColorMap::scaleNames());
    m_scale->setToolTip(tr("Linear: equal value steps get equal colour steps.\n"
                           "Logarithmic: each decade gets an equal share (e.g. 0.0001 - 200);\n"
                           "  chosen automatically when the data spans 3 or more decades.\n"
                           "Equal-count: each colour covers the same number of readings,\n"
                           "  so subtle differences in the bulk of the data become visible.\n"
                           "Classes: one solid colour per class between your own breaks."));
    connect(m_scale, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &MainWindow::onScaleChanged);
    cf->addRow(tr("Scale"), m_scale);
    m_breaksEdit = new QLineEdit;
    m_breaksEdit->setObjectName("classBreaksEdit");
    m_breaksEdit->setText(ColorMap::formatBreaks(m_cmapBase.classBreaks()));
    m_breaksEdit->setPlaceholderText(tr("e.g. 1, 10, 100"));
    m_breaksEdit->setToolTip(tr("Class edges in data units, separated by commas.\n"
                                "1, 10, 100 gives four classes: <1, 1-10, 10-100 and >100.\n"
                                "Edges outside the colour range are ignored."));
    connect(m_breaksEdit, &QLineEdit::editingFinished, this, &MainWindow::applyBreaksEdit);
    m_breaksLabel = new QLabel(tr("Class edges"));
    cf->addRow(m_breaksLabel, m_breaksEdit);
    m_breaksLabel->hide();
    m_breaksEdit->hide();
    m_rangeMode = new QComboBox;
    m_rangeMode->setObjectName("rangeModeCombo");
    m_rangeMode->addItems(QStringList() << tr("Full data") << tr("Robust (2–98 %)") << tr("Custom"));
    m_rangeMode->setCurrentIndex(RangeRobust);
    m_rangeMode->setToolTip(tr("Robust ignores the lowest and highest 2 % (spikes, instrument limits)\n"
                               "so the colours use the range where most of the data lies."));
    connect(m_rangeMode, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &MainWindow::onRangeModeChanged);
    cf->addRow(tr("Range"), m_rangeMode);
    m_rangeMin = new QLineEdit;
    m_rangeMin->setObjectName("rangeMinEdit");
    m_rangeMin->setPlaceholderText(tr("min"));
    m_rangeMax = new QLineEdit;
    m_rangeMax->setObjectName("rangeMaxEdit");
    m_rangeMax->setPlaceholderText(tr("max"));
    for (QLineEdit *e : {m_rangeMin, m_rangeMax}) {
        auto *v = new QDoubleValidator(e);
        v->setNotation(QDoubleValidator::ScientificNotation);  // accepts 0.00025 and 2.5e-4
        v->setLocale(QLocale::c());
        e->setValidator(v);
        e->setEnabled(false);
        connect(e, &QLineEdit::editingFinished, this, &MainWindow::applyRangeEdits);
    }
    auto *mm = new QHBoxLayout;
    mm->setSpacing(6);
    mm->addWidget(m_rangeMin);
    mm->addWidget(new QLabel(QStringLiteral("–")));
    mm->addWidget(m_rangeMax);
    cf->addRow(tr("Min / Max"), mm);
    m_legend = new LegendWidget;
    cf->addRow(m_legend);
    addSection(tr("Colour"), "colourSection", cf, true);

    // Value filter: show only a resistivity band
    auto *tf = newForm();
    m_filterPreset = new QComboBox;
    m_filterPreset->setObjectName("filterPresetCombo");
    m_filterPreset->addItems(QStringList() << tr("Off — show all values") << tr("Custom range")
                                           << tr("Lowest 15 % · conductive / water")
                                           << tr("Highest 15 % · resistive / dry rock")
                                           << tr("Middle 50 %"));
    m_filterPreset->setToolTip(tr("Pick what you are looking for. Presets use the data's own distribution (percentiles), then you can fine-tune From / To."));
    connect(m_filterPreset, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &MainWindow::onFilterPresetChanged);
    tf->addRow(tr("Goal"), m_filterPreset);

    m_filterFrom = new QSlider(Qt::Horizontal);
    m_filterFrom->setObjectName("filterFromSlider");
    m_filterTo = new QSlider(Qt::Horizontal);
    m_filterTo->setObjectName("filterToSlider");
    m_filterFromEdit = new QLineEdit;
    m_filterFromEdit->setObjectName("filterFromEdit");
    m_filterToEdit = new QLineEdit;
    m_filterToEdit->setObjectName("filterToEdit");
    QSlider *sliders[2] = {m_filterFrom, m_filterTo};
    QLineEdit *edits[2] = {m_filterFromEdit, m_filterToEdit};
    const QString rowNames[2] = {tr("From"), tr("To")};
    for (int i = 0; i < 2; ++i) {
        sliders[i]->setRange(0, kSliderSteps);
        sliders[i]->setValue(i == 0 ? 0 : kSliderSteps);
        sliders[i]->setToolTip(i == 0 ? tr("Lower limit (far left = no lower limit)")
                                      : tr("Upper limit (far right = no upper limit)"));
        connect(sliders[i], &QSlider::valueChanged, this, &MainWindow::onFilterSliderMoved);
        auto *v = new QDoubleValidator(edits[i]);
        v->setNotation(QDoubleValidator::ScientificNotation);
        v->setLocale(QLocale::c());
        edits[i]->setValidator(v);
        edits[i]->setPlaceholderText(tr("no limit"));
        edits[i]->setMaximumWidth(92);
        edits[i]->setToolTip(tr("Exact value, e.g. 0.005 or 5e-3. Leave empty for no limit."));
        connect(edits[i], &QLineEdit::editingFinished, this, &MainWindow::applyFilterEdits);
        auto *row = new QHBoxLayout;
        row->setSpacing(6);
        row->addWidget(sliders[i], 1);
        row->addWidget(edits[i]);
        tf->addRow(rowNames[i], row);
    }

    m_filterOutside = new QComboBox;
    m_filterOutside->setObjectName("filterOutsideCombo");
    m_filterOutside->addItems(QStringList() << tr("Hide — show 3D bodies") << tr("Dim — grey on the faces"));
    m_filterOutside->setToolTip(tr("Hide: everything outside the range disappears and the selected zones are drawn as solid 3D bodies."
                                   "Dim: the volume stays, values outside the range are greyed."));
    connect(m_filterOutside, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &MainWindow::updateFilter);
    tf->addRow(tr("Outside"), m_filterOutside);

    m_filterStats = new QLabel(tr("Showing all values."));
    m_filterStats->setObjectName("muted");
    m_filterStats->setWordWrap(true);
    tf->addRow(m_filterStats);
    addSection(tr("Resistivity filter"), "filterSection", tf, true);

    // Sections / cut-away position
    auto *sf = newForm();
    const char *names[3] = {"sliceXSlider", "sliceYSlider", "sliceZSlider"};
    const QString labels[3] = {tr("X (along line)"), tr("Y (across lines)"), tr("Depth")};
    for (int a = 0; a < 3; ++a) {
        m_sliceOn[a] = new QCheckBox(labels[a]);
        m_sliceOn[a]->setChecked(a != 0);
        m_sliceOn[a]->setToolTip(tr("Show this plane when \"Cross-section planes\" is on."));
        m_slice[a] = new QSlider(Qt::Horizontal);
        m_slice[a]->setObjectName(names[a]);
        m_slice[a]->setRange(0, 0);
        m_sliceLabel[a] = new QLabel(QStringLiteral("-"));
        m_sliceLabel[a]->setObjectName("valueChip");
        m_sliceLabel[a]->setMinimumWidth(62);
        m_sliceLabel[a]->setAlignment(Qt::AlignCenter);
        auto *row = new QHBoxLayout;
        row->addWidget(m_slice[a], 1);
        row->addWidget(m_sliceLabel[a]);
        sf->addRow(m_sliceOn[a], row);
        connect(m_sliceOn[a], &QCheckBox::toggled, this, &MainWindow::updateSlices);
        connect(m_slice[a], &QSlider::valueChanged, this, &MainWindow::updateSlices);
    }
    auto *hint = new QLabel(tr("These positions also set the cut-away corner."));
    hint->setObjectName("muted");
    hint->setWordWrap(true);
    sf->addRow(hint);
    addSection(tr("Sections && cut-away"), "sectionsSection", sf, true);

    // Iso-surface
    auto *isf = newForm();
    m_isoSlider = new QSlider(Qt::Horizontal);
    m_isoSlider->setRange(0, kSliderSteps);
    m_isoSlider->setValue(kSliderSteps / 4);
    m_isoLabel = new QLabel(QStringLiteral("-"));
    m_isoLabel->setObjectName("muted");
    isf->addRow(tr("Iso value"), m_isoSlider);
    isf->addRow(QString(), m_isoLabel);
    auto *isoHint = new QLabel(tr("Turn on \"Iso-surface\" in Display. Hide the solid volume to see it whole."));
    isoHint->setObjectName("muted");
    isoHint->setWordWrap(true);
    isf->addRow(isoHint);
    connect(m_isoSlider, &QSlider::valueChanged, this, &MainWindow::updateIso);
    addSection(tr("Iso-surface"), "isoSection", isf, false);

    // Interpolation
    auto *inf = newForm();
    const QString resNames[3] = {tr("Grid X"), tr("Grid Y"), tr("Grid depth")};
    for (int a = 0; a < 3; ++a) {
        m_res[a] = new QSpinBox;
        m_res[a]->setRange(2, 128);
        m_res[a]->setValue(24);
        m_res[a]->setSuffix(tr(" nodes"));
        inf->addRow(resNames[a], m_res[a]);
    }
    m_idwPower = new QDoubleSpinBox;
    m_idwPower->setRange(0.5, 6.0);
    m_idwPower->setSingleStep(0.5);
    m_idwPower->setValue(2.0);
    m_idwPower->setToolTip(tr("Higher power = sharper, more local interpolation."));
    inf->addRow(tr("IDW power"), m_idwPower);
    m_idwNeighbors = new QSpinBox;
    m_idwNeighbors->setRange(0, 64);
    m_idwNeighbors->setValue(8);
    m_idwNeighbors->setSpecialValueText(tr("all"));
    inf->addRow(tr("Neighbours"), m_idwNeighbors);
    auto *rebuild = new QPushButton(tr("Rebuild grid"));
    rebuild->setObjectName("primary");
    rebuild->setCursor(Qt::PointingHandCursor);
    connect(rebuild, &QPushButton::clicked, this, &MainWindow::rebuildGrid);
    inf->addRow(rebuild);
    addSection(tr("Interpolation"), "interpolationSection", inf, false);

    vbox->addStretch();

    // Long choices ("Highest 15 % · resistive / dry rock") must not make the field column so wide
    // that the labels get squeezed; the drop-down list still shows every choice in full.
    for (QComboBox *combo : panel->findChildren<QComboBox *>()) {
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(10);
    }

    auto *scroll = new QScrollArea;
    scroll->setWidget(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMinimumWidth(360);
    auto *dock = new QDockWidget(tr("Controls"), this);
    dock->setObjectName("controlsDock");
    dock->setWidget(scroll);
    dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable |
                      QDockWidget::DockWidgetClosable);
    addDockWidget(Qt::RightDockWidgetArea, dock);

    m_probeLabel = new QLabel;
    m_statsLabel = new QLabel;
    statusBar()->addWidget(m_probeLabel, 1);
    statusBar()->addPermanentWidget(m_statsLabel);
}

void MainWindow::buildActions()
{
    m_actOpen = new QAction(style()->standardIcon(QStyle::SP_DialogOpenButton), tr("Open"), this);
    m_actOpen->setObjectName("actOpen");
    m_actOpen->setShortcut(QKeySequence::Open);
    m_actOpen->setToolTip(tr("Open CSV survey files (Ctrl+O)"));
    connect(m_actOpen, &QAction::triggered, this, &MainWindow::openFiles);

    m_actOpenFolder = new QAction(style()->standardIcon(QStyle::SP_DirOpenIcon), tr("Open folder..."), this);
    m_actOpenFolder->setObjectName("actOpenFolder");
    m_actOpenFolder->setShortcut(QKeySequence(Qt::CTRL + Qt::SHIFT + Qt::Key_O));
    m_actOpenFolder->setToolTip(tr("Open every CSV in a folder, e.g. one exported file per depth (Ctrl+Shift+O)"));
    connect(m_actOpenFolder, &QAction::triggered, this, &MainWindow::openFolder);

    m_actTerrain = new QAction(tr("Load ground &elevation..."), this);
    m_actTerrain->setObjectName("actLoadTerrain");
    m_actTerrain->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_E));
    m_actTerrain->setToolTip(tr("Load the real ground surface (x, y, elevation CSV) to draw contour lines (Ctrl+E)"));
    connect(m_actTerrain, &QAction::triggered, this, &MainWindow::openTerrain);
    m_actClearTerrain = new QAction(tr("Remove ground elevation"), this);
    m_actClearTerrain->setObjectName("actClearTerrain");
    connect(m_actClearTerrain, &QAction::triggered, this, &MainWindow::clearTerrain);

    m_actSelectArea = new QAction(tr("Select area"), this);
    m_actSelectArea->setObjectName("actSelectArea");
    m_actSelectArea->setCheckable(true);
    m_actSelectArea->setShortcut(QKeySequence(Qt::Key_A));
    m_actSelectArea->setToolTip(tr("Drag a box on the map to open the ground there and see the 3D volume below (A)"));
    connect(m_actSelectArea, &QAction::toggled, this, &MainWindow::onSelectAreaToggled);
    m_areaButton->setDefaultAction(m_actSelectArea);
    m_actClearArea = new QAction(tr("Show whole survey"), this);
    m_actClearArea->setObjectName("actClearArea");
    m_actClearArea->setShortcut(QKeySequence(Qt::SHIFT + Qt::Key_A));
    connect(m_actClearArea, &QAction::triggered, this, &MainWindow::clearArea);
    auto *cancel = new QAction(this);  // Esc leaves area selection
    cancel->setShortcut(QKeySequence(Qt::Key_Escape));
    connect(cancel, &QAction::triggered, this, [this]() { m_actSelectArea->setChecked(false); });
    addAction(cancel);

    m_actMock = new QAction(style()->standardIcon(QStyle::SP_FileDialogContentsView), tr("Demo"), this);
    m_actMock->setObjectName("actMock");
    m_actMock->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_M));
    m_actMock->setToolTip(tr("Load the demo survey (Ctrl+M)"));
    connect(m_actMock, &QAction::triggered, this, &MainWindow::openMockData);

    m_actShot = new QAction(style()->standardIcon(QStyle::SP_DialogSaveButton), tr("Screenshot"), this);
    m_actShot->setObjectName("actScreenshot");
    m_actShot->setShortcut(QKeySequence::Save);
    m_actShot->setToolTip(tr("Save the 3D view as an image (Ctrl+S)"));
    connect(m_actShot, &QAction::triggered, this, &MainWindow::exportScreenshot);

    m_actReset = new QAction(style()->standardIcon(QStyle::SP_BrowserReload), tr("Reset"), this);
    m_actReset->setObjectName("actResetView");
    m_actReset->setShortcut(QKeySequence(Qt::Key_R));
    m_actReset->setToolTip(tr("Reset the camera (R or double-click)"));
    connect(m_actReset, &QAction::triggered, this, [this]() {
        m_view->setViewPreset(OrbitCamera::Perspective3D);
        m_actView[0]->setChecked(true);
    });

    m_viewGroup = new QActionGroup(this);
    m_viewGroup->setExclusive(true);
    const char *names[4] = {"actView3D", "actViewTop", "actViewFront", "actViewSide"};
    const QString texts[4] = {tr("3D"), tr("Top"), tr("Front"), tr("Side")};
    const QString tips[4] = {tr("Perspective view (1)"), tr("Plan view from above (2)"),
                             tr("Section along the lines: X / depth (3)"),
                             tr("Section across the lines: Y / depth (4)")};
    const int keys[4] = {Qt::Key_1, Qt::Key_2, Qt::Key_3, Qt::Key_4};
    for (int i = 0; i < 4; ++i) {
        m_actView[i] = new QAction(texts[i], this);
        m_actView[i]->setObjectName(QLatin1String(names[i]));
        m_actView[i]->setCheckable(true);
        m_actView[i]->setShortcut(QKeySequence(keys[i]));
        m_actView[i]->setToolTip(tips[i]);
        m_viewGroup->addAction(m_actView[i]);
        const OrbitCamera::ViewPreset preset = OrbitCamera::ViewPreset(i);
        connect(m_actView[i], &QAction::triggered, this, [this, preset]() { m_view->setViewPreset(preset); });
    }
    m_actView[0]->setChecked(true);
    // turning the camera by hand leaves Top/Front/Side: it is a free 3D view now
    connect(m_view, &GLView::orbited, this, [this]() {
        if (!m_actView[0]->isChecked())
            m_actView[0]->setChecked(true);
    });
    connect(m_view, &GLView::areaDragged, this, &MainWindow::selectAreaFromView);

    m_actTheme = new QAction(tr("Light theme"), this);
    m_actTheme->setObjectName("actToggleTheme");
    m_actTheme->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_T));
    m_actTheme->setToolTip(tr("Switch between dark and light theme (Ctrl+T)"));
    connect(m_actTheme, &QAction::triggered, this, &MainWindow::toggleTheme);
}

void MainWindow::buildMenus()
{
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(m_actOpen);
    file->addAction(m_actOpenFolder);
    m_recentMenu = file->addMenu(tr("Open &recent"));
    file->addAction(m_actMock);
    file->addSeparator();
    file->addAction(m_actTerrain);
    file->addAction(m_actClearTerrain);
    file->addSeparator();
    file->addAction(m_actShot);
    file->addSeparator();
    QAction *quit = file->addAction(tr("E&xit"), this, SLOT(close()));
    quit->setShortcut(QKeySequence::Quit);

    QMenu *view = menuBar()->addMenu(tr("&View"));
    for (QAction *a : m_actView)
        view->addAction(a);
    view->addAction(m_actReset);
    view->addSeparator();
    view->addAction(m_actSelectArea);
    view->addAction(m_actClearArea);
    view->addSeparator();
    view->addAction(m_actTheme);
    if (QDockWidget *dock = findChild<QDockWidget *>("controlsDock")) {
        QAction *panel = dock->toggleViewAction();
        panel->setText(tr("Control panel"));
        panel->setShortcut(QKeySequence(Qt::Key_F9));
        view->addAction(panel);
    }

    QMenu *help = menuBar()->addMenu(tr("&Help"));
    QAction *keys = help->addAction(tr("&Keyboard shortcuts"), this, SLOT(showShortcuts()));
    keys->setShortcut(QKeySequence::HelpContents);
    help->addAction(tr("&About"), this, SLOT(about()));
}

void MainWindow::buildToolBar()
{
    QToolBar *tb = addToolBar(tr("Main"));
    tb->setObjectName("mainToolBar");
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    tb->setIconSize(QSize(18, 18));
    tb->addAction(m_actOpen);
    tb->addAction(m_actMock);
    tb->addSeparator();
    for (QAction *a : m_actView)
        tb->addAction(a);
    tb->addAction(m_actReset);
    tb->addSeparator();
    tb->addAction(m_actSelectArea);
    tb->addSeparator();
    tb->addAction(m_actShot);
    auto *spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    tb->addAction(m_actTheme);
}

// ---------------------------------------------------------------- settings & theme
void MainWindow::restoreSettings()
{
    applyTheme(m_settings->value("ui/theme", int(Theme::Dark)).toInt());
    const int cmap = m_settings->value("ui/colorMap", int(ColorMap::Jet)).toInt();
    if (cmap >= 0 && cmap < m_colorMap->count())
        m_colorMap->setCurrentIndex(cmap);
    QVector<double> breaks;
    if (ColorMap::parseBreaks(m_settings->value("ui/classBreaks").toString(), &breaks)) {
        m_cmapBase.setClassBreaks(breaks);
        m_breaksEdit->setText(ColorMap::formatBreaks(breaks));
    }
    m_recent = m_settings->value("recentFiles").toStringList();
    updateRecentMenu();
    const QByteArray geo = m_settings->value("window/geometry").toByteArray();
    if (!geo.isEmpty())
        restoreGeometry(geo);
    const QByteArray state = m_settings->value("window/state").toByteArray();
    if (!state.isEmpty())
        restoreState(state);
}

void MainWindow::saveSettings()
{
    m_settings->setValue("ui/theme", int(Theme::current()));
    m_settings->setValue("ui/colorMap", m_colorMap->currentIndex());
    m_settings->setValue("ui/classBreaks", ColorMap::formatBreaks(m_cmapBase.classBreaks()));
    m_settings->setValue("recentFiles", m_recent);
    m_settings->setValue("window/geometry", saveGeometry());
    m_settings->setValue("window/state", saveState());
    m_settings->sync();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    saveSettings();
    QMainWindow::closeEvent(e);
}

void MainWindow::applyTheme(int mode)
{
    const Theme::Mode m = mode == Theme::Light ? Theme::Light : Theme::Dark;
    Theme::apply(m);
    m_view->setDarkTheme(m == Theme::Dark);
    if (m_actTheme)
        m_actTheme->setText(m == Theme::Dark ? tr("Light theme") : tr("Dark theme"));
    m_legend->update();
    if (!m_data.isEmpty())
        updateTerrainLayers();  // contour colours follow the theme
    fitFormLabels();
}

void MainWindow::fitFormLabels()
{
    // QFormLayout sizes its label column from the labels' size hints; on scaled (high-DPI)
    // Windows screens and after a style change these can come out a few pixels short, which
    // cut labels off ("Point si", "Palett"). Reserve the measured text width plus a margin.
    for (QFormLayout *form : findChildren<QFormLayout *>()) {
        for (int r = 0; r < form->rowCount(); ++r) {
            QLayoutItem *item = form->itemAt(r, QFormLayout::LabelRole);
            QWidget *w = item ? item->widget() : nullptr;
            if (!w)
                continue;
            int need = 0;
            if (auto *label = qobject_cast<QLabel *>(w)) {
                const int text = label->fontMetrics().width(label->text());
                need = text + text / 10 + 6;
            } else if (auto *button = qobject_cast<QAbstractButton *>(w)) {
                const int text = button->fontMetrics().width(button->text());
                need = qMax(button->sizeHint().width(), text + 16 + 7) + text / 10 + 6;  // + indicator, spacing
            }
            if (need > 0)
                w->setMinimumWidth(need);
        }
    }
    // the drop-down lists show every choice in full, even when the closed combo is narrower
    for (QComboBox *combo : findChildren<QComboBox *>())
        combo->view()->setMinimumWidth(combo->view()->sizeHintForColumn(0) + 24);
}

void MainWindow::toggleTheme()
{
    applyTheme(Theme::current() == Theme::Dark ? Theme::Light : Theme::Dark);
    m_settings->setValue("ui/theme", int(Theme::current()));
}

void MainWindow::rememberFiles(const QStringList &paths)
{
    for (const QString &p : paths)
        m_recent = RecentFiles::push(m_recent, QFileInfo(p).absoluteFilePath(), 8);
    m_settings->setValue("recentFiles", m_recent);
    m_settings->sync();
    // Rebuild the menu later: this may run from one of its own actions.
    QTimer::singleShot(0, this, [this]() { updateRecentMenu(); });
}

void MainWindow::updateRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    if (m_recent.isEmpty()) {
        m_recentMenu->addAction(tr("(no recent files)"))->setEnabled(false);
        return;
    }
    for (int i = 0; i < m_recent.size(); ++i) {
        const QString path = m_recent.at(i);
        QAction *a = m_recentMenu->addAction(QString("&%1   %2").arg(i + 1).arg(QFileInfo(path).fileName()));
        a->setToolTip(path);
        a->setStatusTip(path);
        connect(a, &QAction::triggered, this, [this, path]() {
            if (!QFileInfo::exists(path)) {
                QMessageBox::warning(this, tr("File not found"), tr("%1\nno longer exists.").arg(path));
                m_recent.removeAll(path);
                m_settings->setValue("recentFiles", m_recent);
                QTimer::singleShot(0, this, [this]() { updateRecentMenu(); });
                return;
            }
            loadFiles(QStringList() << path, true);
        });
    }
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(tr("Clear list"), this, [this]() {
        m_recent.clear();
        m_settings->setValue("recentFiles", m_recent);
        QTimer::singleShot(0, this, [this]() { updateRecentMenu(); });
    });
}

// ---------------------------------------------------------------- drag & drop
QStringList MainWindow::csvPathsFrom(const QMimeData *mime)
{
    QStringList out;
    if (!mime || !mime->hasUrls())
        return out;
    for (const QUrl &u : mime->urls()) {
        if (!u.isLocalFile())
            continue;
        const QString path = u.toLocalFile();
        if (QFileInfo(path).isDir()) {  // a dropped folder: all its CSV files (e.g. one per depth)
            out << csvFilesInFolder(path);
            continue;
        }
        const QString ext = QFileInfo(path).suffix().toLower();
        if (ext == QLatin1String("csv") || ext == QLatin1String("txt"))
            out << path;
    }
    return out;
}

QStringList MainWindow::csvFilesInFolder(const QString &dir)
{
    QStringList out;
    const QDir d(dir);
    for (const QString &name : d.entryList(QStringList() << "*.csv" << "*.txt", QDir::Files, QDir::Name))
        out << d.absoluteFilePath(name);
    return out;
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (csvPathsFrom(e->mimeData()).isEmpty()) {
        e->ignore();
        return;
    }
    e->acceptProposedAction();
    m_view->setDropHighlight(true);
}

void MainWindow::dragLeaveEvent(QDragLeaveEvent *e)
{
    m_view->setDropHighlight(false);
    QMainWindow::dragLeaveEvent(e);
}

void MainWindow::dropEvent(QDropEvent *e)
{
    m_view->setDropHighlight(false);
    const QStringList paths = csvPathsFrom(e->mimeData());
    if (paths.isEmpty()) {
        e->ignore();
        return;
    }
    e->acceptProposedAction();
    loadFiles(paths, true);
}

// ---------------------------------------------------------------- loading
bool MainWindow::isElevationFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    for (int n = 0; n < 20 && !f.atEnd(); ++n) {  // first line that is not blank or a comment
        QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(QChar(0xFEFF)))
            line.remove(0, 1);
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        return TerrainSurface::looksLikeElevationHeader(line);
    }
    return false;
}

bool MainWindow::loadFiles(const QStringList &allPaths, bool interactive)
{
    m_lastError.clear();
    if (allPaths.isEmpty())
        return false;
    QStringList paths, elevationPaths;
    for (const QString &path : allPaths)
        (isElevationFile(path) ? elevationPaths : paths) << path;
    if (!elevationPaths.isEmpty() && !loadTerrain(elevationPaths, interactive))
        return false;
    if (paths.isEmpty())
        return true;  // only a ground surface: keep the current survey
    SurveyDataset merged;
    int wideIndex = 0;
    for (const QString &path : paths) {
        QFile f(path);
        QString header;
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            header = QString::fromUtf8(f.readLine());
        f.close();
        WideFormatOptions wide;
        if (CsvLoader::detectFormat(header) == CsvLoader::Wide) {
            wide = WideImportDialog::guessFromFileName(path, wideIndex++);
            if (interactive) {
                WideImportDialog dlg(path, wide, this);
                if (dlg.exec() != QDialog::Accepted)
                    return false;
                wide = dlg.options();
            }
        }
        CsvLoadResult r = CsvLoader::loadFile(path, wide);
        if (!r.ok) {
            m_lastError = r.errorLine > 0
                ? tr("%1, line %2: %3").arg(QFileInfo(path).fileName()).arg(r.errorLine).arg(r.error)
                : tr("%1: %2").arg(QFileInfo(path).fileName(), r.error);
            if (interactive)
                QMessageBox::warning(this, tr("Could not load the file"), m_lastError);
            statusBar()->showMessage(m_lastError);
            return false;
        }
        merged.append(r.dataset);
    }

    m_data = merged;
    m_currentFile = paths.size() == 1 ? QFileInfo(paths.first()).fileName() : tr("%1 files").arg(paths.size());
    setWindowTitle(QString("%1 — ADMT 3D").arg(m_currentFile));

    // Robust range: 2nd-98th percentile, so spikes / instrument limits do not wash out the colours.
    m_robustMin = m_data.valuePercentile(2.0);
    m_robustMax = m_data.valuePercentile(98.0);
    if (!(m_robustMax > m_robustMin)) {
        m_robustMin = m_data.minValue();
        m_robustMax = m_data.maxValue();
    }
    QVector<double> values;
    values.reserve(m_data.size());
    for (const SurveyPoint &p : m_data.points())
        values << p.value;
    m_cmapBase.setDistribution(values);  // for the Equal-count scale

    // Linear / Logarithmic follow the data; an explicit Equal-count / Classes choice is kept.
    ColorMap::Scale scale = ColorMap::Scale(qMax(0, m_scale->currentIndex()));
    if (scale == ColorMap::Linear || scale == ColorMap::Log) {
        scale = ColorMap::suggestScale(m_robustMin, m_robustMax);
        QSignalBlocker b(m_scale);
        m_scale->setCurrentIndex(int(scale));
    }
    if (m_rangeMode->currentIndex() != RangeCustom) {
        double mn, mx;
        rangeFor(RangeMode(m_rangeMode->currentIndex()), &mn, &mx);
        fillRangeEdits(mn, mx);
    }

    const int preset = m_filterPreset->currentIndex();
    if (preset == FilterLowest || preset == FilterHighest || preset == FilterMiddle)
        presetRange(FilterPreset(preset), &m_filterLo, &m_filterHi);

    m_view->setHasData(true);
    rememberFiles(paths);
    autoGridResolution();
    m_view->setViewPreset(OrbitCamera::Perspective3D);
    m_actView[0]->setChecked(true);
    m_area = SurveyArea();  // a new survey is shown whole
    rebuildTerrainSurface();  // the ground surface spans the new survey
    rebuildGrid();
    updateTerrainInfo();
    syncAreaWidgets();

    const Bounds lb = m_data.bounds();
    QString msg = tr("Loaded %1: %2 points, depth %3\u2013%4 m")
                      .arg(m_currentFile).arg(m_data.size()).arg(lb.minDepth).arg(lb.maxDepth);
    if (scale == ColorMap::Log && m_robustMin > 0)
        msg += tr("  —  log colour scale chosen (values span %1 decades)")
                   .arg(std::log10(m_data.maxValue() / qMax(m_data.minValue(), 1e-300)), 0, 'f', 1);
    statusBar()->showMessage(msg, 8000);
    return true;
}

void MainWindow::openFiles()
{
    QString dir;
    if (!m_recent.isEmpty())
        dir = QFileInfo(m_recent.first()).absolutePath();
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Open ADMT survey data"), dir, tr("CSV files (*.csv *.txt);;All files (*)"));
    if (!files.isEmpty())
        loadFiles(files, true);
}

void MainWindow::openFolder()
{
    QString start;
    if (!m_recent.isEmpty())
        start = QFileInfo(m_recent.first()).absolutePath();
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Open a folder of ADMT CSV files"), start);
    if (dir.isEmpty())
        return;
    const QStringList files = csvFilesInFolder(dir);
    if (files.isEmpty()) {
        QMessageBox::information(this, tr("Open folder"), tr("No .csv files in\n%1").arg(QDir::toNativeSeparators(dir)));
        return;
    }
    loadFiles(files, true);
}

void MainWindow::openMockData()
{
    // Prefer the per-depth files (same layout as a real ADMT export).
    const QStringList layerDirs = QStringList()
        << QDir(QCoreApplication::applicationDirPath()).filePath("data/mock/layers")
        << QStringLiteral(ADMT_SOURCE_DIR "/data/mock/layers");
    for (const QString &d : layerDirs) {
        const QStringList files = csvFilesInFolder(d);
        if (!files.isEmpty()) {
            const QString elevation = QDir(d).filePath("../admt300_elevation.csv");
            if (QFileInfo::exists(elevation))
                loadTerrain(QFileInfo(elevation).absoluteFilePath(), true);
            loadFiles(files, true);
            return;
        }
    }
    QStringList candidates;
    candidates << QDir(QCoreApplication::applicationDirPath()).filePath("data/mock/admt300_survey.csv")
               << QStringLiteral(ADMT_SOURCE_DIR "/data/mock/admt300_survey.csv");
    for (const QString &c : candidates)
        if (QFileInfo::exists(c)) {
            loadFiles(QStringList() << c, true);
            return;
        }
    QMessageBox::information(this, tr("Demo survey"),
                             tr("The demo survey was not found next to the program (data/mock)."));
}

// ---------------------------------------------------------------- ground surface
bool MainWindow::loadTerrain(const QStringList &paths, bool interactive)
{
    m_lastError.clear();
    QVector<ElevationPoint> points;
    for (const QString &path : paths) {
        const TerrainLoadResult r = TerrainSurface::loadFile(path);
        if (!r.ok) {
            m_lastError = r.errorLine > 0
                ? tr("%1, line %2: %3").arg(QFileInfo(path).fileName()).arg(r.errorLine).arg(r.error)
                : tr("%1: %2").arg(QFileInfo(path).fileName(), r.error);
            if (interactive)
                QMessageBox::warning(this, tr("Could not load the ground elevation"), m_lastError);
            statusBar()->showMessage(m_lastError);
            return false;
        }
        points += r.points;
    }
    if (points.isEmpty())
        return false;
    m_elevationPoints = points;
    m_terrainFile = paths.size() == 1 ? QFileInfo(paths.first()).fileName() : tr("%1 files").arg(paths.size());
    rebuildTerrainSurface();
    if (!m_data.isEmpty())
        refreshAll();  // the whole model now hangs from the real surface
    updateTerrainInfo();
    statusBar()->showMessage(tr("Ground elevation %1: %2 points").arg(m_terrainFile).arg(points.size()), 8000);
    return true;
}

void MainWindow::clearTerrain()
{
    m_elevationPoints.clear();
    m_terrainFile.clear();
    rebuildTerrainSurface();
    if (!m_data.isEmpty())
        refreshAll();
    updateTerrainLayers();
    updateTerrainInfo();
}

void MainWindow::openTerrain()
{
    QString dir;
    if (!m_recent.isEmpty())
        dir = QFileInfo(m_recent.first()).absolutePath();
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Open ground elevation (x, y, elevation)"), dir, tr("CSV files (*.csv *.txt);;All files (*)"));
    if (!files.isEmpty())
        loadTerrain(files, true);
}

void MainWindow::setContourInterval(double metres)
{
    m_contourInterval->setValue(qMax(0.0, metres));  // valueChanged -> rebuildContours
    rebuildContours();
}

void MainWindow::rebuildTerrainSurface()
{
    m_terrain = (m_elevationPoints.isEmpty() || m_data.isEmpty())
        ? TerrainSurface()
        : TerrainSurface::fromPoints(m_elevationPoints, m_data.bounds());
    m_contours = Contours::trace(m_terrain, m_contourInterval->value());
}

void MainWindow::rebuildContours()
{
    m_contours = Contours::trace(m_terrain, m_contourInterval->value());
    updateTerrainLayers();
    updateTerrainInfo();
}

void MainWindow::updateTerrainLayers()
{
    if (!m_terrain.isValid() || m_data.isEmpty()) {
        m_view->setLayer(GLView::Terrain, VertexBuffer());
        m_view->setLayer(GLView::Contours, VertexBuffer());
        m_view->setContourLabels(QVector<ContourLabel>());
        updateElevationLegend();
        return;
    }
    const bool dark = Theme::current() == Theme::Dark;
    const WorldTransform xf = transform();
    const QColor ground = dark ? QColor(150, 128, 96) : QColor(176, 150, 110);
    const QColor minor = dark ? QColor(196, 168, 120) : QColor(130, 92, 52);
    const QColor major = dark ? QColor(255, 226, 160) : QColor(84, 50, 18);
    const bool bands = terrainStyle() == TerrainBands;
    m_view->setLayer(GLView::Terrain, bands ? SceneBuilder::terrainBands(m_terrain, m_contours, xf, m_area)
                                            : SceneBuilder::terrainMesh(m_terrain, ground, xf, m_area));
    m_view->setLayer(GLView::Contours, SceneBuilder::contourLines(m_contours, minor, major, xf, m_area));
    QVector<ContourLabel> labels;
    for (const ContourLabel &l : m_contours.labels)
        if (!m_area.strictlyContains(l.x, l.y))  // no labels floating over the opening
            labels << l;
    m_view->setContourLabels(labels);
    updateElevationLegend();
}

void MainWindow::setTerrainOpacity(int percent)
{
    m_terrainOpacity->setValue(qBound(0, percent, 100));  // valueChanged -> view
}

int MainWindow::terrainOpacity() const { return m_terrainOpacity->value(); }

MainWindow::TerrainStyle MainWindow::terrainStyle() const
{
    return m_terrainStyle->currentIndex() == TerrainPlain ? TerrainPlain : TerrainBands;
}

void MainWindow::setTerrainStyle(TerrainStyle style)
{
    m_terrainStyle->setCurrentIndex(int(style));  // currentIndexChanged -> updateTerrainLayers
}

void MainWindow::updateElevationLegend()
{
    const bool show = m_terrain.isValid() && !m_data.isEmpty() && terrainStyle() == TerrainBands &&
                      m_showTerrain->isChecked();
    QVector<QColor> colors;
    if (show) {
        const int bands = m_contours.levels.size() + 1;
        for (int b = 0; b < bands; ++b)
            colors << SceneBuilder::elevationBandColor(b, bands);
    }
    m_view->setElevationLegend(show ? m_contours.levels : QVector<double>(), colors);
}

void MainWindow::updateTerrainInfo()
{
    const bool has = !m_elevationPoints.isEmpty();
    const QList<QWidget *> controls = {m_showContours, m_showTerrain, m_terrainStyle, m_contourInterval,
                                       m_terrainOpacity};
    for (QWidget *w : controls)
        w->setEnabled(has);
    if (QWidget *b = findChild<QWidget *>("clearTerrainButton"))
        b->setEnabled(has);
    m_actClearTerrain->setEnabled(has);
    if (!has) {
        m_terrainInfo->setText(tr("Flat ground: depths are drawn below a level surface. Load an x, y, elevation "
                                  "file (GPS heights of the stations or a DEM export) to draw the real ground "
                                  "with contour lines."));
        return;
    }
    if (!m_terrain.isValid()) {
        m_terrainInfo->setText(tr("<b>%1</b>: %2 points. Load a survey to place the ground surface.")
                                   .arg(m_terrainFile.toHtmlEscaped()).arg(m_elevationPoints.size()));
        return;
    }
    m_terrainInfo->setText(tr("<b>%1</b>: %2 points<br>Elevation %3 – %4 m, contours every %5 m")
                               .arg(m_terrainFile.toHtmlEscaped()).arg(m_elevationPoints.size())
                               .arg(m_terrain.minElevation(), 0, 'f', 1).arg(m_terrain.maxElevation(), 0, 'f', 1)
                               .arg(m_contours.interval));
}

// ---------------------------------------------------------------- area of interest
bool MainWindow::setArea(const SurveyArea &requested)
{
    m_lastError.clear();
    if (m_data.isEmpty() || m_grid.isEmpty()) {
        m_lastError = tr("Load a survey before selecting an area.");
        return false;
    }
    const SurveyArea a = requested.clampedTo(m_data.bounds());
    const VoxelGrid g = a.isValid() ? m_grid.cropped(a) : VoxelGrid();
    if (g.isEmpty()) {
        m_lastError = tr("The selected area is outside the survey.");
        statusBar()->showMessage(m_lastError, 5000);
        syncAreaWidgets();
        return false;
    }
    m_area = a;
    m_areaGrid = g;
    resetSliceRanges();
    refreshAll();
    syncAreaWidgets();
    statusBar()->showMessage(tr("Showing the underground of x %1–%2 m, y %3–%4 m")
                                 .arg(a.minX, 0, 'f', 1).arg(a.maxX, 0, 'f', 1)
                                 .arg(a.minY, 0, 'f', 1).arg(a.maxY, 0, 'f', 1), 6000);
    return true;
}

void MainWindow::clearArea()
{
    if (!m_area.isValid())
        return;
    m_area = SurveyArea();
    m_areaGrid = VoxelGrid();
    resetSliceRanges();
    refreshAll();
    syncAreaWidgets();
    statusBar()->showMessage(tr("Whole survey shown again"), 4000);
}

void MainWindow::applyAreaEdits()
{
    if (m_data.isEmpty())
        return;
    const SurveyArea a = SurveyArea::fromCorners(m_areaEdit[0]->value(), m_areaEdit[2]->value(),
                                                 m_areaEdit[1]->value(), m_areaEdit[3]->value());
    const Bounds b = m_data.bounds();
    // typing the whole survey back in means "no area"
    if (a.isValid() && a.minX <= b.minX && a.maxX >= b.maxX && a.minY <= b.minY && a.maxY >= b.maxY) {
        clearArea();
        return;
    }
    if (a.minX == m_area.minX && a.maxX == m_area.maxX && a.minY == m_area.minY && a.maxY == m_area.maxY)
        return;
    setArea(a);
}

void MainWindow::onSelectAreaToggled(bool on)
{
    m_view->setSelectMode(on);
    if (on) {  // draw on the map
        m_actView[1]->setChecked(true);
        m_view->setViewPreset(OrbitCamera::Top);
        statusBar()->showMessage(tr("Drag a box on the map to open the ground there. Esc cancels."));
    }
}

void MainWindow::selectAreaFromView(const QPointF &ndcA, const QPointF &ndcB)
{
    if (std::fabs(ndcA.x() - ndcB.x()) < 0.01 || std::fabs(ndcA.y() - ndcB.y()) < 0.01) {
        statusBar()->showMessage(tr("Drag to draw a box (a click is not an area)."), 4000);
        return;  // stay in select mode for another try
    }
    // the box's corners on the ground (a level plane at the middle of the terrain)
    const WorldTransform xf = transform();
    const double ground = m_terrain.isValid() ? 0.5 * (m_terrain.minElevation() + m_terrain.maxElevation()) : 0.0;
    const QPointF corners[4] = {ndcA, ndcB, QPointF(ndcA.x(), ndcB.y()), QPointF(ndcB.x(), ndcA.y())};
    double x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    int hits = 0;
    for (const QPointF &c : corners) {
        QVector3D origin, dir;
        m_view->camera().ray(float(c.x()), float(c.y()), m_view->aspect(), &origin, &dir);
        double x, y;
        if (!Picking::pickGround(origin, dir, xf, ground, &x, &y))
            continue;
        x0 = hits ? qMin(x0, x) : x; x1 = hits ? qMax(x1, x) : x;
        y0 = hits ? qMin(y0, y) : y; y1 = hits ? qMax(y1, y) : y;
        ++hits;
    }
    if (hits < 2 || !setArea(SurveyArea::fromCorners(x0, y0, x1, y1))) {
        statusBar()->showMessage(m_lastError.isEmpty() ? tr("The box does not cover the survey.") : m_lastError, 5000);
        return;
    }
    m_actSelectArea->setChecked(false);  // one box per click on "Select area"
    m_actView[0]->setChecked(true);      // and look into it in 3D
    m_view->setViewPreset(OrbitCamera::Perspective3D);
    m_view->camera().orbit(0.0f, 15.0f);  // from a little higher: the opening and the map around it
    m_view->update();
}

void MainWindow::resetSliceRanges()
{
    const VoxelGrid &g = viewGrid();
    for (int a = 0; a < 3; ++a) {
        const int n = a == 0 ? g.nx() : a == 1 ? g.ny() : g.nz();
        QSignalBlocker block(m_slice[a]);
        m_slice[a]->setRange(0, qMax(0, n - 1));
        m_slice[a]->setValue(n / 2);
    }
}

void MainWindow::syncAreaWidgets()
{
    const bool has = !m_data.isEmpty();
    for (QDoubleSpinBox *e : m_areaEdit)
        e->setEnabled(has);
    if (m_actSelectArea)
        m_actSelectArea->setEnabled(has);
    if (m_actClearArea)
        m_actClearArea->setEnabled(m_area.isValid());
    if (QWidget *b = findChild<QWidget *>("clearAreaButton"))
        b->setEnabled(m_area.isValid());
    const Bounds b = m_data.bounds();
    const double v[4] = {m_area.isValid() ? m_area.minX : b.minX, m_area.isValid() ? m_area.maxX : b.maxX,
                         m_area.isValid() ? m_area.minY : b.minY, m_area.isValid() ? m_area.maxY : b.maxY};
    for (int k = 0; k < 4; ++k) {
        QSignalBlocker block(m_areaEdit[k]);
        m_areaEdit[k]->setValue(has ? v[k] : 0.0);
    }
    if (!has)
        m_areaInfo->setText(tr("Load a survey, then pick an area to see the underground there."));
    else if (!m_area.isValid())
        m_areaInfo->setText(tr("Whole survey shown. Click <b>Select area</b> (A) and drag a box on the map, "
                               "or type X / Y ranges: the ground opens there and the 3D volume below it is shown."));
    else
        m_areaInfo->setText(tr("Underground shown for <b>%1 × %2 m</b>; elsewhere only the surface.")
                                .arg(m_area.sizeX(), 0, 'f', 0).arg(m_area.sizeY(), 0, 'f', 0));
}

void MainWindow::exportScreenshot()
{
    const QString base = m_currentFile.isEmpty() ? QStringLiteral("admt3d") : QFileInfo(m_currentFile).baseName();
    const QString path = QFileDialog::getSaveFileName(this, tr("Save screenshot"), base + QStringLiteral("_3d.png"),
                                                      tr("PNG image (*.png);;JPEG image (*.jpg)"));
    if (path.isEmpty())
        return;
    if (saveScreenshot(path))
        statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(path)), 5000);
    else
        QMessageBox::warning(this, tr("Save failed"), tr("Could not write %1").arg(path));
}

void MainWindow::showShortcuts()
{
    QMessageBox::information(this, tr("Keyboard & mouse"),
                             tr("<table cellspacing='6'>"
                                "<tr><td><b>Left-drag</b></td><td>Orbit</td></tr>"
                                "<tr><td><b>Right / middle-drag</b></td><td>Pan</td></tr>"
                                "<tr><td><b>Wheel</b></td><td>Zoom</td></tr>"
                                "<tr><td><b>Hover</b></td><td>Read the value under the cursor</td></tr>"
                                "<tr><td><b>Double-click, R</b></td><td>Reset view</td></tr>"
                                "<tr><td><b>1 / 2 / 3 / 4</b></td><td>3D / Top / Front / Side view</td></tr>"
                                "<tr><td><b>Ctrl+O</b></td><td>Open CSV (or drag &amp; drop)</td></tr>"
                                "<tr><td><b>Ctrl+M</b></td><td>Demo survey</td></tr>"
                                "<tr><td><b>Ctrl+E</b></td><td>Load ground elevation (contour lines)</td></tr>"
                                "<tr><td><b>A</b></td><td>Select an area on the map to look underground</td></tr>"
                                "<tr><td><b>Shift+A</b></td><td>Show the whole survey again</td></tr>"
                                "<tr><td><b>Ctrl+S</b></td><td>Save screenshot</td></tr>"
                                "<tr><td><b>Ctrl+T</b></td><td>Dark / light theme</td></tr>"
                                "<tr><td><b>F9</b></td><td>Show / hide the control panel</td></tr>"
                                "</table>"));
}

void MainWindow::about()
{
    QMessageBox::about(this, tr("About ADMT 3D"),
                       tr("<b>ADMT 300 – 3D Geological Visualization</b><br>"
                          "Qt %1 / OpenGL<br><br>"
                          "Visualises ADMT-300 groundwater survey data (resistivity or potential) "
                          "as a smooth 3D volume with cut-away, cross-sections, anomaly filter and "
                          "iso-surfaces.").arg(QT_VERSION_STR));
}

// ---------------------------------------------------------------- pipeline
void MainWindow::autoGridResolution()
{
    QSet<double> xs, ys, ds;
    for (const SurveyPoint &p : m_data.points()) {
        xs.insert(p.x);
        ys.insert(p.y);
        ds.insert(p.depth);
    }
    auto clampRes = [](int n) { return qBound(2, n, 64); };
    m_res[0]->setValue(clampRes(xs.size()));
    m_res[1]->setValue(clampRes(ys.size() > 1 ? (ys.size() - 1) * 2 + 1 : 2));
    m_res[2]->setValue(clampRes(ds.size()));
}

void MainWindow::rebuildGrid()
{
    if (m_data.isEmpty())
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QElapsedTimer timer;
    timer.start();
    IdwParams p;
    p.power = m_idwPower->value();
    p.maxNeighbors = m_idwNeighbors->value();
    m_grid = IdwInterpolator(m_data, p).buildGrid(m_res[0]->value(), m_res[1]->value(), m_res[2]->value());
    m_gridMs = timer.elapsed();
    QApplication::restoreOverrideCursor();

    m_areaGrid = m_grid.cropped(m_area);  // a new grid keeps the selected area
    resetSliceRanges();
    refreshAll();
    const Bounds b = m_data.bounds();
    m_info->setText(tr("<table cellspacing='2'>"
                       "<tr><td>File&nbsp;&nbsp;</td><td><b>%1</b></td></tr>"
                       "<tr><td>Points</td><td>%2 on %3 lines</td></tr>"
                       "<tr><td>Extent</td><td>X %4–%5 m, Y %6–%7 m</td></tr>"
                       "<tr><td>Depth</td><td>%8–%9 m</td></tr>"
                       "<tr><td>%10&nbsp;&nbsp;</td><td>%11 – %12</td></tr>"
                       "</table>")
                        .arg(m_currentFile.toHtmlEscaped()).arg(m_data.size()).arg(m_data.lineIds().size())
                        .arg(b.minX).arg(b.maxX).arg(b.minY).arg(b.maxY).arg(b.minDepth).arg(b.maxDepth)
                        .arg(m_data.valueName().toHtmlEscaped())
                        .arg(formatValue(m_data.minValue()).toHtmlEscaped())
                        .arg(formatValue(m_data.maxValue()).toHtmlEscaped()));
    updateStats();
}

void MainWindow::updateStats()
{
    if (m_data.isEmpty()) {
        m_statsLabel->clear();
        return;
    }
    m_statsLabel->setText(tr("%1 points  ·  %2 lines  ·  grid %3×%4×%5 (%6 ms)  ·  %7 scale")
                              .arg(m_data.size()).arg(m_data.lineIds().size())
                              .arg(m_grid.nx()).arg(m_grid.ny()).arg(m_grid.nz()).arg(m_gridMs)
                              .arg(m_scale->currentText().toLower()));
}

void MainWindow::refreshAll()
{
    updateTransform();  // also rebuilds every layer
    updateVisibility();
}

void MainWindow::rangeFor(RangeMode mode, double *mn, double *mx) const
{
    if (mode == RangeCustom) {
        *mn = m_customMin;
        *mx = m_customMax;
    } else if (m_data.isEmpty()) {
        *mn = 0.0;
        *mx = 1.0;
    } else if (mode == RangeRobust) {
        *mn = m_robustMin;
        *mx = m_robustMax;
    } else {
        *mn = m_data.minValue();
        *mx = m_data.maxValue();
    }
}

double MainWindow::sliderToValue(int pos) const
{
    return currentColorMap().valueAt(double(pos) / kSliderSteps);
}

double MainWindow::thresholdValue() const
{
    // the single active limit of an open-ended filter (lower if set, else upper)
    return std::isinf(m_filterLo) ? m_filterHi : m_filterLo;
}

ColorMap MainWindow::currentColorMap() const
{
    double mn = 0.0, mx = 1.0;
    rangeFor(RangeMode(qMax(0, m_rangeMode->currentIndex())), &mn, &mx);
    ColorMap cm = m_cmapBase;  // shares the distribution table (implicitly shared, cheap)
    cm.setType(ColorMap::Type(qMax(0, m_colorMap->currentIndex())));
    cm.setRange(mn, mx);
    cm.setScale(ColorMap::Scale(qMax(0, m_scale->currentIndex())));
    return cm;
}

void MainWindow::fillRangeEdits(double mn, double mx)
{
    m_rangeMin->setText(ColorMap::formatValue(mn, 6));
    m_rangeMax->setText(ColorMap::formatValue(mx, 6));
}

void MainWindow::applyRangeEdits()
{
    if (m_rangeMode->currentIndex() != RangeCustom)
        return;
    bool okMin = false, okMax = false;
    const double mn = QLocale::c().toDouble(m_rangeMin->text().trimmed(), &okMin);
    const double mx = QLocale::c().toDouble(m_rangeMax->text().trimmed(), &okMax);
    if (!okMin || !okMax || !(mx > mn)) {
        statusBar()->showMessage(tr("Colour range: Max must be greater than Min."), 5000);
        fillRangeEdits(m_customMin, m_customMax);
        return;
    }
    if (mn == m_customMin && mx == m_customMax)
        return;
    m_customMin = mn;
    m_customMax = mx;
    updateColors();
    updateIso();
}

void MainWindow::onRangeModeChanged(int mode)
{
    if (mode == RangeCustom && m_shownRangeMode != RangeCustom)  // start editing from what was shown
        rangeFor(RangeMode(m_shownRangeMode), &m_customMin, &m_customMax);
    m_shownRangeMode = mode;
    const bool custom = mode == RangeCustom;
    m_rangeMin->setEnabled(custom);
    m_rangeMax->setEnabled(custom);
    double mn, mx;
    rangeFor(RangeMode(mode), &mn, &mx);
    fillRangeEdits(mn, mx);
    updateColors();
    updateIso();
}

void MainWindow::setViewPreset(OrbitCamera::ViewPreset preset)
{
    const int i = int(preset);
    if (i >= 0 && i < 4)
        m_actView[i]->setChecked(true);
    m_view->setViewPreset(preset);
}

WorldTransform MainWindow::transform() const
{
    return WorldTransform(m_data.bounds(), float(m_exaggeration->value()), m_terrain);
}

void MainWindow::updateTransform()
{
    if (m_data.isEmpty())
        return;
    const Bounds shown = m_area.limit(m_data.bounds());
    m_view->setTransform(transform(), shown);
    const QColor boxColor = Theme::current() == Theme::Dark ? QColor(200, 200, 200) : QColor(90, 96, 108);
    m_view->setLayer(GLView::Box, SceneBuilder::boundingBox(shown, boxColor, transform()));
    updateTerrainLayers();
    updateColors();
    updateIso();
}

QString MainWindow::formatValue(double v) const
{
    const QString unit = m_data.valueUnit();
    const QString num = ColorMap::formatValue(v, 4);
    return unit.isEmpty() ? num : QString("%1 %2").arg(num, unit);
}

QString MainWindow::legendTitle() const { return m_legend->title(); }

void MainWindow::updateColors()
{
    const ColorMap cm = currentColorMap();
    m_legend->setTitle(m_data.valueLabel());
    m_legend->setColorMap(cm);
    m_view->setColorMap(cm);
    m_view->setLegendTitle(m_data.valueLabel());
    updateFilter();
    updateSlices();
    updateStats();
}

bool MainWindow::filterActive() const { return m_filterPreset->currentIndex() != FilterOff; }

int MainWindow::bandVertexCount() const { return m_view->layerVertexCount(GLView::Band); }

void MainWindow::presetRange(FilterPreset preset, double *lo, double *hi) const
{
    const double inf = std::numeric_limits<double>::infinity();
    *lo = -inf;
    *hi = inf;
    if (m_data.isEmpty())
        return;
    switch (preset) {
    case FilterLowest:  *hi = m_data.valuePercentile(15.0); break;
    case FilterHighest: *lo = m_data.valuePercentile(85.0); break;
    case FilterMiddle:  *lo = m_data.valuePercentile(25.0); *hi = m_data.valuePercentile(75.0); break;
    default: break;
    }
}

int MainWindow::filterValueToSlider(double v, bool isFrom) const
{
    if (std::isinf(v))
        return isFrom ? 0 : kSliderSteps;
    const int pos = qRound(currentColorMap().normalize(v) * kSliderSteps);
    return qBound(1, pos, kSliderSteps - 1);  // the very ends mean "no limit"
}

double MainWindow::filterSliderToValue(int pos, bool isFrom) const
{
    const double inf = std::numeric_limits<double>::infinity();
    if (isFrom && pos <= 0)
        return -inf;
    if (!isFrom && pos >= kSliderSteps)
        return inf;
    return currentColorMap().valueAt(double(pos) / kSliderSteps);
}

void MainWindow::syncFilterWidgets()
{
    const bool active = filterActive();
    QSignalBlocker b1(m_filterFrom), b2(m_filterTo);
    m_filterFrom->setValue(filterValueToSlider(m_filterLo, true));
    m_filterTo->setValue(filterValueToSlider(m_filterHi, false));
    m_filterFromEdit->setText(std::isinf(m_filterLo) ? QString() : ColorMap::formatValue(m_filterLo, 4));
    m_filterToEdit->setText(std::isinf(m_filterHi) ? QString() : ColorMap::formatValue(m_filterHi, 4));
    for (QWidget *w : std::initializer_list<QWidget *>{m_filterFrom, m_filterTo, m_filterFromEdit, m_filterToEdit,
                                                        m_filterOutside})
        w->setEnabled(active);
}

void MainWindow::onFilterPresetChanged(int preset)
{
    if (preset == FilterLowest || preset == FilterHighest || preset == FilterMiddle)
        presetRange(FilterPreset(preset), &m_filterLo, &m_filterHi);
    updateFilter();
}

void MainWindow::onFilterSliderMoved()
{
    int from = m_filterFrom->value(), to = m_filterTo->value();
    if (from > to) {  // keep From <= To: push the other handle along
        if (sender() == m_filterFrom)
            to = from;
        else
            from = to;
    }
    m_filterLo = filterSliderToValue(from, true);
    m_filterHi = filterSliderToValue(to, false);
    {
        QSignalBlocker b(m_filterPreset);
        m_filterPreset->setCurrentIndex(FilterCustom);
    }
    updateFilter();
}

void MainWindow::applyFilterEdits()
{
    const double inf = std::numeric_limits<double>::infinity();
    bool okLo = true, okHi = true;
    const QString tLo = m_filterFromEdit->text().trimmed(), tHi = m_filterToEdit->text().trimmed();
    double lo = tLo.isEmpty() ? -inf : QLocale::c().toDouble(tLo, &okLo);
    double hi = tHi.isEmpty() ? inf : QLocale::c().toDouble(tHi, &okHi);
    if (!okLo || !okHi) {
        statusBar()->showMessage(tr("Filter: please enter a number, or leave the box empty for no limit."), 5000);
        syncFilterWidgets();
        return;
    }
    if (lo == m_filterLo && hi == m_filterHi)
        return;
    setFilterRange(lo, hi);
}

void MainWindow::updateFilter()
{
    const double inf = std::numeric_limits<double>::infinity();
    const bool active = filterActive();
    const double lo = active ? m_filterLo : -inf;
    const double hi = active ? m_filterHi : inf;
    const bool hide = m_filterOutside->currentIndex() == OutsideHide;
    const ColorMap cm = currentColorMap();
    syncFilterWidgets();
    m_legend->setBand(active, lo, hi);
    const float tLo = std::isinf(lo) ? -1.0f : float(cm.normalize(lo));
    const float tHi = std::isinf(hi) ? 2.0f : float(cm.normalize(hi));
    m_view->setBand(active, tLo, tHi, hide);
    if (m_data.isEmpty()) {
        m_filterStats->setText(tr("Showing all values."));
        m_view->setLayer(GLView::Band, VertexBuffer());
        return;
    }

    const VoxelGrid &grid = viewGrid();
    m_visiblePoints = ThresholdFilter::filterPoints(m_data, lo, hi);
    if (m_area.isValid()) {  // only the readings under the selected area
        QVector<int> inside;
        for (int idx : m_visiblePoints)
            if (m_area.contains(m_data.at(idx).x, m_data.at(idx).y))
                inside << idx;
        m_visiblePoints = inside;
    }
    m_visibleVoxels = ThresholdFilter::filterVoxels(grid, lo, hi);
    m_view->setLayer(GLView::Points, SceneBuilder::pointCloud(m_data, m_visiblePoints, cm, transform()));
    m_view->setLayer(GLView::Voxels, SceneBuilder::voxelCloud(grid, m_visibleVoxels, cm, transform()));

    // 3D bodies of the selected zone (closed together with the see-through volume faces)
    if (active && hide && !grid.isEmpty()) {
        const TriangleMesh body = IsoSurface::extractBand(grid, lo, hi, cm.usesLogSpace());
        m_view->setLayer(GLView::Band, SceneBuilder::scalarMesh(body, grid, cm, transform()));
    } else {
        m_view->setLayer(GLView::Band, VertexBuffer());
    }

    if (!active) {
        m_filterStats->setText(tr("Showing all values."));
        return;
    }
    int valid = 0;
    for (float v : grid.data())
        if (!std::isnan(v))
            ++valid;
    const int ptPct = qRound(100.0 * m_visiblePoints.size() / qMax(1, m_data.size()));
    const int volPct = qRound(100.0 * m_visibleVoxels.size() / qMax(1, valid));
    QString range;
    if (std::isinf(lo) && std::isinf(hi))
        range = tr("all values");
    else if (std::isinf(lo))
        range = QStringLiteral("≤ %1").arg(formatValue(hi));
    else if (std::isinf(hi))
        range = QStringLiteral("≥ %1").arg(formatValue(lo));
    else
        range = QStringLiteral("%1 – %2").arg(ColorMap::formatValue(lo, 4), formatValue(hi));
    m_filterStats->setText(tr("<b>%1</b><br>%2 of %3 points (%4 %)  ·  %5 % of the volume")
                               .arg(range.toHtmlEscaped()).arg(m_visiblePoints.size()).arg(m_data.size())
                               .arg(ptPct).arg(volPct));
}

void MainWindow::updateSlices()
{
    if (viewGrid().isEmpty())
        return;
    const ColorMap cm = currentColorMap();
    VertexBuffer all;
    all.scalarColor = true;
    const SceneBuilder::Axis axes[3] = {SceneBuilder::AxisX, SceneBuilder::AxisY, SceneBuilder::AxisZ};
    for (int a = 0; a < 3; ++a) {
        const int idx = m_slice[a]->value();
        const QVector3D pos = viewGrid().position(a == 0 ? idx : 0, a == 1 ? idx : 0, a == 2 ? idx : 0);
        const float coord = a == 0 ? pos.x() : a == 1 ? pos.y() : pos.z();
        m_sliceLabel[a]->setText(QString("%1 m").arg(coord, 0, 'f', 0));
        if (m_sliceOn[a]->isChecked())
            all.data += SceneBuilder::slice(viewGrid(), axes[a], idx, cm, transform()).data;
    }
    m_view->setLayer(GLView::Slices, all);
    updateSolid();
}

void MainWindow::updateSolid()
{
    if (viewGrid().isEmpty())
        return;
    BlockCut cut;
    cut.enabled = m_cutaway->isChecked();
    cut.i = m_slice[0]->value();
    cut.j = m_slice[1]->value();
    cut.k = m_slice[2]->value();
    m_view->setLayer(GLView::Solid, SceneBuilder::solidBlock(viewGrid(), cut, currentColorMap(), transform()));
}

int MainWindow::solidVertexCount() const { return m_view->layerVertexCount(GLView::Solid); }

float MainWindow::isoValue() const
{
    return float(currentColorMap().valueAt(double(m_isoSlider->value()) / kSliderSteps));
}

void MainWindow::computeIso()
{
    const float iso = isoValue();
    m_isoLabel->setText(formatValue(iso));
    m_iso = IsoSurface::extract(viewGrid(), iso);
    m_view->setLayer(GLView::Iso, SceneBuilder::mesh(m_iso, currentColorMap().map(iso), transform()));
}

void MainWindow::updateIso()
{
    if (viewGrid().isEmpty())
        return;
    if (m_showIso->isChecked()) {
        computeIso();
    } else {  // skip extraction while hidden; just keep the label current
        m_isoLabel->setText(formatValue(isoValue()));
        m_iso = TriangleMesh();
        m_view->setLayer(GLView::Iso, VertexBuffer());
    }
}

void MainWindow::updateVisibility()
{
    m_view->setLayerVisible(GLView::Solid, m_showSolid->isChecked());
    m_view->setLayerVisible(GLView::Points, m_showPoints->isChecked());
    m_view->setLayerVisible(GLView::Voxels, m_showVoxels->isChecked());
    m_view->setLayerVisible(GLView::Slices, m_showSlices->isChecked());
    m_view->setLayerVisible(GLView::Iso, m_showIso->isChecked());
    m_view->setLayerVisible(GLView::Box, m_showBox->isChecked());
    m_view->setLayerVisible(GLView::Contours, m_showContours->isChecked());
    m_view->setLayerVisible(GLView::Terrain, m_showTerrain->isChecked());
    updateElevationLegend();
    if (sender() == m_showIso && m_showIso->isChecked())
        updateIso();
}

// ---------------------------------------------------------------- probe
void MainWindow::onHover(const QPoint &pos)
{
    if (viewGrid().isEmpty())
        return;
    const PickResult r = probeAt(m_view->toNdc(pos));
    m_view->setProbe(r.hit, pos, m_probeText);
}

PickResult MainWindow::probeAt(const QPointF &ndc)
{
    PickResult r;
    if (viewGrid().isEmpty()) {
        m_probeText.clear();
        return r;
    }
    QVector3D origin, dir;
    m_view->camera().ray(float(ndc.x()), float(ndc.y()), m_view->aspect(), &origin, &dir);
    BlockCut cut;
    cut.enabled = m_showSolid->isChecked() && m_cutaway->isChecked();
    cut.i = m_slice[0]->value();
    cut.j = m_slice[1]->value();
    cut.k = m_slice[2]->value();
    const double inf = std::numeric_limits<double>::infinity();
    const bool hiding = filterActive() && m_filterOutside->currentIndex() == OutsideHide;
    r = Picking::pickVolume(viewGrid(), cut, transform(), origin, dir, hiding ? m_filterLo : -inf,
                            hiding ? m_filterHi : inf);
    if (r.hit) {
        m_probeText = tr("%1  %2\nx %3 m  ·  y %4 m  ·  depth %5 m")
                          .arg(m_data.valueName(), formatValue(r.value))
                          .arg(r.survey.x(), 0, 'f', 1).arg(r.survey.y(), 0, 'f', 1).arg(r.survey.z(), 0, 'f', 1);
        if (m_terrain.isValid())
            m_probeText += tr("  ·  elev %1 m")
                               .arg(m_terrain.elevationAt(r.survey.x(), r.survey.y()) - r.survey.z(), 0, 'f', 1);
        m_probeLabel->setText(QString(m_probeText).replace('\n', QStringLiteral("    ")));
    } else {
        m_probeText.clear();
        m_probeLabel->clear();
    }
    return r;
}

void MainWindow::clearProbe()
{
    m_probeText.clear();
    m_probeLabel->clear();
    m_view->setProbe(false);
}

// ---------------------------------------------------------------- test / command-line API
void MainWindow::setThreshold(ThresholdFilter::Mode mode, double fraction)
{
    const double inf = std::numeric_limits<double>::infinity();
    if (mode == ThresholdFilter::All) {
        setFilterPreset(FilterOff);
        return;
    }
    const double v = currentColorMap().valueAt(qBound(0.0, fraction, 1.0));
    if (mode == ThresholdFilter::Below)
        setFilterRange(-inf, v);
    else
        setFilterRange(v, inf);
}

void MainWindow::setFilterPreset(FilterPreset preset)
{
    {
        QSignalBlocker b(m_filterPreset);
        m_filterPreset->setCurrentIndex(int(preset));
    }
    onFilterPresetChanged(int(preset));
}

void MainWindow::setFilterRange(double lo, double hi)
{
    if (lo > hi)
        std::swap(lo, hi);
    m_filterLo = lo;
    m_filterHi = hi;
    {
        QSignalBlocker b(m_filterPreset);
        m_filterPreset->setCurrentIndex(FilterCustom);
    }
    updateFilter();
}

void MainWindow::setFilterOutside(FilterOutside mode)
{
    m_filterOutside->setCurrentIndex(int(mode));  // signal -> updateFilter
}

void MainWindow::setIsoFraction(double fraction)
{
    QSignalBlocker b(m_isoSlider);
    m_isoSlider->setValue(qRound(qBound(0.0, fraction, 1.0) * kSliderSteps));
    if (!viewGrid().isEmpty())
        computeIso();
}

void MainWindow::showIsoSurface(double fraction)
{
    setIsoFraction(fraction);
    m_showIso->setChecked(true);
}

void MainWindow::setColorScale(ColorMap::Scale scale)
{
    m_scale->setCurrentIndex(int(scale));  // signal -> onScaleChanged
}

void MainWindow::onScaleChanged()
{
    const bool classes = m_scale->currentIndex() == ColorMap::Classes;
    m_breaksLabel->setVisible(classes);
    m_breaksEdit->setVisible(classes);
    updateColors();
    updateIso();
}

void MainWindow::setClassBreaks(const QVector<double> &breaks)
{
    m_cmapBase.setClassBreaks(breaks);
    m_breaksEdit->setText(ColorMap::formatBreaks(m_cmapBase.classBreaks()));
    updateColors();
    updateIso();
}

void MainWindow::applyBreaksEdit()
{
    QVector<double> breaks;
    if (!ColorMap::parseBreaks(m_breaksEdit->text(), &breaks)) {
        statusBar()->showMessage(tr("Class edges: enter numbers separated by commas, e.g. 1, 10, 100."), 5000);
        m_breaksEdit->setText(ColorMap::formatBreaks(m_cmapBase.classBreaks()));
        return;
    }
    if (breaks == m_cmapBase.classBreaks()) {
        m_breaksEdit->setText(ColorMap::formatBreaks(breaks));
        return;
    }
    setClassBreaks(breaks);
}

void MainWindow::setColorRange(double minValue, double maxValue)
{
    m_customMin = qMin(minValue, maxValue);
    m_customMax = qMax(minValue, maxValue);
    {
        QSignalBlocker b(m_rangeMode);
        m_rangeMode->setCurrentIndex(RangeCustom);
    }
    m_shownRangeMode = RangeCustom;
    m_rangeMin->setEnabled(true);
    m_rangeMax->setEnabled(true);
    fillRangeEdits(m_customMin, m_customMax);
    updateColors();
    updateIso();
}

void MainWindow::setRangeMode(RangeMode mode)
{
    m_rangeMode->setCurrentIndex(int(mode));  // signal -> onRangeModeChanged
}

bool MainWindow::saveScreenshot(const QString &path)
{
    const QImage img = m_view->grabFramebuffer();
    return !img.isNull() && img.save(path);
}

bool MainWindow::saveWindowScreenshot(const QString &path)
{
    // QWidget::grab() on a window containing a QOpenGLWidget is unreliable on
    // some drivers, so compose: GL framebuffer + ordinary grabs of the rest.
    QImage canvas(size(), QImage::Format_RGB32);
    canvas.fill(palette().color(QPalette::Window));
    QPainter p(&canvas);
    for (QWidget *child : findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (!child->isVisible() || child == m_view)
            continue;
        p.drawPixmap(child->geometry().topLeft(), child->grab());
    }
    const QImage gl = m_view->grabFramebuffer();
    if (gl.isNull())
        return false;
    p.drawImage(QRect(m_view->mapTo(this, QPoint(0, 0)), m_view->size()), gl);
    p.end();
    return canvas.save(path);
}

int MainWindow::visiblePointCount() const { return m_visiblePoints.size(); }
