#ifndef ALERT_H
#define ALERT_H

#include <chrono>
#include <sstream>
#include <string>

struct Alert {
    int priority;
    int patientId;
    std::string message;
    int escalationLevel;
    std::chrono::system_clock::time_point createdAt;

    bool operator<(const Alert& other) const {
        if (priority == other.priority) {
            return createdAt > other.createdAt;
        }
        return priority < other.priority;
    }

    std::string toString() const {
        std::ostringstream out;
        out << "[P" << patientId << "] " << message
            << " | priority=" << priority
            << " | escalation=" << escalationLevel;
        return out.str();
    }
};

#endif
