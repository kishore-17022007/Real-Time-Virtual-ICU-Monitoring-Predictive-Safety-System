#include "PredictionEngine.h"

std::string PredictionEngine::predictTrend(const Patient& patient) const {
    const auto history = patient.getHistory();
    if (history.size() < 3) {
        return "Trend unavailable (need >=3 samples)";
    }

    const auto& a = history[history.size() - 3];
    const auto& b = history[history.size() - 2];
    const auto& c = history[history.size() - 1];

    if (a.oxygen > b.oxygen && b.oxygen > c.oxygen) {
        return "Warning: oxygen trending down";
    }
    if (a.heartRate < b.heartRate && b.heartRate < c.heartRate) {
        return "Warning: heart rate trending up";
    }
    return "Stable trend";
}
