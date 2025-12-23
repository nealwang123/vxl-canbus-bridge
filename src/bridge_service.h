#pragma once

#include <QObject>
#include <QTimer>
#include <QVector>
#include <QMap>
#include <QMutex>
#include <atomic>
#include "bridge_config.h"
#include "vxlservice.h"
#include "zlgcan_simple_driver.h"

class BridgeService : public QObject {
    Q_OBJECT
public:
    explicit BridgeService(QObject* parent = nullptr);
    ~BridgeService();
    
    // 初始化桥接服务
    bool initialize(const QString& config_file = QString());
    
    // 启动桥接服务
    bool start();
    
    // 停止桥接服务
    void stop();
    
    // 获取服务状态
    bool isRunning() const { return m_running.load(); }
    bool isInitialized() const { return m_initialized; }
    
    // 获取配置
    const BridgeConfig& getConfig() const { return m_config; }
    
    // 获取统计信息
    struct Statistics {
        unsigned long vector_to_zlgcan_frames = 0;
        unsigned long zlgcan_to_vector_frames = 0;
        unsigned long vector_dropped_frames = 0;
        unsigned long zlgcan_dropped_frames = 0;
        unsigned long vector_errors = 0;
        unsigned long zlgcan_errors = 0;
        unsigned long queue_size = 0;
        qint64 start_time = 0; // 启动时间戳（毫秒）
        
        // 计算运行时间（秒）
        double uptimeSeconds() const {
            if (start_time == 0) return 0.0;
            return (QDateTime::currentMSecsSinceEpoch() - start_time) / 1000.0;
        }
        
        // 计算帧率（帧/秒）
        double vectorToZlgcanFrameRate() const {
            double uptime = uptimeSeconds();
            return uptime > 0 ? vector_to_zlgcan_frames / uptime : 0.0;
        }
        
        double zlgcanToVectorFrameRate() const {
            double uptime = uptimeSeconds();
            return uptime > 0 ? zlgcan_to_vector_frames / uptime : 0.0;
        }
    };
    
    Statistics getStatistics() const;
    
    // 获取Vector服务（用于自测模式）
    VxlService* getVectorService() const { return m_vector_service; }
    
    // 重置统计信息
    void resetStatistics();
    
signals:
    // 状态信号
    void bridgeStarted();
    void bridgeStopped();
    void bridgeError(const QString& error);
    
    // 统计信号
    void statisticsUpdated(const Statistics& stats);
    
    // 帧转发信号（用于调试/日志）
    void frameForwardedToZlgcan(unsigned int vector_channel, unsigned int zlgcan_channel, 
                               unsigned int can_id, bool is_fd, unsigned int data_len);
    void frameForwardedToVector(unsigned int zlgcan_channel, unsigned int vector_channel,
                               unsigned int can_id, bool is_fd, unsigned int data_len);
    
    // 配置加载信号
    void configLoaded(bool success, const QString& error = QString());

private slots:
    // 处理 Vector 接收到的帧
    void onVectorFrameReceived(const SimpleCanFrame& frame, quint64 channel_index);
    
    // 处理 ZLGCAN 接收到的帧
    void onZlgcanFrameReceived(const ZlgcanSimpleDriver::ReceivedFrame& frame);
    
    // 处理错误
    void onVectorError(const QString& error);
    void onZlgcanError(const QString& error);
    
    // 定时器槽函数
    void onStatisticsTimer();
    void onQueueFlushTimer();

private:
    // 内部方法
    bool loadConfiguration(const QString& config_file);
    bool initializeDrivers();
    void cleanupDrivers();
    void setupSignalConnections();
    void removeSignalConnections();
    
    // 帧转发方法
    bool forwardVectorToZlgcan(const SimpleCanFrame& frame, unsigned int vector_channel);
    bool forwardZlgcanToVector(const ZlgcanSimpleDriver::ReceivedFrame& frame);
    
    // 队列管理
    struct QueuedFrame {
        enum class Direction {
            VectorToZlgcan,
            ZlgcanToVector
        };
        
        Direction direction;
        qint64 timestamp; // 加入队列的时间
        
        // 使用指针避免 union 中的复杂类型问题
        SimpleCanFrame vector_frame;
        unsigned int vector_channel;
        ZlgcanSimpleDriver::ReceivedFrame zlgcan_frame;
        
        // 构造函数
        QueuedFrame() 
            : direction(Direction::VectorToZlgcan)
            , timestamp(0)
            , vector_frame()
            , vector_channel(0) {
        }
        
        // 创建 Vector 到 ZLGCAN 的帧
        static QueuedFrame createVectorToZlgcan(const SimpleCanFrame& frame, unsigned int channel, qint64 ts = 0) {
            QueuedFrame qf;
            qf.direction = Direction::VectorToZlgcan;
            qf.timestamp = ts > 0 ? ts : QDateTime::currentMSecsSinceEpoch();
            qf.vector_frame = frame;
            qf.vector_channel = channel;
            return qf;
        }
        
        // 创建 ZLGCAN 到 Vector 的帧
        static QueuedFrame createZlgcanToVector(const ZlgcanSimpleDriver::ReceivedFrame& frame, qint64 ts = 0) {
            QueuedFrame qf;
            qf.direction = Direction::ZlgcanToVector;
            qf.timestamp = ts > 0 ? ts : QDateTime::currentMSecsSinceEpoch();
            qf.zlgcan_frame = frame;
            qf.vector_channel = 0; // 不需要
            return qf;
        }
    };
    
    bool enqueueFrame(const QueuedFrame& frame);
    void processQueue();
    
    // 配置
    BridgeConfig m_config;
    QString m_config_file_path;
    
    // 驱动实例
    VxlService* m_vector_service = nullptr;
    ZlgcanSimpleDriver* m_zlgcan_driver = nullptr;
    
    // 状态
    std::atomic<bool> m_initialized{false};
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_shutdown_requested{false};
    
    // 统计信息
    mutable QMutex m_stats_mutex;
    Statistics m_statistics;
    
    // 定时器
    QTimer* m_statistics_timer = nullptr;
    QTimer* m_queue_flush_timer = nullptr;
    
    // 队列
    QVector<QueuedFrame> m_frame_queue;
    mutable QMutex m_queue_mutex;
    
    // 通道映射缓存（提升查找性能）
    QMap<unsigned int, QVector<const BridgeConfig::ChannelMapping*>> m_vector_channel_cache;
    QMap<unsigned int, QVector<const BridgeConfig::ChannelMapping*>> m_zlgcan_channel_cache;
    
    // 信号连接
    QVector<QMetaObject::Connection> m_signal_connections;
    
    // 错误计数
    unsigned int m_consecutive_errors = 0;
    const unsigned int MAX_CONSECUTIVE_ERRORS = 10;
    
    // 性能优化
    bool m_use_queues = true;
    const unsigned int MAX_QUEUE_SIZE = 1000;
    const unsigned int QUEUE_FLUSH_INTERVAL_MS = 100;
};
