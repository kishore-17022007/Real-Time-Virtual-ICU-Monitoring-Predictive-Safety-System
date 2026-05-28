#include "Logger.h"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>

Logger::Logger(const std::string& filePath) {
    file_.open(filePath, std::ios::app);
    if (!file_.is_open()) {
        throw std::runtime_error("Failed to open log file: " + filePath);
    }
}

Logger::~Logger() {
    if (file_.is_open()) {
        file_.close();
    }
}

void Logger::append(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = std::chrono::system_clock::now();
    const auto nowTime = std::chrono::system_clock::to_time_t(now);

    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &nowTime);
#else
    local = *std::localtime(&nowTime);
#endif

    std::ostringstream stamp;
    stamp << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
    file_ << "[" << stamp.str() << "] " << line << "\n";
    file_.flush();
}
