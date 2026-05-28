#ifndef EXCEPTIONS_H
#define EXCEPTIONS_H

#include <stdexcept>
#include <string>

class ICUException : public std::runtime_error {
public:
    explicit ICUException(const std::string& message)
        : std::runtime_error(message) {}
};

class InvalidDataException : public ICUException {
public:
    explicit InvalidDataException(const std::string& message)
        : ICUException(message) {}
};

class ICUFullException : public ICUException {
public:
    explicit ICUFullException(const std::string& message)
        : ICUException(message) {}
};

class DeviceFailureException : public ICUException {
public:
    explicit DeviceFailureException(const std::string& message)
        : ICUException(message) {}
};

#endif
