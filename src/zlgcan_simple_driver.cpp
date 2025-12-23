#include "zlgcan_simple_driver.h"

#include <QDebug>
#include <QThread>
#include <chrono>
#include <cstring>
#include <algorithm>

// 包含 zlgcan 头文件
#include "../zlgcan/zlgcan_x64/zlgcan.h"

// 辅助函数：将错误码转换为字符串
static QString zlgcanErrorToString(UINT error_code) {
    switch (error_code) {
        case STATUS_OK: return "成功";
        case STATUS_ERR: return "一般错误";
        case STATUS_ONLINE: return "设备在线";
        case STATUS_OFFLINE: return "设备离线";
        case STATUS_UNSUPPORTED: return "操作不支持";
        case STATUS_BUFFER_TOO_SMALL: return "缓冲区太小";
        default: return QString("未知错误代码: %1").arg(error_code);
    }
}

// 辅助函数：获取设备类型名称
static QString deviceTypeToString(UINT device_type) {
    switch (device_type) {
        case ZCAN_USBCANFD_200U: return "USBCANFD_200U";
        case ZCAN_USBCANFD_100U: return "USBCANFD_100U";
        case ZCAN_USBCANFD_400U: return "USBCANFD_400U";
        case ZCAN_USBCANFD_800U: return "USBCANFD_800U";
        case ZCAN_PCIE_CANFD_100U: return "PCIE_CANFD_100U";
        case ZCAN_PCIE_CANFD_200U: return "PCIE_CANFD_200U";
        case ZCAN_PCIE_CANFD_400U: return "PCIE_CANFD_400U";
        case ZCAN_USBCAN1: return "USBCAN1";
        case ZCAN_USBCAN2: return "USBCAN2";
        case ZCAN_USBCAN_2E_U: return "USBCAN_2E_U";
        case ZCAN_USBCAN_4E_U: return "USBCAN_4E_U";
        case ZCAN_USBCAN_8E_U: return "USBCAN_8E_U";
        default: return QString("未知设备类型: %1").arg(device_type);
    }
}

ZlgcanSimpleDriver::ZlgcanSimpleDriver(QObject* parent)
    : QObject(parent)
    , m_initialized(false)
    , m_can_fd_enabled(false) {
    // 注册跨线程信号槽使用的元类型
    qRegisterMetaType<ZlgcanSimpleDriver::ReceivedFrame>("ZlgcanSimpleDriver::ReceivedFrame");
    qDebug() << "ZlgcanSimpleDriver 创建";
}

ZlgcanSimpleDriver::~ZlgcanSimpleDriver() {
    shutdown();
    qDebug() << "ZlgcanSimpleDriver 销毁";
}

bool ZlgcanSimpleDriver::initialize(const Config& config) {
    if (m_initialized) {
        m_last_error = "驱动已经初始化";
        qWarning() << m_last_error;
        return false;
    }
    
    if (!config.validate()) {
        m_last_error = "配置无效";
        qWarning() << m_last_error;
        return false;
    }
    
    m_config = config;
    m_can_fd_enabled = config.enable_can_fd;
    
    qInfo() << "初始化 ZLGCAN 驱动，设备类型:" << deviceTypeToString(config.device_type)
            << "CAN-FD:" << (config.enable_can_fd ? "启用" : "禁用");
    
    // 打开设备
    if (!openDevice()) {
        m_last_error = "打开设备失败: " + m_last_error;
        qCritical() << m_last_error;
        return false;
    }
    
    // 初始化通道
    if (!initializeChannels()) {
        m_last_error = "初始化通道失败: " + m_last_error;
        qCritical() << m_last_error;
        closeDevice();
        return false;
    }
    
    // 启动接收线程
    if (!startReceiveThread()) {
        m_last_error = "启动接收线程失败";
        qCritical() << m_last_error;
        closeDevice();
        return false;
    }
    
    // 启动发送线程
    if (!m_transmit_running.load()) {
        m_transmit_running.store(true);
        m_transmit_thread = std::make_unique<std::thread>(&ZlgcanSimpleDriver::transmitThreadFunc, this);
    }
    
    m_initialized = true;
    m_last_error.clear();
    
    qInfo() << "ZLGCAN 驱动初始化成功，通道数:" << m_channels.size()
            << "设备信息:" << m_device_info;
    
    return true;
}

bool ZlgcanSimpleDriver::reconfigure(const Config& config) {
    if (!m_initialized) {
        return initialize(config);
    }
    
    qInfo() << "重新配置 ZLGCAN 驱动";
    
    // 停止线程
    stopReceiveThread();
    if (m_transmit_running.load()) {
        m_transmit_running.store(false);
        m_tx_cv.notify_all();
        if (m_transmit_thread && m_transmit_thread->joinable()) {
            m_transmit_thread->join();
        }
        m_transmit_thread.reset();
    }
    
    // 关闭设备
    closeDevice();
    
    // 应用新配置
    m_config = config;
    m_can_fd_enabled = config.enable_can_fd;
    
    // 重新初始化
    return initialize(config);
}

void ZlgcanSimpleDriver::shutdown() {
    if (!m_initialized) {
        return;
    }
    
    qInfo() << "关闭 ZLGCAN 驱动";
    
    // 停止线程
    stopReceiveThread();
    
    if (m_transmit_running.load()) {
        m_transmit_running.store(false);
        m_tx_cv.notify_all();
        if (m_transmit_thread && m_transmit_thread->joinable()) {
            m_transmit_thread->join();
        }
        m_transmit_thread.reset();
    }
    
    // 关闭设备
    closeDevice();
    
    // 清理状态
    m_initialized = false;
    m_can_fd_enabled = false;
    m_channels.clear();
    m_channel_handles.clear();
    m_device_info.clear();
    
    {
        std::lock_guard<std::mutex> lock(m_tx_mutex);
        m_tx_queue.clear();
    }
    
    {
        std::lock_guard<std::mutex> lock(m_receive_mutex);
        m_receive_buffer.clear();
    }
    
    qInfo() << "ZLGCAN 驱动已关闭";
}

bool ZlgcanSimpleDriver::isDeviceOnline() const {
    if (!m_initialized || !m_device_handle) {
        return false;
    }
    
    UINT status = ZCAN_IsDeviceOnLine(m_device_handle);
    return status == STATUS_ONLINE;
}

bool ZlgcanSimpleDriver::transmit(UINT channel, UINT can_id, const unsigned char* data, 
                                 UINT data_len, bool is_fd) {
    if (!m_initialized) {
        m_last_error = "驱动未初始化";
        return false;
    }
    
    // 检查通道是否有效
    bool channel_valid = false;
    CHANNEL_HANDLE channel_handle = nullptr;
    for (size_t i = 0; i < m_channels.size(); ++i) {
        if (m_channels[i] == channel) {
            channel_valid = true;
            channel_handle = m_channel_handles[i];
            break;
        }
    }
    
    if (!channel_valid || !channel_handle) {
        m_last_error = QString("无效的通道: %1").arg(channel);
        return false;
    }
    
    // 数据长度检查
    UINT max_len = is_fd ? 64 : 8;
    if (data_len > max_len) {
        m_last_error = QString("数据长度超出限制: %1 > %2").arg(data_len).arg(max_len);
        return false;
    }
    
    if (is_fd && !m_can_fd_enabled) {
        m_last_error = "CAN-FD 未启用";
        return false;
    }
    
    UINT result = STATUS_ERR;
    
    if (is_fd) {
        // 发送 CAN-FD 帧
        ZCAN_TransmitFD_Data fd_data;
        memset(&fd_data, 0, sizeof(fd_data));
        fd_data.frame.can_id = can_id;
        fd_data.frame.len = static_cast<BYTE>(data_len);
        fd_data.frame.flags = CANFD_BRS; // 启用比特率切换
        
        if (data && data_len > 0) {
            memcpy(fd_data.frame.data, data, data_len);
        }
        
        fd_data.transmit_type = 0; // 正常传输
        result = ZCAN_TransmitFD(channel_handle, &fd_data, 1);
    } else {
        // 发送经典 CAN 帧
        ZCAN_Transmit_Data can_data;
        memset(&can_data, 0, sizeof(can_data));
        can_data.frame.can_id = can_id;
        can_data.frame.can_dlc = static_cast<BYTE>(std::min(data_len, 8u));
        
        if (data && data_len > 0) {
            memcpy(can_data.frame.data, data, std::min(data_len, 8u));
        }
        
        can_data.transmit_type = 0; // 正常传输
        result = ZCAN_Transmit(channel_handle, &can_data, 1);
    }
    
    if (result == 1) { // ZCAN_Transmit/TransmitFD 返回发送的帧数
        m_tx_frame_count++;
        return true;
    } else {
        m_tx_error_count++;
        m_last_error = QString("发送失败: %1").arg(zlgcanErrorToString(result));
        
        // 尝试错误恢复
        if (m_config.auto_recovery) {
            handleDeviceError();
        }
        
        return false;
    }
}

bool ZlgcanSimpleDriver::transmitAsync(UINT channel, UINT can_id, const unsigned char* data,
                                     UINT data_len, bool is_fd) {
    if (!m_initialized) {
        m_last_error = "驱动未初始化";
        return false;
    }
    
    // 数据长度检查
    UINT max_len = is_fd ? 64 : 8;
    if (data_len > max_len) {
        m_last_error = QString("数据长度超出限制: %1 > %2").arg(data_len).arg(max_len);
        return false;
    }
    
    if (is_fd && !m_can_fd_enabled) {
        m_last_error = "CAN-FD 未启用";
        return false;
    }
    
    TxItem item;
    item.channel = channel;
    item.can_id = can_id;
    item.is_fd = is_fd;
    item.data_len = std::min(data_len, max_len);
    item.timestamp = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    if (data && item.data_len > 0) {
        memcpy(item.data, data, item.data_len);
    } else {
        memset(item.data, 0, sizeof(item.data));
    }
    
    {
        std::lock_guard<std::mutex> lock(m_tx_mutex);
        m_tx_queue.push_back(item);
        
        // 发出队列状态信号
        emit transmitQueueStatus(m_tx_queue.size());
    }
    
    m_tx_cv.notify_one();
    return true;
}

int ZlgcanSimpleDriver::receive(ReceivedFrame* frames, UINT max_frames) {
    if (!m_initialized || !frames || max_frames == 0) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(m_receive_mutex);
    
    if (m_receive_buffer.empty()) {
        return 0;
    }
    
    // 从缓冲区复制帧
    UINT copy_count = std::min(static_cast<UINT>(m_receive_buffer.size()), max_frames);
    for (UINT i = 0; i < copy_count; ++i) {
        frames[i] = m_receive_buffer[i];
    }
    
    // 移除已复制的帧
    m_receive_buffer.erase(m_receive_buffer.begin(), m_receive_buffer.begin() + copy_count);
    
    return static_cast<int>(copy_count);
}

void ZlgcanSimpleDriver::clearTransmitQueue() {
    std::lock_guard<std::mutex> lock(m_tx_mutex);
    m_tx_queue.clear();
    emit transmitQueueStatus(0);
}

void ZlgcanSimpleDriver::clearReceiveBuffer() {
    std::lock_guard<std::mutex> lock(m_receive_mutex);
    m_receive_buffer.clear();
}

bool ZlgcanSimpleDriver::openDevice() {
    if (m_device_handle) {
        qDebug() << "ZLGCAN设备已经打开";
        return true;
    }
    
    qInfo() << "打开 ZLGCAN 设备:" << deviceTypeToString(m_config.device_type);
    
    // 尝试打开设备
    m_device_handle = ZCAN_OpenDevice(m_config.device_type, m_config.device_index, 0);
    
    if (m_device_handle == INVALID_DEVICE_HANDLE || !m_device_handle) {
        m_last_error = "无法打开设备，请检查设备连接";
        qCritical() << m_last_error;
        return false;
    }
    
    // 获取设备信息
    ZCAN_DEVICE_INFO device_info;
    memset(&device_info, 0, sizeof(device_info));
    UINT result = ZCAN_GetDeviceInf(m_device_handle, &device_info);
    
    if (result != STATUS_OK) {
        m_last_error = QString("获取设备信息失败: %1").arg(zlgcanErrorToString(result));
        qWarning() << m_last_error;
        
        // 仍然继续，设备可能不支持 GetDeviceInf
        m_device_info = QString("设备类型: %1 (无法获取详细信息)")
                           .arg(deviceTypeToString(m_config.device_type));
    } else {
        m_device_info = QString("硬件版本: 0x%1, 固件版本: 0x%2, 通道数: %3, 序列号: %4")
                           .arg(device_info.hw_Version, 0, 16)
                           .arg(device_info.fw_Version, 0, 16)
                           .arg(device_info.can_Num)
                           .arg(QString::fromLocal8Bit(reinterpret_cast<const char*>(device_info.str_Serial_Num)));
        
        qInfo() << "设备信息:" << m_device_info;
    }
    
    return true;
}

bool ZlgcanSimpleDriver::closeDevice() {
    if (!m_device_handle) {
        return true;
    }
    
    qDebug() << "关闭 ZLGCAN 设备";
    
    // 重置所有通道
    for (CHANNEL_HANDLE handle : m_channel_handles) {
        if (handle != INVALID_CHANNEL_HANDLE) {
            ZCAN_ResetCAN(handle);
        }
    }
    
    // 关闭设备
    UINT result = ZCAN_CloseDevice(m_device_handle);
    
    if (result != STATUS_OK) {
        qWarning() << "关闭设备时出错:" << zlgcanErrorToString(result);
    }
    
    m_device_handle = nullptr;
    m_channel_handles.clear();
    m_channels.clear();
    
    return true;
}

bool ZlgcanSimpleDriver::initializeChannels() {
    if (!m_device_handle) {
        m_last_error = "设备未打开";
        return false;
    }
    
    // 获取设备信息以确定通道数
    ZCAN_DEVICE_INFO device_info;
    memset(&device_info, 0, sizeof(device_info));
    UINT result = ZCAN_GetDeviceInf(m_device_handle, &device_info);
    
    if (result != STATUS_OK) {
        // 如果无法获取设备信息，假设有2个通道（常见配置）
        device_info.can_Num = 2;
        qWarning() << "无法获取设备信息，假设通道数为 2";
    }
    
    qInfo() << "设备通道数:" << device_info.can_Num;
    
    // 确定要初始化的通道
    std::vector<UINT> channels_to_init;
    if (m_config.enabled_channels.empty()) {
        // 启用所有通道
        for (BYTE i = 0; i < device_info.can_Num; ++i) {
            channels_to_init.push_back(i);
        }
    } else {
        // 只启用配置中指定的通道
        for (UINT ch : m_config.enabled_channels) {
            if (ch < static_cast<UINT>(device_info.can_Num)) {
                channels_to_init.push_back(ch);
            } else {
                qWarning() << "通道" << ch << "超出设备范围，忽略";
            }
        }
    }
    
    if (channels_to_init.empty()) {
        m_last_error = "没有有效的通道可以初始化";
        return false;
    }
    
    // 初始化每个通道
    for (UINT channel_index : channels_to_init) {
        ZCAN_CHANNEL_INIT_CONFIG config;
        memset(&config, 0, sizeof(config));
        
        if (m_can_fd_enabled) {
            // CAN-FD 配置
            config.can_type = TYPE_CANFD;
            config.canfd.acc_code = 0;           // 接受所有帧
            config.canfd.acc_mask = 0xFFFFFFFF;  // 接受所有帧
            config.canfd.abit_timing = 0x00050C03; // 1Mbps 仲裁
            config.canfd.dbit_timing = 0x00050C01; // 2Mbps 数据
            config.canfd.brp = 1;
            config.canfd.filter = 0;             // 不过滤
            config.canfd.mode = 0;               // 正常模式
            config.canfd.pad = 0;
            config.canfd.reserved = 0;
        } else {
            // 经典 CAN 配置
            config.can_type = TYPE_CAN;
            config.can.acc_code = 0;           // 接受所有帧
            config.can.acc_mask = 0xFFFFFFFF;  // 接受所有帧
            config.can.reserved = 0;
            config.can.filter = 0;             // 不过滤
            
            // 根据波特率设置 timing0 和 timing1
            // 这里使用 500kbps 的默认配置
            config.can.timing0 = 0x01;  // 1Mbps: 0x00, 500kbps: 0x01
            config.can.timing1 = 0x1C;  // 1Mbps: 0x14, 500kbps: 0x1C
            config.can.mode = 0;        // 正常模式
        }
        
        CHANNEL_HANDLE channel_handle = ZCAN_InitCAN(m_device_handle, channel_index, &config);
        
        if (channel_handle == INVALID_CHANNEL_HANDLE || !channel_handle) {
            qWarning() << "初始化通道" << channel_index << "失败";
            continue;
        }
        
        // 启动通道
        result = ZCAN_StartCAN(channel_handle);
        if (result != STATUS_OK) {
            qWarning() << "启动通道" << channel_index << "失败:" << zlgcanErrorToString(result);
            continue;
        }
        
        // 配置通道
        if (!configureChannel(channel_index, channel_handle)) {
            qWarning() << "配置通道" << channel_index << "失败";
            continue;
        }
        
        // 添加到列表
        m_channels.push_back(channel_index);
        m_channel_handles.push_back(channel_handle);
        
        qInfo() << "初始化通道" << channel_index << "成功";
    }
    
    if (m_channels.empty()) {
        m_last_error = "没有成功初始化的通道";
        return false;
    }
    
    return true;
}

bool ZlgcanSimpleDriver::configureChannel(UINT channel_index, CHANNEL_HANDLE channel_handle) {
    // 这里可以添加通道特定的配置
    // 例如：滤波器设置、错误处理配置等
    
    // 目前使用默认配置
    Q_UNUSED(channel_index);
    Q_UNUSED(channel_handle);
    return true;
}

bool ZlgcanSimpleDriver::startReceiveThread() {
    if (m_receive_running.load()) {
        return true;
    }
    
    m_receive_running.store(true);
    m_receive_thread = std::make_unique<std::thread>(&ZlgcanSimpleDriver::receiveThreadFunc, this);
    
    return true;
}

void ZlgcanSimpleDriver::stopReceiveThread() {
    if (!m_receive_running.load()) {
        return;
    }
    
    m_receive_running.store(false);
    if (m_receive_thread && m_receive_thread->joinable()) {
        m_receive_thread->join();
    }
    m_receive_thread.reset();
}

void ZlgcanSimpleDriver::receiveThreadFunc() {
    qDebug() << "ZLGCAN 接收线程启动";
    
    const int timeout_ms = m_config.receive_timeout_ms;
    const size_t buffer_size = m_config.receive_buffer_size;
    
    while (m_receive_running.load()) {
        // 检查设备是否在线
        if (!isDeviceOnline()) {
            if (m_config.auto_recovery) {
                handleDeviceError();
            }
            
            // 等待一段时间再重试
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
            continue;
        }
        
        // 遍历所有通道接收数据
        for (size_t i = 0; i < m_channels.size() && m_receive_running.load(); ++i) {
            UINT channel_index = m_channels[i];
            CHANNEL_HANDLE channel_handle = m_channel_handles[i];
            
            if (!channel_handle || channel_handle == INVALID_CHANNEL_HANDLE) {
                continue;
            }
            
            // 接收 CAN-FD 帧
            if (m_can_fd_enabled) {
                ZCAN_ReceiveFD_Data fd_frames[100];
                UINT received = ZCAN_ReceiveFD(channel_handle, fd_frames, 100, timeout_ms);
                
                for (UINT j = 0; j < received; ++j) {
                    ReceivedFrame frame;
                    frame.channel = channel_index;
                    frame.can_id = fd_frames[j].frame.can_id;
                    frame.is_fd = true;
                    frame.is_extended = (fd_frames[j].frame.can_id > 0x7FF);
                    frame.is_remote = false; // CAN-FD 没有远程帧
                    frame.is_error = false;
                    frame.dlc = fd_frames[j].frame.len;
                    frame.data_len = std::min(static_cast<UINT>(fd_frames[j].frame.len), 64u);
                    frame.timestamp = fd_frames[j].timestamp;
                    
                    memcpy(frame.data, fd_frames[j].frame.data, frame.data_len);
                    
                    // 添加到缓冲区
                    {
                        std::lock_guard<std::mutex> lock(m_receive_mutex);
                        if (m_receive_buffer.size() < buffer_size) {
                            m_receive_buffer.push_back(frame);
                        } else {
                            // 缓冲区满，丢弃最旧的帧
                            m_receive_buffer.erase(m_receive_buffer.begin());
                            m_receive_buffer.push_back(frame);
                            m_rx_error_count++;
                        }
                    }
                    
                    m_rx_frame_count++;
                    
                    // 发出信号
                    emit frameReceived(frame);
                    
                    // 定期发出统计信号
                    if (m_rx_frame_count % 100 == 0) {
                        emit receiveStatistics(m_rx_frame_count, m_rx_error_count);
                    }
                }
            }
            
            // 接收经典 CAN 帧
            if (!m_can_fd_enabled || m_receive_running.load()) {
                ZCAN_Receive_Data can_frames[100];
                UINT received = ZCAN_Receive(channel_handle, can_frames, 100, timeout_ms);
                
                for (UINT j = 0; j < received; ++j) {
                    ReceivedFrame frame;
                    frame.channel = channel_index;
                    frame.can_id = can_frames[j].frame.can_id;
                    frame.is_fd = false;
                    frame.is_extended = (can_frames[j].frame.can_id > 0x7FF);
                    frame.is_remote = (can_frames[j].frame.can_dlc & 0x10) != 0; // 远程帧标志
                    frame.is_error = false;
                    frame.dlc = can_frames[j].frame.can_dlc & 0x0F; // 低4位是DLC
                    frame.data_len = std::min(static_cast<UINT>(frame.dlc), 8u);
                    frame.timestamp = can_frames[j].timestamp;
                    
                    memcpy(frame.data, can_frames[j].frame.data, frame.data_len);
                    
                    // 添加到缓冲区
                    {
                        std::lock_guard<std::mutex> lock(m_receive_mutex);
                        if (m_receive_buffer.size() < buffer_size) {
                            m_receive_buffer.push_back(frame);
                        } else {
                            // 缓冲区满，丢弃最旧的帧
                            m_receive_buffer.erase(m_receive_buffer.begin());
                            m_receive_buffer.push_back(frame);
                            m_rx_error_count++;
                        }
                    }
                    
                    m_rx_frame_count++;
                    
                    // 发出信号
                    emit frameReceived(frame);
                    
                    // 定期发出统计信号
                    if (m_rx_frame_count % 100 == 0) {
                        emit receiveStatistics(m_rx_frame_count, m_rx_error_count);
                    }
                }
            }
        }
        
        // 短暂休眠以避免过度占用CPU
        if (m_receive_running.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    
    qDebug() << "ZLGCAN 接收线程结束";
}

void ZlgcanSimpleDriver::transmitThreadFunc() {
    qDebug() << "ZLGCAN 发送线程启动";
    
    while (m_transmit_running.load()) {
        std::vector<TxItem> batch;
        
        {
            std::unique_lock<std::mutex> lock(m_tx_mutex);
            
            // 等待队列中有数据或超时
            if (m_tx_queue.empty()) {
                m_tx_cv.wait_for(lock, std::chrono::milliseconds(m_config.tx_flush_ms));
            }
            
            // 获取一批数据
            size_t batch_size = std::min(m_tx_queue.size(), m_config.tx_batch_size);
            if (batch_size > 0) {
                batch.reserve(batch_size);
                for (size_t i = 0; i < batch_size; ++i) {
                    batch.push_back(std::move(m_tx_queue.front()));
                    m_tx_queue.erase(m_tx_queue.begin());
                }
                
                // 发出队列状态信号
                emit transmitQueueStatus(m_tx_queue.size());
            }
        }
        
        // 发送批量数据
        if (!batch.empty()) {
            for (const auto& item : batch) {
                if (!transmit(item.channel, item.can_id, item.data, item.data_len, item.is_fd)) {
                    qWarning() << "异步发送失败:" << m_last_error;
                }
            }
        }
        
        // 短暂休眠
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    
    // 发送队列中剩余的数据
    flushTransmitQueue();
    
    qDebug() << "ZLGCAN 发送线程结束";
}

bool ZlgcanSimpleDriver::flushTransmitQueue() {
    std::vector<TxItem> remaining;
    
    {
        std::lock_guard<std::mutex> lock(m_tx_mutex);
        remaining.swap(m_tx_queue);
        emit transmitQueueStatus(0);
    }
    
    if (remaining.empty()) {
        return true;
    }
    
    qInfo() << "刷新发送队列，剩余" << remaining.size() << "个帧";
    
    bool all_success = true;
    for (const auto& item : remaining) {
        if (!transmit(item.channel, item.can_id, item.data, item.data_len, item.is_fd)) {
            all_success = false;
            qWarning() << "刷新发送失败:" << m_last_error;
        }
    }
    
    return all_success;
}

void ZlgcanSimpleDriver::handleDeviceError() {
    if (m_recovery_in_progress.load()) {
        return; // 已经在恢复中
    }
    
    m_recovery_in_progress.store(true);
    m_recovery_attempts++;
    
    qWarning() << "处理设备错误，恢复尝试:" << m_recovery_attempts.load();
    
    // 停止接收线程
    stopReceiveThread();
    
    // 关闭设备
    closeDevice();
    
    // 等待一段时间
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    
    // 尝试重新打开设备
    bool recovered = openDevice();
    if (recovered) {
        // 重新初始化通道
        recovered = initializeChannels();
    }
    
    if (recovered) {
        // 重新启动接收线程
        startReceiveThread();
        
        qInfo() << "设备恢复成功";
        emit errorOccurred("设备恢复成功");
        emit deviceStatusChanged(true);
        
        m_recovery_attempts.store(0);
    } else {
        qCritical() << "设备恢复失败";
        emit errorOccurred("设备恢复失败");
        emit deviceStatusChanged(false);
        
        // 如果尝试次数太多，停止恢复
        if (m_recovery_attempts.load() >= 3) {
            qCritical() << "设备恢复失败次数过多，停止自动恢复";
            m_recovery_in_progress.store(false);
            return;
        }
    }
    
    m_recovery_in_progress.store(false);
}
