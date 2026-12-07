// Mouse probe: ray through the view -> first visible point of the volume.
#include <QtTest>
#include <cmath>
#include "Picking.h"

static Bounds bounds100()
{
    Bounds b;
    b.maxX = b.maxY = b.maxDepth = 100;
    b.valid = true;
    return b;
}

// 11^3 nodes over x, y, depth in [0, 100]; value = depth so a hit's depth is readable from it.
static VoxelGrid depthGrid()
{
    VoxelGrid g(11, 11, 11, QVector3D(0, 0, 0), QVector3D(10, 10, 10));
    for (int k = 0; k < 11; ++k)
        for (int j = 0; j < 11; ++j)
            for (int i = 0; i < 11; ++i)
                g.setValue(i, j, k, float(k * 10));
    return g;
}

class TstPicking : public QObject
{
    Q_OBJECT
private slots:
    void rayFromAboveHitsTopFace()
    {
        const WorldTransform xf(bounds100());
        const QVector3D top = xf.toRender(30, 40, 0);
        const PickResult r = Picking::pickVolume(depthGrid(), BlockCut(), xf, top + QVector3D(0, 5, 0),
                                                 QVector3D(0, -1, 0));
        QVERIFY(r.hit);
        QVERIFY(qAbs(r.survey.x() - 30.f) < 0.5f);
        QVERIFY(qAbs(r.survey.y() - 40.f) < 0.5f);
        QVERIFY2(r.survey.z() < 1.5f, qPrintable(QString::number(r.survey.z())));
        QVERIFY(r.value < 1.5f);
    }

    void rayFromAboveFollowsTerrain()
    {
        // ground rises 0.5 m per m to the east; the grid starts at depth 0
        QVector<double> h;
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i)
                h << 300 + 50.0 * i;
        const WorldTransform xf(bounds100(), 1.0f, TerrainSurface(2, 2, 0, 0, 100, 100, h));
        for (double x : {10.0, 50.0, 90.0}) {
            const QVector3D top = xf.toRender(x, 40, 0);
            const PickResult r = Picking::pickVolume(depthGrid(), BlockCut(), xf, top + QVector3D(0, 5, 0),
                                                     QVector3D(0, -1, 0));
            QVERIFY(r.hit);
            QVERIFY(qAbs(r.survey.x() - float(x)) < 0.5f);
            QVERIFY2(r.survey.z() < 1.5f, qPrintable(QString::number(r.survey.z())));
        }
        // a ray just above the high east side, aimed level, must not hit the lower west part early
        const PickResult deep = Picking::pickVolume(depthGrid(), BlockCut(), xf, xf.toRender(90, 40, 60),
                                                    QVector3D(0, -1, 0));
        QVERIFY(deep.hit && qAbs(deep.survey.z() - 60.f) < 1.5f);
    }

    void rayThroughCutAwayHitsNotchFloor()
    {
        const WorldTransform xf(bounds100());
        BlockCut cut;
        cut.enabled = true;
        cut.i = 5; cut.j = 5; cut.k = 5;   // removes x >= 50, y >= 50, depth < 50
        const QVector3D top = xf.toRender(80, 80, 0);
        const PickResult r = Picking::pickVolume(depthGrid(), cut, xf, top + QVector3D(0, 5, 0), QVector3D(0, -1, 0));
        QVERIFY(r.hit);
        QVERIFY2(qAbs(r.survey.z() - 50.f) < 1.5f, qPrintable(QString::number(r.survey.z())));
        QVERIFY(qAbs(r.value - 50.f) < 1.5f);
        // outside the notch the top face is still there
        const PickResult r2 = Picking::pickVolume(depthGrid(), cut, xf, xf.toRender(20, 80, 0) + QVector3D(0, 5, 0),
                                                  QVector3D(0, -1, 0));
        QVERIFY(r2.hit && r2.survey.z() < 1.5f);
    }

    void sideRayHitsSideFace()
    {
        const WorldTransform xf(bounds100());
        const QVector3D side = xf.toRender(100, 20, 70);
        const PickResult r = Picking::pickVolume(depthGrid(), BlockCut(), xf, side + QVector3D(3, 0, 0),
                                                 QVector3D(-1, 0, 0));
        QVERIFY(r.hit);
        QVERIFY(qAbs(r.survey.x() - 100.f) < 1.5f);
        QVERIFY(qAbs(r.value - 70.f) < 1.0f);
    }

    void rayMissingVolumeReportsNoHit()
    {
        const WorldTransform xf(bounds100());
        const QVector3D top = xf.toRender(50, 50, 0);
        QVERIFY(!Picking::pickVolume(depthGrid(), BlockCut(), xf, top + QVector3D(0, 5, 0), QVector3D(0, 1, 0)).hit);
        QVERIFY(!Picking::pickVolume(depthGrid(), BlockCut(), xf, top + QVector3D(9, 5, 0), QVector3D(0, -1, 0)).hit);
        QVERIFY(!Picking::pickVolume(VoxelGrid(), BlockCut(), xf, top, QVector3D(0, -1, 0)).hit);
    }

    void nanCellsAreTransparent()
    {
        VoxelGrid g = depthGrid();
        for (int k = 0; k <= 2; ++k)          // no data down to 20 m
            for (int j = 0; j < 11; ++j)
                for (int i = 0; i < 11; ++i)
                    g.setValue(i, j, k, qQNaN());
        const WorldTransform xf(bounds100());
        const PickResult r = Picking::pickVolume(g, BlockCut(), xf, xf.toRender(50, 50, 0) + QVector3D(0, 5, 0),
                                                 QVector3D(0, -1, 0));
        QVERIFY(r.hit);
        QVERIFY2(r.survey.z() > 19.f && r.survey.z() < 32.f, qPrintable(QString::number(r.survey.z())));
    }
};

QTEST_APPLESS_MAIN(TstPicking)
#include "tst_picking.moc"
