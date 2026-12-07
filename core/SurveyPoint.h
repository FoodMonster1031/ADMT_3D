#ifndef ADMT_SURVEYPOINT_H
#define ADMT_SURVEYPOINT_H

#include <QString>

// One ADMT measurement: potential difference at a station / depth level.
struct SurveyPoint
{
    QString lineId;
    int station = 0;
    double x = 0.0;          // metres along survey line
    double y = 0.0;          // metres across lines (line offset)
    double depth = 0.0;      // metres below surface (positive down)
    double frequency = 0.0;  // Hz (0 if unknown)
    double value = 0.0;      // potential difference, mV
};

#endif
