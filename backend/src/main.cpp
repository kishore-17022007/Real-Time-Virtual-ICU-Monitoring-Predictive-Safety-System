#include "ICUManager.h"
#include "Logger.h"

#include <atomic>
#include <csignal>
#include <chrono>
#include <iostream>
#include <memory>
#include <thread>

namespace {
std::atomic<bool> gKeepRunning{true};

void handleSignal(int) {
    gKeepRunning = false;
}
}

int main() {
    try {
        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);

        ICUManager manager(2, 3, "logs/icu.log");

        manager.admitPatient(std::make_shared<Patient>(1, "Aarav"));
        manager.admitPatient(std::make_shared<Patient>(2, "Meera"));
        manager.admitPatient(std::make_shared<Patient>(3, "Ishaan"));

        manager.startSimulation();
        Logger topAlertsLogger("logs/icu.log");

        std::cout << "ICU simulation running continuously. Press Ctrl+C to stop." << std::endl;
        std::cout << "Top alerts are being written to logs/icu.log" << std::endl;

        while (gKeepRunning) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            const auto alerts = manager.getTopAlerts(3);
            if (alerts.empty()) {
                topAlertsLogger.append("Top alerts: No critical alerts.");
            } else {
                for (const auto& alert : alerts) {
                    topAlertsLogger.append("Top alert: " + alert.toString());
                }
            }
        }

        manager.stopSimulation();
        std::cout << "Simulation paused/stopped. Logs saved in logs/." << std::endl;
    } catch (const std::exception& ex) {
        std::cerr << "Fatal error: " << ex.what() << std::endl;
        return 1;
    }

    return 0;
}
