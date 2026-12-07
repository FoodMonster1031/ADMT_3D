#ifndef ADMT_TERRAINSURFACE_H
#define ADMT_TERRAINSURFACE_H

#include "SurveyDataset.h"
#include <QIODevice>
#include <QString>
#include <QVector>

// One ground-surface height sample (GPS / RTK at a station, or a DEM export).
struct ElevationPoint
{
    double x;          // metres, same local system as the survey
    double y;
    double elevation;  // metres above datum (e.g. sea level), positive up
};

struct TerrainLoadResult
{
    bool ok = false;
    QString error;
    int errorLine = 0;  // 1-based line of the error (0 = n/a)
    QVector<ElevationPoint> points;
};

// The real earth surface over the survey footprint: a regular height grid,
// sampled bilinearly. Survey depths are measured down from this surface.
class TerrainSurface
{
public:
    TerrainSurface() {}
    // nx * ny heights, row-major: heights[i + nx * j] at (x0 + i*dx, y0 + j*dy).
    TerrainSurface(int nx, int ny, double x0, double y0, double dx, double dy, const QVector<double> &heights);

    // ---- loading: CSV with x, y and an elevation column (any order; , ; or tab)
    static TerrainLoadResult load(QIODevice &device);
    static TerrainLoadResult loadFile(const QString &path);
    static TerrainLoadResult loadString(const QString &text);
    // True for an x,y,elevation header that is not a survey (no value column).
    static bool looksLikeElevationHeader(const QString &headerLine);

    // ---- building: inverse-distance weighting onto an nx * ny grid over [minX,maxX] x [minY,maxY]
    static TerrainSurface fromPoints(const QVector<ElevationPoint> &points, double minX, double maxX,
                                     double minY, double maxY, int nx, int ny);
    // Grid over coverage(points, survey) (a zero-width side, e.g. one survey line, is padded),
    // resolution chosen automatically.
    static TerrainSurface fromPoints(const QVector<ElevationPoint> &points, const Bounds &survey);
    // The ground to draw: the survey footprint grown to the measured heights around it, but
    // by at most one survey width (the longer side) on each side, so a large DEM tile does
    // not spread the grid thin over a small survey. Depths are the survey's.
    static Bounds coverage(const QVector<ElevationPoint> &points, const Bounds &survey);

    bool isValid() const { return m_nx >= 2 && m_ny >= 2 && m_h.size() == m_nx * m_ny; }
    int nx() const { return m_nx; }
    int ny() const { return m_ny; }
    double minX() const { return m_x0; }
    double minY() const { return m_y0; }
    double maxX() const { return m_x0 + m_dx * (m_nx - 1); }
    double maxY() const { return m_y0 + m_dy * (m_ny - 1); }
    double nodeX(int i) const { return m_x0 + m_dx * i; }
    double nodeY(int j) const { return m_y0 + m_dy * j; }
    double height(int i, int j) const { return m_h[i + m_nx * j]; }
    double minElevation() const { return m_min; }
    double maxElevation() const { return m_max; }

    // Bilinear; positions outside the grid are clamped to its edge. 0 if invalid.
    double elevationAt(double x, double y) const;
    // d(elevation)/dx, d(elevation)/dy of the bilinear surface (0 if invalid).
    void gradientAt(double x, double y, double *gx, double *gy) const;

private:
    // cell (i, j) and local fractions for a position, clamped
    void locate(double x, double y, int *i, int *j, double *fx, double *fy) const;

    int m_nx = 0, m_ny = 0;
    double m_x0 = 0, m_y0 = 0, m_dx = 1, m_dy = 1;
    double m_min = 0, m_max = 0;
    QVector<double> m_h;
};

#endif
