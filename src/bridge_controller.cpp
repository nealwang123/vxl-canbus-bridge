#include "bridge_controller.h"
#include <QDateTime>
#include <QDebug>
#include <QCoreApplication>
#include <QTimer>

BridgeController::BridgeController(QObject* parent)
    : QObject(parent)
    , m_bridge_service(nullptr)
    , m_vector_service(nullptr)
    , m_initialized(false)
    , m_running(false)
    , m_shutdown_requested(false)
    , m_batch_size(64)
    , m_flush_ms(2)
    , m_self_test(false)
    , m_print_stats_timer(nullptr) {
    
    qDebug() << "BridgeController 创建";
}

BridgeController::~BridgeController() {
    stop();
    qDebug() << "BridgeController 销毁";
}

bool BridgeController::initialize(const QCommandLineParser& parser) {
    if (m_initialized) {
        qWarning() << "桥接控制器已经初始化";
        return true;
    }
    
    qInfo() << "初始化桥接控制器...";
    
    // 解析命令行参数
    parseCommandLine(parser);
    
    // 初始化服务
    if (!initializeServices()) {
        qCritical() << "服务初始化失败";
        cleanupServices();
        return false;
    }
    
    m_initialized = true;
    qInfo() << "桥接控制器初始化成功";
    
    return true;
}

bool BridgeController::start() {
    if (!m_initialized) {
        qCritical() << "桥接控制器未初始化";
        return false;
    }
    
    if (m_running) {
        qWarning() << "桥接控制器已经在运行";
        return true;
    }
    
    qInfo() << "启动桥接控制器...";
    
    // 启动桥接服务
    if (m_bridge_service && m_enable_bridge) {
        if (!m_bridge_service->start()) {
            qCritical() << "桥接服务启动失败";
            return false;
        }
        
        // 连接桥接服务信号
        connect(m_bridge_service, &BridgeService::bridgeError,
                this, &BridgeController::onBridgeError);
        connect(m_bridge_service, &BridgeService::statisticsUpdated,
                this, &BridgeController::onStatisticsUpdated);
        connect(m_bridge_service, &BridgeService::configLoaded,
                this, &BridgeController::onConfigLoaded);
        
        // 桥接服务内部已输出启动成功信息，此处无需重复输出
    }
    
    // 启动统计打印定时器
    m_print_stats_timer = new QTimer(this);
    connect(m_print_stats_timer, &QTimer::timeout,
            this, &BridgeController::onPrintStatisticsTimer);
    m_print_stats_timer->start(m_statistics_interval * 1000); // 转换为毫秒
    
    qInfo() << "统计打印定时器启动，间隔:" << m_statistics_interval << "秒";
    
    m_running = true;
    
    qInfo() << "桥接控制器启动成功";
    emit bridgeStarted();
    
    // 自测模式处理
    if (m_self_test) {
        QTimer::singleShot(200, this, &BridgeController::runSelfTest);
        QTimer::singleShot(2000, this, [this]() {
            qInfo() << "自测完成，准备退出应用";
            emit quitRequested();
        });
    }
    
    return true;
}

void BridgeController::stop() {
    if (!m_running) {
        return;
    }
    
    qInfo() << "停止桥接控制器...";
    
    m_shutdown_requested = true;
    m_running = false;
    
    // 停止定时器
    if (m_print_stats_timer) {
        m_print_stats_timer->stop();
        m_print_stats_timer->deleteLater();
        m_print_stats_timer = nullptr;
    }
    
    // 停止桥接服务
    if (m_bridge_service && m_bridge_service->isRunning()) {
        m_bridge_service->stop();
        qInfo() << "桥接服务已停止";
    }
    
    // 清理服务
    cleanupServices();
    
    m_initialized = false;
    
    qInfo() << "桥接控制器已停止";
    emit bridgeStopped();
}

void BridgeController::parseCommandLine(const QCommandLineParser& parser) {
    // 配置文件路径
    m_config_file_path = parser.value("config");
    
    // 桥接模式
    QString bridge_mode = parser.value("bridge-mode");
    m_enable_bridge = (bridge_mode != "vector-only" && bridge_mode != "zlgcan-only");
    m_enable_vector_only = (bridge_mode == "vector-only");
    
    // 批处理参数
    m_batch_size = parser.value("batch-size").toULong();
    m_flush_ms = parser.value("flush-ms").toUInt();
    
    // 自测模式
    m_self_test = parser.isSet("selftest");
    
    // 统计间隔
    m_statistics_interval = parser.value("stats-interval").toUInt();
    if (m_statistics_interval == 0) {
        m_statistics_interval = 60;
        qWarning() << "统计间隔无效，使用默认值:" << m_statistics_interval << "秒";
    }
    
    qInfo() << "命令行参数解析完成:";
    qInfo() << "  配置文件:" << (m_config_file_path.isEmpty() ? "默认" : m_config_file_path);
    qInfo() << "  桥接模式:" << bridge_mode << "(enable_bridge:" << m_enable_bridge << ", vector_only:" << m_enable_vector_only << ")";
    qInfo() << "  批处理大小:" << m_batch_size;
    qInfo() << "  刷新间隔:" << m_flush_ms << "ms";
    qInfo() << "  自测模式:" << (m_self_test ? "是" : "否");
    qInfo() << "  统计间隔:" << m_statistics_interval << "秒";
}

bool BridgeController::initializeServices() {
    qInfo() << "初始化服务...";
    
    if (m_enable_vector_only) {
        // 仅 Vector 模式（兼容性）
        qInfo() << "初始化 Vector 服务（兼容模式）...";
        
        m_vector_service = new VxlService(this);
        if (!m_vector_service->init()) {
            qCritical() << "Vector 服务初始化失败";
            delete m_vector_service;
            m_vector_service = nullptr;
            return false;
        }
        
        // 配置批处理参数
        m_vector_service->setTxBatchParams(m_batch_size, m_flush_ms);
        
        if (!m_vector_service->enableNotification()) {
            qWarning() << "Vector 服务通知启用失败，但继续运行";
        }
        
        qInfo() << "Vector 服务初始化成功，通道数:" << m_vector_service->channelsQ().size();
        
        return true;
    } else {
        // 桥接模式
        qInfo() << "初始化桥接服务...";
        
    m_bridge_service = new BridgeService(this);
    
    // 加载配置并初始化
    if (!m_bridge_service->initialize(m_config_file_path)) {
        qCritical() << "桥接服务初始化失败";
        delete m_bridge_service;
        m_bridge_service = nullptr;
        return false;
    }
    
    // 桥接服务内部已输出初始化成功信息，此处无需重复输出
        
        return true;
    }
}

void BridgeController::runSelfTest() {
    if (m_bridge_service && m_bridge_service->isRunning()) {
        // 获取桥接服务的Vector服务
        VxlService* vector_service = m_bridge_service->getVectorService();
        if (vector_service) {
            auto channels = vector_service->channelsQ();
            if (!channels.empty() && vector_service->canFdEnabled()) {
                // 创建CAN-FD测试帧
                SimpleCanFrame f;
                f.id = 0x123;
                f.fd = true;
                f.dlc = 15;
                f.data.resize(64);
                for (int i = 0; i < 64; ++i) f.data[i] = (char)i;
                
                // 发送100个测试帧
                for (int i = 0; i < 100; ++i) {
                    vector_service->sendFrame(f, static_cast<quint64>(channels[0]));
                }
                
                qInfo() << "桥接模式自测: 在通道" << channels[0] << "上排队100个CAN-FD测试帧 (ID: 0x123)";
            }
        }
    } else if (m_vector_service) {
        // Vector单独模式自测
        auto channels = m_vector_service->channelsQ();
        if (!channels.empty() && m_vector_service->canFdEnabled()) {
            SimpleCanFrame f;
            f.id = 0x123;
            f.fd = true;
            f.dlc = 15;
            f.data.resize(64);
            for (int i = 0; i < 64; ++i) f.data[i] = (char)i;
            
            for (int i = 0; i < 100; ++i) {
                m_vector_service->sendFrame(f, static_cast<quint64>(channels[0]));
            }
            
            qInfo() << "Vector单独模式自测: 在通道" << channels[0] << "上排队100个CAN-FD测试帧 (ID: 0x123)";
        }
    }
}

void BridgeController::cleanupServices() {
    qInfo() << "清理服务...";
    
    if (m_bridge_service) {
        delete m_bridge_service;
        m_bridge_service = nullptr;
        qInfo() << "桥接服务已清理";
    }
    
    if (m_vector_service) {
        delete m_vector_service;
        m_vector_service = nullptr;
        qInfo() << "Vector 服务已清理";
    }
}

void BridgeController::onBridgeError(const QString& error) {
    qWarning() << "桥接错误:" << error;
    
    // 发出信号供外部处理
    emit bridgeError(error);
    
    // 如果错误严重，考虑退出
    if (error.contains("fatal", Qt::CaseInsensitive) ||
        error.contains("无法初始化", Qt::CaseInsensitive)) {
        qCritical() << "致命错误，请求退出应用";
        emit quitRequested();
    }
}

void BridgeController::onStatisticsUpdated(const BridgeService::Statistics& stats) {
    // 更新性能统计
    m_perf_stats.last_stats = stats;
    
    // 发出信号供外部处理
    emit statisticsUpdated(stats);
}

void BridgeController::onPrintStatisticsTimer() {
    if (!m_running) {
        return;
    }
    
    if (m_bridge_service && m_bridge_service->isRunning()) {
        BridgeService::Statistics current_stats = m_bridge_service->getStatistics();
        m_perf_stats.print(current_stats);
    } else if (m_vector_service) {
        // Vector 单独模式，显示基本信息
        qInfo() << "Vector 服务运行中，通道数:" << m_vector_service->channelsQ().size();
    }
}

void BridgeController::onConfigLoaded(bool success, const QString& error) {
    if (success) {
        qInfo() << "配置加载成功";
    } else {
        qCritical() << "配置加载失败:" << error;
        emit bridgeError("配置加载失败: " + error);
    }
}
