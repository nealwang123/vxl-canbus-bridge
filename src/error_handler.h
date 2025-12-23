#pragma once

#include <string>
#include <functional>
#include <system_error>
#include "driver_config.h"

// Error categories for CAN driver operations
class DriverErrorCategory : public std::error_category {
public:
    static const std::error_category& instance() {
        static DriverErrorCategory category;
        return category;
    }

    const char* name() const noexcept override {
        return "driver";
    }

    std::string message(int ev) const override {
        switch (static_cast<DriverError>(ev)) {
            case DriverError::Success:
                return "Success";
            case DriverError::AlreadyInitialized:
                return "Driver already initialized";
            case DriverError::NotInitialized:
                return "Driver not initialized";
            case DriverError::DriverOpenFailed:
                return "Failed to open driver";
            case DriverError::DriverConfigFailed:
                return "Failed to configure driver";
            case DriverError::DeviceConfigFailed:
                return "Failed to get device configuration";
            case DriverError::ChannelConfigFailed:
                return "Failed to get channel configuration";
            case DriverError::PortCreationFailed:
                return "Failed to create port";
            case DriverError::NoChannelsAvailable:
                return "No CAN channels available";
            case DriverError::PortFinalizationFailed:
                return "Failed to finalize port";
            case DriverError::NotificationFailed:
                return "Failed to enable notifications";
            case DriverError::ChannelActivationFailed:
                return "Failed to activate channels";
            case DriverError::InvalidConfiguration:
                return "Invalid configuration";
            case DriverError::InvalidHandle:
                return "Invalid driver handle";
            case DriverError::TransmitQueueFull:
                return "Transmit queue is full";
            case DriverError::HardwareNotSupported:
                return "Hardware not supported";
            case DriverError::PermissionDenied:
                return "Permission denied";
            case DriverError::UnknownError:
            default:
                return "Unknown error";
        }
    }
};

// Helper to create std::error_code from DriverError
inline std::error_code make_error_code(DriverError e) {
    return std::error_code(static_cast<int>(e), DriverErrorCategory::instance());
}

// Register DriverError with std::error_code system
namespace std {
    template<>
    struct is_error_code_enum<DriverError> : true_type {};
}

// Error result wrapper with context information
struct ErrorResult {
    std::error_code errorCode;
    std::string context;
    int line = 0;
    std::string file;
    
    ErrorResult() = default;
    
    ErrorResult(DriverError err, std::string ctx = "", int ln = 0, std::string f = "")
        : errorCode(make_error_code(err))
        , context(std::move(ctx))
        , line(ln)
        , file(std::move(f)) {}
        
    ErrorResult(std::error_code ec, std::string ctx = "", int ln = 0, std::string f = "")
        : errorCode(ec)
        , context(std::move(ctx))
        , line(ln)
        , file(std::move(f)) {}
    
    explicit operator bool() const {
        return static_cast<bool>(errorCode);
    }
    
    bool success() const {
        return !errorCode;
    }
    
    bool failed() const {
        return static_cast<bool>(errorCode);
    }
    
    std::string toString() const {
        if (success()) {
            return "Success";
        }
        
        std::string result = errorCode.message();
        if (!context.empty()) {
            result += " [" + context + "]";
        }
        if (!file.empty()) {
            result += " at " + file;
            if (line > 0) {
                result += ":" + std::to_string(line);
            }
        }
        return result;
    }
};

// Success result
inline ErrorResult Success() {
    return ErrorResult();
}

// Error logging and reporting
class ErrorReporter {
public:
    using LogCallback = std::function<void(const std::string&, bool)>;
    
    static ErrorReporter& instance() {
        static ErrorReporter reporter;
        return reporter;
    }
    
    void setLogCallback(LogCallback callback) {
        m_logCallback = std::move(callback);
    }
    
    void logError(const ErrorResult& error, bool isWarning = false) {
        if (m_logCallback) {
            m_logCallback(error.toString(), isWarning);
        }
    }
    
    void logError(const std::string& message, bool isWarning = false) {
        if (m_logCallback) {
            m_logCallback(message, isWarning);
        }
    }
    
private:
    ErrorReporter() = default;
    LogCallback m_logCallback;
};

// Helper macro for creating errors with context
#define DRIVER_ERROR(err, ctx) ErrorResult(err, ctx, __LINE__, __FILE__)
#define DRIVER_ERROR_CODE(ec, ctx) ErrorResult(ec, ctx, __LINE__, __FILE__)

// Helper macro for logging
#define LOG_ERROR(err) ErrorReporter::instance().logError(err, false)
#define LOG_WARNING(err) ErrorReporter::instance().logError(err, true)
