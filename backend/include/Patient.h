#ifndef PATIENT_H
#define PATIENT_H

#include "Device.h"

#include <mutex>
#include <random>
#include <string>
#include <vector>

struct VitalSnapshot {
    int heartRate;
    int oxygen;
    int bloodPressure;
    int respiratoryRate;
    int temperatureC;
    long long epochSeconds;
};

class Patient {
public:
    Patient(int id, std::string name);
    ~Patient();

    int getId() const;
    const std::string& getName() const;

    VitalSnapshot sampleVitals(std::mt19937& rng);
    std::vector<VitalSnapshot> getHistory() const;
    void appendHistoryToFile(const std::string& filePath) const;

    void incrementCriticalStreak();
    void resetCriticalStreak();
    int getCriticalStreak() const;

private:
    int id_;
    std::string name_;
    std::vector<Device*> devices_;
    mutable std::mutex mutex_;
    std::vector<VitalSnapshot> history_;
    int criticalStreak_;
};

#endif
