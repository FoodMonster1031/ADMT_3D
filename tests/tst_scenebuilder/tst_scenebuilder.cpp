#include <QtTest>
#include "SceneBuilder.h"

static Bounds box()
{
    Bounds b;
    b.minX = 0; b.maxX = 100;
    b.minY = 0; b.maxY = 50;
    b.minDepth = 10; b.maxDepth = 210;
    b.valid = true;
    return b;
}

// n^3 grid with unit spacing, value = x index.
static VoxelGrid ramp(int n)
{
    VoxelGrid g(n, n, n, QVector3D(0, 0, 0), QVector3D(1, 1, 1));
    for (int k = 0; k < n; ++k)
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i)
                g.setValue(i, j, k, float(i));
    return g;
}

static Bounds gridBounds(int n)
{
    Bounds b;
    b.maxX = b.maxY = b.maxDepth = n - 1;
    b.valid = true;
    return b;
}

class TstSceneBuilder : public QObject
{
    Q_OBJECT
private slots:
    void transformCentresAndScales()
    {
        WorldTransform xf(box(), 1.0f);
        // largest extent = 200 (depth) -> scale 2/200
        QCOMPARE(xf.scale(), 0.01f);
        QVERIFY((xf.toRender(50, 25, 110) - QVector3D(0, 0, 0)).length() < 1e-5f);
        QVector3D shallow = xf.toRender(50, 25, 10);
        QVector3D deep = xf.toRender(50, 25, 210);
        QVERIFY(shallow.y() > deep.y());  // depth points down
        QVERIFY(qAbs(shallow.y() - 1.f) < 1e-5f);
        QVERIFY(qAbs(xf.toRender(100, 25, 110).x() - 0.5f) < 1e-5f);
        QVERIFY(qAbs(xf.toRender(50, 50, 110).z() - 0.25f) < 1e-5f);
    }

    void toSurveyInvertsToRender()
    {
        WorldTransform xf(box(), 2.5f);
        const QVector3D s(37, 12, 150);
        QVERIFY((xf.toSurvey(xf.toRender(s)) - s).length() < 1e-3f);
    }

    void depthExaggeration()
    {
        WorldTransform a(box(), 1.0f), b(box(), 2.0f);
        QVERIFY(qAbs(b.toRender(50, 25, 10).y() - 2.f * a.toRender(50, 25, 10).y()) < 1e-5f);
    }

    void pointCloudUsesIndicesAndColours()
    {
        SurveyDataset d;
        for (int i = 0; i < 5; ++i) {
            SurveyPoint p; p.x = i * 10; p.depth = 10 + i * 10; p.value = i;
            d.add(p);
        }
        ColorMap cm(ColorMap::Grayscale, 0, 4);
        WorldTransform xf(d.bounds());
        VertexBuffer all = SceneBuilder::pointCloud(d, QVector<int>(), cm, xf);
        QCOMPARE(all.vertexCount(), 0);  // empty indices -> nothing
        VertexBuffer vb = SceneBuilder::pointCloud(d, QVector<int>() << 0 << 4, cm, xf);
        QCOMPARE(vb.stride, 6);
        QCOMPARE(vb.vertexCount(), 2);
        QCOMPARE(vb.data[3], 0.f);  // black for min
        QCOMPARE(vb.data[6 + 3], 1.f);  // white for max
    }

    void sliceTriangulatesValidCells()
    {
        VoxelGrid g(3, 2, 2, QVector3D(0, 0, 0), QVector3D(1, 1, 1));
        for (int n = 0; n < g.count(); ++n) {
            int i, j, k; g.indexToIjk(n, &i, &j, &k);
            g.setValue(i, j, k, float(n));
        }
        Bounds b; b.maxX = 2; b.maxY = 1; b.maxDepth = 1; b.valid = true;
        WorldTransform xf(b);
        ColorMap cm(ColorMap::Jet, 0, 11);
        // Z slice: 3x2 nodes -> 2x1 cells -> 4 triangles -> 12 vertices
        QCOMPARE(SceneBuilder::slice(g, SceneBuilder::AxisZ, 0, cm, xf).vertexCount(), 12);
        // X slice: 2x2 nodes -> 1 cell -> 6 vertices
        QCOMPARE(SceneBuilder::slice(g, SceneBuilder::AxisX, 1, cm, xf).vertexCount(), 6);
        g.setValue(0, 0, 0, qQNaN());
        QCOMPARE(SceneBuilder::slice(g, SceneBuilder::AxisZ, 0, cm, xf).vertexCount(), 6);
        QCOMPARE(SceneBuilder::slice(g, SceneBuilder::AxisZ, 5, cm, xf).vertexCount(), 0);
    }

    void sliceUsesScalarColours()
    {
        VoxelGrid g = ramp(3);
        ColorMap cm(ColorMap::Jet, 0, 2);
        VertexBuffer vb = SceneBuilder::slice(g, SceneBuilder::AxisZ, 0, cm, WorldTransform(gridBounds(3)));
        QVERIFY(vb.scalarColor);  // colour.r carries the normalized value for the GPU colour lookup
        for (int v = 0; v < vb.vertexCount(); ++v) {
            const float r = vb.data[v * vb.stride + 3];
            QVERIFY(r == 0.f || r == 0.5f || r == 1.f);
        }
    }

    void solidBlockSingleCellHasSixFaces()
    {
        VertexBuffer vb = SceneBuilder::solidBlock(ramp(2), BlockCut(), ColorMap(ColorMap::Jet, 0, 1),
                                                   WorldTransform(gridBounds(2)));
        QCOMPARE(vb.stride, 9);
        QVERIFY(vb.scalarColor);
        QCOMPARE(vb.vertexCount(), 6 * 6);
    }

    void solidBlockEmitsOnlyOuterSurface()
    {
        // 3x3x3 nodes = 2x2x2 cells: 6 sides x 4 cell faces, no interior faces.
        VertexBuffer vb = SceneBuilder::solidBlock(ramp(3), BlockCut(), ColorMap(ColorMap::Jet, 0, 2),
                                                   WorldTransform(gridBounds(3)));
        QCOMPARE(vb.vertexCount(), 24 * 6);
        for (int v = 0; v < vb.vertexCount(); ++v) {  // unit normals
            const float *d = vb.data.constData() + v * 9;
            QVERIFY(qAbs(QVector3D(d[6], d[7], d[8]).length() - 1.f) < 1e-5f);
        }
    }

    void solidBlockColoursFollowValues()
    {
        const WorldTransform xf(gridBounds(2));
        VertexBuffer vb = SceneBuilder::solidBlock(ramp(2), BlockCut(), ColorMap(ColorMap::Grayscale, 0, 1), xf);
        const float xMax = xf.toRender(1, 0, 0).x();
        for (int v = 0; v < vb.vertexCount(); ++v) {
            const float *d = vb.data.constData() + v * 9;
            QCOMPARE(d[3], qAbs(d[0] - xMax) < 1e-5f ? 1.f : 0.f);  // value = x index
        }
    }

    void cutAwayRemovesTopFrontCorner()
    {
        const WorldTransform xf(gridBounds(3));
        BlockCut cut;
        cut.enabled = true;
        cut.i = 1; cut.j = 1; cut.k = 1;   // remove cell x>=1, y>=1, depth<1
        VertexBuffer vb = SceneBuilder::solidBlock(ramp(3), cut, ColorMap(ColorMap::Jet, 0, 2), xf);
        // A box with one corner cell removed still has 24 unit faces (3 lost, 3 exposed).
        QCOMPARE(vb.vertexCount(), 24 * 6);
        const QVector3D corner = xf.toRender(2, 2, 0);  // the removed corner node
        const QVector3D notch = xf.toRender(1, 1, 1);   // inner corner of the notch
        bool sawNotch = false;
        for (int v = 0; v < vb.vertexCount(); ++v) {
            const float *d = vb.data.constData() + v * 9;
            const QVector3D p(d[0], d[1], d[2]);
            QVERIFY((p - corner).length() > 1e-5f);
            sawNotch |= (p - notch).length() < 1e-5f;
        }
        QVERIFY(sawNotch);
    }

    void solidBlockSkipsFacesTouchingNaN()
    {
        VoxelGrid g = ramp(2);
        g.setValue(0, 0, 0, qQNaN());  // node shared by 3 of the 6 faces
        VertexBuffer vb = SceneBuilder::solidBlock(g, BlockCut(), ColorMap(ColorMap::Jet, 0, 1),
                                                   WorldTransform(gridBounds(2)));
        QCOMPARE(vb.vertexCount(), 3 * 6);
    }

    void scalarMeshColoursFromGrid()
    {
        VoxelGrid g = ramp(3);                      // value = x index 0..2
        TriangleMesh m;
        m.vertices << QVector3D(0, 0, 0) << QVector3D(2, 0, 0) << QVector3D(1, 1, 1);
        m.normals << QVector3D(0, 0, 1) << QVector3D(0, 0, 1) << QVector3D(0, 0, 1);
        VertexBuffer vb = SceneBuilder::scalarMesh(m, g, ColorMap(ColorMap::Jet, 0, 2), WorldTransform(gridBounds(3)));
        QCOMPARE(vb.stride, 9);
        QVERIFY(vb.scalarColor);
        QCOMPARE(vb.vertexCount(), 3);
        QVERIFY(qAbs(vb.data[0 * 9 + 3] - 0.0f) < 1e-5f);
        QVERIFY(qAbs(vb.data[1 * 9 + 3] - 1.0f) < 1e-5f);
        QVERIFY(qAbs(vb.data[2 * 9 + 3] - 0.5f) < 1e-5f);
    }

    void meshHasNormalsStride9()
    {
        TriangleMesh m;
        m.vertices << QVector3D(0, 0, 0) << QVector3D(1, 0, 0) << QVector3D(0, 1, 0);
        m.normals << QVector3D(0, 0, 1) << QVector3D(0, 0, 1) << QVector3D(0, 0, 1);
        VertexBuffer vb = SceneBuilder::mesh(m, Qt::red, WorldTransform(box()));
        QCOMPARE(vb.stride, 9);
        QCOMPARE(vb.vertexCount(), 3);
        QCOMPARE(vb.data[3], 1.f);
        // render-space normal must be unit length
        QVector3D n(vb.data[6], vb.data[7], vb.data[8]);
        QVERIFY(qAbs(n.length() - 1.f) < 1e-5f);
    }

    void boundingBoxHas12Edges()
    {
        VertexBuffer vb = SceneBuilder::boundingBox(box(), Qt::white, WorldTransform(box()));
        QCOMPARE(vb.vertexCount(), 24);
    }
};

QTEST_APPLESS_MAIN(TstSceneBuilder)
#include "tst_scenebuilder.moc"
