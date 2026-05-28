#ifndef LOGGER_H
#define LOGGER_H

#include <fstream>
#include <mutex>
#include <string>

class Logger {
public:
    explicit Logger(const std::string& filePath);
    ~Logger();

    void append(const std::string& line);

private:
    std::ofstream file_;
    std::mutex mutex_;
};

#endif
