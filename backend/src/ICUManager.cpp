#include "ICUManager.h"

#include "Exceptions.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

ICUManager::ICUManager(std::size_t rows, std::size_t cols, const std::string& logFilePath)
    : rows_(rows), cols_(cols), capacity_(rows * cols), bedGrid_(nullptr),
      running_(false), logger_(logFilePath),
      doctorAlertQueuePath_("logs/doctor_alerts.queue"), doctorQueueProcessedLines_(0),
      stateFilePath_("logs/state.json") {
    thresholds_["oxygen_low"] = 90;
    thresholds_["heart_rate_high"] = 120;
    thresholds_["rr_low"] = 10;
    thresholds_["rr_high"] = 24;
    thresholds_["temp_low"] = 35;
    thresholds_["temp_high"] = 38;

    allocateBedGrid();

    // Ensure integration files exist before simulation starts.
    std::ofstream queueInit(doctorAlertQueuePath_, std::ios::app);
    queueInit.close();
    writeStateSnapshot();
}

ICUManager::~ICUManager() {
    stopSimulation();
    freeBedGrid();
}

void ICUManager::allocateBedGrid() {
    bedGrid_ = new Patient**[rows_];
    for (std::size_t r = 0; r < rows_; ++r) {
        bedGrid_[r] = new Patient*[cols_];
        for (std::size_t c = 0; c < cols_; ++c) {
            bedGrid_[r][c] = nullptr;
        }
    }
}

void ICUManager::freeBedGrid() {
    if (bedGrid_ == nullptr) {
        return;
    }

    for (std::size_t r = 0; r < rows_; ++r) {
        delete[] bedGrid_[r];
    }
    delete[] bedGrid_;
    bedGrid_ = nullptr;
}

void ICUManager::admitPatient(const std::shared_ptr<Patient>& patient) {
    std::lock_guard<std::mutex> lock(patientRegistryMutex_);

    if (patientStore_.size() >= capacity_) {
        throw ICUFullException("ICU is full, cannot admit patient");
    }
    if (patientIds_.count(patient->getId()) > 0) {
        throw InvalidDataException("Duplicate patient ID");
    }

    patientStore_.add(patient);
    patientIds_.insert(patient->getId());

    const std::size_t patientNumber = patientStore_.size();

    {
        std::lock_guard<std::mutex> stateLock(stateMutex_);
        VitalSnapshot initialSnapshot{};

        if (patientNumber == 1) {
            initialSnapshot = VitalSnapshot{78, 97, 118, 16, 36, 0};
            latestRiskScores_[patient->getId()] = 15;
            latestSummaries_[patient->getId()] = "stable baseline";
            awaitingClinicalReview_[patient->getId()] = false;
            doctorAssigned_[patient->getId()] = false;
            assignedDoctorByPatient_[patient->getId()] = "";
        } else if (patientNumber == 2) {
            initialSnapshot = VitalSnapshot{104, 92, 106, 22, 37, 0};
            latestRiskScores_[patient->getId()] = 45;
            latestSummaries_[patient->getId()] = "watch baseline";
            awaitingClinicalReview_[patient->getId()] = false;
            doctorAssigned_[patient->getId()] = false;
            assignedDoctorByPatient_[patient->getId()] = "";
        } else if (patientNumber == 3) {
            initialSnapshot = VitalSnapshot{132, 86, 94, 28, 39, 0};
            latestRiskScores_[patient->getId()] = 80;
            latestSummaries_[patient->getId()] = "critical at startup";
            awaitingClinicalReview_[patient->getId()] = true;
            doctorAssigned_[patient->getId()] = false;
            assignedDoctorByPatient_[patient->getId()] = "";
        } else {
            initialSnapshot = VitalSnapshot{82, 96, 114, 17, 36, 0};
            latestRiskScores_[patient->getId()] = 20;
            latestSummaries_[patient->getId()] = "admitted";
            awaitingClinicalReview_[patient->getId()] = false;
            doctorAssigned_[patient->getId()] = false;
            assignedDoctorByPatient_[patient->getId()] = "";
        }

        patientNames_[patient->getId()] = patient->getName();
        latestSnapshots_[patient->getId()] = initialSnapshot;
    }

    bool placed = false;
    for (std::size_t r = 0; r < rows_ && !placed; ++r) {
        for (std::size_t c = 0; c < cols_ && !placed; ++c) {
            if (bedGrid_[r][c] == nullptr) {
                bedGrid_[r][c] = patient.get();
                placed = true;
            }
        }
    }

    if (patientNumber == 3) {
        pushAlert(99, patient->getId(), "Startup critical case: immediate doctor/nurse check required", 3);
        appendSystemLog("Startup profile set: one normal, one moderate, one critical patient");
    }

    writeStateSnapshot();
}

void ICUManager::startSimulation() {
    if (running_) {
        return;
    }

    running_ = true;
    const auto patients = patientStore_.getAll();

    for (const auto& patient : patients) {
        workers_.emplace_back(&ICUManager::monitorPatient, this, patient);
    }

    logger_.append("Simulation started with " + std::to_string(patients.size()) + " patients");
    appendSystemLog("Simulation started with " + std::to_string(patients.size()) + " patients");
}

void ICUManager::stopSimulation() {
    if (!running_) {
        return;
    }

    running_ = false;

    for (std::thread& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    workers_.clear();

    logger_.append("Simulation stopped");
    appendSystemLog("Simulation stopped");
}

void ICUManager::monitorPatient(std::shared_ptr<Patient> patient) {
    std::random_device rd;
    std::mt19937 rng(static_cast<unsigned int>(rd()) + patient->getId());
    constexpr int sampleGapSeconds = 5;

    while (running_) {
        try {
            processDoctorAlertQueue();

            const VitalSnapshot snapshot = patient->sampleVitals(rng);
            const CriticalAssessment assessment = checkThresholds(patient, snapshot);
            const std::string trend = predictor_.predictTrend(*patient);

            std::ostringstream line;
            line << "Patient " << patient->getId()
                 << " | HR=" << snapshot.heartRate
                 << " O2=" << snapshot.oxygen
                 << " BP=" << snapshot.bloodPressure
                 << " RR=" << snapshot.respiratoryRate
                 << " Temp=" << snapshot.temperatureC
                 << " Score=" << assessment.score
                 << " | " << assessment.summary
                 << " | " << trend;

            logger_.append(line.str());
            appendSystemLog(line.str());
            patient->appendHistoryToFile("logs/patient_" + std::to_string(patient->getId()) + ".csv");

            {
                std::lock_guard<std::mutex> stateLock(stateMutex_);
                latestSnapshots_[patient->getId()] = snapshot;
                latestRiskScores_[patient->getId()] = assessment.score * 20;
                latestSummaries_[patient->getId()] = assessment.summary;
            }

            writeStateSnapshot();
        } catch (const DeviceFailureException& ex) {
            pushAlert(95, patient->getId(), ex.what(), 3);
            logger_.append("Device failure for patient " + std::to_string(patient->getId()) + ": " + ex.what());
            appendSystemLog("Device failure for patient " + std::to_string(patient->getId()) + ": " + ex.what());
        } catch (const std::exception& ex) {
            pushAlert(60, patient->getId(), ex.what(), 1);
            logger_.append("Error for patient " + std::to_string(patient->getId()) + ": " + ex.what());
            appendSystemLog("Error for patient " + std::to_string(patient->getId()) + ": " + ex.what());
        }

        std::this_thread::sleep_for(std::chrono::seconds(sampleGapSeconds));
    }
}

CriticalAssessment ICUManager::checkThresholds(const std::shared_ptr<Patient>& patient, const VitalSnapshot& snapshot) {
    int score = 0;
    std::vector<std::string> reasons;
    const int patientId = patient->getId();

    {
        std::lock_guard<std::mutex> stateLock(stateMutex_);
        const auto stableIt = stabilizedUntil_.find(patientId);
        if (stableIt != stabilizedUntil_.end() && std::chrono::system_clock::now() < stableIt->second) {
            latestRiskScores_[patientId] = 20;
            latestSummaries_[patientId] = "stable after doctor assigned";
            awaitingClinicalReview_[patientId] = false;
            return CriticalAssessment{1, false, "stable after doctor assigned"};
        }

        // Stabilization window ended: free doctor allocation for next assignment.
        if (stableIt != stabilizedUntil_.end() && std::chrono::system_clock::now() >= stableIt->second) {
            const std::string assignedDoctor = assignedDoctorByPatient_[patientId];
            if (!assignedDoctor.empty()) {
                activePatientByDoctor_.erase(assignedDoctor);
            }
            doctorAssigned_[patientId] = false;
            doctorAssignedAt_.erase(patientId);
            assignedDoctorByPatient_[patientId] = "";
            stabilizedUntil_.erase(patientId);
        }
    }

    bool autoStabilized = false;
    {
        std::lock_guard<std::mutex> stateLock(stateMutex_);
        if (awaitingClinicalReview_[patientId] && doctorAssigned_[patientId]) {
            const auto assignedAtIt = doctorAssignedAt_.find(patientId);
            if (assignedAtIt != doctorAssignedAt_.end()) {
                const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now() - assignedAtIt->second).count();
                if (elapsed >= 3) {
                    awaitingClinicalReview_[patientId] = false;
                    doctorAssigned_[patientId] = false;
                    doctorAssignedAt_.erase(patientId);
                    const std::string assignedDoctor = assignedDoctorByPatient_[patientId];
                    if (!assignedDoctor.empty()) {
                        activePatientByDoctor_.erase(assignedDoctor);
                    }
                    assignedDoctorByPatient_[patientId] = "";
                    latestSummaries_[patientId] = "stable after doctor assigned";
                    latestRiskScores_[patientId] = 20;
                    autoStabilized = true;
                }
            }
        }
    }

    if (autoStabilized) {
        const std::string msg = "Patient " + std::to_string(patientId) +
                                " stabilized 3s after doctor assignment";
        pushAlert(50, patientId, msg, 1);
        logger_.append(msg);
        appendSystemLog(msg);
        return CriticalAssessment{1, false, "stable after doctor assigned"};
    }

    const double shockIndex = static_cast<double>(snapshot.heartRate) /
                              static_cast<double>(snapshot.bloodPressure > 0 ? snapshot.bloodPressure : 1);

    if (snapshot.oxygen < thresholds_["oxygen_low"]) {
        score += 3;
        reasons.push_back("low oxygen");
        pushAlert(85, patientId, "Oxygen critical: " + std::to_string(snapshot.oxygen), 2);
    }

    if (snapshot.heartRate > thresholds_["heart_rate_high"]) {
        score += 2;
        reasons.push_back("high heart rate");
        pushAlert(80, patientId, "Heart rate high: " + std::to_string(snapshot.heartRate), 2);
    }

    if (snapshot.respiratoryRate < thresholds_["rr_low"] || snapshot.respiratoryRate > thresholds_["rr_high"]) {
        score += 2;
        reasons.push_back("abnormal respiration");
        pushAlert(79, patientId, "Respiration abnormal: " + std::to_string(snapshot.respiratoryRate), 2);
    }

    if (snapshot.temperatureC < thresholds_["temp_low"] || snapshot.temperatureC > thresholds_["temp_high"]) {
        score += 2;
        reasons.push_back("abnormal temperature");
        pushAlert(77, patientId, "Temperature abnormal: " + std::to_string(snapshot.temperatureC), 2);
    }

    if (shockIndex > 0.9) {
        score += 2;
        reasons.push_back("high shock index");
        pushAlert(82, patientId, "Shock index elevated", 2);
    }

    const bool combinedHypoxiaTachypnea = snapshot.oxygen < 90 && snapshot.respiratoryRate > 24;
    if (combinedHypoxiaTachypnea) {
        score += 2;
        reasons.push_back("combined hypoxia/tachypnea");
        pushAlert(88, patientId, "Combined respiratory stress pattern", 3);
    }

    bool awaitingReview = false;
    {
        std::lock_guard<std::mutex> stateLock(stateMutex_);
        awaitingReview = awaitingClinicalReview_[patientId];
    }

    const bool newlyCritical = score >= 5;
    if (newlyCritical && !awaitingReview) {
        {
            std::lock_guard<std::mutex> stateLock(stateMutex_);
            awaitingClinicalReview_[patientId] = true;
        }
        awaitingReview = true;
        pushAlert(98, patientId, "Critical state latched: wait for doctor/nurse review", 3);
    }

    if (awaitingReview) {
        if (score < 5) {
            score = 5;
        }
        reasons.push_back("awaiting doctor/nurse review");
    }

    const bool critical = score >= 5;
    const bool concerning = score >= 3;

    if (concerning) {
        patient->incrementCriticalStreak();
        const int streak = patient->getCriticalStreak();

        if (streak >= 3) {
            const int escalatedPriority = 90 + (streak > 10 ? 10 : streak);
            pushAlert(escalatedPriority, patientId, "Auto-escalation: persistent instability", 3);
        }
    } else if (!awaitingReview) {
        patient->resetCriticalStreak();
    }

    std::ostringstream summary;
    if (reasons.empty()) {
        summary << "stable";
    } else {
        summary << "flags=";
        for (std::size_t i = 0; i < reasons.size(); ++i) {
            if (i > 0) {
                summary << ",";
            }
            summary << reasons[i];
        }
    }

    return CriticalAssessment{score, critical, summary.str()};
}

void ICUManager::pushAlert(int priority, int patientId, const std::string& message, int escalationLevel) {
    std::lock_guard<std::mutex> lock(alertMutex_);
    Alert alert{priority, patientId, message, escalationLevel, std::chrono::system_clock::now()};
    alertQueue_.push(alert);

    {
        std::lock_guard<std::mutex> stateLock(stateMutex_);
        recentAlerts_.push_front(alert);
        while (recentAlerts_.size() > 30) {
            recentAlerts_.pop_back();
        }
    }
}

std::vector<Alert> ICUManager::getTopAlerts(std::size_t maxCount) {
    std::lock_guard<std::mutex> lock(alertMutex_);

    std::vector<Alert> result;
    std::vector<Alert> temp;

    while (!alertQueue_.empty() && result.size() < maxCount) {
        Alert top = alertQueue_.top();
        alertQueue_.pop();
        result.push_back(top);
        temp.push_back(top);
    }

    for (const auto& alert : temp) {
        alertQueue_.push(alert);
    }

    return result;
}

void ICUManager::appendSystemLog(const std::string& line) {
    std::lock_guard<std::mutex> stateLock(stateMutex_);
    recentLogs_.push_front(line);
    while (recentLogs_.size() > 60) {
        recentLogs_.pop_back();
    }
}

void ICUManager::processDoctorAlertQueue() {
    std::lock_guard<std::mutex> lock(doctorQueueMutex_);
    static const std::set<std::string> kDoctors = {
        "Dr. Rao", "Dr. Mehta", "Dr. Iyer", "Dr. Khan", "Dr. Singh"
    };
    bool stateChanged = false;

    std::ifstream in(doctorAlertQueuePath_);
    if (!in.is_open()) {
        return;
    }

    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) {
            lines.push_back(line);
        }
    }
    in.close();

    // Consume the queue exactly once per read so old commands are not replayed.
    {
        std::ofstream clearQueue(doctorAlertQueuePath_, std::ios::trunc);
    }

    for (const auto& queuedLine : lines) {
        std::stringstream ss(queuedLine);
        std::string patientStr;
        std::string staff;
        std::string note;

        std::getline(ss, patientStr, '|');
        std::getline(ss, staff, '|');
        std::getline(ss, note);

        if (patientStr.empty()) {
            continue;
        }

        int patientId = 0;
        try {
            patientId = std::stoi(patientStr);
        } catch (...) {
            continue;
        }

        bool unknownPatient = false;
        {
            std::lock_guard<std::mutex> stateLock(stateMutex_);
            unknownPatient = (patientNames_.count(patientId) == 0);
        }
        if (unknownPatient) {
            const std::string message = "Assignment blocked: invalid patient ID " + std::to_string(patientId);
            pushAlert(89, patientId, message, 2);
            logger_.append(message);
            appendSystemLog(message);
            stateChanged = true;
            continue;
        }

        std::string noteLower = note;
        std::transform(noteLower.begin(), noteLower.end(), noteLower.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

        const bool reviewDone = (noteLower.find("check") != std::string::npos) ||
                                (noteLower.find("adjust") != std::string::npos) ||
                                (noteLower.find("stabil") != std::string::npos) ||
                                (noteLower.find("resolved") != std::string::npos) ||
                                (noteLower.find("done") != std::string::npos);

        if (reviewDone) {
            bool assigned = false;
            std::string assignedDoctor;
            bool awaitingReview = false;
            int latestRiskScore = 0;
            {
                std::lock_guard<std::mutex> stateLock(stateMutex_);
                assigned = doctorAssigned_[patientId];
                assignedDoctor = assignedDoctorByPatient_[patientId];
                awaitingReview = awaitingClinicalReview_[patientId];
                latestRiskScore = latestRiskScores_[patientId];
            }

            const bool watchPatient = (!awaitingReview && latestRiskScore >= 30 && latestRiskScore < 60);

            if (!assigned && !watchPatient) {
                const std::string message = "Review blocked for patient " + std::to_string(patientId) +
                                            ": assign doctor/nurse first";
                pushAlert(92, patientId, message, 2);
                logger_.append(message);
                appendSystemLog(message);
                stateChanged = true;
            } else if (!assignedDoctor.empty() && assignedDoctor != staff) {
                const std::string message = "Review blocked for patient " + std::to_string(patientId) +
                                            ": assigned doctor is " + assignedDoctor;
                pushAlert(91, patientId, message, 2);
                logger_.append(message);
                appendSystemLog(message);
                stateChanged = true;
            } else {
                {
                    std::lock_guard<std::mutex> stateLock(stateMutex_);
                    awaitingClinicalReview_[patientId] = false;
                    doctorAssigned_[patientId] = false;
                    doctorAssignedAt_.erase(patientId);
                    if (!assignedDoctorByPatient_[patientId].empty()) {
                        activePatientByDoctor_.erase(assignedDoctorByPatient_[patientId]);
                    }
                    assignedDoctorByPatient_[patientId] = "";
                    stabilizedUntil_[patientId] = std::chrono::system_clock::now() + std::chrono::seconds(60);
                    latestSummaries_[patientId] = "stable after check";
                    latestRiskScores_[patientId] = 20;
                    latestSnapshots_[patientId] = VitalSnapshot{82, 97, 118, 16, 36, 0};
                }

                const std::string message = staff + " completed review for patient " +
                                            std::to_string(patientId) + ": " + note;
                pushAlert(55, patientId, message, 1);
                logger_.append(message);
                appendSystemLog(message);

                const std::string stableMessage = "Patient " + std::to_string(patientId) +
                                                  " is stable after check by " + staff;
                pushAlert(45, patientId, stableMessage, 1);
                logger_.append(stableMessage);
                appendSystemLog(stableMessage);
                stateChanged = true;
            }
        } else {
            if (kDoctors.count(staff) == 0) {
                const std::string message = "Assignment blocked for patient " + std::to_string(patientId) +
                                            ": unknown doctor " + staff;
                pushAlert(90, patientId, message, 2);
                logger_.append(message);
                appendSystemLog(message);
                stateChanged = true;
                continue;
            }

            bool clash = false;
            int clashPatient = 0;
            {
                std::lock_guard<std::mutex> stateLock(stateMutex_);
                auto activeIt = activePatientByDoctor_.find(staff);
                if (activeIt != activePatientByDoctor_.end() && activeIt->second != patientId) {
                    clash = true;
                    clashPatient = activeIt->second;
                } else {
                    doctorAssigned_[patientId] = true;
                    doctorAssignedAt_[patientId] = std::chrono::system_clock::now();
                    assignedDoctorByPatient_[patientId] = staff;
                    activePatientByDoctor_[staff] = patientId;
                    awaitingClinicalReview_[patientId] = false;
                    stabilizedUntil_[patientId] = std::chrono::system_clock::now() + std::chrono::seconds(60);
                    latestRiskScores_[patientId] = 20;
                    latestSummaries_[patientId] = "stable after doctor assigned";
                    latestSnapshots_[patientId] = VitalSnapshot{82, 97, 118, 16, 36, 0};
                }
            }

            if (clash) {
                const std::string message = "Assignment blocked: " + staff +
                                            " is already assigned to patient " + std::to_string(clashPatient);
                pushAlert(93, patientId, message, 2);
                logger_.append(message);
                appendSystemLog(message);
                stateChanged = true;
                continue;
            }

            const std::string message = staff + " assigned to attend patient " +
                                        std::to_string(patientId) + ": " + note;
            const std::string stableMessage = "Patient " + std::to_string(patientId) +
                                              " set to normal after doctor assigned";
            pushAlert(70, patientId, message, 1);
            pushAlert(50, patientId, stableMessage, 1);
            logger_.append(message);
            logger_.append(stableMessage);
            appendSystemLog(message);
            appendSystemLog(stableMessage);
            stateChanged = true;
        }
    }

    doctorQueueProcessedLines_ = 0;
    if (stateChanged) {
        writeStateSnapshot();
    }
}

std::string ICUManager::escapeJson(const std::string& value) const {
    std::string escaped;
    escaped.reserve(value.size());

    for (const char ch : value) {
        if (ch == '"') {
            escaped += "\\\"";
        } else if (ch == '\\') {
            escaped += "\\\\";
        } else if (ch == '\n') {
            escaped += "\\n";
        } else if (ch == '\r') {
            escaped += "\\r";
        } else if (ch == '\t') {
            escaped += "\\t";
        } else {
            escaped += ch;
        }
    }

    return escaped;
}

void ICUManager::writeStateSnapshot() {
    std::lock_guard<std::mutex> stateLock(stateMutex_);

    std::ostringstream out;
    out << "{\n";
    out << "  \"generatedAt\": " << std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count() << ",\n";

    out << "  \"patients\": [\n";
    bool firstPatient = true;
    for (const auto& pair : patientNames_) {
        const int patientId = pair.first;
        if (latestSnapshots_.find(patientId) == latestSnapshots_.end()) {
            continue;
        }

        const VitalSnapshot& snap = latestSnapshots_.at(patientId);
        if (!firstPatient) {
            out << ",\n";
        }
        firstPatient = false;

        out << "    {\"id\": " << patientId
            << ", \"name\": \"" << escapeJson(pair.second) << "\""
            << ", \"vitals\": {\"heartRate\": " << snap.heartRate
            << ", \"oxygen\": " << snap.oxygen
            << ", \"bp\": " << snap.bloodPressure
            << ", \"rr\": " << snap.respiratoryRate
            << ", \"temp\": " << snap.temperatureC << "}"
            << ", \"riskScore\": " << latestRiskScores_[patientId]
            << ", \"awaitingReview\": " << (awaitingClinicalReview_[patientId] ? "true" : "false")
            << ", \"summary\": \"" << escapeJson(latestSummaries_[patientId]) << "\""
            << "}";
    }
    out << "\n  ],\n";

    out << "  \"alerts\": [\n";
    for (std::size_t i = 0; i < recentAlerts_.size(); ++i) {
        const Alert& alert = recentAlerts_[i];
        if (i > 0) {
            out << ",\n";
        }

        out << "    {\"patientId\": " << alert.patientId
            << ", \"priority\": " << alert.priority
            << ", \"escalation\": " << alert.escalationLevel
            << ", \"message\": \"" << escapeJson(alert.message) << "\""
            << ", \"timestamp\": " << std::chrono::duration_cast<std::chrono::seconds>(
                alert.createdAt.time_since_epoch()).count()
            << "}";
    }
    out << "\n  ],\n";

    out << "  \"logs\": [\n";
    for (std::size_t i = 0; i < recentLogs_.size(); ++i) {
        if (i > 0) {
            out << ",\n";
        }
        out << "    \"" << escapeJson(recentLogs_[i]) << "\"";
    }
    out << "\n  ]\n";
    out << "}\n";

    const std::string tempStatePath = stateFilePath_ + ".tmp";
    std::ofstream stateOut(tempStatePath, std::ios::trunc);
    if (!stateOut.is_open()) {
        return;
    }

    stateOut << out.str();
    stateOut.flush();
    stateOut.close();

    try {
        std::filesystem::rename(tempStatePath, stateFilePath_);
    } catch (...) {
        // Fallback for platforms where rename over an existing file may fail.
        std::filesystem::remove(stateFilePath_);
        std::filesystem::rename(tempStatePath, stateFilePath_);
    }
}
