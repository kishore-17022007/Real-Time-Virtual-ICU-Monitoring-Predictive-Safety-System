#ifndef PREDICTION_ENGINE_H
#define PREDICTION_ENGINE_H

#include "Patient.h"

#include <string>

class PredictionEngine {
public:
    std::string predictTrend(const Patient& patient) const;
};

#endif
