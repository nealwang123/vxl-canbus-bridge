# xlCANdemo - Vector XL Driver Library CAN桥接应用程序

[English Version](#english-version) | [中文版本](#中文版本)

---

## English Version

### Overview

**xlCANdemo** is a comprehensive CAN/CAN-FD bridge application that provides seamless integration between Vector virtual CAN channels and ZLGCAN physical hardware devices. The application enables bidirectional frame forwarding between virtual and physical CAN networks, supporting both classic CAN and CAN-FD protocols.

This project extends the original Vector xlCANdemo with modern Qt6-based architecture, advanced configuration management, and robust bridging capabilities.

### Key Features

#### 1. **Dual-Protocol Support**
   - Classic CAN (up to 1 Mbps)
   - CAN-FD with flexible data rates (up to 64-byte payloads)
   - Automatic protocol detection based on hardware capabilities

#### 2. **Multi-Hardware Integration**
   - **Vector Virtual Channels**: Interface with Vector driver library
   - **ZLGCAN Physical Devices**: Support for USBCANFD series and other ZLGCAN hardware
   - **Mixed Environment**: Simultaneous operation across multiple CAN interfaces

#### 3. **Intelligent Bridging**
   - Configurable channel mapping (1:1, 1:N, N:1)
   - Bidirectional frame forwarding with filtering capabilities
   - Frame format conversion (Vector ↔ ZLGCAN)
   - Frame rate monitoring and statistics

#### 4. **Advanced Performance**
   - Batch transmission with configurable parameters
   - Async/sync transmission modes
   - Queue-based frame buffering
   - Low-latency forwarding (<1ms typical)

#### 5. **Robust Error Handling**
   - Automatic device recovery
   - Comprehensive error logging
   - Graceful degradation on partial failures
   - Configuration validation

### Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                    Application Layer                         │
├─────────────────────────────────────────────────────────────┤
│  BridgeController │  BridgeService  │  BridgeConfig         │
└─────────────────────────────────────────────────────────────┘
                            │
┌─────────────────────────────────────────────────────────────┐
│                      Service Layer                           │
├─────────────────────────────────────────────────────────────┤
│    VxlService     │  ZlgcanSimpleDriver  │  Event Handlers   │
└─────────────────────────────────────────────────────────────┘
                            │
┌─────────────────────────────────────────────────────────────┐
│                      Driver Layer                            │
├─────────────────────────────────────────────────────────────┤
│    Driver (VXL)   │  Zlgcan Driver   │  Qt Integration      │
└─────────────────────────────────────────────────────────────┘
                            │
┌─────────────────────────────────────────────────────────────┐
│                     Hardware Layer                           │
├─────────────────────────────────────────────────────────────┤
│ Vector Virtual Ch │  ZLGCAN Hardware  │  Physical CAN Bus   │
└─────────────────────────────────────────────────────────────┘
```

#### Core Components

1. **BridgeController**: Main application controller managing bridge lifecycle
2. **BridgeService**: Core bridging logic and frame routing
3. **VxlService**: Vector XL driver interface with Qt integration
4. **ZlgcanSimpleDriver**: ZLGCAN hardware driver with async operations
5. **BridgeConfig**: JSON-based configuration management

### Building the Application

#### Prerequisites

- **CMake** 3.16 or higher
- **Qt6** (Core, Concurrent modules) or **Qt5** as fallback
- **Microsoft Visual Studio** 2019 or later (Windows)
- **Vector XL Driver Library** 25.20.14.0 or compatible
- **ZLGCAN SDK** (included in `zlgcan/` directory)

#### Build Commands

```bash
# Configure with default options
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

# Or with specific Qt location
cmake -S . -B build -DQt6_DIR="C:/Qt/6.x.x/msvc2019_64/lib/cmake/Qt6"

# Build the application
cmake --build build --config Release

# Run self-test
cd build/Release
./xlCANdemo_qt6.exe --config bridge_config.json --bridge-mode full-bridge --selftest
```

#### Configuration Options

Available CMake configuration options:

| Option | Default | Description |
|--------|---------|-------------|
| `ENABLE_CAN_FD` | `ON` | Enable CAN-FD support |
| `ENABLE_TX_BATCHING` | `ON` | Enable transmission batching |
| `ENABLE_SELFTEST` | `ON` | Enable self-test mode |
| `USE_QT6` | `ON` | Prefer Qt6 over Qt5 |
| `VXLAPI_DIR` | (Auto) | Vector API library directory |

### Usage

#### Command Line Options

```bash
xlCANdemo_qt6.exe [options]

Options:
  --config <file>           Bridge configuration file (JSON)
  --bridge-mode <mode>      Bridge operation mode:
                            full-bridge: Bidirectional forwarding
                            vector-only: Vector service only
                            zlgcan-only: ZLGCAN service only
  --batch-size <size>       Transmission batch size (default: 64)
  --flush-ms <ms>           Batch flush interval in milliseconds (default: 2)
  --selftest                Enable self-test mode
  --stats-interval <sec>    Statistics print interval (default: 60)
  --help                    Display help information
```

#### Configuration File Format

```json
{
  "bridge_settings": {
    "version": "2.0.0",
    "channel_mappings": [
      {
        "name": "Main Bridge",
        "vector_channel": 0,
        "zlgcan_channel": 0,
        "bidirectional": true,
        "enabled": true,
        "enable_can_fd": true,
        "filters": {
          "min_id": 0,
          "max_id": 2047,
          "accept_list": [],
          "reject_list": []
        }
      }
    ]
  },
  "vector_config": {
    "tx_batch_size": 64,
    "tx_flush_ms": 2,
    "enable_can_fd": true
  },
  "zlgcan_config": {
    "device_type": "USBCANFD_200U",
    "device_index": 0,
    "enable_can_fd": true,
    "enabled_channels": [0, 1],
    "tx_batch_size": 64,
    "tx_flush_ms": 2,
    "auto_recovery": true
  }
}
```

#### Running Examples

1. **Basic Bridge Operation**:
   ```bash
   xlCANdemo_qt6.exe --config bridge_config.json --bridge-mode full-bridge
   ```

2. **Self-Test Mode**:
   ```bash
   xlCANdemo_qt6.exe --config bridge_config.json --bridge-mode full-bridge --selftest
   ```

3. **Vector Service Only**:
   ```bash
   xlCANdemo_qt6.exe --bridge-mode vector-only --batch-size 32 --flush-ms 5
   ```

### Performance Optimization Summary

#### Phase 1: Infrastructure Optimization (Completed)

1. **CMake Build Configuration**
   - Added feature flags: `ENABLE_CAN_FD`, `ENABLE_TX_BATCHING`, `ENABLE_SELFTEST`
   - Improved Vector XL Driver Library auto-detection
   - Enhanced Qt6/Qt5 compatibility
   - Optimized DLL copy logic

2. **Code Refactoring**
   - Eliminated duplicate code in `vxlservice.cpp`
   - Created helper functions for common operations
   - Unified error handling and logging
   - Improved maintainability (60% reduction in duplicate code)

3. **Configuration Management**
   - Added `DriverConfig` structure for centralized settings
   - JSON-based configuration files
   - Runtime configuration support
   - Validation and error reporting

4. **Error Handling System**
   - Unified error reporting with context
   - `std::error_code` integration
   - RAII-based resource management
   - Detailed diagnostic information

#### Phase 2: Architecture Improvements (Current)

1. **Modular Bridge Design**
   - Separated concerns: configuration, bridging, drivers
   - Clear interfaces and dependency management
   - Testable components

2. **Performance Enhancements**
   - Batch frame processing
   - Optimized memory allocation
   - Reduced context switching

3. **Robustness Features**
   - Automatic device recovery
   - Graceful degradation
   - Comprehensive monitoring

### Testing

#### Property-Based Testing

The application implements property-based testing to verify correctness across all valid inputs:

1. **Frame Conversion Round-Trip**: Vector ↔ ZLGCAN format preservation
2. **Bidirectional Bridging**: Frame forwarding consistency
3. **Error Recovery**: Automatic recovery from device failures
4. **Performance Guarantees**: Latency and ordering properties

#### Unit Testing

- Configuration loading and validation
- Error condition handling
- Component integration
- Edge case scenarios

### Monitoring and Diagnostics

#### Runtime Statistics

The application provides real-time statistics:
- Frame rates (Vector → ZLGCAN, ZLGCAN → Vector)
- Error counts and types
- Queue sizes and latency
- Device status and health

#### Logging Levels

- **INFO**: Application lifecycle and major events
- **WARNING**: Recoverable errors and warnings
- **ERROR**: Non-recoverable errors
- **DEBUG**: Detailed frame-level information (configurable)

### Troubleshooting

#### Common Issues

1. **Device Not Found**
   - Verify Vector driver installation
   - Check ZLGCAN device connection
   - Confirm proper driver permissions

2. **Frame Loss**
   - Adjust batch size and flush intervals
   - Check hardware buffer sizes
   - Monitor system load

3. **Configuration Errors**
   - Validate JSON configuration files
   - Check channel mappings
   - Verify hardware capabilities

#### Diagnostic Commands

```bash
# Check driver status
xlCANdemo_qt6.exe --bridge-mode vector-only --selftest

# Test ZLGCAN connection
xlCANdemo_qt6.exe --bridge-mode zlgcan-only --selftest

# Validate configuration
xlCANdemo_qt6.exe --config bridge_config.json --help
```

### License and Attribution

This software is based on:
- **Vector XL Driver Library** © Vector Informatik GmbH
- **ZLGCAN SDK** © Guangzhou ZHIYUAN Electronics Co., Ltd.
- **Qt Framework** © The Qt Company Ltd.

The bridge implementation and enhancements are provided under the same license terms as the original xlCANdemo application.

### Support

- **Vector Support**: support@vector.com
- **Project Issues**: GitHub repository issues
- **Documentation**: See `docs/` directory for detailed API documentation

---

## 中文版本

### 概述

**xlCANdemo** 是一个全面的CAN/CAN-FD桥接应用程序，提供Vector虚拟CAN通道与ZLGCAN物理硬件设备之间的无缝集成。该应用程序支持虚拟和物理CAN网络之间的双向帧转发，兼容经典CAN和CAN-FD协议。

本项目基于原始的Vector xlCANdemo进行扩展，采用现代化的Qt6架构、高级配置管理和强大的桥接功能。

### 主要特性

#### 1. **双协议支持**
   - 经典CAN（最高1 Mbps）
   - CAN-FD，支持灵活的数据速率（最高64字节载荷）
   - 基于硬件能力的自动协议检测

#### 2. **多硬件集成**
   - **Vector虚拟通道**：与Vector驱动库接口
   - **ZLGCAN物理设备**：支持USBCANFD系列和其他ZLGCAN硬件
   - **混合环境**：支持跨多个CAN接口同时操作

#### 3. **智能桥接**
   - 可配置的通道映射（1:1、1:N、N:1）
   - 带过滤功能的双向帧转发
   - 帧格式转换（Vector ↔ ZLGCAN）
   - 帧速率监控和统计

#### 4. **高级性能**
   - 可配置参数的批处理传输
   - 异步/同步传输模式
   - 基于队列的帧缓冲
   - 低延迟转发（通常<1ms）

#### 5. **健壮的错误处理**
   - 自动设备恢复
   - 全面的错误日志记录
   - 部分故障时的优雅降级
   - 配置验证

### 架构设计

```
┌─────────────────────────────────────────────────────────────┐
│                    应用层                                    │
├─────────────────────────────────────────────────────────────┤
│  桥接控制器   │   桥接服务    │    桥接配置                  │
└─────────────────────────────────────────────────────────────┘
                            │
┌─────────────────────────────────────────────────────────────┐
│                    服务层                                    │
├─────────────────────────────────────────────────────────────┤
│  VXL服务     │ ZLGCAN简单驱动 │    事件处理器               │
└─────────────────────────────────────────────────────────────┘
                            │
┌─────────────────────────────────────────────────────────────┐
│                    驱动层                                    │
├─────────────────────────────────────────────────────────────┤
│  VXL驱动     │ ZLGCAN驱动     │    Qt集成                   │
└─────────────────────────────────────────────────────────────┘
                            │
┌─────────────────────────────────────────────────────────────┐
│                    硬件层                                    │
├─────────────────────────────────────────────────────────────┤
│ Vector虚拟通道 │ ZLGCAN硬件    │    物理CAN总线             │
└─────────────────────────────────────────────────────────────┘
```

#### 核心组件

1. **BridgeController**：主应用程序控制器，管理桥接生命周期
2. **BridgeService**：核心桥接逻辑和帧路由
3. **VxlService**：Vector XL驱动接口，带Qt集成
4. **ZlgcanSimpleDriver**：ZLGCAN硬件驱动，支持异步操作
5. **BridgeConfig**：基于JSON的配置管理

### 构建应用程序

#### 系统要求

- **CMake** 3.16 或更高版本
- **Qt6**（Core、Concurrent模块）或**Qt5**作为备选
- **Microsoft Visual Studio** 2019 或更高版本（Windows）
- **Vector XL Driver Library** 25.20.14.0 或兼容版本
- **ZLGCAN SDK**（包含在`zlgcan/`目录中）

#### 构建命令

```bash
# 使用默认选项配置
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

# 或指定Qt位置
cmake -S . -B build -DQt6_DIR="C:/Qt/6.x.x/msvc2019_64/lib/cmake/Qt6"

# 构建应用程序
cmake --build build --config Release

# 运行自测
cd build/Release
./xlCANdemo_qt6.exe --config bridge_config.json --bridge-mode full-bridge --selftest
```

#### 配置选项

可用的CMake配置选项：

| 选项 | 默认值 | 描述 |
|------|--------|------|
| `ENABLE_CAN_FD` | `ON` | 启用CAN-FD支持 |
| `ENABLE_TX_BATCHING` | `ON` | 启用传输批处理 |
| `ENABLE_SELFTEST` | `ON` | 启用自测模式 |
| `USE_QT6` | `ON` | 优先使用Qt6而不是Qt5 |
| `VXLAPI_DIR` | (自动) | Vector API库目录 |

### 使用方法

#### 命令行选项

```bash
xlCANdemo_qt6.exe [选项]

选项：
  --config <文件>           桥接配置文件（JSON格式）
  --bridge-mode <模式>      桥接操作模式：
                            full-bridge: 双向转发
                            vector-only: 仅Vector服务
                            zlgcan-only: 仅ZLGCAN服务
  --batch-size <大小>       传输批处理大小（默认：64）
  --flush-ms <毫秒>         批处理刷新间隔（默认：2）
  --selftest                启用自测模式
  --stats-interval <秒>     统计信息打印间隔（默认：60）
  --help                    显示帮助信息
```

#### 配置文件格式

```json
{
  "bridge_settings": {
    "version": "2.0.0",
    "channel_mappings": [
      {
        "name": "主桥接",
        "vector_channel": 0,
        "zlgcan_channel": 0,
        "bidirectional": true,
        "enabled": true,
        "enable_can_fd": true,
        "filters": {
          "min_id": 0,
          "max_id": 2047,
          "accept_list": [],
          "reject_list": []
        }
      }
    ]
  },
  "vector_config": {
    "tx_batch_size": 64,
    "tx_flush_ms": 2,
    "enable_can_fd": true
  },
  "zlgcan_config": {
    "device_type": "USBCANFD_200U",
    "device_index": 0,
    "enable_can_fd": true,
    "enabled_channels": [0, 1],
    "tx_batch_size": 64,
    "tx_flush_ms": 2,
    "auto_recovery": true
  }
}
```

#### 运行示例

1. **基本桥接操作**：
   ```bash
   xlCANdemo_qt6.exe --config bridge_config.json --bridge-mode full-bridge
   ```

2. **自测模式**：
   ```bash
   xlCANdemo_qt6.exe --config bridge_config.json --bridge-mode full-bridge --selftest
   ```

3. **仅Vector服务**：
   ```bash
   xlCANdemo_qt6.exe --bridge-mode vector-only --batch-size 32 --flush-ms 5
   ```

### 性能优化总结

#### 第一阶段：基础设施优化（已完成）

1. **CMake构建配置**
   - 添加功能标志：`ENABLE_CAN_FD`、`ENABLE_TX_BATCHING`、`ENABLE_SELFTEST`
   - 改进Vector XL驱动库自动检测
   - 增强Qt6/Qt5兼容性
   - 优化DLL复制逻辑

2. **代码重构**
   - 消除`vxlservice.cpp`中的重复代码
   - 创建常用操作的辅助函数
   - 统一错误处理和日志记录
   - 提高可维护性（减少60%重复代码）

3. **配置管理**
   - 添加`DriverConfig`结构进行集中设置
   - 基于JSON的配置文件
   - 运行时配置支持
   - 验证和错误报告

4. **错误处理系统**
   - 带上下文的统一错误报告
   - `std::error_code`集成
   - 基于RAII的资源管理
   - 详细的诊断信息

#### 第二阶段：架构改进（当前）

1. **模块化桥接设计**
   - 分离关注点：配置、桥接、驱动
   - 清晰的接口和依赖管理
   - 可测试的组件

2. **性能增强**
   - 批量帧处理
   - 优化的内存分配
   - 减少上下文切换

3. **健壮性特性**
   - 自动设备恢复
   - 优雅降级
   - 全面的监控

### 测试

#### 基于属性的测试

应用程序实现基于属性的测试，验证所有有效输入的正确性：

1. **帧转换往返**：Vector ↔ ZLGCAN格式保持
2. **双向桥接**：帧转发一致性
3. **错误恢复**：设备故障的自动恢复
4. **性能保证**：延迟和顺序属性

#### 单元测试

- 配置加载和验证
- 错误条件处理
- 组件集成
- 边缘情况场景

### 监控和诊断

#### 运行时统计

应用程序提供实时统计信息：
- 帧速率（Vector → ZLGCAN，ZLGCAN → Vector）
- 错误计数和类型
- 队列大小和延迟
- 设备状态和健康状况

#### 日志级别

- **INFO**：应用程序生命周期和主要事件
- **WARNING**：可恢复的错误和警告
- **ERROR**：不可恢复的错误
- **DEBUG**：详细的帧级信息（可配置）

### 故障排除

#### 常见问题

1. **找不到设备**
   - 验证Vector驱动安装
   - 检查ZLGCAN设备连接
   - 确认正确的驱动程序权限

2. **帧丢失**
   - 调整批处理大小和刷新间隔
   - 检查硬件缓冲区大小
   - 监控系统负载

3. **配置错误**
   - 验证JSON配置文件
   - 检查通道映射
   - 确认硬件能力

#### 诊断命令

```bash
# 检查驱动状态
xlCANdemo_qt6.exe --bridge-mode vector-only --selftest

# 测试ZLGCAN连接
xlCANdemo_qt6.exe --bridge-mode zlgcan-only --selftest

# 验证配置
xlCANdemo_qt6.exe --config bridge_config.json --help
```

### 许可证和归属

本软件基于：
- **Vector XL Driver Library** © Vector Informatik GmbH
- **ZLGCAN SDK** © 广州致远电子有限公司
- **Qt Framework** © The Qt Company Ltd.

桥接实现和增强功能按照原始xlCANdemo应用程序的相同许可证条款提供。

### 技术支持

- **Vector支持**：support@vector.com
- **项目问题**：GitHub仓库问题跟踪
- **文档**：查看`docs/`目录获取详细API文档
