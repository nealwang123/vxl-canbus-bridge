#pragma once

#include <QObject>
#include <QTimer>
#include <QCommandLineParser>
#include "bridge_service.h"
#include "vxlservice.h"

class BridgeController : public QObject {
    Q_OBJECT
public:
    explicit BridgeController(QObject* parent = nullptr);
    ~BridgeController();
    
    // 初始化桥接控制器
    bool initialize(const QCommandLineParser& parser);
    
    // 启动桥接控制器
    bool start();
    
    // 停止桥接控制器
    void stop();
    
    // 获取桥接服务
    BridgeService* getBridgeService() const { return m_bridge_service; }
    
    // 获取 Vector 服务（如果单独使用）
    VxlService* getVectorService() const { return m_vector_service; }
    
    // 检查是否正在运行
    bool isRunning() const { return m_running; }
    
signals:
    // 状态信号
    void bridgeStarted();
    void bridgeStopped();
    void bridgeError(const QString& error);
    
    // 统计信号
    void statisticsUpdated(const BridgeService::Statistics& stats);
    
    // 请求退出应用
    void quitRequested();

private slots:
    // 处理桥接错误
    void onBridgeError(const QString& error);
    
    // 处理统计更新
    void onStatisticsUpdated(const BridgeService::Statistics& stats);
    
    // 定时器槽函数
    void onPrintStatisticsTimer();
    
    // 处理配置加载结果
    void onConfigLoaded(bool success, const QString& error = QString());

private:
    // 解析命令行参数
    void parseCommandLine(const QCommandLineParser& parser);
    
    // 初始化服务
    bool initializeServices();
    
    // 清理服务
    void cleanupServices();
    
    // 运行自测
    void runSelfTest();
    
    // 服务实例
    BridgeService* m_bridge_service = nullptr;
    VxlService* m_vector_service = nullptr; // 独立使用的 Vector 服务（备用）
    
    // 配置
    QString m_config_file_path;
    bool m_enable_vector_only = false; // 仅启用 Vector 服务（兼容模式）
    bool m_enable_bridge = true; // 启用桥接功能
    
    // 状态
    bool m_initialized = false;
    bool m_running = false;
    bool m_shutdown_requested = false;
    
    // 命令行参数
    size_t m_batch_size = 64;
    unsigned int m_flush_ms = 2;
    bool m_self_test = false;
    
    // 定时器
    QTimer* m_print_stats_timer = nullptr;
    unsigned int m_statistics_interval = 60; // 统计打印间隔（秒）
    
    // 性能统计
    struct PerformanceStats {
        qint64 last_print_time = 0;
        BridgeService::Statistics last_stats;
        
        void print(const BridgeService::Statistics& current_stats) {
            double uptime = current_stats.uptimeSeconds();
            qInfo().noquote() << QString("=== Bridge Statistics (uptime: %1s) ===").arg(uptime, 0, 'f', 1);
            qInfo().noquote() << QString("Vector -> ZLG CAN: %1 frames (%2 fps)")
                .arg(current_stats.vector_to_zlgcan_frames)
                .arg(current_stats.vectorToZlgcanFrameRate(), 0, 'f', 1);
            qInfo().noquote() << QString("ZLG CAN -> Vector: %1 frames (%2 fps)")
                .arg(current_stats.zlgcan_to_vector_frames)
                .arg(current_stats.zlgcanToVectorFrameRate(), 0, 'f', 1);
            qInfo().noquote() << QString("Dropped frames: Vector=%1, ZLG CAN=%2")
                .arg(current_stats.vector_dropped_frames)
                .arg(current_stats.zlgcan_dropped_frames);
            qInfo().noquote() << QString("Errors: Vector=%1, ZLG CAN=%2")
                .arg(current_stats.vector_errors)
                .arg(current_stats.zlgcan_errors);
            qInfo().noquote() << QString("Queue size: %1").arg(current_stats.queue_size);
            qInfo() << "========================================";
            
            last_stats = current_stats;
            last_print_time = QDateTime::currentMSecsSinceEpoch();
        }
    } m_perf_stats;
};
