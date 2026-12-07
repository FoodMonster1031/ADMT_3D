#include <QtTest>
#include "SceneBuilder.h"
#include "Contours.h"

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

// Terrain over box(): elevation = 400 + 0.2 * x (slopes up to the east), 11 x 6 nodes.
static TerrainSurface slope()
{
    QVector<double> h;
    for (int j = 0; j < 6; ++j)
        for (int i = 0; i < 11; ++i)
            h << 400 + 0.2 * (i * 10);
    return TerrainSurface(11, 6, 0, 0, 10, 10, h);
}

static TerrainSurface flat(double elevation)
{
    return TerrainSurface(2, 2, 0, 0, 100, 50, QVector<double>(4, elevation));
}

// Elevation (m) of a render-space height.
static double elevationOf(const WorldTransform &xf, float renderY)
{
    const float y0 = xf.renderYForElevation(0.0), y1 = xf.renderYForElevation(1.0);
    return double(renderY - y0) / double(y1 - y0);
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
    // ---------------------------------------------------------------- terrain
    void noTerrainByDefault()
    {
        WorldTransform xf(box());
        QVERIFY(!xf.hasTerrain());
        QCOMPARE(xf.surfaceElevation(10, 10), 0.0);
    }

    void depthIsMeasuredBelowTheSurface()
    {
        WorldTransform xf(box(), 1.0f, slope());
        QVERIFY(xf.hasTerrain());
        QCOMPARE(xf.surfaceElevation(50, 20), 410.0);
        // the same depth sits higher where the ground is higher
        QVERIFY(xf.toRender(100, 20, 50).y() > xf.toRender(0, 20, 50).y());
        // 20 m of rise over 100 m: render height difference = 20 m * scale
        const float dy = xf.toRender(100, 20, 50).y() - xf.toRender(0, 20, 50).y();
        QVERIFY(qAbs(dy - 20.f * xf.scale()) < 1e-4f);
        // depth 0 is the surface
        QVERIFY(qAbs(xf.toRender(30, 10, 0).y() - xf.renderYForElevation(406)) < 1e-5f);
    }

    void terrainRoundTrip()
    {
        WorldTransform xf(box(), 2.5f, slope());
        const QVector3D p(37, 12, 140);
        const QVector3D back = xf.toSurvey(xf.toRender(p));
        QVERIFY((back - p).length() < 1e-2f);
    }

    void flatTerrainKeepsTheShape()
    {
        WorldTransform plain(box(), 1.0f), raised(box(), 1.0f, flat(500));
        QCOMPARE(raised.scale(), plain.scale());
        const QVector3D a = plain.toRender(20, 10, 30) - plain.toRender(80, 40, 190);
        const QVector3D b = raised.toRender(20, 10, 30) - raised.toRender(80, 40, 190);
        QVERIFY((a - b).length() < 1e-5f);
        // the model stays centred in render space
        QVERIFY(qAbs(raised.toRender(50, 25, 110).y()) < 1e-4f);
    }

    void scaleCoversTheRelief()
    {
        Bounds b = box();
        b.maxDepth = 20;  // shallow survey: 100 m wide, 10 m deep
        WorldTransform xf(b, 1.0f, TerrainSurface(2, 2, 0, 0, 100, 50, QVector<double>{0, 300, 0, 300}));
        // vertical extent = 300 m relief + 10 m thickness -> largest extent 310
        QVERIFY(qAbs(xf.scale() - float(2.0 / 310.0)) < 1e-6f);
    }

    void solidBlockFollowsTerrain()
    {
        // 3 x 3 x 3 grid over box()
        VoxelGrid g(3, 3, 3, QVector3D(0, 0, 10), QVector3D(50, 25, 100));
        for (int n = 0; n < g.count(); ++n) {
            int i, j, k;
            g.indexToIjk(n, &i, &j, &k);
            g.setValue(i, j, k, 1.0f);
        }
        ColorMap cm(ColorMap::Jet, 0, 2);
        WorldTransform xf(box(), 1.0f, slope());
        VertexBuffer vb = SceneBuilder::solidBlock(g, BlockCut(), cm, xf);
        QVERIFY(vb.vertexCount() > 0);
        for (int v = 0; v < vb.vertexCount(); ++v) {
            const float *d = vb.data.constData() + v * 9;
            const QVector3D s = xf.toSurvey(QVector3D(d[0], d[1], d[2]));
            // every vertex is a grid node: depth 10, 110 or 210 below the local surface
            const float depth = s.z();
            QVERIFY2(qAbs(depth - 10) < 0.05f || qAbs(depth - 110) < 0.05f || qAbs(depth - 210) < 0.05f,
                     qPrintable(QString::number(depth)));
            QVERIFY(qAbs(QVector3D(d[6], d[7], d[8]).length() - 1.f) < 1e-4f);
        }
    }

    void solidBlockNormalsUnchangedOnFlatTerrain()
    {
        VoxelGrid g(2, 2, 2, QVector3D(0, 0, 10), QVector3D(100, 50, 200));
        for (int n = 0; n < g.count(); ++n) {
            int i, j, k;
            g.indexToIjk(n, &i, &j, &k);
            g.setValue(i, j, k, 1.0f);
        }
        ColorMap cm(ColorMap::Jet, 0, 2);
        const VertexBuffer a = SceneBuilder::solidBlock(g, BlockCut(), cm, WorldTransform(box()));
        const VertexBuffer b = SceneBuilder::solidBlock(g, BlockCut(), cm, WorldTransform(box(), 1.0f, flat(300)));
        QCOMPARE(a.vertexCount(), b.vertexCount());
        for (int v = 0; v < a.vertexCount(); ++v)
            for (int c = 6; c < 9; ++c)
                QVERIFY(qAbs(a.data[v * 9 + c] - b.data[v * 9 + c]) < 1e-5f);
    }

    void meshNormalsFollowTerrain()
    {
        // a horizontal (constant-depth) surface in survey space; normal points up (-depth)
        TriangleMesh m;
        m.vertices << QVector3D(20, 10, 50) << QVector3D(30, 10, 50) << QVector3D(20, 20, 50);
        m.normals << QVector3D(0, 0, -1) << QVector3D(0, 0, -1) << QVector3D(0, 0, -1);
        WorldTransform xf(box(), 3.0f, slope());
        VertexBuffer vb = SceneBuilder::mesh(m, Qt::red, xf);
        const QVector3D n(vb.data[6], vb.data[7], vb.data[8]);
        const QVector3D alongX = xf.toRender(30, 10, 50) - xf.toRender(20, 10, 50);
        const QVector3D alongY = xf.toRender(20, 20, 50) - xf.toRender(20, 10, 50);
        QVERIFY(qAbs(QVector3D::dotProduct(n, alongX.normalized())) < 1e-4f);
        QVERIFY(qAbs(QVector3D::dotProduct(n, alongY.normalized())) < 1e-4f);
        QVERIFY(n.y() > 0.5f);  // still points mostly up
    }

    void boundingBoxTopFollowsTerrain()
    {
        WorldTransform xf(box(), 1.0f, slope());
        VertexBuffer vb = SceneBuilder::boundingBox(box(), Qt::white, xf);
        QVERIFY(vb.vertexCount() > 24);  // edges along the surface are subdivided
        QCOMPARE(vb.vertexCount() % 2, 0);
        for (int v = 0; v < vb.vertexCount(); ++v) {
            const float *d = vb.data.constData() + v * 6;
            const float depth = xf.toSurvey(QVector3D(d[0], d[1], d[2])).z();
            QVERIFY(qAbs(depth - 10) < 0.05f || qAbs(depth - 210) < 0.05f);
        }
    }

    void terrainMeshIsTheSurface()
    {
        const TerrainSurface t = slope();
        WorldTransform xf(box(), 1.0f, t);
        VertexBuffer vb = SceneBuilder::terrainMesh(t, QColor(200, 180, 140), xf);
        QCOMPARE(vb.stride, 9);
        QVERIFY(!vb.scalarColor);
        QCOMPARE(vb.vertexCount(), 6 * 10 * 5);
        for (int v = 0; v < vb.vertexCount(); ++v) {
            const float *d = vb.data.constData() + v * 9;
            QVERIFY(qAbs(xf.toSurvey(QVector3D(d[0], d[1], d[2])).z()) < 0.05f);  // depth 0
            QVERIFY(QVector3D(d[6], d[7], d[8]).y() > 0.5f);  // gentle slope: normals point up
        }
        QCOMPARE(SceneBuilder::terrainMesh(TerrainSurface(), Qt::white, xf).vertexCount(), 0);
    }

    void contourLinesOnTheSurface()
    {
        const TerrainSurface t = slope();
        WorldTransform xf(box(), 1.0f, t);
        const ContourSet c = Contours::trace(t, 2.0, 5);  // levels 402 .. 418, 410 major
        const QColor minor(10, 20, 30), major(200, 100, 50);
        VertexBuffer vb = SceneBuilder::contourLines(c, minor, major, xf);
        QCOMPARE(vb.stride, 6);
        QCOMPARE(vb.vertexCount(), 2 * c.segments.size());
        bool sawMajor = false;
        for (int v = 0; v < vb.vertexCount(); ++v) {
            const float *d = vb.data.constData() + v * 6;
            const QVector3D s = xf.toSurvey(QVector3D(d[0], d[1], d[2]));
            QVERIFY(qAbs(s.z()) < 0.01f);  // on the surface
            const QColor col = QColor::fromRgbF(d[3], d[4], d[5]);
            const bool isMajor = qAbs(400 + 0.2 * s.x() - 410) < 0.05;
            QCOMPARE(col.red(), isMajor ? major.red() : minor.red());
            sawMajor = sawMajor || isMajor;
        }
        QVERIFY(sawMajor);
    }
    // ---------------------------------------------------------------- filled elevation bands
    void bandPaletteRunsLowGreenToHighPale()
    {
        const QColor low = SceneBuilder::elevationBandColor(0, 6), high = SceneBuilder::elevationBandColor(5, 6);
        QVERIFY(low.green() > low.red() && low.green() > low.blue());  // green lowland
        QVERIFY(high.lightness() > low.lightness());                    // pale high ground
        QVERIFY(SceneBuilder::elevationBandColor(2, 6) != SceneBuilder::elevationBandColor(3, 6));
        QCOMPARE(SceneBuilder::elevationBandColor(0, 1).isValid(), true);
    }

    void bandsCoverTheWholeSurface()
    {
        const TerrainSurface t = slope();  // 400 .. 420 m over 100 x 50 m
        WorldTransform xf(box(), 1.0f, t);
        const ContourSet c = Contours::trace(t, 2.0, 5);
        VertexBuffer vb = SceneBuilder::terrainBands(t, c, xf);
        QCOMPARE(vb.stride, 9);
        QVERIFY(!vb.scalarColor);
        QCOMPARE(vb.vertexCount() % 3, 0);
        double area = 0;
        for (int v = 0; v < vb.vertexCount(); v += 3) {
            const float *a = vb.data.constData() + v * 9, *b = a + 9, *d = a + 18;
            // footprint area of the triangle in render X / Z
            area += 0.5 * qAbs((b[0] - a[0]) * (d[2] - a[2]) - (d[0] - a[0]) * (b[2] - a[2]));
        }
        const double expected = 100.0 * 50.0 * xf.scale() * xf.scale();
        QVERIFY2(qAbs(area - expected) < expected * 1e-4, qPrintable(QString("%1 vs %2").arg(area).arg(expected)));
    }

    void eachBandStaysBetweenItsContours()
    {
        const TerrainSurface t = slope();
        WorldTransform xf(box(), 1.0f, t);
        const ContourSet c = Contours::trace(t, 2.0, 5);  // levels 402 .. 418 -> 10 bands
        const int bands = c.levels.size() + 1;
        VertexBuffer vb = SceneBuilder::terrainBands(t, c, xf);
        QSet<QRgb> seen;
        for (int v = 0; v < vb.vertexCount(); v += 3) {
            const float *tri = vb.data.constData() + v * 9;
            const QColor col = QColor::fromRgbF(tri[3], tri[4], tri[5]);
            // one flat colour per triangle
            for (int k = 1; k < 3; ++k)
                QCOMPARE(QColor::fromRgbF(tri[k * 9 + 3], tri[k * 9 + 4], tri[k * 9 + 5]), col);
            // which band is it? all corners must lie inside that band's elevations
            int band = -1;
            for (int b = 0; b < bands; ++b)
                if (SceneBuilder::elevationBandColor(b, bands) == col)
                    band = b;
            QVERIFY(band >= 0);
            const double lo = band == 0 ? -1e9 : c.levels[band - 1];
            const double hi = band == bands - 1 ? 1e9 : c.levels[band];
            for (int k = 0; k < 3; ++k) {
                const double h = elevationOf(xf, tri[k * 9 + 1]);
                QVERIFY2(h >= lo - 0.01 && h <= hi + 0.01, qPrintable(QString("%1 in [%2, %3]").arg(h).arg(lo).arg(hi)));
            }
            QVERIFY(QVector3D(tri[6], tri[7], tri[8]).y() > 0.5f);  // normals point up
            seen.insert(col.rgb());
        }
        QCOMPARE(seen.size(), bands);
    }

    void flatGroundIsOneBand()
    {
        const TerrainSurface t = flat(300);
        WorldTransform xf(box(), 1.0f, t);
        const ContourSet c = Contours::trace(t, 1.0, 5);
        VertexBuffer vb = SceneBuilder::terrainBands(t, c, xf);
        QCOMPARE(vb.vertexCount(), 6);  // one cell, two triangles
        QCOMPARE(SceneBuilder::terrainBands(TerrainSurface(), c, xf).vertexCount(), 0);
    }
};

QTEST_APPLESS_MAIN(TstSceneBuilder)
#include "tst_scenebuilder.moc"
