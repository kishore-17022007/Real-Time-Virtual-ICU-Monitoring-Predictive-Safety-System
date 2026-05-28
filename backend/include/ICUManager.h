#ifndef ICU_MANAGER_H
#define ICU_MANAGER_H

#include "Alert.h"
#include "DataStore.h"
#include "Logger.h"
#include "Patient.h"
#include "PredictionEngine.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <queue>
#include <set>
#include <thread>
#include <string>
#include <vector>

struct CriticalAssessment {
    int score;
    bool isCritical;
    std::string summary;
};

class ICUManager {
public:
    ICUManager(std::size_t rows, std::size_t cols, const std::string& logFilePath);
    ~ICUManager();

    void admitPatient(const std::shared_ptr<Patient>& patient);
    void startSimulation();
    void stopSimulation();

    std::vector<Alert> getTopAlerts(std::size_t maxCount);

private:
    void allocateBedGrid();
    void freeBedGrid();
    void monitorPatient(std::shared_ptr<Patient> patient);
    CriticalAssessment checkThresholds(const std::shared_ptr<Patient>& patient, const VitalSnapshot& snapshot);
    void pushAlert(int priority, int patientId, const std::string& message, int escalationLevel);
    void appendSystemLog(const std::string& line);
    void processDoctorAlertQueue();
    void writeStateSnapshot();
    std::string escapeJson(const std::string& value) const;

    std::size_t rows_;
    std::size_t cols_;
    std::size_t capacity_;

    Patient*** bedGrid_;

    DataStore<Patient> patientStore_;
    std::map<std::string, int> thresholds_;
    std::set<int> patientIds_;

    std::priority_queue<Alert> alertQueue_;
    std::mutex alertMutex_;
    std::mutex patientRegistryMutex_;

    std::vector<std::thread> workers_;
    std::atomic<bool> running_;

    Logger logger_;
    PredictionEngine predictor_;

    std::map<int, std::string> patientNames_;
    std::map<int, VitalSnapshot> latestSnapshots_;
    std::map<int, int> latestRiskScores_;
    std::map<int, std::string> latestSummaries_;
    std::map<int, bool> awaitingClinicalReview_;
    std::map<int, bool> doctorAssigned_;
    std::map<int, std::chrono::system_clock::time_point> doctorAssignedAt_;
    std::map<int, std::chrono::system_clock::time_point> stabilizedUntil_;
    std::map<int, std::string> assignedDoctorByPatient_;
    std::map<std::string, int> activePatientByDoctor_;
    std::deque<Alert> recentAlerts_;
    std::deque<std::string> recentLogs_;

    std::mutex stateMutex_;

    std::string doctorAlertQueuePath_;
    std::size_t doctorQueueProcessedLines_;
    std::mutex doctorQueueMutex_;
    std::string stateFilePath_;
};

#endif
