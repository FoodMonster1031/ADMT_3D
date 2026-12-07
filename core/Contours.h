#ifndef ADMT_CONTOURS_H
#define ADMT_CONTOURS_H

#include "TerrainSurface.h"
#include <QVector>

// One straight piece of a contour line, in survey coordinates.
struct ContourSegment
{
    double x0, y0, x1, y1;
    double elevation;
    int level;  // index into ContourSet::levels
};

// Where to write the elevation of a (major) contour line.
struct ContourLabel
{
    double x, y;
    double elevation;
};

struct ContourSet
{
    double interval = 0;
    QVector<double> levels;  // ascending
    QVector<bool> major;     // per level: every n-th line (index contour), drawn stronger
    QVector<ContourSegment> segments;
    QVector<ContourLabel> labels;  // one per major level that has a line
};

// Elevation contour lines of a terrain surface (marching squares).
class Contours
{
public:
    // A round interval (1, 2 or 5 x 10^n) giving about `targetLines` lines over `range`.
    static double niceInterval(double range, int targetLines = 12);
    // Multiples of `interval` strictly between min and max.
    static QVector<double> levels(double minElevation, double maxElevation, double interval);
    // True if `level` is a multiple of interval * every (an index contour).
    static bool isMajor(double level, double interval, int every);
    // interval <= 0 picks niceInterval() of the surface's relief.
    static ContourSet trace(const TerrainSurface &surface, double interval, int majorEvery = 5);
};

#endif
