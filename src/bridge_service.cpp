#include "bridge_service.h"
#include <QDateTime>
#include <QDebug>
#include <QCoreApplication>

BridgeService::BridgeService(QObject* parent)
    : QObject(parent)
    , m_vector_service(nullptr)
    , m_zlgcan_driver(nullptr)
    , m_initialized(false)
    , m_running(false)
    , m_shutdown_requested(false)
    , m_consecutive_errors(0)
    , m_use_queues(true) {
    
    qDebug() << "BridgeService 创建";
}

BridgeService::~BridgeService() {
    stop();
    qDebug() << "BridgeService 销毁";
}

bool BridgeService::initialize(const QString& config_file) {
    if (m_initialized) {
        qWarning() << "桥接服务已经初始化";
        return true;
    }
    
    qInfo() << "初始化桥接服务...";
    
    // 加载配置
    if (!loadConfiguration(config_file)) {
        qCritical() << "配置加载失败";
        return false;
    }
    
    // 初始化驱动程序
    if (!initializeDrivers()) {
        qCritical() << "驱动初始化失败";
        cleanupDrivers();
        return false;
    }
    
    // 设置信号连接
    setupSignalConnections();
    
    // 初始化统计信息
    {
        QMutexLocker locker(&m_stats_mutex);
        m_statistics.start_time = QDateTime::currentMSecsSinceEpoch();
    }
    
    m_initialized = true;
    qInfo() << "桥接服务初始化成功";
    
    return true;
}

bool BridgeService::start() {
    if (!m_initialized) {
        qCritical() << "桥接服务未初始化";
        return false;
    }
    
    if (m_running.load()) {
        qWarning() << "桥接服务已经在运行";
        return true;
    }
    
    qInfo() << "启动桥接服务...";
    
    // 启动定时器
    m_statistics_timer = new QTimer(this);
    connect(m_statistics_timer, &QTimer::timeout, this, &BridgeService::onStatisticsTimer);
    m_statistics_timer->start(1000); // 每秒更新一次统计
    
    if (m_use_queues) {
        m_queue_flush_timer = new QTimer(this);
        connect(m_queue_flush_timer, &QTimer::timeout, this, &BridgeService::onQueueFlushTimer);
        m_queue_flush_timer->start(QUEUE_FLUSH_INTERVAL_MS);
    }
    
    m_running.store(true);
    
    qInfo() << "桥接服务启动成功";
    emit bridgeStarted();
    
    return true;
}

void BridgeService::stop() {
    if (!m_running.load()) {
        return;
    }
    
    qInfo() << "停止桥接服务...";
    
    m_shutdown_requested.store(true);
    m_running.store(false);
    
    // 停止定时器
    if (m_statistics_timer) {
        m_statistics_timer->stop();
        m_statistics_timer->deleteLater();
        m_statistics_timer = nullptr;
    }
    
    if (m_queue_flush_timer) {
        m_queue_flush_timer->stop();
        m_queue_flush_timer->deleteLater();
        m_queue_flush_timer = nullptr;
    }
    
    // 处理队列中剩余的帧
    processQueue();
    
    // 清理驱动程序
    cleanupDrivers();
    
    // 移除信号连接
    removeSignalConnections();
    
    // 清理队列
    {
        QMutexLocker locker(&m_queue_mutex);
        m_frame_queue.clear();
    }
    
    m_initialized = false;
    
    qInfo() << "桥接服务已停止";
    emit bridgeStopped();
}

BridgeService::Statistics BridgeService::getStatistics() const {
    QMutexLocker locker(&m_stats_mutex);
    Statistics stats = m_statistics;
    
    // 更新队列大小
    QMutexLocker queue_locker(&m_queue_mutex);
    stats.queue_size = static_cast<unsigned long>(m_frame_queue.size());
    
    return stats;
}

void BridgeService::resetStatistics() {
    QMutexLocker locker(&m_stats_mutex);
    m_statistics = Statistics();
    m_statistics.start_time = QDateTime::currentMSecsSinceEpoch();
    
    m_consecutive_errors = 0;
    
    qInfo() << "统计信息已重置";
    emit statisticsUpdated(m_statistics);
}

bool BridgeService::loadConfiguration(const QString& config_file) {
    qInfo() << "加载桥接配置...";
    
    if (!m_config.loadFromFile(config_file)) {
        QString error = m_config.getLastError();
        qCritical() << "配置加载失败:" << error;
        emit bridgeError("配置加载失败: " + error);
        return false;
    }
    
    qInfo() << "配置加载成功，文件:" << m_config.getConfigFilePath();
    
    // 构建通道映射缓存
    const auto& bridge_settings = m_config.getBridgeSettings();
    
    m_vector_channel_cache.clear();
    m_zlgcan_channel_cache.clear();
    
    for (const auto& mapping : bridge_settings.channel_mappings) {
        if (!mapping.enabled) {
            continue;
        }
        
        // 添加到 Vector 通道缓存
        if (!m_vector_channel_cache.contains(mapping.vector_channel)) {
            m_vector_channel_cache[mapping.vector_channel] = 
                bridge_settings.findMappingsByVectorChannel(mapping.vector_channel);
        }
        
        // 添加到 ZLG CAN 通道缓存
        if (!m_zlgcan_channel_cache.contains(mapping.zlgcan_channel)) {
            m_zlgcan_channel_cache[mapping.zlgcan_channel] = 
                bridge_settings.findMappingsByZlgcanChannel(mapping.zlgcan_channel);
        }
    }
    
    qInfo() << "通道映射缓存构建完成，Vector通道数:" << m_vector_channel_cache.size()
            << "ZLG CAN通道数:" << m_zlgcan_channel_cache.size();
    
    emit configLoaded(true);
    return true;
}

bool BridgeService::initializeDrivers() {
    qInfo() << "初始化驱动程序...";
    
    // 初始化 Vector 服务
    m_vector_service = new VxlService(this);
    if (!m_vector_service->init()) {
        qCritical() << "Vector 服务初始化失败";
        delete m_vector_service;
        m_vector_service = nullptr;
        return false;
    }
    
    // 配置 Vector 服务
    const auto& vector_config = m_config.getVectorConfig();
    m_vector_service->setTxBatchParams(vector_config.tx_batch_size, vector_config.tx_flush_ms);
    
    if (!m_vector_service->enableNotification()) {
        qWarning() << "Vector 服务通知启用失败，但继续运行";
    }
    
    qInfo() << "Vector 服务初始化成功，通道数:" << m_vector_service->channelsQ().size();
    
    // 初始化 ZLG CAN 驱动
    m_zlgcan_driver = new ZlgcanSimpleDriver(this);
    const auto& zlgcan_config = m_config.getZlgcanConfig();
    
    if (!m_zlgcan_driver->initialize(zlgcan_config.driver_config)) {
        qCritical() << "ZLG CAN 驱动初始化失败:" << m_zlgcan_driver->getLastError();
        delete m_zlgcan_driver;
        m_zlgcan_driver = nullptr;
        delete m_vector_service;
        m_vector_service = nullptr;
        return false;
    }
    
    qInfo() << "ZLG CAN 驱动初始化成功，设备信息:" << m_zlgcan_driver->getDeviceInfo()
            << "通道数:" << m_zlgcan_driver->getChannels().size();
    
    return true;
}

void BridgeService::cleanupDrivers() {
    qInfo() << "清理驱动程序...";
    
    if (m_zlgcan_driver) {
        m_zlgcan_driver->shutdown();
        delete m_zlgcan_driver;
        m_zlgcan_driver = nullptr;
        qInfo() << "ZLG CAN 驱动已清理";
    }
    
    if (m_vector_service) {
        m_vector_service->finalize();
        delete m_vector_service;
        m_vector_service = nullptr;
        qInfo() << "Vector 服务已清理";
    }
}

void BridgeService::setupSignalConnections() {
    // 注册元类型，用于跨线程信号槽连接
    qRegisterMetaType<ZlgcanSimpleDriver::ReceivedFrame>("ZlgcanSimpleDriver::ReceivedFrame");
    
    if (m_vector_service) {
        m_signal_connections.append(
            connect(m_vector_service, &VxlService::vxlFrameReceived,
                    this, &BridgeService::onVectorFrameReceived)
        );
        m_signal_connections.append(
            connect(m_vector_service, &VxlService::bridgeError,
                    this, &BridgeService::onVectorError)
        );
    }
    
    if (m_zlgcan_driver) {
        // 对于跨线程的信号槽连接，显式使用 QueuedConnection
        m_signal_connections.append(
            connect(m_zlgcan_driver, &ZlgcanSimpleDriver::frameReceived,
                    this, &BridgeService::onZlgcanFrameReceived,
                    Qt::QueuedConnection)
        );
        m_signal_connections.append(
            connect(m_zlgcan_driver, &ZlgcanSimpleDriver::errorOccurred,
                    this, &BridgeService::onZlgcanError,
                    Qt::QueuedConnection)
        );
    }
}

void BridgeService::removeSignalConnections() {
    for (const auto& connection : m_signal_connections) {
        disconnect(connection);
    }
    m_signal_connections.clear();
}

void BridgeService::onVectorFrameReceived(const SimpleCanFrame& frame, quint64 channel_index) {
    if (!m_running.load() || m_shutdown_requested.load()) {
        return;
    }
    
    unsigned int vector_channel = static_cast<unsigned int>(channel_index);
    
    if (m_use_queues) {
        QueuedFrame queued_frame = QueuedFrame::createVectorToZlgcan(frame, vector_channel);
        
        if (!enqueueFrame(queued_frame)) {
            // 队列已满，直接转发
            forwardVectorToZlgcan(frame, vector_channel);
        }
    } else {
        // 不使用队列，直接转发
        forwardVectorToZlgcan(frame, vector_channel);
    }
}

void BridgeService::onZlgcanFrameReceived(const ZlgcanSimpleDriver::ReceivedFrame& frame) {
    if (!m_running.load() || m_shutdown_requested.load()) {
        return;
    }
    
    if (m_use_queues) {
        QueuedFrame queued_frame = QueuedFrame::createZlgcanToVector(frame);
        
        if (!enqueueFrame(queued_frame)) {
            // 队列已满，直接转发
            forwardZlgcanToVector(frame);
        }
    } else {
        // 不使用队列，直接转发
        forwardZlgcanToVector(frame);
    }
}

void BridgeService::onVectorError(const QString& error) {
    qWarning() << "Vector 错误:" << error;
    
    {
        QMutexLocker locker(&m_stats_mutex);
        m_statistics.vector_errors++;
    }
    
    emit bridgeError("Vector: " + error);
    
    // 错误处理逻辑
    m_consecutive_errors++;
    if (m_consecutive_errors >= MAX_CONSECUTIVE_ERRORS) {
        qCritical() << "连续错误次数过多:" << m_consecutive_errors;
        emit bridgeError("连续错误次数过多，考虑重启服务");
    }
}

void BridgeService::onZlgcanError(const QString& error) {
    qWarning() << "ZLG CAN 错误:" << error;
    
    {
        QMutexLocker locker(&m_stats_mutex);
        m_statistics.zlgcan_errors++;
    }
    
    emit bridgeError("ZLG CAN: " + error);
    
    // 错误处理逻辑
    m_consecutive_errors++;
    if (m_consecutive_errors >= MAX_CONSECUTIVE_ERRORS) {
        qCritical() << "连续错误次数过多:" << m_consecutive_errors;
        emit bridgeError("连续错误次数过多，考虑重启服务");
    }
}

void BridgeService::onStatisticsTimer() {
    if (!m_running.load()) {
        return;
    }
    
    Statistics stats = getStatistics();
    emit statisticsUpdated(stats);
    
    // 重置连续错误计数（如果最近没有错误）
    if (m_consecutive_errors > 0) {
        m_consecutive_errors = 0;
    }
}

void BridgeService::onQueueFlushTimer() {
    if (!m_running.load()) {
        return;
    }
    
    processQueue();
}

bool BridgeService::forwardVectorToZlgcan(const SimpleCanFrame& frame, unsigned int vector_channel) {
    if (!m_zlgcan_driver || !m_zlgcan_driver->isInitialized()) {
        return false;
    }
    
    // 查找通道映射
    auto it = m_vector_channel_cache.find(vector_channel);
    if (it == m_vector_channel_cache.end()) {
        // 没有映射到这个 Vector 通道
        return false;
    }
    
    const auto& mappings = it.value();
    bool forwarded = false;
    
    for (const auto* mapping : mappings) {
        if (!mapping || !mapping->enabled) {
            continue;
        }
        
        // 检查过滤条件
        if (!mapping->passesFilter(frame.id)) {
            continue;
        }
        
        // 检查 CAN-FD 支持
        if (frame.fd && !mapping->enable_can_fd) {
            continue;
        }
        
        // 转发帧
        bool success = m_zlgcan_driver->transmitAsync(
            mapping->zlgcan_channel,
            frame.id,
            reinterpret_cast<const unsigned char*>(frame.data.constData()),
            static_cast<unsigned int>(frame.data.size()),
            frame.fd
        );
        
        if (success) {
            forwarded = true;
            
            // 更新统计
            {
                QMutexLocker locker(&m_stats_mutex);
                m_statistics.vector_to_zlgcan_frames++;
            }
            
            // 发出转发信号
            emit frameForwardedToZlgcan(
                vector_channel,
                mapping->zlgcan_channel,
                frame.id,
                frame.fd,
                static_cast<unsigned int>(frame.data.size())
            );
            
            // 减少日志输出频率，每10帧输出一次
            static int vectorToZlgcanFrameCount = 0;
            vectorToZlgcanFrameCount++;
            
            if (vectorToZlgcanFrameCount % 10 == 0) {
                qInfo() << "Vector -> ZLG CAN: CH" << vector_channel << "-> CH" << mapping->zlgcan_channel
                        << "ID: 0x" << QString::number(frame.id, 16) << "FD:" << frame.fd
                        << "Len:" << frame.data.size();
            } else {
                qDebug() << "V->Z: CH" << vector_channel << "-> CH" << mapping->zlgcan_channel
                         << "ID: 0x" << QString::number(frame.id, 16);
            }
        } else {
            qWarning() << "Vector -> ZLG CAN 转发失败: CH" << vector_channel << "-> CH" << mapping->zlgcan_channel;
        }
    }
    
    if (!forwarded) {
        // 更新丢弃帧统计
        QMutexLocker locker(&m_stats_mutex);
        m_statistics.vector_dropped_frames++;
    }
    
    return forwarded;
}

bool BridgeService::forwardZlgcanToVector(const ZlgcanSimpleDriver::ReceivedFrame& frame) {
    if (!m_vector_service) {
        return false;
    }
    
    // 查找通道映射
    auto it = m_zlgcan_channel_cache.find(frame.channel);
    if (it == m_zlgcan_channel_cache.end()) {
        // 没有映射到这个 ZLG CAN 通道
        return false;
    }
    
    const auto& mappings = it.value();
    bool forwarded = false;
    
    for (const auto* mapping : mappings) {
        if (!mapping || !mapping->enabled || !mapping->bidirectional) {
            continue;
        }
        
        // 检查过滤条件
        if (!mapping->passesFilter(frame.can_id)) {
            continue;
        }
        
        // 检查 CAN-FD 支持
        if (frame.is_fd && !mapping->enable_can_fd) {
            continue;
        }
        
        // 创建 SimpleCanFrame
        SimpleCanFrame simple_frame;
        simple_frame.id = frame.can_id;
        simple_frame.fd = frame.is_fd;
        simple_frame.extended = frame.is_extended;
        simple_frame.dlc = frame.dlc;
        
        // 复制数据
        simple_frame.data.resize(static_cast<int>(frame.data_len));
        for (unsigned int i = 0; i < frame.data_len; ++i) {
            simple_frame.data[i] = static_cast<char>(frame.data[i]);
        }
        
        // 转发帧
        m_vector_service->sendFrame(simple_frame, static_cast<quint64>(mapping->vector_channel));
        
        // 更新统计
        {
            QMutexLocker locker(&m_stats_mutex);
            m_statistics.zlgcan_to_vector_frames++;
        }
        
        forwarded = true;
        
        // 发出转发信号
        emit frameForwardedToVector(
            frame.channel,
            mapping->vector_channel,
            frame.can_id,
            frame.is_fd,
            frame.data_len
        );
        
        // 减少日志输出频率，每10帧输出一次
        static int zlgcanToVectorFrameCount = 0;
        zlgcanToVectorFrameCount++;
        
        if (zlgcanToVectorFrameCount % 10 == 0) {
            qInfo() << "ZLG CAN -> Vector: CH" << frame.channel << "-> CH" << mapping->vector_channel
                    << "ID: 0x" << QString::number(frame.can_id, 16) << "FD:" << frame.is_fd
                    << "Len:" << frame.data_len;
        } else {
            qDebug() << "Z->V: CH" << frame.channel << "-> CH" << mapping->vector_channel
                     << "ID: 0x" << QString::number(frame.can_id, 16);
        }
    }
    
    if (!forwarded) {
        // 更新丢弃帧统计
        QMutexLocker locker(&m_stats_mutex);
        m_statistics.zlgcan_dropped_frames++;
    }
    
    return forwarded;
}

bool BridgeService::enqueueFrame(const QueuedFrame& frame) {
    QMutexLocker locker(&m_queue_mutex);
    
    if (m_frame_queue.size() >= MAX_QUEUE_SIZE) {
        return false; // 队列已满
    }
    
    m_frame_queue.append(frame);
    return true;
}

void BridgeService::processQueue() {
    QVector<QueuedFrame> frames_to_process;
    
    {
        QMutexLocker locker(&m_queue_mutex);
        if (m_frame_queue.isEmpty()) {
            return;
        }
        
        // 取出所有待处理的帧
        frames_to_process.swap(m_frame_queue);
    }
    
    // 处理队列中的帧
    for (const auto& frame : frames_to_process) {
        if (!m_running.load() || m_shutdown_requested.load()) {
            break;
        }
        
        switch (frame.direction) {
        case QueuedFrame::Direction::VectorToZlgcan:
            forwardVectorToZlgcan(frame.vector_frame, frame.vector_channel);
            break;
            
        case QueuedFrame::Direction::ZlgcanToVector:
            forwardZlgcanToVector(frame.zlgcan_frame);
            break;
        }
    }
}
