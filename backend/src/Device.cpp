#include "Device.h"

#include <chrono>

Device::Device(std::string name, int minValue, int maxValue)
    : name_(std::move(name)), minValue_(minValue), maxValue_(maxValue),
      currentValue_((minValue + maxValue) / 2) {}

int Device::read(std::mt19937& rng) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::uniform_int_distribution<int> failureRoll(1, 100);
    if (failureRoll(rng) <= 1) {
        throw DeviceFailureException(name_ + " sensor failure");
    }

    currentValue_ = clamp(generateNextValue(rng));
    if (currentValue_ < minValue_ || currentValue_ > maxValue_) {
        throw InvalidDataException(name_ + " produced invalid reading");
    }
    return currentValue_;
}

const std::string& Device::getName() const {
    return name_;
}

int Device::clamp(int value) const {
    if (value < minValue_) {
        return minValue_;
    }
    if (value > maxValue_) {
        return maxValue_;
    }
    return value;
}

HeartRateMonitor::HeartRateMonitor()
    : Device("HeartRate", 60, 140) {
    currentValue_ = 82;
}

int HeartRateMonitor::generateNextValue(std::mt19937& rng) {
    std::uniform_int_distribution<int> delta(-6, 6);
    return currentValue_ + delta(rng);
}

OxygenMonitor::OxygenMonitor()
    : Device("Oxygen", 85, 100), direction_(-1) {
    currentValue_ = 98;
}

int OxygenMonitor::generateNextValue(std::mt19937& rng) {
    std::uniform_int_distribution<int> flip(1, 10);
    std::uniform_int_distribution<int> step(0, 2);

    if (flip(rng) <= 2) {
        direction_ *= -1;
    }
    return currentValue_ + (direction_ * step(rng));
}

BPMonitor::BPMonitor()
    : Device("BloodPressure", 90, 160) {
    currentValue_ = 120;
}

int BPMonitor::generateNextValue(std::mt19937& rng) {
    std::uniform_int_distribution<int> delta(-5, 5);
    return currentValue_ + delta(rng);
}

RespiratoryRateMonitor::RespiratoryRateMonitor()
    : Device("RespiratoryRate", 8, 32) {
    currentValue_ = 16;
}

int RespiratoryRateMonitor::generateNextValue(std::mt19937& rng) {
    std::uniform_int_distribution<int> delta(-2, 2);
    return currentValue_ + delta(rng);
}

TemperatureMonitor::TemperatureMonitor()
    : Device("Temperature", 34, 41) {
    currentValue_ = 37;
}

int TemperatureMonitor::generateNextValue(std::mt19937& rng) {
    std::uniform_int_distribution<int> delta(-1, 1);
    return currentValue_ + delta(rng);
}
