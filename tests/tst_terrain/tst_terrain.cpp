#include <QtTest>
#include "TerrainSurface.h"
#include <cmath>

static QVector<ElevationPoint> planePoints(double a, double bx, double by, int n, double size)
{
    QVector<ElevationPoint> pts;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const double x = size * i / (n - 1), y = size * j / (n - 1);
            pts.append(ElevationPoint{x, y, a + bx * x + by * y});
        }
    return pts;
}

class TstTerrain : public QObject
{
    Q_OBJECT
private slots:
    // ------------------------------------------------------------ loading
    void loadsBasicCsv()
    {
        const TerrainLoadResult r = TerrainSurface::loadString("x,y,elevation\n0,0,100\n10,0,102.5\n0,10,98\n");
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.points.size(), 3);
        QCOMPARE(r.points[1].x, 10.0);
        QCOMPARE(r.points[1].elevation, 102.5);
        QCOMPARE(r.points[2].y, 10.0);
    }

    void acceptsAliasesOrderSemicolonAndBom()
    {
        const QString text = QString(QChar(0xFEFF)) + "# surveyed with RTK\nElev_m;Northing;Easting\n512.5;20;5\n";
        const TerrainLoadResult r = TerrainSurface::loadString(text);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.points.size(), 1);
        QCOMPARE(r.points[0].x, 5.0);
        QCOMPARE(r.points[0].y, 20.0);
        QCOMPARE(r.points[0].elevation, 512.5);
    }

    void acceptsOtherElevationNames_data()
    {
        QTest::addColumn<QString>("name");
        for (const char *n : {"elevation", "elev", "altitude", "alt", "height", "z", "surface", "topo", "elevation_m"})
            QTest::newRow(n) << QString(n);
    }
    void acceptsOtherElevationNames()
    {
        QFETCH(QString, name);
        const TerrainLoadResult r = TerrainSurface::loadString("x\ty\t" + name + "\n1\t2\t3\n");
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.points[0].elevation, 3.0);
    }

    void rejectsMissingElevationColumn()
    {
        const TerrainLoadResult r = TerrainSurface::loadString("x,y,resistivity\n0,0,1\n");
        QVERIFY(!r.ok);
        QVERIFY(r.error.contains("elevation", Qt::CaseInsensitive));
    }

    void rejectsBadNumberWithLine()
    {
        const TerrainLoadResult r = TerrainSurface::loadString("x,y,elevation\n0,0,100\n1,0,abc\n");
        QVERIFY(!r.ok);
        QCOMPARE(r.errorLine, 3);
    }

    void rejectsEmpty()
    {
        QVERIFY(!TerrainSurface::loadString("").ok);
        QVERIFY(!TerrainSurface::loadString("x,y,elevation\n").ok);
    }

    void skipsBlankLines()
    {
        const TerrainLoadResult r = TerrainSurface::loadString("x,y,elevation\n0,0,1\n\n2,2,3\n");
        QVERIFY(r.ok);
        QCOMPARE(r.points.size(), 2);
    }

    void detectsElevationHeader()
    {
        QVERIFY(TerrainSurface::looksLikeElevationHeader("x,y,elevation"));
        QVERIFY(TerrainSurface::looksLikeElevationHeader("Easting;Northing;Height"));
        // survey files are not terrain files
        QVERIFY(!TerrainSurface::looksLikeElevationHeader("x,y,z,resistivity"));
        QVERIFY(!TerrainSurface::looksLikeElevationHeader("x,y,resistivity"));
        QVERIFY(!TerrainSurface::looksLikeElevationHeader("Point,10m,20m"));
    }

    void loadsFile()
    {
        const QString path = QString(ADMT_SOURCE_DIR) + "/data/mock/admt300_elevation.csv";
        const TerrainLoadResult r = TerrainSurface::loadFile(path);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(r.points.size() > 100);
        QVERIFY(!TerrainSurface::loadFile("/no/such/file.csv").ok);
    }

    // ------------------------------------------------------------ surface
    void defaultIsInvalid()
    {
        TerrainSurface t;
        QVERIFY(!t.isValid());
    }

    void bilinearOnExplicitGrid()
    {
        // 2 x 2 nodes over [0,10] x [0,20]
        TerrainSurface t(2, 2, 0, 0, 10, 20, QVector<double>{0, 10, 20, 30});
        QVERIFY(t.isValid());
        QCOMPARE(t.elevationAt(0, 0), 0.0);
        QCOMPARE(t.elevationAt(10, 0), 10.0);
        QCOMPARE(t.elevationAt(0, 20), 20.0);
        QCOMPARE(t.elevationAt(5, 10), 15.0);
        QCOMPARE(t.minElevation(), 0.0);
        QCOMPARE(t.maxElevation(), 30.0);
        // clamped outside
        QCOMPARE(t.elevationAt(-5, -5), 0.0);
        QCOMPARE(t.elevationAt(50, 50), 30.0);
        double gx = 0, gy = 0;
        t.gradientAt(5, 10, &gx, &gy);
        QVERIFY(qAbs(gx - 1.0) < 1e-12);   // 10 m over 10 m
        QVERIFY(qAbs(gy - 1.0) < 1e-12);   // 20 m over 20 m
    }

    void constantFromOnePoint()
    {
        QVector<ElevationPoint> pts{ElevationPoint{3, 4, 250}};
        TerrainSurface t = TerrainSurface::fromPoints(pts, 0, 100, 0, 50, 11, 6);
        QVERIFY(t.isValid());
        QCOMPARE(t.nx(), 11);
        QCOMPARE(t.ny(), 6);
        QCOMPARE(t.elevationAt(70, 20), 250.0);
        QCOMPARE(t.minElevation(), 250.0);
        QCOMPARE(t.maxElevation(), 250.0);
    }

    void exactAtNodesWithMatchingPoints()
    {
        const QVector<ElevationPoint> pts = planePoints(100, 0.2, -0.1, 11, 100);
        TerrainSurface t = TerrainSurface::fromPoints(pts, 0, 100, 0, 100, 11, 11);
        for (const ElevationPoint &p : pts)
            QVERIFY(qAbs(t.elevationAt(p.x, p.y) - p.elevation) < 1e-9);
        // bilinear between nodes of a plane is the plane
        QVERIFY(qAbs(t.elevationAt(33, 71) - (100 + 0.2 * 33 - 0.1 * 71)) < 1e-9);
    }

    void interpolatesBetweenScatteredPoints()
    {
        const QVector<ElevationPoint> pts = planePoints(50, 0.1, 0.05, 21, 200);
        TerrainSurface t = TerrainSurface::fromPoints(pts, 0, 200, 0, 200, 33, 33);
        // IDW is not exact off the samples, but close on a gentle dense plane
        QVERIFY(qAbs(t.elevationAt(123, 77) - (50 + 12.3 + 3.85)) < 0.6);
        QVERIFY(t.minElevation() >= 50 - 1e-9);
        QVERIFY(t.maxElevation() <= 50 + 20 + 10 + 1e-9);  // IDW never overshoots
    }

    void fromPointsWithBoundsPadsSingleLine()
    {
        // one survey line: y size 0 -> footprint padded so the surface is 2D
        Bounds b;
        b.minX = 0; b.maxX = 150; b.minY = 40; b.maxY = 40; b.minDepth = 10; b.maxDepth = 100;
        b.valid = true;
        QVector<ElevationPoint> pts{ElevationPoint{0, 40, 10}, ElevationPoint{150, 40, 25}};
        TerrainSurface t = TerrainSurface::fromPoints(pts, b);
        QVERIFY(t.isValid());
        QVERIFY(t.ny() >= 2);
        QVERIFY(t.minY() < 40 && t.maxY() > 40);
        QCOMPARE(t.minX(), 0.0);
        QCOMPARE(t.maxX(), 150.0);
        QVERIFY(qAbs(t.elevationAt(0, 40) - 10) < 0.5);
        QVERIFY(qAbs(t.elevationAt(150, 40) - 25) < 0.5);
    }

    void coverageOfPointsInsideIsTheSurvey()
    {
        Bounds b;
        b.minX = 0; b.maxX = 150; b.minY = 0; b.maxY = 100; b.minDepth = 10; b.maxDepth = 300;
        b.valid = true;
        const Bounds c = TerrainSurface::coverage(planePoints(400, 0, 0, 5, 20), b);  // 0..80 x 0..80
        QVERIFY(c.valid);
        QCOMPARE(c.minX, 0.0); QCOMPARE(c.maxX, 150.0);
        QCOMPARE(c.minY, 0.0); QCOMPARE(c.maxY, 100.0);
        QCOMPARE(c.minDepth, 10.0); QCOMPARE(c.maxDepth, 300.0);
    }

    void groundAroundTheSurveyIsKept()
    {
        // heights measured 75 m beyond the survey on every side: the surface reaches them
        Bounds b;
        b.minX = 0; b.maxX = 150; b.minY = 0; b.maxY = 100; b.valid = true;
        QVector<ElevationPoint> pts;
        for (double y = -75; y <= 175; y += 25)
            for (double x = -75; x <= 225; x += 25)
                pts << ElevationPoint{x, y, 400 + 0.1 * x};
        const Bounds c = TerrainSurface::coverage(pts, b);
        QCOMPARE(c.minX, -75.0); QCOMPARE(c.maxX, 225.0);
        QCOMPARE(c.minY, -75.0); QCOMPARE(c.maxY, 175.0);
        const TerrainSurface t = TerrainSurface::fromPoints(pts, b);
        QCOMPARE(t.minX(), -75.0);
        QVERIFY(qAbs(t.maxX() - 225.0) < 1e-9);
        QCOMPARE(t.minY(), -75.0);
        QVERIFY(qAbs(t.maxY() - 175.0) < 1e-9);
        QVERIFY(qAbs(t.elevationAt(-75, 0) - 392.5) < 0.5);
        // still fine enough over the survey: at least 129 nodes on the long side
        QVERIFY(t.nx() >= 129);
    }

    void groundAroundTheSurveyIsLimited()
    {
        // a DEM tile kilometres wide must not spread the grid thin over a small survey:
        // at most one survey width of ground on each side
        Bounds b;
        b.minX = 0; b.maxX = 150; b.minY = 0; b.maxY = 100; b.valid = true;
        QVector<ElevationPoint> pts{ElevationPoint{-10000, -10000, 400}, ElevationPoint{10000, 10000, 500},
                                    ElevationPoint{75, 50, 450}};
        const Bounds c = TerrainSurface::coverage(pts, b);
        QCOMPARE(c.minX, -150.0); QCOMPARE(c.maxX, 300.0);
        QCOMPARE(c.minY, -150.0); QCOMPARE(c.maxY, 250.0);
        QVERIFY(!TerrainSurface::coverage(pts, Bounds()).valid);
    }

    void fromPointsResolutionIsBounded()
    {
        Bounds b;
        b.minX = 0; b.maxX = 10000; b.minY = 0; b.maxY = 20; b.valid = true;
        TerrainSurface t = TerrainSurface::fromPoints(planePoints(0, 0, 0, 5, 20), b);
        QVERIFY(t.nx() <= 257 && t.ny() <= 257);
        QVERIFY(t.nx() >= 2 && t.ny() >= 2);
    }

    void emptyPointsGiveInvalid()
    {
        Bounds b;
        b.maxX = 10; b.maxY = 10; b.valid = true;
        QVERIFY(!TerrainSurface::fromPoints(QVector<ElevationPoint>(), b).isValid());
    }

    void densePointsAreFast()
    {
        // 200 x 200 DEM-like input must not take long
        const QVector<ElevationPoint> pts = planePoints(0, 0.01, 0.02, 200, 1000);
        QElapsedTimer timer;
        timer.start();
        Bounds b;
        b.maxX = 1000; b.maxY = 1000; b.valid = true;
        TerrainSurface t = TerrainSurface::fromPoints(pts, b);
        QVERIFY(t.isValid());
        QVERIFY2(timer.elapsed() < 3000, qPrintable(QString::number(timer.elapsed())));
        QVERIFY(qAbs(t.elevationAt(500, 500) - 15.0) < 0.5);
    }
};

QTEST_APPLESS_MAIN(TstTerrain)
#include "tst_terrain.moc"
