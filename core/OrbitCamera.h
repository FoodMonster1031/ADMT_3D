#ifndef ADMT_ORBITCAMERA_H
#define ADMT_ORBITCAMERA_H

#include <QMatrix4x4>
#include <QVector3D>

// Orbit camera around a target point (y is up). Angles in degrees.
class OrbitCamera
{
public:
    // Standard views. Front looks along -Z (x / depth section along the lines),
    // Side along -X (y / depth section across the lines).
    enum ViewPreset { Perspective3D = 0, Top, Front, Side };

    OrbitCamera();

    void reset();
    void setView(ViewPreset preset);  // also re-centres and resets the zoom
    void orbit(float dYawDeg, float dPitchDeg);
    void zoom(float factor);          // distance *= factor (clamped)
    void pan(float dx, float dy);     // in view-plane units scaled by distance

    float yaw() const { return m_yaw; }
    float pitch() const { return m_pitch; }
    float distance() const { return m_distance; }
    QVector3D target() const { return m_target; }
    void setTarget(const QVector3D &t) { m_target = t; }
    void setDistance(float d);

    QVector3D eye() const;
    QVector3D forward() const;  // unit vector eye -> target
    QMatrix4x4 viewMatrix() const;
    QMatrix4x4 projectionMatrix(float aspect) const;
    // World-space ray through a point given in normalized device coordinates
    // (-1..1, y up). dir is unit length.
    void ray(float ndcX, float ndcY, float aspect, QVector3D *origin, QVector3D *dir) const;

    static constexpr float kMinPitch = -89.0f;
    static constexpr float kMaxPitch = 89.0f;
    static constexpr float kMinDistance = 0.2f;
    static constexpr float kMaxDistance = 50.0f;
    static constexpr float kFovDeg = 45.0f;

private:
    float m_yaw;
    float m_pitch;
    float m_distance;
    QVector3D m_target;
};

#endif
