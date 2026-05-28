#include "Patient.h"

#include <chrono>
#include <fstream>

Patient::Patient(int id, std::string name)
    : id_(id), name_(std::move(name)), criticalStreak_(0) {
    // Devices are allocated dynamically to demonstrate pointer ownership.
    devices_.push_back(new HeartRateMonitor());
    devices_.push_back(new OxygenMonitor());
    devices_.push_back(new BPMonitor());
    devices_.push_back(new RespiratoryRateMonitor());
    devices_.push_back(new TemperatureMonitor());
}

Patient::~Patient() {
    for (Device* device : devices_) {
        delete device;
    }
    devices_.clear();
}

int Patient::getId() const {
    return id_;
}

const std::string& Patient::getName() const {
    return name_;
}

VitalSnapshot Patient::sampleVitals(std::mt19937& rng) {
    std::lock_guard<std::mutex> lock(mutex_);

    const int heartRate = devices_[0]->read(rng);
    const int oxygen = devices_[1]->read(rng);
    const int bloodPressure = devices_[2]->read(rng);
    const int respiratoryRate = devices_[3]->read(rng);
    const int temperatureC = devices_[4]->read(rng);

    const auto now = std::chrono::system_clock::now();
    const auto epoch = std::chrono::duration_cast<std::chrono::seconds>(
        now.time_since_epoch()).count();

    VitalSnapshot snapshot{heartRate, oxygen, bloodPressure, respiratoryRate, temperatureC, epoch};
    history_.push_back(snapshot);
    return snapshot;
}

std::vector<VitalSnapshot> Patient::getHistory() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return history_;
}

void Patient::appendHistoryToFile(const std::string& filePath) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ofstream out(filePath, std::ios::app);
    if (!out.is_open() || history_.empty()) {
        return;
    }

    const VitalSnapshot& latest = history_.back();
    out << latest.epochSeconds << ","
        << latest.heartRate << ","
        << latest.oxygen << ","
        << latest.bloodPressure << ","
        << latest.respiratoryRate << ","
        << latest.temperatureC << "\n";
}

void Patient::incrementCriticalStreak() {
    std::lock_guard<std::mutex> lock(mutex_);
    ++criticalStreak_;
}

void Patient::resetCriticalStreak() {
    std::lock_guard<std::mutex> lock(mutex_);
    criticalStreak_ = 0;
}

int Patient::getCriticalStreak() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return criticalStreak_;
}
