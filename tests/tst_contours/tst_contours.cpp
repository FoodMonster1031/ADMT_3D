#include <QtTest>
#include "Contours.h"
#include <cmath>

// nx * ny grid over [0, nx-1] x [0, ny-1] (unit spacing), height = f(x, y)
template <typename F>
static TerrainSurface grid(int nx, int ny, F f)
{
    QVector<double> h;
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
            h << f(double(i), double(j));
    return TerrainSurface(nx, ny, 0, 0, 1, 1, h);
}

static double rampX(double x, double) { return x; }
static double saddle(double x, double y) { return (x - 0.5) * (y - 0.5) * 4 + 0.5; }
static double cone(double x, double y) { return 100 - std::sqrt((x - 10) * (x - 10) + (y - 10) * (y - 10)); }

class TstContours : public QObject
{
    Q_OBJECT
private slots:
    void nodeOnALevelGivesNoEmptySegments()
    {
        // heights given to the centimetre often put a grid node exactly on a level: the
        // cells around it must not emit zero-length pieces there
        QVector<double> h{5, 5, 5,
                          5, 10, 5,
                          5, 5, 15};
        const TerrainSurface t(3, 3, 0, 0, 10, 10, h);
        const ContourSet c = Contours::trace(t, 5.0);
        QCOMPARE(c.levels, QVector<double>() << 10.0);
        QVERIFY(!c.segments.isEmpty());
        for (const ContourSegment &s : c.segments)
            QVERIFY2(std::hypot(s.x1 - s.x0, s.y1 - s.y0) > 1e-9,
                     qPrintable(QString("empty segment at %1, %2").arg(s.x0).arg(s.y0)));
    }

    void niceIntervals_data()
    {
        QTest::addColumn<double>("range");
        QTest::addColumn<double>("expected");
        QTest::newRow("27 m relief") << 27.0 << 2.0;
        QTest::newRow("300 m") << 300.0 << 20.0;
        QTest::newRow("6 m") << 6.0 << 0.5;
        QTest::newRow("60 m") << 60.0 << 5.0;
        QTest::newRow("flat") << 0.0 << 1.0;
    }
    void niceIntervals()
    {
        QFETCH(double, range);
        QFETCH(double, expected);
        QCOMPARE(Contours::niceInterval(range), expected);
    }

    void levelsAreMultiplesInsideRange()
    {
        const QVector<double> l = Contours::levels(417.01, 444.53, 5);
        QCOMPARE(l, (QVector<double>{420, 425, 430, 435, 440}));
        QVERIFY(Contours::levels(0, 10, 0).isEmpty());   // bad interval
        QVERIFY(Contours::levels(5, 5, 1).isEmpty());    // flat
        // an exact extreme is not a line (it would be a point / the edge)
        QCOMPARE(Contours::levels(0, 10, 2), (QVector<double>{2, 4, 6, 8}));
    }

    void majorEveryFifth()
    {
        QVERIFY(Contours::isMajor(430, 2, 5));   // 430 is a multiple of 10
        QVERIFY(!Contours::isMajor(432, 2, 5));
        QVERIFY(Contours::isMajor(-20, 2, 5));
        QVERIFY(Contours::isMajor(1.0, 0.2, 5));  // floating point tolerant
        QVERIFY(!Contours::isMajor(1.2, 0.2, 5));
    }

    void rampGivesStraightLines()
    {
        const TerrainSurface t = grid(11, 6, rampX);
        const ContourSet c = Contours::trace(t, 2.0, 5);
        QCOMPARE(c.levels, (QVector<double>{2, 4, 6, 8}));
        QCOMPARE(c.major, (QVector<bool>{false, false, false, false}));
        QVector<double> length(c.levels.size(), 0.0);
        for (const ContourSegment &s : c.segments) {
            const double level = c.levels[s.level];
            QVERIFY(qAbs(s.x0 - level) < 1e-9 && qAbs(s.x1 - level) < 1e-9);
            QCOMPARE(s.elevation, level);
            length[s.level] += std::hypot(s.x1 - s.x0, s.y1 - s.y0);
        }
        for (double len : length)
            QVERIFY(qAbs(len - 5.0) < 1e-9);  // full height of the grid
    }

    void endpointsLieOnTheSurface()
    {
        const TerrainSurface t = grid(21, 21, cone);
        const ContourSet c = Contours::trace(t, 1.0, 5);
        QVERIFY(!c.segments.isEmpty());
        for (const ContourSegment &s : c.segments) {
            QVERIFY(qAbs(t.elevationAt(s.x0, s.y0) - s.elevation) < 1e-9);
            QVERIFY(qAbs(t.elevationAt(s.x1, s.y1) - s.elevation) < 1e-9);
        }
    }

    void circlesAroundAPeak()
    {
        const TerrainSurface t = grid(21, 21, cone);
        const ContourSet c = Contours::trace(t, 1.0, 5);
        // level 95 is a circle of radius 5 around (10, 10)
        const int idx = c.levels.indexOf(95.0);
        QVERIFY(idx >= 0);
        QVERIFY(c.major[idx]);
        double len = 0;
        for (const ContourSegment &s : c.segments)
            if (s.level == idx) {
                QVERIFY(qAbs(std::hypot(s.x0 - 10, s.y0 - 10) - 5) < 0.15);
                len += std::hypot(s.x1 - s.x0, s.y1 - s.y0);
            }
        QVERIFY(qAbs(len - 2 * 3.14159265358979 * 5) < 0.5);
    }

    void saddleIsResolvedWithoutCrossing()
    {
        // corners 1, 0 / 0, 1 with centre 0.5: two separate segments
        const TerrainSurface t = grid(2, 2, saddle);
        const ContourSet c = Contours::trace(t, 0.4, 5);  // levels 0.4 and 0.8
        int at04 = 0;
        for (const ContourSegment &s : c.segments)
            if (c.levels[s.level] == 0.4)
                ++at04;
        QCOMPARE(at04, 2);
    }

    void labelsOnMajorLines()
    {
        const TerrainSurface t = grid(21, 21, cone);
        const ContourSet c = Contours::trace(t, 1.0, 5);
        QVERIFY(!c.labels.isEmpty());
        for (const ContourLabel &l : c.labels) {
            QVERIFY(Contours::isMajor(l.elevation, 1.0, 5));
            QVERIFY(qAbs(t.elevationAt(l.x, l.y) - l.elevation) < 1e-6);
        }
        QVector<double> labelled;
        for (const ContourLabel &l : c.labels)
            labelled << l.elevation;
        for (int i = 0; i < c.levels.size(); ++i)
            if (c.major[i])
                QVERIFY(labelled.contains(c.levels[i]));
    }

    void autoIntervalAndInvalid()
    {
        QVERIFY(Contours::trace(TerrainSurface(), 1.0, 5).segments.isEmpty());
        const TerrainSurface t = grid(21, 21, cone);  // relief ~ 14 m
        const ContourSet c = Contours::trace(t, 0.0, 5);  // 0 -> automatic
        QCOMPARE(c.interval, Contours::niceInterval(t.maxElevation() - t.minElevation()));
        QVERIFY(!c.segments.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TstContours)
#include "tst_contours.moc"
