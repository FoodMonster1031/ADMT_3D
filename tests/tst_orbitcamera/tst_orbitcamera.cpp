#include <QtTest>
#include "OrbitCamera.h"

static bool fuzzyVec(const QVector3D &a, const QVector3D &b, float eps = 1e-4f)
{
    return (a - b).length() < eps;
}

class TstOrbitCamera : public QObject
{
    Q_OBJECT
private slots:
    void eyeIsAtDistanceFromTarget()
    {
        OrbitCamera c;
        c.setTarget(QVector3D(1, 2, 3));
        c.orbit(37, 21);
        QVERIFY(qAbs((c.eye() - c.target()).length() - c.distance()) < 1e-4f);
        QVERIFY(fuzzyVec(c.forward(), (c.target() - c.eye()).normalized()));
    }

    void viewMatrixMapsTargetToNegativeZ()
    {
        OrbitCamera c;
        c.setTarget(QVector3D(5, -1, 2));
        c.orbit(-60, 30);
        QVector3D t = c.viewMatrix().map(c.target());
        QVERIFY(fuzzyVec(t, QVector3D(0, 0, -c.distance())));
    }

    void pitchIsClamped()
    {
        OrbitCamera c;
        c.orbit(0, 500);
        QCOMPARE(c.pitch(), OrbitCamera::kMaxPitch);
        c.orbit(0, -1000);
        QCOMPARE(c.pitch(), OrbitCamera::kMinPitch);
    }

    void yawWraps()
    {
        OrbitCamera c;
        float y0 = c.yaw();
        c.orbit(360, 0);
        QVERIFY(qAbs(c.yaw() - y0) < 1e-3f);
        QVERIFY(c.yaw() >= 0 && c.yaw() < 360);
    }

    void zoomIsClamped()
    {
        OrbitCamera c;
        c.zoom(1e-6f);
        QCOMPARE(c.distance(), OrbitCamera::kMinDistance);
        c.zoom(1e6f);
        QCOMPARE(c.distance(), OrbitCamera::kMaxDistance);
        c.setDistance(4);
        c.zoom(0.5f);
        QCOMPARE(c.distance(), 2.f);
    }

    void panMovesTargetPerpendicularToView()
    {
        OrbitCamera c;
        c.orbit(25, 15);
        QVector3D before = c.target();
        QVector3D f = c.forward();
        c.pan(0.3f, -0.2f);
        QVector3D delta = c.target() - before;
        QVERIFY(delta.length() > 1e-4f);
        QVERIFY(qAbs(QVector3D::dotProduct(delta, f)) < 1e-4f);
    }

    void resetRestoresDefaults()
    {
        OrbitCamera c, ref;
        c.orbit(40, 40);
        c.zoom(3);
        c.pan(1, 1);
        c.reset();
        QCOMPARE(c.yaw(), ref.yaw());
        QCOMPARE(c.pitch(), ref.pitch());
        QCOMPARE(c.distance(), ref.distance());
        QCOMPARE(c.target(), ref.target());
    }

    void viewPresetsLookAlongAxes()
    {
        OrbitCamera c;
        c.orbit(77.f, -30.f);
        c.setView(OrbitCamera::Top);
        QVERIFY(c.forward().y() < -0.99f);                 // straight down
        c.setView(OrbitCamera::Front);
        QVERIFY(qAbs(c.forward().z() + 1.f) < 1e-4f);      // along -Z: x / depth section
        c.setView(OrbitCamera::Side);
        QVERIFY(qAbs(c.forward().x() + 1.f) < 1e-4f);      // along -X: y / depth section
        c.setView(OrbitCamera::Perspective3D);
        OrbitCamera fresh;
        QCOMPARE(c.yaw(), fresh.yaw());
        QCOMPARE(c.pitch(), fresh.pitch());
    }

    void centreRayFollowsViewDirection()
    {
        OrbitCamera c;
        QVector3D o, d;
        c.ray(0.f, 0.f, 1.5f, &o, &d);
        QVERIFY((d - c.forward()).length() < 1e-3f);
        QVERIFY(QVector3D::crossProduct(o - c.eye(), c.forward()).length() < 1e-3f);  // starts on the view axis
    }

    void offCentreRayProjectsBackToSamePixel()
    {
        OrbitCamera c;
        QVector3D o, d;
        c.ray(0.5f, -0.25f, 1.5f, &o, &d);
        QVERIFY(qAbs(d.length() - 1.f) < 1e-4f);
        const QVector3D p = o + d * 3.0f;
        const QVector4D clip = c.projectionMatrix(1.5f) * c.viewMatrix() * QVector4D(p, 1.f);
        QVERIFY(qAbs(clip.x() / clip.w() - 0.5f) < 1e-3f);
        QVERIFY(qAbs(clip.y() / clip.w() + 0.25f) < 1e-3f);
    }

    void projectionIsPerspective()
    {
        OrbitCamera c;
        QMatrix4x4 p = c.projectionMatrix(16.f / 9.f);
        QCOMPARE(p(3, 2), -1.f);
    }
};

QTEST_APPLESS_MAIN(TstOrbitCamera)
#include "tst_orbitcamera.moc"
