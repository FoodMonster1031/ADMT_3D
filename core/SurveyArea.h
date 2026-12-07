#ifndef ADMT_SURVEYAREA_H
#define ADMT_SURVEYAREA_H

#include "SurveyDataset.h"

// A rectangle on the ground (survey x / y, metres): the part of the survey whose
// underground is shown in 3D. Default-constructed = no area (the whole survey).
struct SurveyArea
{
    double minX = 0, maxX = 0, minY = 0, maxY = 0;
    bool valid = false;

    static SurveyArea fromCorners(double x0, double y0, double x1, double y1);

    bool isValid() const { return valid && maxX > minX && maxY > minY; }
    double sizeX() const { return maxX - minX; }
    double sizeY() const { return maxY - minY; }
    bool contains(double x, double y) const;          // edges included
    bool strictlyContains(double x, double y) const;  // interior only
    // Cut to the survey's footprint; invalid if they do not overlap. A survey with no
    // width on one axis (a single line) keeps the area's width on that axis if it covers it.
    SurveyArea clampedTo(const Bounds &survey) const;
    // The survey bounds limited to this area (depths unchanged); `b` itself if no area.
    Bounds limit(const Bounds &b) const;
};

#endif
