// Area of interest: the part of the survey whose underground is opened up in 3D.
#include <QtTest>
#include "Picking.h"
#include "SurveyArea.h"
#include "VoxelGrid.h"

// 11 x 6 x 5 nodes over x 0..100, y 0..50, depth 0..40; value = x + 1000 * depth
static VoxelGrid grid()
{
    VoxelGrid g(11, 6, 5, QVector3D(0, 0, 0), QVector3D(10, 10, 10));
    for (int k = 0; k < 5; ++k)
        for (int j = 0; j < 6; ++j)
            for (int i = 0; i < 11; ++i)
                g.setValue(i, j, k, float(i * 10 + 1000 * k * 10));
    return g;
}

static Bounds bounds()
{
    Bounds b;
    b.maxX = 100; b.maxY = 50; b.maxDepth = 40;
    b.valid = true;
    return b;
}

class TstArea : public QObject
{
    Q_OBJECT
private slots:
    // ------------------------------------------------------------ SurveyArea
    void defaultIsInvalid()
    {
        QVERIFY(!SurveyArea().isValid());
    }

    void fromCornersSortsAndValidates()
    {
        const SurveyArea a = SurveyArea::fromCorners(80, 40, 20, 10);
        QVERIFY(a.isValid());
        QCOMPARE(a.minX, 20.0);
        QCOMPARE(a.maxX, 80.0);
        QCOMPARE(a.minY, 10.0);
        QCOMPARE(a.maxY, 40.0);
        QCOMPARE(a.sizeX(), 60.0);
        QVERIFY(!SurveyArea::fromCorners(5, 5, 5, 20).isValid());  // no width
    }

    void containment()
    {
        const SurveyArea a = SurveyArea::fromCorners(20, 10, 80, 40);
        QVERIFY(a.contains(20, 10));     // edges belong to the area
        QVERIFY(a.contains(50, 25));
        QVERIFY(!a.contains(19.9, 25));
        QVERIFY(a.strictlyContains(50, 25));
        QVERIFY(!a.strictlyContains(20, 25));  // the edge is not the interior
    }

    void clampedToTheSurvey()
    {
        const SurveyArea a = SurveyArea::fromCorners(-30, -5, 60, 200).clampedTo(bounds());
        QVERIFY(a.isValid());
        QCOMPARE(a.minX, 0.0);
        QCOMPARE(a.maxX, 60.0);
        QCOMPARE(a.minY, 0.0);
        QCOMPARE(a.maxY, 50.0);
        QVERIFY(!SurveyArea::fromCorners(200, 0, 300, 50).clampedTo(bounds()).isValid());  // outside
    }

    void singleLineSurveyKeepsTheAreaWidth()
    {
        Bounds line = bounds();
        line.minY = line.maxY = 20;  // one survey line: no width across lines
        const SurveyArea a = SurveyArea::fromCorners(10, 15, 60, 25).clampedTo(line);
        QVERIFY(a.isValid());
        QCOMPARE(a.minY, 15.0);
        QCOMPARE(a.maxY, 25.0);
        QVERIFY(!SurveyArea::fromCorners(10, 30, 60, 40).clampedTo(line).isValid());  // misses the line
    }

    void limitsBounds()
    {
        const Bounds b = SurveyArea::fromCorners(20, 10, 80, 40).limit(bounds());
        QVERIFY(b.valid);
        QCOMPARE(b.minX, 20.0);
        QCOMPARE(b.maxY, 40.0);
        QCOMPARE(b.minDepth, 0.0);
        QCOMPARE(b.maxDepth, 40.0);
        QCOMPARE(SurveyArea().limit(bounds()).maxX, 100.0);  // no area: unchanged
    }

    // ------------------------------------------------------------ cropping the volume
    void cropKeepsDepthAndValues()
    {
        const VoxelGrid g = grid();
        const VoxelGrid c = g.cropped(SurveyArea::fromCorners(25, 10, 75, 45));
        QVERIFY(!c.isEmpty());
        QCOMPARE(c.nz(), g.nz());
        QCOMPARE(c.spacing().z(), g.spacing().z());
        QCOMPARE(c.origin(), QVector3D(25, 10, 0));
        const QVector3D last = c.position(c.nx() - 1, c.ny() - 1, c.nz() - 1);
        QVERIFY((last - QVector3D(75, 45, 40)).length() < 1e-4f);
        QVERIFY(c.spacing().x() <= g.spacing().x() + 1e-6f);  // no coarser than the source
        for (int n = 0; n < c.count(); ++n) {
            int i, j, k;
            c.indexToIjk(n, &i, &j, &k);
            const QVector3D p = c.position(i, j, k);
            float expected = 0;
            QVERIFY(g.sample(p.x(), p.y(), p.z(), &expected));
            QVERIFY(qAbs(c.valueAt(n) - expected) < 1e-2f);
        }
    }

    void cropIsClampedToTheGrid()
    {
        const VoxelGrid c = grid().cropped(SurveyArea::fromCorners(-50, -50, 30, 20));
        QCOMPARE(c.origin().x(), 0.0f);
        QCOMPARE(c.origin().y(), 0.0f);
        QVERIFY(qAbs(c.position(c.nx() - 1, 0, 0).x() - 30.f) < 1e-4f);
        QVERIFY(grid().cropped(SurveyArea::fromCorners(500, 0, 600, 50)).isEmpty());
        QVERIFY(grid().cropped(SurveyArea()).isEmpty());
    }

    // ------------------------------------------------------------ picking the ground from the view
    void rayHitsTheGroundPlane()
    {
        const WorldTransform xf(bounds());
        const QVector3D at = xf.toRender(30, 40, 0);
        double x = 0, y = 0;
        QVERIFY(Picking::pickGround(at + QVector3D(0, 3, 0), QVector3D(0, -1, 0), xf, 0.0, &x, &y));
        QVERIFY(qAbs(x - 30) < 1e-3 && qAbs(y - 40) < 1e-3);
        // an oblique ray lands where it crosses the plane
        QVERIFY(Picking::pickGround(at + QVector3D(-1, 1, 0), QVector3D(1, -1, 0), xf, 0.0, &x, &y));
        QVERIFY(qAbs(x - 30) < 1e-3 && qAbs(y - 40) < 1e-3);
        // looking up or level never reaches the ground
        QVERIFY(!Picking::pickGround(at + QVector3D(0, 3, 0), QVector3D(0, 1, 0), xf, 0.0, &x, &y));
        QVERIFY(!Picking::pickGround(at + QVector3D(0, 3, 0), QVector3D(1, 0, 0), xf, 0.0, &x, &y));
    }
};

QTEST_APPLESS_MAIN(TstArea)
#include "tst_area.moc"
