#include <QtTest>
#include "VoxelGrid.h"

// f(x,y,z) = x + 10y + 100z sampled on a 4x3x2 grid, origin (1,2,3), spacing (1,2,4)
static VoxelGrid makeGrid()
{
    VoxelGrid g(4, 3, 2, QVector3D(1, 2, 3), QVector3D(1, 2, 4));
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 4; ++i) {
                QVector3D p = g.position(i, j, k);
                g.setValue(i, j, k, p.x() + 10 * p.y() + 100 * p.z());
            }
    return g;
}

class TstVoxelGrid : public QObject
{
    Q_OBJECT
private slots:
    void constructionFillsNaN()
    {
        VoxelGrid g(2, 2, 2, QVector3D(), QVector3D(1, 1, 1));
        QCOMPARE(g.count(), 8);
        QVERIFY(qIsNaN(g.value(1, 1, 1)));
        float a, b;
        QVERIFY(!g.minMax(&a, &b));
    }

    void indexingRoundTrip()
    {
        VoxelGrid g = makeGrid();
        for (int n = 0; n < g.count(); ++n) {
            int i, j, k;
            g.indexToIjk(n, &i, &j, &k);
            QCOMPARE(g.index(i, j, k), n);
        }
        QCOMPARE(g.position(3, 2, 1), QVector3D(4, 6, 7));
    }

    void trilinearIsExactForLinearField()
    {
        VoxelGrid g = makeGrid();
        float v = 0;
        QVERIFY(g.sample(2.5, 3.0, 5.0, &v));
        QVERIFY(qAbs(v - (2.5f + 30.f + 500.f)) < 1e-3f);
        QVERIFY(g.sample(4.0, 6.0, 7.0, &v));  // upper corner inclusive
        QVERIFY(qAbs(v - (4.f + 60.f + 700.f)) < 1e-3f);
    }

    void sampleOutsideFails()
    {
        VoxelGrid g = makeGrid();
        float v = 0;
        QVERIFY(!g.sample(0.5, 3, 5, &v));
        QVERIFY(!g.sample(2, 3, 7.5, &v));
    }

    void sampleNearNaNFails()
    {
        VoxelGrid g = makeGrid();
        g.setValue(1, 0, 0, qQNaN());
        float v = 0;
        QVERIFY(!g.sample(1.5, 2.5, 3.5, &v));
    }

    void minMaxIgnoresNaN()
    {
        VoxelGrid g = makeGrid();
        g.setValue(0, 0, 0, qQNaN());
        float a, b;
        QVERIFY(g.minMax(&a, &b));
        QCOMPARE(a, 2.f + 20.f + 300.f);
        QCOMPARE(b, 4.f + 60.f + 700.f);
    }

    void sliceDimensionsAndValues()
    {
        VoxelGrid g = makeGrid();
        GridSlice sx = g.sliceX(1);
        QCOMPARE(sx.width, 3);
        QCOMPARE(sx.height, 2);
        QCOMPARE(sx.at(2, 1), g.value(1, 2, 1));
        GridSlice sy = g.sliceY(2);
        QCOMPARE(sy.width, 4);
        QCOMPARE(sy.height, 2);
        QCOMPARE(sy.at(3, 0), g.value(3, 2, 0));
        GridSlice sz = g.sliceZ(1);
        QCOMPARE(sz.width, 4);
        QCOMPARE(sz.height, 3);
        QCOMPARE(sz.at(1, 2), g.value(1, 2, 1));
    }

    void sliceOutOfRangeIsEmpty()
    {
        VoxelGrid g = makeGrid();
        QCOMPARE(g.sliceX(4).width, 0);
        QCOMPARE(g.sliceZ(-1).v.size(), 0);
    }
};

QTEST_APPLESS_MAIN(TstVoxelGrid)
#include "tst_voxelgrid.moc"
