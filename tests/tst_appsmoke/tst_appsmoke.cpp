// GUI smoke test: builds the main window (no GL rendering needed) and drives
// the load -> interpolate -> filter pipeline through the public API.
#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QAbstractItemView>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QStyleOptionButton>
#include <QStyleOptionComboBox>
#include <QStyleOptionSpinBox>
#include <cmath>
#include <QAction>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QSignalSpy>
#include <QSlider>
#include <QStatusBar>
#include <QToolBar>
#include <QWheelEvent>
#include <QUrl>
#include "CollapsibleSection.h"
#include "Contours.h"
#include "GLView.h"
#include "MainWindow.h"
#include "RecentFiles.h"
#include "SurveyArea.h"
#include "Theme.h"

static const QString kMock = QStringLiteral(ADMT_SOURCE_DIR "/data/mock/admt300_survey.csv");
static const QString kElevation = QStringLiteral(ADMT_SOURCE_DIR "/data/mock/admt300_elevation.csv");

static int countInBand(const MainWindow &w, double lo, double hi)
{
    int n = 0;
    for (const SurveyPoint &p : w.dataset().points())
        if (p.value >= lo && p.value <= hi)
            ++n;
    return n;
}

class TstAppSmoke : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        // keep the developer's real settings / recent files untouched
        const QString ini = QDir::temp().filePath("admt3d_tst_appsmoke.ini");
        QFile::remove(ini);
        qputenv("ADMT_SETTINGS_FILE", ini.toLocal8Bit());
    }

    void loadsLongCsv()
    {
        MainWindow w;
        QVERIFY2(w.loadFiles(QStringList() << QStringLiteral(ADMT_TEST_DATA "/valid_long.csv"), false),
                 qPrintable(w.lastError()));
        QCOMPARE(w.dataset().size(), 4);
        QCOMPARE(w.visiblePointCount(), 4);
        QVERIFY(!w.grid().isEmpty());
    }

    void reportsErrorForBadFile()
    {
        MainWindow w;
        QVERIFY(!w.loadFiles(QStringList() << QStringLiteral(ADMT_TEST_DATA "/bad_number.csv"), false));
        QVERIFY(w.lastError().contains("potential_mv"));
        QVERIFY(w.dataset().isEmpty());
    }

    void mergesWideFilesAsSeparateLines()
    {
        MainWindow w;
        QStringList files;
        files << QStringLiteral(ADMT_TEST_DATA "/wide.csv") << QStringLiteral(ADMT_TEST_DATA "/wide.csv");
        QVERIFY2(w.loadFiles(files, false), qPrintable(w.lastError()));
        QCOMPARE(w.dataset().lineIds(), QStringList() << "L01" << "L02");
        QCOMPARE(w.dataset().bounds().maxY, 20.0);
    }

    void loadsXyzResistivityAndLabelsUnits()
    {
        MainWindow w;
        QVERIFY2(w.loadFiles(QStringList() << QStringLiteral(ADMT_TEST_DATA "/xyz_resistivity.csv"), false),
                 qPrintable(w.lastError()));
        QCOMPARE(w.dataset().size(), 6);
        QCOMPARE(w.legendTitle(), QString::fromUtf8("Resistivity (Ω·m)"));
        QVERIFY(!w.grid().isEmpty());
    }

    void mockDataIsResistivity()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QCOMPARE(w.dataset().valueName(), QString("Resistivity"));
    }

    void thresholdReducesVisiblePoints()
    {
        MainWindow w;
        QVERIFY2(w.loadFiles(QStringList() << kMock, false), qPrintable(w.lastError()));
        const int all = w.visiblePointCount();
        QCOMPARE(all, w.dataset().size());
        w.setThreshold(ThresholdFilter::Below, 0.25);  // lowest quarter of range
        QVERIFY(w.visiblePointCount() > 0);
        QVERIFY(w.visiblePointCount() < all);
        w.setThreshold(ThresholdFilter::All, 0.0);
        QCOMPARE(w.visiblePointCount(), all);
    }

    void isoSurfaceBuildsMesh()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.setIsoFraction(0.3);
        QVERIFY(w.isoTriangleCount() > 0);
    }

    void wideValueRangeDefaultsToLogScale()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(w.dataset().minValue() < 0.01);       // mock spans ~0.000x .. ~200
        QCOMPARE(w.colorMap().scale(), ColorMap::Log);
        QCOMPARE(w.colorMap().minValue(), w.dataset().valuePercentile(2));  // robust range by default
        QCOMPARE(w.findChild<QComboBox *>("scaleCombo")->currentIndex(), int(ColorMap::Log));
    }

    void equalCountScaleUsesLoadedData()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.setColorScale(ColorMap::EqualCount);
        const ColorMap cm = w.colorMap();
        QCOMPARE(cm.scale(), ColorMap::EqualCount);
        QVERIFY(cm.hasDistribution());
        // robust range = 2..98 %, so the median reading sits in the middle of the colours
        QVERIFY2(qAbs(cm.normalize(w.dataset().valuePercentile(50.0)) - 0.5) < 0.03,
                 qPrintable(QString::number(cm.normalize(w.dataset().valuePercentile(50.0)))));
    }

    void classesScaleUsesEditableBreaks()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QLineEdit *edit = w.findChild<QLineEdit *>("classBreaksEdit");
        QVERIFY(edit);
        QVERIFY(edit->isHidden());  // only shown for the Classes scale
        w.setColorScale(ColorMap::Classes);
        QVERIFY(!edit->isHidden());
        QCOMPARE(w.colorMap().classBreaks(), ColorMap::defaultClassBreaks());
        QCOMPARE(edit->text(), ColorMap::formatBreaks(ColorMap::defaultClassBreaks()));

        edit->setText("0.1; 5 50");
        QMetaObject::invokeMethod(edit, "editingFinished");
        QCOMPARE(w.colorMap().classBreaks(), QVector<double>() << 0.1 << 5.0 << 50.0);
        QCOMPARE(edit->text(), QString("0.1, 5, 50"));  // normalised spelling

        edit->setText("abc");  // rejected: previous breaks stay
        QMetaObject::invokeMethod(edit, "editingFinished");
        QCOMPARE(w.colorMap().classBreaks(), QVector<double>() << 0.1 << 5.0 << 50.0);
        QCOMPARE(edit->text(), QString("0.1, 5, 50"));

        w.setClassBreaks(QVector<double>() << 2.0 << 20.0);
        QCOMPARE(edit->text(), QString("2, 20"));
        QCOMPARE(w.colorMap().classCount(), 3);

        w.setColorScale(ColorMap::Log);
        QVERIFY(edit->isHidden());
    }

    void chosenScaleSurvivesLoadingNewData()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.setColorScale(ColorMap::Classes);
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QCOMPARE(w.colorMap().scale(), ColorMap::Classes);  // not reset to Log by the auto choice
        w.setColorScale(ColorMap::Linear);
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QCOMPARE(w.colorMap().scale(), ColorMap::Log);       // Linear/Log are still chosen automatically
    }

    void classBreaksAreRemembered()
    {
        {
            MainWindow w;
            w.setClassBreaks(QVector<double>() << 3.0 << 30.0);
            w.close();  // saves settings
        }
        MainWindow w2;
        QCOMPARE(w2.colorMap().classBreaks(), QVector<double>() << 3.0 << 30.0);
        w2.setClassBreaks(ColorMap::defaultClassBreaks());
        w2.close();
    }

    void formLabelsFitTheirText()
    {
        MainWindow w;
        int checked = 0;
        for (QFormLayout *f : w.findChildren<QFormLayout *>()) {
            for (int r = 0; r < f->rowCount(); ++r) {
                QLayoutItem *it = f->itemAt(r, QFormLayout::LabelRole);
                QWidget *lw = it ? it->widget() : nullptr;
                if (!lw)
                    continue;
                QString text;
                int need = 0;
                if (auto *l = qobject_cast<QLabel *>(lw)) {
                    text = l->text();
                    need = l->fontMetrics().width(text);
                } else if (auto *b = qobject_cast<QAbstractButton *>(lw)) {
                    text = b->text();
                    need = b->fontMetrics().width(text) + 16;  // + check box indicator
                }
                if (text.isEmpty())
                    continue;
                QVERIFY2(lw->minimumWidth() >= need, qPrintable(text));
                ++checked;
            }
        }
        QVERIFY(checked >= 10);  // Point size, Palette, Scale, Range, Goal, From, To, X/Y/Depth, ...
    }

    void comboBoxesDoNotForceAWidePanel()
    {
        MainWindow w;
        QComboBox *goal = w.findChild<QComboBox *>("filterPresetCombo");
        QVERIFY(goal);
        // long preset names must not squeeze the label column; the popup still shows them in full
        QVERIFY(goal->minimumSizeHint().width() < 200);
        QVERIFY(goal->view()->minimumWidth() >= goal->view()->sizeHintForColumn(0));
    }

    void checkBoxesHaveAVisibleBox()
    {
        Theme::apply(Theme::Dark);
        const QColor panel(QStringLiteral("#1b1e23"));
        QCheckBox box(QStringLiteral("Survey points"));
        box.resize(box.sizeHint());
        QStyleOptionButton opt;
        opt.initFrom(&box);
        const QRect ind = box.style()->subElementRect(QStyle::SE_CheckBoxIndicator, &opt, &box);
        QVERIFY(ind.width() >= 14);

        // unchecked: a clearly visible outline (old look: only the tick was visible)
        QImage img = box.grab().toImage();
        int outline = 0;
        for (int y = ind.top(); y <= ind.bottom(); ++y)
            for (int x = ind.left(); x <= ind.right(); ++x)
                if (qAbs(img.pixelColor(x, y).lightness() - panel.lightness()) > 60)
                    ++outline;
        QVERIFY2(outline >= ind.width() * 2, qPrintable(QString::number(outline)));

        // checked: filled with the accent colour
        box.setChecked(true);
        img = box.grab().toImage();
        const QColor fill = img.pixelColor(ind.right() - 4, ind.bottom() - 4);  // away from the tick
        const QColor accent = Theme::accent(Theme::Dark);
        QVERIFY2(qAbs(fill.red() - accent.red()) < 40 && qAbs(fill.green() - accent.green()) < 40 &&
                     qAbs(fill.blue() - accent.blue()) < 40,
                 qPrintable(fill.name()));
    }

    void spinBoxesAndCombosAreFlatWithChevrons()
    {
        Theme::apply(Theme::Dark);
        const QColor field(QStringLiteral("#2b3038"));  // input token
        auto closeTo = [](const QColor &a, const QColor &b) {
            return qAbs(a.red() - b.red()) < 24 && qAbs(a.green() - b.green()) < 24 && qAbs(a.blue() - b.blue()) < 24;
        };
        auto hasBrightPixel = [](const QImage &img, const QRect &r) {
            for (int y = r.top(); y <= r.bottom(); ++y)
                for (int x = r.left(); x <= r.right(); ++x)
                    if (img.pixelColor(x, y).lightness() > 150)
                        return true;
            return false;
        };

        // spin box: the up/down buttons sit on the field colour (old look: white bevelled buttons)
        QSpinBox spin;
        spin.setRange(0, 10);
        spin.setValue(5);
        spin.resize(120, spin.sizeHint().height());
        QStyleOptionSpinBox so;
        so.initFrom(&spin);
        so.subControls = QStyle::SC_SpinBoxUp | QStyle::SC_SpinBoxDown | QStyle::SC_SpinBoxFrame | QStyle::SC_SpinBoxEditField;
        so.frame = true;
        so.buttonSymbols = QAbstractSpinBox::UpDownArrows;
        so.stepEnabled = QAbstractSpinBox::StepUpEnabled | QAbstractSpinBox::StepDownEnabled;
        const QRect up = spin.style()->subControlRect(QStyle::CC_SpinBox, &so, QStyle::SC_SpinBoxUp, &spin);
        const QRect down = spin.style()->subControlRect(QStyle::CC_SpinBox, &so, QStyle::SC_SpinBoxDown, &spin);
        QVERIFY(up.isValid() && down.isValid());
        const QImage si = spin.grab().toImage();
        QVERIFY2(closeTo(si.pixelColor(up.left() + 3, up.center().y()), field),
                 qPrintable(si.pixelColor(up.left() + 3, up.center().y()).name()));
        QVERIFY2(closeTo(si.pixelColor(down.left() + 3, down.center().y()), field),
                 qPrintable(si.pixelColor(down.left() + 3, down.center().y()).name()));
        QVERIFY(hasBrightPixel(si, up));    // chevron
        QVERIFY(hasBrightPixel(si, down));

        // combo box: same field colour behind a chevron (old look: white box with a small triangle)
        QComboBox combo;
        combo.addItems(QStringList() << "Jet" << "Viridis");
        combo.resize(160, combo.sizeHint().height());
        QStyleOptionComboBox co;
        co.initFrom(&combo);
        co.subControls = QStyle::SC_All;
        co.frame = true;
        const QRect arrow = combo.style()->subControlRect(QStyle::CC_ComboBox, &co, QStyle::SC_ComboBoxArrow, &combo);
        QVERIFY(arrow.isValid());
        const QImage ci = combo.grab().toImage();
        QVERIFY2(closeTo(ci.pixelColor(arrow.left() + 3, arrow.center().y()), field),
                 qPrintable(ci.pixelColor(arrow.left() + 3, arrow.center().y()).name()));
        QVERIFY(hasBrightPixel(ci, arrow));
        QVERIFY(combo.sizeHint().height() >= 26);
        QVERIFY(spin.sizeHint().height() >= 26);
    }

    void narrowValueRangeDefaultsToLinear()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << QStringLiteral(ADMT_TEST_DATA "/xyz_resistivity.csv"), false));
        QCOMPARE(w.colorMap().scale(), ColorMap::Linear);
    }

    void customRangeDrivesColoursAndThreshold()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.setColorScale(ColorMap::Log);
        w.setColorRange(0.001, 100.0);
        QCOMPARE(w.findChild<QComboBox *>("rangeModeCombo")->currentIndex(), int(MainWindow::RangeCustom));
        QCOMPARE(w.colorMap().minValue(), 0.001);
        QCOMPARE(w.colorMap().maxValue(), 100.0);
        w.setThreshold(ThresholdFilter::Below, 0.5);   // log midpoint of 0.001..100 = 0.316
        QVERIFY(qAbs(w.thresholdValue() - std::sqrt(0.1)) < 1e-6);
        int expected = 0;
        for (const SurveyPoint &p : w.dataset().points())
            if (p.value <= w.thresholdValue())
                ++expected;
        QCOMPARE(w.visiblePointCount(), expected);
        w.setAutoRange();
        QCOMPARE(w.colorMap().maxValue(), w.dataset().maxValue());
    }

    void solidVolumeIsDefaultView()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(w.findChild<QCheckBox *>("showSolidCheck")->isChecked());
        QVERIFY(w.findChild<QCheckBox *>("cutawayCheck")->isChecked());
        QVERIFY(w.solidVertexCount() > 0);
        QVERIFY(!w.findChild<QCheckBox *>("showPointsCheck")->isChecked());
    }

    void robustRangeClipsSpikesAndCeiling()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QCOMPARE(w.findChild<QComboBox *>("rangeModeCombo")->currentIndex(), int(MainWindow::RangeRobust));
        QVERIFY(w.colorMap().maxValue() < w.dataset().maxValue());
        QVERIFY(w.colorMap().minValue() > w.dataset().minValue());
        w.setRangeMode(MainWindow::RangeFull);
        QCOMPARE(w.colorMap().maxValue(), w.dataset().maxValue());
    }

    void viewPresetActionsMoveCamera()
    {
        MainWindow w;
        QAction *top = w.findChild<QAction *>("actViewTop");
        QVERIFY(top);
        top->trigger();
        QVERIFY(w.view()->camera().pitch() > 80.f);
        w.findChild<QAction *>("actView3D")->trigger();
        QCOMPARE(w.view()->camera().pitch(), OrbitCamera().pitch());
    }

    void themeSwitchChangesPalette()
    {
        Theme::apply(Theme::Dark);
        QCOMPARE(Theme::current(), Theme::Dark);
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() < 80);
        QVERIFY(qApp->styleSheet().contains("QToolBar"));
        Theme::apply(Theme::Light);
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() > 180);
        Theme::apply(Theme::Dark);
    }

    void advancedSectionsStartCollapsed()
    {
        MainWindow w;
        CollapsibleSection *s = w.findChild<CollapsibleSection *>("interpolationSection");
        QVERIFY(s);
        QVERIFY(!s->isExpanded());
        QVERIFY(s->content()->isHidden());
        s->setExpanded(true);
        QVERIFY(s->isExpanded());
        QVERIFY(!s->content()->isHidden());
        QVERIFY(w.findChild<CollapsibleSection *>("colourSection")->isExpanded());
    }

    void probeReportsValueUnderCursor()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.findChild<QAction *>("actViewTop")->trigger();
        const PickResult r = w.probeAt(QPointF(0.0, 0.0));   // centre of the view
        QVERIFY(r.hit);
        QVERIFY(r.value > 0.f);
        QVERIFY(w.probeText().contains("depth"));
        w.clearProbe();
        QVERIFY(w.probeText().isEmpty());
    }

    void recentFilesAreUniqueAndCapped()
    {
        QStringList l;
        for (int i = 0; i < 12; ++i)
            l = RecentFiles::push(l, QString("C:/data/f%1.csv").arg(i), 8);
        QCOMPARE(l.size(), 8);
        QCOMPARE(l.first(), QString("C:/data/f11.csv"));
        l = RecentFiles::push(l, "C:/data/f5.csv", 8);
        QCOMPARE(l.first(), QString("C:/data/f5.csv"));
        QCOMPARE(l.count("C:/data/f5.csv"), 1);
        QCOMPARE(l.size(), 8);
    }

    void loadingRemembersRecentFile()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << QStringLiteral(ADMT_TEST_DATA "/xyz_resistivity.csv"), false));
        QVERIFY(!w.recentFiles().isEmpty());
        QVERIFY(w.recentFiles().first().endsWith("xyz_resistivity.csv"));
        MainWindow again;   // persisted across windows
        QVERIFY(again.recentFiles().first().endsWith("xyz_resistivity.csv"));
    }

    void droppingCsvLoadsIt()
    {
        MainWindow w;
        QMimeData mime;
        mime.setUrls(QList<QUrl>() << QUrl::fromLocalFile(QStringLiteral(ADMT_TEST_DATA "/xyz_resistivity.csv")));
        QDragEnterEvent enter(QPoint(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &drop);
        QCOMPARE(w.dataset().size(), 6);
    }

    void droppingNonCsvIsRejected()
    {
        MainWindow w;
        QMimeData mime;
        mime.setUrls(QList<QUrl>() << QUrl::fromLocalFile("C:/pictures/photo.png"));
        QDragEnterEvent enter(QPoint(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &enter);
        QVERIFY(!enter.isAccepted());
    }

    void filterOffByDefault()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(!w.filterActive());
        QCOMPARE(w.visiblePointCount(), w.dataset().size());
        QCOMPARE(w.bandVertexCount(), 0);
    }

    void lowestPresetShowsConductiveBodies()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.setFilterPreset(MainWindow::FilterLowest);
        QVERIFY(w.filterActive());
        const double p15 = w.dataset().valuePercentile(15);
        QVERIFY(std::isinf(w.filterRange().first) && w.filterRange().first < 0);  // open lower end
        QCOMPARE(w.filterRange().second, p15);
        QCOMPARE(w.visiblePointCount(), countInBand(w, -1e300, p15));
        QVERIFY(w.bandVertexCount() > 0);   // 3D bodies of the selected zone
        QCOMPARE(w.findChild<QComboBox *>("filterPresetCombo")->currentIndex(), int(MainWindow::FilterLowest));
    }

    void customRangeIsInclusiveBand()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.setFilterRange(0.01, 1.0);
        QCOMPARE(w.findChild<QComboBox *>("filterPresetCombo")->currentIndex(), int(MainWindow::FilterCustom));
        QCOMPARE(w.visiblePointCount(), countInBand(w, 0.01, 1.0));
        QVERIFY(w.visiblePointCount() > 0 && w.visiblePointCount() < w.dataset().size());
        w.setFilterRange(1.0, 0.01);   // reversed input is normalised
        QCOMPARE(w.filterRange().first, 0.01);
        QCOMPARE(w.filterRange().second, 1.0);
    }

    void dimModeKeepsVolumeAndSkipsBodies()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.setFilterPreset(MainWindow::FilterHighest);
        QVERIFY(w.bandVertexCount() > 0);
        w.setFilterOutside(MainWindow::OutsideDim);
        QCOMPARE(w.bandVertexCount(), 0);           // outside is greyed on the faces instead
        QVERIFY(w.solidVertexCount() > 0);
        QCOMPARE(w.findChild<QComboBox *>("filterOutsideCombo")->currentIndex(), int(MainWindow::OutsideDim));
    }

    void presetFollowsNewData()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        w.setFilterPreset(MainWindow::FilterMiddle);
        QVERIFY(w.loadFiles(QStringList() << QStringLiteral(ADMT_TEST_DATA "/xyz_resistivity.csv"), false));
        QCOMPARE(w.filterRange().first, w.dataset().valuePercentile(25));
        QCOMPARE(w.filterRange().second, w.dataset().valuePercentile(75));
    }

    void loadsDepthLayerFilesAsOneVolume()
    {
        MainWindow w;
        QStringList files;
        files << QStringLiteral(ADMT_TEST_DATA "/layer_depth50.csv") << QStringLiteral(ADMT_TEST_DATA "/layer_depth60.csv");
        QVERIFY2(w.loadFiles(files, false), qPrintable(w.lastError()));
        QCOMPARE(w.dataset().size(), 8);
        QCOMPARE(w.dataset().bounds().minDepth, 50.0);
        QCOMPARE(w.dataset().bounds().maxDepth, 60.0);
        QVERIFY(!w.grid().isEmpty());
        QVERIFY(w.solidVertexCount() > 0);
    }

    void droppingFolderLoadsAllDepthFiles()
    {
        MainWindow w;
        QMimeData mime;
        mime.setUrls(QList<QUrl>() << QUrl::fromLocalFile(QStringLiteral(ADMT_SOURCE_DIR "/data/mock/layers")));
        QDragEnterEvent enter(QPoint(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &drop);
        QCOMPARE(w.dataset().size(), 13 * 61 * 30);
        QCOMPARE(w.dataset().bounds().maxDepth, 300.0);
    }

    // ---------------------------------------------------------------- terrain / contours
    void noTerrainByDefault()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(!w.terrain().isValid());
        QCOMPARE(w.view()->layerVertexCount(GLView::Terrain), 0);
        QCOMPARE(w.view()->layerVertexCount(GLView::Contours), 0);
    }

    void loadsTerrainOverSurvey()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY2(w.loadTerrain(kElevation, false), qPrintable(w.lastError()));
        QVERIFY(w.terrain().isValid());
        QVERIFY(w.terrain().minElevation() > 410 && w.terrain().maxElevation() < 450);
        QVERIFY(!w.contours().segments.isEmpty());
        QVERIFY(w.view()->layerVertexCount(GLView::Terrain) > 0);
        QCOMPARE(w.view()->layerVertexCount(GLView::Contours), 2 * w.contours().segments.size());
        QVERIFY(w.view()->isLayerVisible(GLView::Terrain));
        QVERIFY(w.view()->isLayerVisible(GLView::Contours));
        QVERIFY(w.solidVertexCount() > 0);
    }

    void terrainBeforeSurveyIsKept()
    {
        MainWindow w;
        QVERIFY(w.loadTerrain(kElevation, false));
        QVERIFY(w.dataset().isEmpty());
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(w.terrain().isValid());
        QVERIFY(!w.contours().segments.isEmpty());
        bool described = false;
        for (QLabel *l : w.findChildren<QLabel *>())
            described = described || l->text().contains("contours every");
        QVERIFY(described);
    }

    void openingAnElevationFileRoutesItToTerrain()
    {
        MainWindow w;
        QVERIFY2(w.loadFiles(QStringList() << kMock << kElevation, false), qPrintable(w.lastError()));
        QCOMPARE(w.dataset().size(), 13 * 61 * 30);  // elevation rows are not survey points
        QVERIFY(w.terrain().isValid());
        // an elevation file on its own keeps the current survey
        MainWindow w2;
        QVERIFY(w2.loadFiles(QStringList() << kMock, false));
        QVERIFY(w2.loadFiles(QStringList() << kElevation, false));
        QCOMPARE(w2.dataset().size(), 13 * 61 * 30);
        QVERIFY(w2.terrain().isValid());
    }

    void badTerrainFileReportsError()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(!w.loadTerrain(QStringLiteral(ADMT_TEST_DATA "/valid_long.csv"), false));
        QVERIFY(w.lastError().contains("elevation", Qt::CaseInsensitive));
        QVERIFY(!w.terrain().isValid());
    }

    void volumeHangsFromTheSurface()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(w.loadTerrain(kElevation, false));
        w.view()->setViewPreset(OrbitCamera::Top);
        const PickResult r = w.probeAt(QPointF(0.0, 0.0));
        QVERIFY(r.hit);
        QVERIFY2(qAbs(r.survey.z() - 10.f) < 3.f, qPrintable(QString::number(r.survey.z())));  // top of the model
        QVERIFY(w.probeText().contains("elev", Qt::CaseInsensitive));
    }

    void contourIntervalIsAdjustable()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock << kElevation, false));
        const double autoInterval = w.contours().interval;
        QVERIFY(autoInterval > 0);
        w.setContourInterval(5.0);
        QCOMPARE(w.contours().interval, 5.0);
        for (double level : w.contours().levels)
            QVERIFY(std::fmod(level, 5.0) == 0.0);
        w.setContourInterval(0.0);  // automatic
        QCOMPARE(w.contours().interval, autoInterval);
    }

    void terrainTogglesAndClear()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock << kElevation, false));
        auto *contours = w.findChild<QCheckBox *>("showContoursCheck");
        auto *surface = w.findChild<QCheckBox *>("showTerrainCheck");
        QVERIFY(contours && surface);
        QVERIFY(contours->isEnabled() && contours->isChecked() && surface->isChecked());
        contours->setChecked(false);
        QVERIFY(!w.view()->isLayerVisible(GLView::Contours));
        surface->setChecked(false);
        QVERIFY(!w.view()->isLayerVisible(GLView::Terrain));
        w.clearTerrain();
        QVERIFY(!w.terrain().isValid());
        QCOMPARE(w.view()->layerVertexCount(GLView::Contours), 0);
        QCOMPARE(w.view()->layerVertexCount(GLView::Terrain), 0);
        QVERIFY(w.solidVertexCount() > 0);  // the survey stays
    }

    void droppingElevationCsvLoadsTerrain()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QMimeData mime;
        mime.setUrls(QList<QUrl>() << QUrl::fromLocalFile(kElevation));
        QDragEnterEvent enter(QPoint(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &drop);
        QVERIFY2(w.terrain().isValid(), qPrintable(w.lastError()));
        QCOMPARE(w.dataset().size(), 13 * 61 * 30);
    }

    void elevationBandsAreTheDefaultStyle()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock << kElevation, false));
        auto *style = w.findChild<QComboBox *>("terrainStyleCombo");
        QVERIFY(style);
        QVERIFY(style->isEnabled());
        QCOMPARE(w.terrainStyle(), MainWindow::TerrainBands);
        QCOMPARE(w.terrainOpacity(), 75);
        w.setTerrainOpacity(150);
        QCOMPARE(w.terrainOpacity(), 100);
        w.setTerrainOpacity(75);
        const int banded = w.view()->layerVertexCount(GLView::Terrain);
        QVERIFY(banded > 0);
        QCOMPARE(w.view()->elevationLegendBands(), w.contours().levels.size() + 1);
        w.setTerrainStyle(MainWindow::TerrainPlain);
        QCOMPARE(style->currentIndex(), int(MainWindow::TerrainPlain));
        QVERIFY(w.view()->layerVertexCount(GLView::Terrain) > 0);
        QVERIFY(w.view()->layerVertexCount(GLView::Terrain) != banded);
        QCOMPARE(w.view()->elevationLegendBands(), 0);  // no colour key for a plain surface
        w.setTerrainStyle(MainWindow::TerrainBands);
        QCOMPARE(w.view()->layerVertexCount(GLView::Terrain), banded);
        // the key follows the contour interval
        w.setContourInterval(5.0);
        QCOMPARE(w.view()->elevationLegendBands(), w.contours().levels.size() + 1);
        // and goes away with the surface
        w.findChild<QCheckBox *>("showTerrainCheck")->setChecked(false);
        QCOMPARE(w.view()->elevationLegendBands(), 0);
    }

    void areaOpensTheGroundAndLimitsTheVolume()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock << kElevation, false));
        QVERIFY(!w.area().isValid());
        const int fullSolid = w.solidVertexCount();
        const int fullTerrain = w.view()->layerVertexCount(GLView::Terrain);
        QVERIFY(w.setArea(SurveyArea::fromCorners(40, 20, 110, 70)));
        QVERIFY(w.area().isValid());
        // the volume is only the selected block
        const VoxelGrid &g = w.viewGrid();
        QCOMPARE(g.origin().x(), 40.0f);
        QCOMPARE(g.origin().y(), 20.0f);
        QVERIFY(qAbs(g.position(g.nx() - 1, 0, 0).x() - 110.f) < 1e-3f);
        QVERIFY(qAbs(g.position(0, g.ny() - 1, 0).y() - 70.f) < 1e-3f);
        QCOMPARE(g.nz(), w.grid().nz());
        QVERIFY(w.solidVertexCount() > 0 && w.solidVertexCount() < fullSolid);
        // the ground is cut open over it (more pieces at the edges, but less surface)
        QVERIFY(w.view()->layerVertexCount(GLView::Terrain) > 0);
        QVERIFY(w.view()->layerVertexCount(GLView::Terrain) != fullTerrain);
        // section sliders run over the selected block
        QCOMPARE(w.findChild<QSlider *>("sliceXSlider")->maximum(), g.nx() - 1);
        // the typed ranges show the area
        QCOMPARE(w.findChild<QDoubleSpinBox *>("areaMinX")->value(), 40.0);
        QCOMPARE(w.findChild<QDoubleSpinBox *>("areaMaxY")->value(), 70.0);
        // survey points outside the area are not drawn
        auto *pts = w.findChild<QCheckBox *>("showPointsCheck");
        pts->setChecked(true);
        int inside = 0;
        for (const SurveyPoint &p : w.dataset().points())
            if (p.x >= 40 && p.x <= 110 && p.y >= 20 && p.y <= 70)
                ++inside;
        QCOMPARE(w.visiblePointCount(), inside);

        w.clearArea();
        QVERIFY(!w.area().isValid());
        QCOMPARE(w.viewGrid().nx(), w.grid().nx());
        QCOMPARE(w.solidVertexCount(), fullSolid);
        QCOMPARE(w.view()->layerVertexCount(GLView::Terrain), fullTerrain);
        QCOMPARE(w.visiblePointCount(), w.dataset().size());
    }

    void areaIsClampedAndRejectedOutside()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(w.setArea(SurveyArea::fromCorners(-50, -50, 60, 30)));
        QCOMPARE(w.area().minX, 0.0);
        QCOMPARE(w.area().minY, 0.0);
        QVERIFY(!w.setArea(SurveyArea::fromCorners(500, 500, 600, 600)));
        QVERIFY(!w.lastError().isEmpty());
        QCOMPARE(w.area().maxX, 60.0);  // the previous area stays
        MainWindow empty;
        QVERIFY(!empty.setArea(SurveyArea::fromCorners(0, 0, 10, 10)));  // nothing loaded
    }

    void probeOnlySeesTheSelectedBlock()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(w.setArea(SurveyArea::fromCorners(135, 105, 165, 135)));
        w.view()->setViewPreset(OrbitCamera::Top);
        QVERIFY(w.probeAt(QPointF(0.0, 0.0)).hit);         // survey centre (150, 120) is inside
        QVERIFY(!w.probeAt(QPointF(-0.6, 0.0)).hit);       // far west: no volume there
    }

    void areaFollowsANewSurveyOrIsDropped()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        QVERIFY(w.setArea(SurveyArea::fromCorners(40, 20, 110, 70)));
        QVERIFY(w.loadFiles(QStringList() << QStringLiteral(ADMT_TEST_DATA "/valid_long.csv"), false));
        QVERIFY(!w.area().isValid());  // a new survey starts with the whole of it
    }

    void dragOnTheMapSelectsTheArea()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock << kElevation, false));
        QAction *select = w.findChild<QAction *>("actSelectArea");
        QVERIFY(select && select->isCheckable());
        select->setChecked(true);
        QVERIFY(w.view()->selectMode());
        QVERIFY(w.findChild<QAction *>("actViewTop")->isChecked());  // a map to draw on
        // a box around the centre of the plan view
        w.selectAreaFromView(QPointF(-0.2, -0.2), QPointF(0.2, 0.2));
        QVERIFY(w.area().isValid());
        QVERIFY(w.area().contains(150, 120));  // the middle of the 300 x 240 m survey
        QVERIFY(w.area().minX > 0 && w.area().maxX < 300);
        QVERIFY(!select->isChecked());                                  // one box per click
        QVERIFY(!w.view()->selectMode());
        QVERIFY(w.findChild<QAction *>("actView3D")->isChecked());      // look at it in 3D
        QVERIFY(w.view()->camera().pitch() > 30.0f);                     // from above the ground
        // a click without dragging is not an area
        const SurveyArea before = w.area();
        select->setChecked(true);
        w.selectAreaFromView(QPointF(0.1, 0.1), QPointF(0.1, 0.1));
        QCOMPARE(w.area().minX, before.minX);
    }

    void viewEmitsTheDraggedBox()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        GLView *v = w.view();
        v->resize(800, 600);
        v->setSelectMode(true);
        QSignalSpy spy(v, SIGNAL(areaDragged(QPointF, QPointF)));
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, QPoint(200, 150));
        QTest::mouseMove(v, QPoint(500, 400));
        QMouseEvent move(QEvent::MouseMove, QPointF(600, 450), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(v, &move);
        QVERIFY(v->hasSelectionRect());
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, QPoint(600, 450));
        QCOMPARE(spy.count(), 1);
        const QPointF a = spy.at(0).at(0).toPointF(), b = spy.at(0).at(1).toPointF();
        QVERIFY(qAbs(a.x() - v->toNdc(QPoint(200, 150)).x()) < 1e-6);
        QVERIFY(qAbs(b.y() - v->toNdc(QPoint(600, 450)).y()) < 1e-6);
        QVERIFY(!v->hasSelectionRect());
    }

    void demoGroundAndVolumeCoverTheSameArea()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock << kElevation, false));
        const Bounds b = w.dataset().bounds();
        QCOMPARE(b.sizeX(), 300.0);  // a site wide enough to pick areas in
        QCOMPARE(b.sizeY(), 240.0);
        // the ground is drawn exactly over the 3D data: no surface without an underground
        const TerrainSurface &t = w.terrain();
        QCOMPARE(t.minX(), b.minX);
        QCOMPARE(t.minY(), b.minY);
        QVERIFY(qAbs(t.maxX() - b.maxX) < 1e-6);
        QVERIFY(qAbs(t.maxY() - b.maxY) < 1e-6);
        // so any box on the ground opens a volume, corners included
        QVERIFY(w.setArea(SurveyArea::fromCorners(b.maxX - 60, b.maxY - 60, b.maxX, b.maxY)));
        QVERIFY(w.solidVertexCount() > 0);
        QVERIFY(w.setArea(SurveyArea::fromCorners(b.minX, b.minY, b.minX + 40, b.minY + 40)));
        QVERIFY(w.solidVertexCount() > 0);
        // a box dragged past the edge is cut to the data
        QVERIFY(w.setArea(SurveyArea::fromCorners(-60, -60, 40, 40)));
        QCOMPARE(w.area().minX, b.minX);
    }

    void viewPresetFromCodeLightsItsButton()
    {
        // used by --view: the toolbar must show the view that is on screen
        MainWindow w;
        w.setViewPreset(OrbitCamera::Top);
        QVERIFY(w.view()->camera().pitch() > 80.f);
        QVERIFY(w.findChild<QAction *>("actViewTop")->isChecked());
        w.setViewPreset(OrbitCamera::Side);
        QVERIFY(w.findChild<QAction *>("actViewSide")->isChecked());
    }

    void orbitingLeavesTheViewPreset()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock, false));
        GLView *v = w.view();
        v->resize(800, 600);
        w.findChild<QAction *>("actViewTop")->trigger();
        QVERIFY(w.findChild<QAction *>("actViewTop")->isChecked());
        // turning the camera by hand is a free 3D view, not "Top" any more
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, QPoint(400, 300));
        QMouseEvent move(QEvent::MouseMove, QPointF(380, 340), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(v, &move);
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, QPoint(380, 340));
        QVERIFY(w.findChild<QAction *>("actView3D")->isChecked());
        QVERIFY(!w.findChild<QAction *>("actViewTop")->isChecked());
        // zooming keeps the preset
        w.findChild<QAction *>("actViewFront")->trigger();
        QWheelEvent wheel(QPointF(400, 300), QPointF(400, 300), QPoint(), QPoint(0, 120), 120, Qt::Vertical,
                          Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(v, &wheel);
        QVERIFY(w.findChild<QAction *>("actViewFront")->isChecked());
    }

    void clearingTheAreaSaysSo()
    {
        MainWindow w;
        QVERIFY(w.loadFiles(QStringList() << kMock << kElevation, false));
        const Bounds b = w.dataset().bounds();
        QVERIFY(w.setArea(SurveyArea::fromCorners(b.minX, 9, b.maxX, b.maxY)));
        QVERIFY(w.statusBar()->currentMessage().contains("underground"));
        w.clearArea();
        // the status bar must not keep claiming that an area is shown
        QVERIFY(!w.statusBar()->currentMessage().contains("underground of"));
        QVERIFY(w.statusBar()->currentMessage().contains("whole survey", Qt::CaseInsensitive));
        // typing the whole survey back into the boxes clears it the same way
        QVERIFY(w.setArea(SurveyArea::fromCorners(b.minX, 9, b.maxX, b.maxY)));
        auto *minY = w.findChild<QDoubleSpinBox *>("areaMinY");
        minY->setValue(b.minY);
        emit minY->editingFinished();
        QVERIFY(!w.area().isValid());
        QVERIFY(!w.statusBar()->currentMessage().contains("underground of"));
    }

    void terrainActionsExist()
    {
        MainWindow w;
        QVERIFY(w.findChild<QAction *>("actLoadTerrain"));
        QVERIFY(w.findChild<QAction *>("actClearTerrain"));
        QVERIFY(w.findChild<CollapsibleSection *>("terrainSection"));
        QVERIFY(w.findChild<CollapsibleSection *>("areaSection"));
    }

    void demoIncludesTheGroundSurface()
    {
        MainWindow w;
        QAction *demo = w.findChild<QAction *>("actMock");
        QVERIFY(demo);
        demo->trigger();
        QVERIFY(!w.dataset().isEmpty());
        QVERIFY(w.terrain().isValid());
    }

    void controlsExist()
    {
        MainWindow w;
        QVERIFY(w.findChild<QComboBox *>("colorMapCombo"));
        QVERIFY(w.findChild<QSlider *>("sliceXSlider"));
        QVERIFY(w.findChild<QCheckBox *>("showIsoCheck"));
        QVERIFY(w.findChild<QComboBox *>("scaleCombo"));
        QVERIFY(w.findChild<QComboBox *>("rangeModeCombo"));
        QVERIFY(w.findChild<QToolBar *>("mainToolBar"));
        QVERIFY(w.findChild<QAction *>("actToggleTheme"));
        QVERIFY(w.findChild<QAction *>("actOpen"));
        QVERIFY(w.findChild<QComboBox *>("filterPresetCombo"));
        QVERIFY(w.findChild<QComboBox *>("filterOutsideCombo"));
        QVERIFY(w.findChild<QSlider *>("filterFromSlider"));
        QVERIFY(w.findChild<QSlider *>("filterToSlider"));
        QVERIFY(w.findChild<QLineEdit *>("filterFromEdit"));
        QVERIFY(w.findChild<QLineEdit *>("filterToEdit"));
        QVERIFY(w.findChild<QLineEdit *>("rangeMinEdit"));
        QVERIFY(w.findChild<QLineEdit *>("rangeMaxEdit"));
    }
};

QTEST_MAIN(TstAppSmoke)
#include "tst_appsmoke.moc"
