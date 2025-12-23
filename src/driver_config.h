#pragma once

#include <string>
#include <cstddef>

// Forward declaration to avoid including vxlapi.h here
typedef unsigned int XLstatus;

// Driver configuration structure
struct DriverConfig {
    // Communication parameters
    unsigned int baudRate = 500000;
    std::string appName = "xlCANdemo_qt6";
    
    // CAN-FD settings
    bool enableCanFd = true;          // Enable CAN-FD if hardware supports it
    bool canFdModeNoIso = false;      // Use Bosch (NO-ISO) mode if supported
    
    // Transmission batching
    size_t txBatchSize = 32;          // Number of messages to batch before sending
    unsigned int txFlushMs = 5;       // Maximum time to wait before flushing batch
    
    // Queue sizes
    unsigned int rxQueueSize = 4096;          // Classic CAN queue size
    unsigned int rxQueueSizeFd = 16384;       // CAN-FD queue size
    
    // Port configuration
    bool autoActivateChannels = true; // Automatically activate all channels
    bool resetClockOnActivate = true; // Reset clock when activating channels
    
    // Error recovery
    bool enableAutoRecovery = true;   // Automatically recover from invalid handle errors
    
    // Validation
    bool validate() const {
        if (baudRate == 0) return false;
        if (appName.empty()) return false;
        if (txBatchSize == 0) return false;
        if (rxQueueSize == 0 || rxQueueSizeFd == 0) return false;
        return true;
    }
    
    // Default configuration for classic CAN
    static DriverConfig classicCan() {
        DriverConfig config;
        config.enableCanFd = false;
        config.baudRate = 500000;
        return config;
    }
    
    // Default configuration for CAN-FD
    static DriverConfig canFd() {
        DriverConfig config;
        config.enableCanFd = true;
        config.baudRate = 1000000;
        return config;
    }
    
    // Create configuration with specific baud rate
    static DriverConfig withBaudRate(unsigned int rate) {
        DriverConfig config;
        config.baudRate = rate;
        return config;
    }
    
    // Create configuration with specific application name
    static DriverConfig withAppName(const std::string& name) {
        DriverConfig config;
        config.appName = name;
        return config;
    }
};

// Error codes for driver operations
enum class DriverError {
    Success = 0,
    AlreadyInitialized,
    NotInitialized,
    DriverOpenFailed,
    DriverConfigFailed,
    DeviceConfigFailed,
    ChannelConfigFailed,
    PortCreationFailed,
    NoChannelsAvailable,
    PortFinalizationFailed,
    NotificationFailed,
    ChannelActivationFailed,
    InvalidConfiguration,
    InvalidHandle,
    TransmitQueueFull,
    HardwareNotSupported,
    PermissionDenied,
    UnknownError
};

// Helper function to convert XLstatus to DriverError
DriverError xlStatusToDriverError(XLstatus xlStatus);
