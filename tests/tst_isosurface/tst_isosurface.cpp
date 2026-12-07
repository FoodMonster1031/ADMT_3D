#include <QtTest>
#include <cmath>
#include <limits>
#include "IsoSurface.h"

// Distance-to-centre field on an n^3 grid with unit spacing.
static VoxelGrid sphereField(int n, const QVector3D &c)
{
    VoxelGrid g(n, n, n, QVector3D(0, 0, 0), QVector3D(1, 1, 1));
    for (int k = 0; k < n; ++k)
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i)
                g.setValue(i, j, k, (QVector3D(i, j, k) - c).length());
    return g;
}

class TstIsoSurface : public QObject
{
    Q_OBJECT
private slots:
    void sphereVerticesLieOnSphere()
    {
        const QVector3D c(16, 16, 16);
        const float r = 10.f;
        TriangleMesh m = IsoSurface::extract(sphereField(33, c), r);
        QVERIFY(m.triangleCount() > 100);
        QCOMPARE(m.vertices.size(), m.normals.size());
        QCOMPARE(m.vertices.size() % 3, 0);
        for (const QVector3D &v : m.vertices)
            QVERIFY(qAbs((v - c).length() - r) < 0.1f);
    }

    void normalsAreSmoothOnSphere()
    {
        // Gradient-based vertex normals must follow the true surface normal
        // (radial for a sphere), not the faceted triangle orientation.
        const QVector3D c(16, 16, 16);
        TriangleMesh m = IsoSurface::extract(sphereField(33, c), 10.f);
        QVERIFY(!m.isEmpty());
        double sum = 0.0, worst = 1.0;
        for (int i = 0; i < m.vertices.size(); ++i) {
            const double d = qAbs(QVector3D::dotProduct(m.normals[i], (m.vertices[i] - c).normalized()));
            sum += d;
            worst = qMin(worst, d);
        }
        const double mean = sum / m.vertices.size();
        QVERIFY2(mean > 0.999, qPrintable(QString("mean %1").arg(mean)));
        QVERIFY2(worst > 0.98, qPrintable(QString("worst %1").arg(worst)));
    }

    void sharedVerticesShareNormals()
    {
        // Same position -> same normal, so shading is continuous across triangles.
        TriangleMesh m = IsoSurface::extract(sphereField(17, QVector3D(8, 8, 8)), 5.f);
        QHash<QString, QVector3D> seen;
        for (int i = 0; i < m.vertices.size(); ++i) {
            const QVector3D &v = m.vertices[i];
            const QString key = QString("%1,%2,%3").arg(v.x(), 0, 'f', 4).arg(v.y(), 0, 'f', 4).arg(v.z(), 0, 'f', 4);
            if (seen.contains(key))
                QVERIFY((seen[key] - m.normals[i]).length() < 1e-4f);
            else
                seen.insert(key, m.normals[i]);
        }
    }

    void bandSurfaceEnclosesShell()
    {
        // distance field, band 5..8 -> a spherical shell: boundary at r = 5 and r = 8
        const QVector3D c(12, 12, 12);
        TriangleMesh m = IsoSurface::extractBand(sphereField(25, c), 5.0, 8.0, false);
        QVERIFY(m.triangleCount() > 100);
        bool inner = false, outer = false;
        for (const QVector3D &v : m.vertices) {
            const float r = (v - c).length();
            QVERIFY2(qAbs(r - 5.f) < 0.15f || qAbs(r - 8.f) < 0.15f, qPrintable(QString::number(r)));
            inner |= qAbs(r - 5.f) < 0.15f;
            outer |= qAbs(r - 8.f) < 0.15f;
        }
        QVERIFY(inner && outer);
    }

    void openEndedBandHasOneBoundary()
    {
        const QVector3D c(12, 12, 12);
        const double inf = std::numeric_limits<double>::infinity();
        TriangleMesh m = IsoSurface::extractBand(sphereField(25, c), -inf, 6.0, false);  // everything <= 6
        QVERIFY(!m.isEmpty());
        for (const QVector3D &v : m.vertices)
            QVERIFY(qAbs((v - c).length() - 6.f) < 0.15f);
    }

    void logBandFollowsDecades()
    {
        // value = 10^(x+0.5): in log space the band 10..1000 ends exactly at x = 0.5 and x = 2.5
        VoxelGrid g(6, 2, 2, QVector3D(0, 0, 0), QVector3D(1, 1, 1));
        for (int k = 0; k < 2; ++k)
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 6; ++i)
                    g.setValue(i, j, k, float(std::pow(10.0, i + 0.5)));
        TriangleMesh m = IsoSurface::extractBand(g, 10.0, 1000.0, true);
        QVERIFY(!m.isEmpty());
        for (const QVector3D &v : m.vertices)
            QVERIFY2(qAbs(v.x() - 0.5f) < 1e-3f || qAbs(v.x() - 2.5f) < 1e-3f, qPrintable(QString::number(v.x())));
    }

    void sphereAreaMatches()
    {
        const float r = 10.f;
        TriangleMesh m = IsoSurface::extract(sphereField(33, QVector3D(16, 16, 16)), r);
        const double expected = 4.0 * 3.14159265358979 * r * r;
        QVERIFY2(qAbs(m.area() - expected) / expected < 0.05,
                 qPrintable(QString("area %1 vs %2").arg(m.area()).arg(expected)));
    }

    void normalsAreUnit()
    {
        TriangleMesh m = IsoSurface::extract(sphereField(17, QVector3D(8, 8, 8)), 5.f);
        QVERIFY(!m.isEmpty());
        for (const QVector3D &n : m.normals)
            QVERIFY(qAbs(n.length() - 1.f) < 1e-3f);
    }

    void isoOutsideRangeGivesNothing()
    {
        VoxelGrid g = sphereField(9, QVector3D(4, 4, 4));
        QVERIFY(IsoSurface::extract(g, 100.f).isEmpty());
        QVERIFY(IsoSurface::extract(g, -1.f).isEmpty());
    }

    void nanCellsAreSkipped()
    {
        VoxelGrid g = sphereField(9, QVector3D(4, 4, 4));
        int before = IsoSurface::extract(g, 3.f).triangleCount();
        for (int j = 0; j < 9; ++j)
            for (int k = 0; k < 9; ++k)
                g.setValue(4, j, k, qQNaN());
        int after = IsoSurface::extract(g, 3.f).triangleCount();
        QVERIFY(after > 0);
        QVERIFY(after < before);
    }

    void respectsOriginAndSpacing()
    {
        VoxelGrid g(3, 3, 3, QVector3D(100, 200, 300), QVector3D(2, 2, 2));
        for (int k = 0; k < 3; ++k)
            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < 3; ++i)
                    g.setValue(i, j, k, i);  // plane x-index
        TriangleMesh m = IsoSurface::extract(g, 0.5f);
        QVERIFY(!m.isEmpty());
        for (const QVector3D &v : m.vertices)
            QVERIFY(qAbs(v.x() - 101.f) < 1e-4f);
        QVERIFY(qAbs(m.area() - 16.0) < 1e-3);  // 4x4 m plane
    }

    void emptyGrid()
    {
        QVERIFY(IsoSurface::extract(VoxelGrid(), 0.f).isEmpty());
    }
};

QTEST_APPLESS_MAIN(TstIsoSurface)
#include "tst_isosurface.moc"
