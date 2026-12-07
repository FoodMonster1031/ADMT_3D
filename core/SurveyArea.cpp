#include "SurveyArea.h"

SurveyArea SurveyArea::fromCorners(double x0, double y0, double x1, double y1)
{
    SurveyArea a;
    a.minX = qMin(x0, x1);
    a.maxX = qMax(x0, x1);
    a.minY = qMin(y0, y1);
    a.maxY = qMax(y0, y1);
    a.valid = a.maxX > a.minX && a.maxY > a.minY;
    return a;
}

bool SurveyArea::contains(double x, double y) const
{
    return isValid() && x >= minX && x <= maxX && y >= minY && y <= maxY;
}

bool SurveyArea::strictlyContains(double x, double y) const
{
    return isValid() && x > minX && x < maxX && y > minY && y < maxY;
}

SurveyArea SurveyArea::clampedTo(const Bounds &b) const
{
    if (!isValid() || !b.valid)
        return SurveyArea();
    SurveyArea a = *this;
    auto clampAxis = [](double lo, double hi, double *amin, double *amax) {
        if (hi > lo) {
            *amin = qMax(*amin, lo);
            *amax = qMin(*amax, hi);
            return *amax > *amin;
        }
        return *amin <= lo && *amax >= hi;  // no width: the area must cover it
    };
    a.valid = clampAxis(b.minX, b.maxX, &a.minX, &a.maxX) && clampAxis(b.minY, b.maxY, &a.minY, &a.maxY);
    return a.valid ? a : SurveyArea();
}

Bounds SurveyArea::limit(const Bounds &b) const
{
    if (!isValid() || !b.valid)
        return b;
    Bounds out = b;
    out.minX = qMax(b.minX, minX);
    out.maxX = qMin(b.maxX, maxX);
    if (b.maxY > b.minY) {
        out.minY = qMax(b.minY, minY);
        out.maxY = qMin(b.maxY, maxY);
    }
    return out;
}
