#ifndef DEVICE_H
#define DEVICE_H

#include "Exceptions.h"

#include <mutex>
#include <random>
#include <string>

class Device {
public:
    Device(std::string name, int minValue, int maxValue);
    virtual ~Device() = default;

    int read(std::mt19937& rng);
    const std::string& getName() const;

protected:
    virtual int generateNextValue(std::mt19937& rng) = 0;

    int clamp(int value) const;

    std::string name_;
    int minValue_;
    int maxValue_;
    int currentValue_;
    mutable std::mutex mutex_;
};

class HeartRateMonitor : public Device {
public:
    HeartRateMonitor();

protected:
    int generateNextValue(std::mt19937& rng) override;
};

class OxygenMonitor : public Device {
public:
    OxygenMonitor();

protected:
    int generateNextValue(std::mt19937& rng) override;

private:
    int direction_;
};

class BPMonitor : public Device {
public:
    BPMonitor();

protected:
    int generateNextValue(std::mt19937& rng) override;
};

class RespiratoryRateMonitor : public Device {
public:
    RespiratoryRateMonitor();

protected:
    int generateNextValue(std::mt19937& rng) override;
};

class TemperatureMonitor : public Device {
public:
    TemperatureMonitor();

protected:
    int generateNextValue(std::mt19937& rng) override;
};

#endif
