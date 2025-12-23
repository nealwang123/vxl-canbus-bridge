#pragma once

#include <QObject>
#include <QString>
#include <vector>
#include <memory>
#include <atomic>
#include <mutex>
#include <thread>

// 前向声明，避免直接包含 zlgcan.h 以减少依赖
typedef void* DEVICE_HANDLE;
typedef void* CHANNEL_HANDLE;
typedef unsigned int UINT;
typedef unsigned char BYTE;

class ZlgcanSimpleDriver : public QObject {
    Q_OBJECT
public:
    explicit ZlgcanSimpleDriver(QObject* parent = nullptr);
    ~ZlgcanSimpleDriver();
    
    // 驱动配置结构
    struct Config {
        // 设备类型，默认为 USBCANFD_200U
        UINT device_type = 41;  // ZCAN_USBCANFD_200U
        
        // 设备索引，同一类型设备的编号
        UINT device_index = 0;
        
        // 波特率（用于经典 CAN）
        UINT baud_rate = 500000;
        
        // 是否启用 CAN-FD
        bool enable_can_fd = true;
        
        // CAN-FD 仲裁域波特率
        UINT can_fd_arb_baud = 1000000;
        
        // CAN-FD 数据域波特率  
        UINT can_fd_data_baud = 2000000;
        
        // 是否启用自动错误恢复
        bool auto_recovery = true;
        
        // 发送批处理大小
        size_t tx_batch_size = 32;
        
        // 发送刷新时间（毫秒）
        unsigned int tx_flush_ms = 5;
        
        // 启用的通道列表，为空表示启用所有通道
        std::vector<UINT> enabled_channels;
        
        // 接收超时时间（毫秒）
        int receive_timeout_ms = 10;
        
        // 接收缓冲区大小
        size_t receive_buffer_size = 1000;
        
        // 验证配置是否有效
        bool validate() const {
            if (baud_rate == 0) return false;
            if (can_fd_arb_baud == 0) return false;
            if (can_fd_data_baud == 0) return false;
            if (tx_batch_size == 0) return false;
            if (receive_buffer_size == 0) return false;
            return true;
        }
    };
    
    // 接收到的 CAN 帧结构
    struct ReceivedFrame {
        UINT channel = 0;          // 通道索引
        UINT can_id = 0;           // CAN ID
        bool is_fd = false;        // 是否是 CAN-FD 帧
        bool is_extended = false;  // 是否是扩展帧
        bool is_remote = false;    // 是否是远程帧
        bool is_error = false;     // 是否是错误帧
        UINT dlc = 0;              // 数据长度代码
        unsigned char data[64];    // 数据
        UINT data_len = 0;         // 实际数据长度
        unsigned long long timestamp = 0;      // 时间戳（微秒）
        
        // 转换为十六进制字符串，便于调试
        QString toHexString() const {
            QString hexStr;
            hexStr = QString("CH%1 ID:%2 %3 %4 Len:%5 Data:")
                .arg(channel)
                .arg(can_id, 0, 16)
                .arg(is_fd ? "FD" : "CAN")
                .arg(is_extended ? "EXT" : "STD")
                .arg(data_len);
            
            for (UINT i = 0; i < data_len; ++i) {
                hexStr += QString(" %1").arg(data[i], 2, 16, QChar('0'));
            }
            return hexStr;
        }
    };
    
    // 初始化驱动
    bool initialize(const Config& config);
    
    // 重新配置驱动
    bool reconfigure(const Config& config);
    
    // 关闭驱动
    void shutdown();
    
    // 状态查询
    bool isInitialized() const { return m_initialized; }
    bool isDeviceOnline() const;
    const std::vector<UINT>& getChannels() const { return m_channels; }
    bool canFdEnabled() const { return m_can_fd_enabled; }
    QString getDeviceInfo() const { return m_device_info; }
    
    // 发送 CAN 帧（同步）
    bool transmit(UINT channel, UINT can_id, const unsigned char* data, 
                  UINT data_len, bool is_fd);
    
    // 发送 CAN 帧（异步，放入队列）
    bool transmitAsync(UINT channel, UINT can_id, const unsigned char* data,
                      UINT data_len, bool is_fd);
    
    // 接收 CAN 帧（轮询模式）
    // 返回接收到的帧数，最多接收 max_frames 帧
    int receive(ReceivedFrame* frames, UINT max_frames);
    
    // 错误信息
    QString getLastError() const { return m_last_error; }
    
    // 清空发送队列
    void clearTransmitQueue();
    
    // 清空接收缓冲区
    void clearReceiveBuffer();
    
signals:
    // 接收到 CAN 帧信号
    void frameReceived(const ReceivedFrame& frame);
    
    // 错误信号
    void errorOccurred(const QString& error);
    
    // 设备状态变化信号
    void deviceStatusChanged(bool online);
    
    // 发送队列状态信号
    void transmitQueueStatus(size_t queue_size);
    
    // 接收统计信号
    void receiveStatistics(UINT frame_count, UINT error_count);

private:
    // 内部方法
    bool openDevice();
    bool closeDevice();
    bool initializeChannels();
    bool configureChannel(UINT channel_index, CHANNEL_HANDLE handle);
    bool startReceiveThread();
    void stopReceiveThread();
    void receiveThreadFunc();
    void transmitThreadFunc();
    bool flushTransmitQueue();
    void handleDeviceError();
    
    // 配置
    Config m_config;
    
    // 设备句柄
    DEVICE_HANDLE m_device_handle = nullptr;
    std::vector<CHANNEL_HANDLE> m_channel_handles;
    std::vector<UINT> m_channels;
    
    // 状态信息
    bool m_initialized = false;
    bool m_can_fd_enabled = false;
    QString m_device_info;
    QString m_last_error;
    
    // 接收线程
    std::unique_ptr<std::thread> m_receive_thread;
    std::atomic<bool> m_receive_running{false};
    
    // 发送线程
    std::unique_ptr<std::thread> m_transmit_thread;
    std::atomic<bool> m_transmit_running{false};
    
    // 发送队列
    struct TxItem {
        UINT channel;
        UINT can_id;
        bool is_fd;
        unsigned char data[64];
        UINT data_len;
        unsigned long long timestamp; // 加入队列的时间
    };
    
    std::vector<TxItem> m_tx_queue;
    std::mutex m_tx_mutex;
    std::condition_variable m_tx_cv;
    
    // 接收缓冲区
    std::vector<ReceivedFrame> m_receive_buffer;
    std::mutex m_receive_mutex;
    
    // 统计信息
    std::atomic<UINT> m_rx_frame_count{0};
    std::atomic<UINT> m_rx_error_count{0};
    std::atomic<UINT> m_tx_frame_count{0};
    std::atomic<UINT> m_tx_error_count{0};
    
    // 错误恢复
    std::atomic<bool> m_recovery_in_progress{false};
    std::atomic<int> m_recovery_attempts{0};
};

Q_DECLARE_METATYPE(ZlgcanSimpleDriver::ReceivedFrame)
