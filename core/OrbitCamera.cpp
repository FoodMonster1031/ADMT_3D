#include "OrbitCamera.h"
#include <QVector4D>
#include <QtMath>
#include <cmath>

constexpr float OrbitCamera::kMinPitch;
constexpr float OrbitCamera::kMaxPitch;
constexpr float OrbitCamera::kMinDistance;
constexpr float OrbitCamera::kMaxDistance;
constexpr float OrbitCamera::kFovDeg;

OrbitCamera::OrbitCamera() { reset(); }

void OrbitCamera::reset()
{
    m_yaw = 35.0f;
    m_pitch = 25.0f;
    m_distance = 4.0f;
    m_target = QVector3D(0, 0, 0);
}

void OrbitCamera::setView(ViewPreset preset)
{
    reset();
    switch (preset) {
    case Top:   m_yaw = 0.0f;  m_pitch = kMaxPitch; break;
    case Front: m_yaw = 0.0f;  m_pitch = 0.0f; break;
    case Side:  m_yaw = 90.0f; m_pitch = 0.0f; break;
    case Perspective3D:
    default: break;
    }
}

void OrbitCamera::orbit(float dYawDeg, float dPitchDeg)
{
    m_yaw = std::fmod(m_yaw + dYawDeg, 360.0f);
    if (m_yaw < 0) m_yaw += 360.0f;
    m_pitch = qBound(kMinPitch, m_pitch + dPitchDeg, kMaxPitch);
}

void OrbitCamera::setDistance(float d) { m_distance = qBound(kMinDistance, d, kMaxDistance); }

void OrbitCamera::zoom(float factor)
{
    if (factor > 0)
        setDistance(m_distance * factor);
}

QVector3D OrbitCamera::eye() const
{
    const float yaw = qDegreesToRadians(m_yaw);
    const float pitch = qDegreesToRadians(m_pitch);
    const QVector3D offset(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
    return m_target + offset * m_distance;
}

QVector3D OrbitCamera::forward() const { return (m_target - eye()).normalized(); }

void OrbitCamera::pan(float dx, float dy)
{
    const QVector3D f = forward();
    const QVector3D right = QVector3D::crossProduct(f, QVector3D(0, 1, 0)).normalized();
    const QVector3D up = QVector3D::crossProduct(right, f).normalized();
    m_target += (right * -dx + up * dy) * m_distance;
}

QMatrix4x4 OrbitCamera::viewMatrix() const
{
    QMatrix4x4 m;
    m.lookAt(eye(), m_target, QVector3D(0, 1, 0));
    return m;
}

void OrbitCamera::ray(float ndcX, float ndcY, float aspect, QVector3D *origin, QVector3D *dir) const
{
    const QMatrix4x4 inv = (projectionMatrix(aspect) * viewMatrix()).inverted();
    auto unproject = [&](float z) {
        const QVector4D p = inv * QVector4D(ndcX, ndcY, z, 1.0f);
        return p.toVector3D() / p.w();
    };
    const QVector3D nearP = unproject(-1.0f);
    const QVector3D midP = unproject(0.0f);  // better precision than the far plane
    *origin = nearP;
    *dir = (midP - nearP).normalized();
}

QMatrix4x4 OrbitCamera::projectionMatrix(float aspect) const
{
    QMatrix4x4 m;
    m.perspective(kFovDeg, aspect > 0 ? aspect : 1.0f, 0.01f, 200.0f);
    return m;
}
