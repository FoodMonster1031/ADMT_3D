#include <QtTest>
#include <cmath>
#include "IdwInterpolator.h"

static SurveyDataset makeData()
{
    SurveyDataset d;
    const double xs[] = {0, 10};
    const double ys[] = {0, 10};
    const double ds[] = {10, 20};
    for (double x : xs)
        for (double y : ys)
            for (double z : ds) {
                SurveyPoint p;
                p.x = x; p.y = y; p.depth = z;
                p.value = x + 2 * y + 3 * z;  // simple field
                d.add(p);
            }
    return d;
}

class TstIdw : public QObject
{
    Q_OBJECT
private slots:
    void exactAtSamplePoints()
    {
        SurveyDataset d = makeData();
        IdwInterpolator idw(d);
        for (const SurveyPoint &p : d.points()) {
            double v = 0;
            QVERIFY(idw.interpolate(p.x, p.y, p.depth, &v));
            QCOMPARE(v, p.value);
        }
    }

    void boundedBySampleRange()
    {
        SurveyDataset d = makeData();
        IdwInterpolator idw(d);
        for (double x = -5; x <= 15; x += 2.5)
            for (double z = 5; z <= 25; z += 2.5) {
                double v = 0;
                QVERIFY(idw.interpolate(x, 5, z, &v));
                QVERIFY(v >= d.minValue() - 1e-9 && v <= d.maxValue() + 1e-9);
            }
    }

    void centreOfSymmetricCubeIsMean()
    {
        SurveyDataset d = makeData();
        IdwParams p;
        p.maxNeighbors = 0;
        IdwInterpolator idw(d, p);
        double v = 0;
        QVERIFY(idw.interpolate(5, 5, 15, &v));
        double mean = 0;
        for (const SurveyPoint &s : d.points()) mean += s.value;
        mean /= d.size();
        QVERIFY(qAbs(v - mean) < 1e-9);
    }

    void radiusLimitsSearch()
    {
        SurveyDataset d = makeData();
        IdwParams p;
        p.radius = 1.0;
        IdwInterpolator idw(d, p);
        double v = -1;
        QVERIFY(!idw.interpolate(5, 5, 15, &v));
        QCOMPARE(v, -1.0);
        QVERIFY(idw.interpolate(0.5, 0, 10, &v));
        QCOMPARE(v, 10.0 * 3);  // only sample (0,0,10) in range
    }

    void nearestNeighbourWhenK1()
    {
        SurveyDataset d = makeData();
        IdwParams p;
        p.maxNeighbors = 1;
        IdwInterpolator idw(d, p);
        double v = 0;
        QVERIFY(idw.interpolate(9, 9, 19, &v));
        QCOMPARE(v, 10.0 + 20.0 + 60.0);
    }

    void depthScaleChangesNeighbours()
    {
        // Two samples: one 4 m away horizontally, one 3 m away in depth.
        SurveyDataset d;
        SurveyPoint a; a.x = 4; a.depth = 0; a.value = 1; d.add(a);
        SurveyPoint b; b.x = 0; b.depth = 3; b.value = 2; d.add(b);
        IdwParams p; p.maxNeighbors = 1;
        double v = 0;
        QVERIFY(IdwInterpolator(d, p).interpolate(0, 0, 0, &v));
        QCOMPARE(v, 2.0);
        p.depthScale = 2.0;  // depth 3 -> 6 effective
        QVERIFY(IdwInterpolator(d, p).interpolate(0, 0, 0, &v));
        QCOMPARE(v, 1.0);
    }

    void buildGridSpansBounds()
    {
        SurveyDataset d = makeData();
        IdwInterpolator idw(d);
        VoxelGrid g = idw.buildGrid(3, 3, 3);
        QCOMPARE(g.nx(), 3);
        QCOMPARE(g.count(), 27);
        QCOMPARE(g.origin(), QVector3D(0, 0, 10));
        QCOMPARE(g.spacing(), QVector3D(5, 5, 5));
        QCOMPARE(double(g.value(0, 0, 0)), 30.0);
        QCOMPARE(double(g.value(2, 2, 2)), 10.0 + 20.0 + 60.0);
    }

    void buildGridOnEmptyDataIsEmpty()
    {
        SurveyDataset d;
        QVERIFY(IdwInterpolator(d).buildGrid(4, 4, 4).isEmpty());
    }
};

QTEST_APPLESS_MAIN(TstIdw)
#include "tst_idw.moc"
