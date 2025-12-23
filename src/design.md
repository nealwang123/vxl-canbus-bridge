# Design Document / 设计文档

## Overview / 概述

This document describes the design for implementing a CAN bridge between ZLGCAN FD devices and Vector virtual CAN channels. The bridge enables bidirectional frame forwarding: frames received from Vector virtual channels via vxlapi are transmitted through ZLGCAN FD devices to physical CAN buses, and frames received from ZLGCAN FD devices are transmitted to Vector virtual channels via vxlapi.

本文档描述了在ZLGCAN FD设备和Vector虚拟CAN通道之间实现CAN桥接的设计。桥接器实现双向帧转发：通过vxlapi从Vector虚拟通道接收的帧通过ZLGCAN FD设备传输到物理CAN总线，从ZLGCAN FD设备接收的帧通过vxlapi传输到Vector虚拟通道。

## Architecture / 架构

### High-Level Architecture / 高级架构

```mermaid
graph TB
    subgraph "Application Layer / 应用层"
        APP[CAN Applications / CAN应用程序]
    end
    
    subgraph "Bridge Layer / 桥接层"
        BC[BridgeController / 桥接控制器]
        CB[CanBridge / CAN桥接器]
    end
    
    subgraph "Service Layer / 服务层"
        VS[VxlService / VXL服务]
        ZS[ZlgcanService / ZLGCAN服务]
    end
    
    subgraph "Driver Layer / 驱动层"
        VD[Driver / VXL驱动]
        ZD[ZlgcanDriver / ZLGCAN驱动]
    end
    
    subgraph "Hardware Layer / 硬件层"
        VH[Vector Virtual Channels / Vector虚拟通道]
        ZH[ZLGCAN FD Hardware / ZLGCAN FD硬件]
    end
    
    APP --> BC
    BC --> CB
    CB --> VS
    CB --> ZS
    VS --> VD
    ZS --> ZD
    VD --> VH
    ZD --> ZH
    
    VH -.->|Physical CAN Bus / 物理CAN总线| ZH
```

### Component Relationships / 组件关系

The bridge architecture maintains the existing VXL infrastructure while adding ZLGCAN support and bridging logic:

桥接架构在保持现有VXL基础设施的同时添加ZLGCAN支持和桥接逻辑：

1. **Existing Components Unchanged / 现有组件保持不变**
   - Driver, VxlService, VxlQtBridge remain fully functional
   - Driver、VxlService、VxlQtBridge保持完全功能

2. **New ZLGCAN Components / 新的ZLGCAN组件**
   - ZlgcanDriver: Mirrors Driver interface for ZLGCAN hardware
   - ZlgcanService: Mirrors VxlService interface for ZLGCAN devices
   - ZlgcanDriver：为ZLGCAN硬件镜像Driver接口
   - ZlgcanService：为ZLGCAN设备镜像VxlService接口

3. **Bridge Components / 桥接组件**
   - CanBridge: Core bridging logic for frame routing
   - BridgeController: Enhanced AppController managing both services
   - CanBridge：用于帧路由的核心桥接逻辑
   - BridgeController：管理两个服务的增强型AppController

## Components and Interfaces / 组件和接口

### ZlgcanDriver Class / ZlgcanDriver类

The ZlgcanDriver provides low-level ZLGCAN API access with the same interface patterns as the existing Driver class.

ZlgcanDriver提供底层ZLGCAN API访问，具有与现有Driver类相同的接口模式。

```cpp
class ZlgcanDriver {
public:
    // Lifecycle management / 生命周期管理
    bool init(unsigned int baudRate = 500000, const QString &appName = QString("zlgcan_bridge"));
    void finalize();
    
    // Channel management / 通道管理
    const std::vector<UINT>& channels() const { return m_channels; }
    bool enableNotification();
    
    // Frame transmission / 帧传输
    ZCAN_RET_STATUS transmitAsync(unsigned int canId, const unsigned char *data, 
                                 unsigned int dataLen, bool isFd, UINT channelIndex);
    
    // Frame reception / 帧接收
    ZCAN_RET_STATUS pollReceive(ZCAN_Receive_Data *pReceive, UINT len, int waitTime = 0);
    ZCAN_RET_STATUS pollReceiveFD(ZCAN_ReceiveFD_Data *pReceive, UINT len, int waitTime = 0);
    
    // Configuration / 配置
    bool canFdEnabled() const { return m_canFdEnabled; }
    void setCanFdEnabled(bool enabled) { m_canFdEnabled = enabled; }
    
    // Error recovery / 错误恢复
    bool recoverIfDeviceError(ZCAN_RET_STATUS status);
    
    // Batching configuration / 批处理配置
    void setTxBatchParams(size_t batchSize, unsigned int flushMs);

private:
    DEVICE_HANDLE m_deviceHandle;
    std::vector<CHANNEL_HANDLE> m_channelHandles;
    std::vector<UINT> m_channels;
    bool m_canFdEnabled;
    bool m_initialized;
    
    // Async transmission infrastructure / 异步传输基础设施
    std::thread m_txThread;
    std::mutex m_txMutex;
    std::condition_variable m_txCv;
    std::deque<TxMessage> m_txQueue;
    std::atomic<bool> m_txRunning;
    size_t m_txBatchSize;
    unsigned int m_txFlushMs;
};
```

### ZlgcanService Class / ZlgcanService类

The ZlgcanService provides high-level ZLGCAN device management with Qt integration, mirroring VxlService functionality.

ZlgcanService提供高级ZLGCAN设备管理和Qt集成，镜像VxlService功能。

```cpp
class ZlgcanService : public QObject {
    Q_OBJECT
public:
    explicit ZlgcanService(QObject *parent = nullptr);
    ~ZlgcanService();
    
    // Service lifecycle / 服务生命周期
    bool init();
    void finalize();
    bool enableNotification();
    
    // Channel access / 通道访问
    const std::vector<UINT>& channels() const { return m_driver.channels(); }
    QVector<quint64> channelsQ() const;
    
    // Configuration / 配置
    void setTxBatchParams(size_t batchSize, unsigned int flushMs);
    bool canFdEnabled() const { return m_driver.canFdEnabled(); }
    
    // Frame transmission / 帧传输
    ZCAN_RET_STATUS transmitAsync(unsigned int canId, const unsigned char *data, 
                                 unsigned int dataLen, bool isFd, UINT channelIndex);

signals:
    void zlgcanFrameReceived(const SimpleCanFrame &frame, quint64 channelIndex);
    void bridgeError(const QString &what);
    
    // Compatibility signals / 兼容性信号
    void frameReceived(const SimpleCanFrame &frame, quint64 channelIndex);
    void adapterError(const QString &what);

public slots:
    void sendFrame(const SimpleCanFrame &frame, quint64 channelIndex);

private slots:
    void handleReceiveTimer();

private:
    ZlgcanDriver m_driver;
    QTimer *m_receiveTimer;
    
    // Frame conversion helpers / 帧转换辅助函数
    SimpleCanFrame convertFromZlgcan(const ZCAN_Receive_Data &zlgFrame);
    SimpleCanFrame convertFromZlgcanFD(const ZCAN_ReceiveFD_Data &zlgFrame);
    ZCAN_Transmit_Data convertToZlgcan(const SimpleCanFrame &frame);
    ZCAN_TransmitFD_Data convertToZlgcanFD(const SimpleCanFrame &frame);
};
```

### CanBridge Class / CanBridge类

The CanBridge implements the core bridging logic, routing frames between Vector virtual channels and ZLGCAN physical channels.

CanBridge实现核心桥接逻辑，在Vector虚拟通道和ZLGCAN物理通道之间路由帧。

```cpp
class CanBridge : public QObject {
    Q_OBJECT
public:
    explicit CanBridge(VxlService *vxlService, ZlgcanService *zlgcanService, QObject *parent = nullptr);
    ~CanBridge();
    
    // Bridge configuration / 桥接配置
    struct ChannelMapping {
        quint64 vxlChannel;
        quint64 zlgcanChannel;
        bool bidirectional;
        QString name;
    };
    
    void addChannelMapping(const ChannelMapping &mapping);
    void removeChannelMapping(quint64 vxlChannel, quint64 zlgcanChannel);
    void clearChannelMappings();
    
    // Bridge control / 桥接控制
    void startBridging();
    void stopBridging();
    bool isBridging() const { return m_bridging; }
    
    // Statistics / 统计信息
    struct BridgeStats {
        quint64 vxlToZlgcanFrames;
        quint64 zlgcanToVxlFrames;
        quint64 conversionErrors;
        quint64 transmissionErrors;
    };
    BridgeStats getStatistics() const;
    void resetStatistics();

signals:
    void bridgeError(const QString &error);
    void frameForwarded(const QString &direction, const SimpleCanFrame &frame, 
                       quint64 sourceChannel, quint64 targetChannel);

private slots:
    void onVxlFrameReceived(const SimpleCanFrame &frame, quint64 channelIndex);
    void onZlgcanFrameReceived(const SimpleCanFrame &frame, quint64 channelIndex);

private:
    VxlService *m_vxlService;
    ZlgcanService *m_zlgcanService;
    QVector<ChannelMapping> m_channelMappings;
    bool m_bridging;
    BridgeStats m_stats;
    mutable QMutex m_statsMutex;
    
    // Helper functions / 辅助函数
    QVector<quint64> findTargetChannels(quint64 sourceChannel, bool vxlToZlgcan) const;
    void forwardFrame(const SimpleCanFrame &frame, quint64 sourceChannel, 
                     const QVector<quint64> &targetChannels, bool vxlToZlgcan);
};
```

### BridgeController Class / BridgeController类

The BridgeController extends AppController to manage both VXL and ZLGCAN services with bridging functionality.

BridgeController扩展AppController以管理VXL和ZLGCAN服务以及桥接功能。

```cpp
class BridgeController : public QObject {
    Q_OBJECT
public:
    explicit BridgeController(QObject *parent = nullptr);
    ~BridgeController();
    
    // Initialization / 初始化
    bool init(bool selftest, size_t vxlBatchSize = 64, unsigned int vxlFlushMs = 2,
              size_t zlgcanBatchSize = 64, unsigned int zlgcanFlushMs = 2);
    void start();
    
    // Service access / 服务访问
    VxlService* vxlService() const { return m_vxlService; }
    ZlgcanService* zlgcanService() const { return m_zlgcanService; }
    CanBridge* canBridge() const { return m_canBridge; }
    
    // Configuration / 配置
    bool loadBridgeConfiguration(const QString &configFile);
    bool saveBridgeConfiguration(const QString &configFile);

signals:
    void quitRequested();

private slots:
    void onVxlBridgeError(const QString &what);
    void onZlgcanBridgeError(const QString &what);
    void onBridgeError(const QString &what);

private:
    VxlService *m_vxlService;
    ZlgcanService *m_zlgcanService;
    CanBridge *m_canBridge;
    bool m_selftest;
};
```

## Data Models / 数据模型

### Frame Conversion / 帧转换

The bridge uses SimpleCanFrame as the unified frame representation for conversion between Vector and ZLGCAN formats.

桥接器使用SimpleCanFrame作为统一的帧表示，用于Vector和ZLGCAN格式之间的转换。

#### Vector to ZLGCAN Conversion / Vector到ZLGCAN转换

```cpp
// Convert SimpleCanFrame to ZLGCAN format
ZCAN_Transmit_Data convertToZlgcan(const SimpleCanFrame &frame) {
    ZCAN_Transmit_Data zlgFrame;
    memset(&zlgFrame, 0, sizeof(zlgFrame));
    
    // Set CAN ID with flags
    zlgFrame.frame.can_id = frame.id;
    if (frame.extended) {
        zlgFrame.frame.can_id |= CAN_EFF_FLAG;
    }
    
    // Set data length
    zlgFrame.frame.can_dlc = frame.dlc;
    
    // Copy data
    int copyLen = std::min(frame.data.size(), CAN_MAX_DLEN);
    memcpy(zlgFrame.frame.data, frame.data.constData(), copyLen);
    
    // Set transmission type
    zlgFrame.transmit_type = 0; // Normal transmission
    
    return zlgFrame;
}

ZCAN_TransmitFD_Data convertToZlgcanFD(const SimpleCanFrame &frame) {
    ZCAN_TransmitFD_Data zlgFrame;
    memset(&zlgFrame, 0, sizeof(zlgFrame));
    
    // Set CAN ID with flags
    zlgFrame.frame.can_id = frame.id;
    if (frame.extended) {
        zlgFrame.frame.can_id |= CAN_EFF_FLAG;
    }
    
    // Set data length
    zlgFrame.frame.len = frame.data.size();
    
    // Set CAN-FD flags
    if (frame.fd) {
        zlgFrame.frame.flags |= CANFD_BRS; // Bit rate switch
    }
    
    // Copy data
    int copyLen = std::min(frame.data.size(), CANFD_MAX_DLEN);
    memcpy(zlgFrame.frame.data, frame.data.constData(), copyLen);
    
    // Set transmission type
    zlgFrame.transmit_type = 0; // Normal transmission
    
    return zlgFrame;
}
```

#### ZLGCAN to Vector Conversion / ZLGCAN到Vector转换

```cpp
// Convert ZLGCAN format to SimpleCanFrame
SimpleCanFrame convertFromZlgcan(const ZCAN_Receive_Data &zlgFrame) {
    SimpleCanFrame frame;
    
    // Extract CAN ID and flags
    frame.id = GET_ID(zlgFrame.frame.can_id);
    frame.extended = IS_EFF(zlgFrame.frame.can_id);
    frame.fd = false;
    frame.dlc = zlgFrame.frame.can_dlc;
    
    // Copy data
    int dataLen = std::min((int)zlgFrame.frame.can_dlc, CAN_MAX_DLEN);
    frame.data = QByteArray((const char*)zlgFrame.frame.data, dataLen);
    
    return frame;
}

SimpleCanFrame convertFromZlgcanFD(const ZCAN_ReceiveFD_Data &zlgFrame) {
    SimpleCanFrame frame;
    
    // Extract CAN ID and flags
    frame.id = GET_ID(zlgFrame.frame.can_id);
    frame.extended = IS_EFF(zlgFrame.frame.can_id);
    frame.fd = true;
    frame.dlc = zlgFrame.frame.len;
    
    // Copy data
    int dataLen = std::min((int)zlgFrame.frame.len, CANFD_MAX_DLEN);
    frame.data = QByteArray((const char*)zlgFrame.frame.data, dataLen);
    
    return frame;
}
```

### Channel Mapping Configuration / 通道映射配置

The bridge supports flexible channel mapping configuration through JSON files:

桥接器通过JSON文件支持灵活的通道映射配置：

```json
{
    "bridge_config": {
        "version": "1.0",
        "mappings": [
            {
                "name": "Primary Bridge",
                "vxl_channel": 1,
                "zlgcan_channel": 0,
                "bidirectional": true,
                "enabled": true
            },
            {
                "name": "Secondary Bridge", 
                "vxl_channel": 2,
                "zlgcan_channel": 1,
                "bidirectional": true,
                "enabled": false
            }
        ],
        "settings": {
            "auto_start_bridging": true,
            "log_frame_details": false,
            "max_frame_rate": 10000
        }
    }
}
```
## Correctness Properties / 正确性属性

*A property is a characteristic or behavior that should hold true across all valid executions of a system—essentially, a formal statement about what the system should do. Properties serve as the bridge between human-readable specifications and machine-verifiable correctness guarantees.*

*属性是在系统的所有有效执行中都应该成立的特征或行为——本质上是关于系统应该做什么的正式声明。属性是人类可读规范和机器可验证正确性保证之间的桥梁。*

### Property 1: ZLGCAN Device Initialization and Management / ZLGCAN设备初始化和管理

*For any* ZLGCAN FD device configuration, when the ZlgcanDriver initializes, it should successfully open the device, enumerate all available CAN channels, configure CAN/CAN-FD modes based on hardware capabilities, and properly close all handles during shutdown.

*对于任何* ZLGCAN FD设备配置，当ZlgcanDriver初始化时，它应该成功打开设备，枚举所有可用的CAN通道，根据硬件能力配置CAN/CAN-FD模式，并在关闭时正确关闭所有句柄。

**Validates: Requirements 1.1, 1.2, 1.3, 1.5**

### Property 2: VXL Service Compatibility Preservation / VXL服务兼容性保持

*For any* existing VXL functionality (frame transmission, reception, CAN-FD support, batching), the behavior should remain identical to the current system when the bridge is implemented, ensuring that existing applications continue to work unchanged.

*对于任何* 现有的VXL功能（帧传输、接收、CAN-FD支持、批处理），当实现桥接器时，行为应与当前系统保持相同，确保现有应用程序继续正常工作。

**Validates: Requirements 2.1, 2.2, 2.3, 2.4, 2.5**

### Property 3: Bidirectional Frame Bridging / 双向帧桥接

*For any* CAN/CAN-FD frame with valid properties (ID, data, flags), when transmitted on either a Vector virtual channel or ZLGCAN physical channel, it should be correctly forwarded to the corresponding mapped channel in the opposite direction while preserving all frame properties including CAN-FD attributes.

*对于任何* 具有有效属性（ID、数据、标志）的CAN/CAN-FD帧，当在Vector虚拟通道或ZLGCAN物理通道上传输时，它应该被正确转发到相反方向的相应映射通道，同时保留所有帧属性包括CAN-FD属性。

**Validates: Requirements 3.1, 3.2, 3.3, 3.4**

### Property 4: Frame Format Conversion Round-Trip / 帧格式转换往返

*For any* valid CAN/CAN-FD frame, converting from Vector format to ZLGCAN format and back should produce an equivalent frame, and converting from ZLGCAN format to Vector format and back should produce an equivalent frame, preserving all essential properties including timestamps, IDs, and data.

*对于任何* 有效的CAN/CAN-FD帧，从Vector格式转换为ZLGCAN格式再转换回来应该产生等效的帧，从ZLGCAN格式转换为Vector格式再转换回来应该产生等效的帧，保留所有基本属性包括时间戳、ID和数据。

**Validates: Requirements 4.1, 4.2, 4.3, 4.5**

### Property 5: Channel Mapping Configuration / 通道映射配置

*For any* valid channel mapping configuration (one-to-one, one-to-many, many-to-one), frames should be routed correctly according to the configuration, and invalid configurations should be rejected with appropriate validation errors.

*对于任何* 有效的通道映射配置（一对一、一对多、多对一），帧应该根据配置正确路由，无效配置应该被拒绝并返回适当的验证错误。

**Validates: Requirements 5.2, 5.3, 5.4, 3.5**

### Property 6: Performance and Frame Ordering / 性能和帧顺序

*For any* sequence of CAN frames transmitted at supported frame rates (up to 10,000 fps), the system should maintain frame ordering during bridging and forward frames with acceptable latency (under 1ms under normal load).

*对于任何* 以支持的帧率（高达10,000 fps）传输的CAN帧序列，系统应该在桥接过程中保持帧顺序，并以可接受的延迟转发帧（正常负载下低于1ms）。

**Validates: Requirements 6.1, 6.2, 6.3**

### Property 7: Error Handling and Recovery / 错误处理和恢复

*For any* error condition (device disconnection, frame conversion failure, channel unavailability), the system should detect the error, log detailed information, attempt appropriate recovery actions, and continue operating other functional channels without interruption.

*对于任何* 错误条件（设备断开连接、帧转换失败、通道不可用），系统应该检测错误，记录详细信息，尝试适当的恢复操作，并继续操作其他功能通道而不中断。

**Validates: Requirements 7.1, 7.2, 7.4, 7.5, 4.4**

### Property 8: Application Integration Transparency / 应用程序集成透明性

*For any* existing CAN application using Vector virtual channels, the application should continue to work identically with automatic bridging to physical CAN, receiving frames from physical networks and having its transmitted frames automatically forwarded to physical CAN without any code changes.

*对于任何* 使用Vector虚拟通道的现有CAN应用程序，应用程序应该继续以相同方式工作，自动桥接到物理CAN，从物理网络接收帧，并将其传输的帧自动转发到物理CAN，无需任何代码更改。

**Validates: Requirements 8.1, 8.2, 8.3, 8.4, 8.5**

## Error Handling / 错误处理

### ZLGCAN Error Code Mapping / ZLGCAN错误代码映射

The system maps ZLGCAN error codes to descriptive error messages for better diagnostics:

系统将ZLGCAN错误代码映射到描述性错误消息以便更好地诊断：

```cpp
QString ZlgcanDriver::getErrorString(ZCAN_RET_STATUS status) {
    switch (status) {
        case STATUS_OK:
            return "Success / 成功";
        case STATUS_ERR:
            return "General error / 一般错误";
        case STATUS_ONLINE:
            return "Device online / 设备在线";
        case STATUS_OFFLINE:
            return "Device offline / 设备离线";
        case STATUS_UNSUPPORTED:
            return "Operation not supported / 操作不支持";
        case STATUS_BUFFER_TOO_SMALL:
            return "Buffer too small / 缓冲区太小";
        default:
            return QString("Unknown error code: %1 / 未知错误代码: %1").arg(status);
    }
}
```

### Device Recovery Strategy / 设备恢复策略

The ZlgcanDriver implements automatic recovery similar to the existing Driver class:

ZlgcanDriver实现类似于现有Driver类的自动恢复：

```cpp
bool ZlgcanDriver::recoverIfDeviceError(ZCAN_RET_STATUS status) {
    if (status == STATUS_OFFLINE || status == STATUS_ERR) {
        qWarning() << "ZLGCAN device error detected, attempting recovery...";
        
        // Close current connections
        finalize();
        
        // Wait before retry
        QThread::msleep(1000);
        
        // Attempt reinitialization
        bool recovered = init();
        if (recovered) {
            qInfo() << "ZLGCAN device recovery successful";
        } else {
            qCritical() << "ZLGCAN device recovery failed";
        }
        return recovered;
    }
    return false;
}
```

### Bridge Error Handling / 桥接错误处理

The CanBridge implements comprehensive error handling for frame conversion and transmission failures:

CanBridge为帧转换和传输失败实现全面的错误处理：

```cpp
void CanBridge::forwardFrame(const SimpleCanFrame &frame, quint64 sourceChannel, 
                           const QVector<quint64> &targetChannels, bool vxlToZlgcan) {
    for (quint64 targetChannel : targetChannels) {
        try {
            if (vxlToZlgcan) {
                // Convert and send to ZLGCAN
                ZCAN_RET_STATUS status = m_zlgcanService->transmitAsync(
                    frame.id, (const unsigned char*)frame.data.constData(), 
                    frame.data.size(), frame.fd, targetChannel);
                
                if (status != STATUS_OK) {
                    m_stats.transmissionErrors++;
                    emit bridgeError(QString("ZLGCAN transmission failed: %1")
                                   .arg(ZlgcanDriver::getErrorString(status)));
                    continue;
                }
            } else {
                // Convert and send to VXL
                XLstatus status = m_vxlService->transmitAsync(
                    frame.id, (const unsigned char*)frame.data.constData(),
                    frame.data.size(), frame.fd, targetChannel);
                
                if (status != XL_SUCCESS) {
                    m_stats.transmissionErrors++;
                    emit bridgeError(QString("VXL transmission failed: %1").arg(status));
                    continue;
                }
            }
            
            // Update statistics
            if (vxlToZlgcan) {
                m_stats.vxlToZlgcanFrames++;
            } else {
                m_stats.zlgcanToVxlFrames++;
            }
            
            emit frameForwarded(vxlToZlgcan ? "VXL->ZLGCAN" : "ZLGCAN->VXL", 
                              frame, sourceChannel, targetChannel);
                              
        } catch (const std::exception &e) {
            m_stats.conversionErrors++;
            emit bridgeError(QString("Frame forwarding exception: %1").arg(e.what()));
        }
    }
}
```

## Testing Strategy / 测试策略

### Dual Testing Approach / 双重测试方法

The system uses both unit testing and property-based testing for comprehensive coverage:

系统使用单元测试和基于属性的测试来实现全面覆盖：

- **Unit Tests / 单元测试**: Verify specific examples, edge cases, and error conditions
  验证特定示例、边缘情况和错误条件
- **Property Tests / 属性测试**: Verify universal properties across all inputs using fast-check library
  使用fast-check库验证所有输入的通用属性

### Property-Based Testing Configuration / 基于属性的测试配置

Each property test runs a minimum of 100 iterations and is tagged with references to design properties:

每个属性测试运行至少100次迭代，并标记有对设计属性的引用：

```cpp
// Example property test for frame conversion
TEST_CASE("Frame Conversion Round-Trip Property") {
    // **Feature: zlgcan-bridge, Property 4: Frame Format Conversion Round-Trip**
    
    fc::check(fc::property([](const ArbitraryCanFrame& frame) {
        // Convert Vector -> ZLGCAN -> Vector
        auto zlgcanFrame = convertToZlgcan(frame.toSimpleCanFrame());
        auto reconverted = convertFromZlgcan(zlgcanFrame);
        
        // Verify round-trip preservation
        return frame.toSimpleCanFrame().isEquivalent(reconverted);
    }), fc::make_arbitrary<ArbitraryCanFrame>(), 100);
}
```

### Unit Testing Focus Areas / 单元测试重点领域

Unit tests focus on:
单元测试重点关注：

1. **Configuration Loading / 配置加载**: Test specific configuration file formats
   测试特定的配置文件格式
2. **Error Conditions / 错误条件**: Test specific error scenarios and recovery
   测试特定的错误场景和恢复
3. **Integration Points / 集成点**: Test interactions between components
   测试组件之间的交互
4. **Edge Cases / 边缘情况**: Test boundary conditions and special cases
   测试边界条件和特殊情况

### Test Data Generation / 测试数据生成

Property tests use smart generators that create realistic CAN frame data:

属性测试使用智能生成器创建真实的CAN帧数据：

```cpp
class ArbitraryCanFrame {
public:
    static fc::arbitrary<ArbitraryCanFrame> arbitrary() {
        return fc::gen::construct<ArbitraryCanFrame>(
            fc::gen::inRange(0u, 0x1FFFFFFFu),  // CAN ID
            fc::gen::container<QByteArray>(fc::gen::inRange(0, 64), fc::gen::inRange(0, 255)), // Data
            fc::gen::boolean(),  // Extended ID
            fc::gen::boolean(),  // CAN-FD
            fc::gen::inRange(0, 15)  // DLC
        );
    }
    
    SimpleCanFrame toSimpleCanFrame() const {
        SimpleCanFrame frame;
        frame.id = m_id;
        frame.data = m_data;
        frame.extended = m_extended;
        frame.fd = m_canFd;
        frame.dlc = m_dlc;
        return frame;
    }

private:
    unsigned int m_id;
    QByteArray m_data;
    bool m_extended;
    bool m_canFd;
    unsigned int m_dlc;
};
```