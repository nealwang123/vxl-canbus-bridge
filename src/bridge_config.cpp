#include "bridge_config.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QDebug>

BridgeConfig::BridgeConfig(QObject* parent)
    : QObject(parent)
    , m_loaded(false) {
}

bool BridgeConfig::loadFromFile(const QString& filepath) {
    QString config_path = filepath;

    // 如果未指定文件路径，使用默认路径
    if (config_path.isEmpty()) {
        QString app_dir = QCoreApplication::applicationDirPath();
        config_path = QDir(app_dir).filePath("bridge_config.json");
    }

    m_config_file_path = config_path;

    qInfo() << "加载配置文件:" << config_path;

    QFile config_file(config_path);
    if (!config_file.exists()) {
        qWarning() << "配置文件不存在，创建默认配置";
        if (!createDefaultConfigFile(config_path)) {
            m_last_error = "无法创建默认配置文件: " + config_path;
            qCritical() << m_last_error;
            return false;
        }
    }

    if (!config_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_last_error = "无法打开配置文件: " + config_path;
        qCritical() << m_last_error;
        return false;
    }

    QByteArray json_data = config_file.readAll();
    config_file.close();

    QJsonParseError parse_error;
    QJsonDocument json_doc = QJsonDocument::fromJson(json_data, &parse_error);

    if (parse_error.error != QJsonParseError::NoError) {
        m_last_error = QString("JSON 解析错误: %1 at offset %2")
                          .arg(parse_error.errorString())
                          .arg(parse_error.offset);
        qCritical() << m_last_error;
        return false;
    }

    if (!json_doc.isObject()) {
        m_last_error = "配置文件不是有效的 JSON 对象";
        qCritical() << m_last_error;
        return false;
    }

    QJsonObject root_obj = json_doc.object();
    bool success = loadFromJson(root_obj);

    if (success) {
        m_loaded = true;
        qInfo() << "配置文件加载成功";
        emit configChanged();
    } else {
        qCritical() << "配置文件加载失败:" << m_last_error;
        emit configLoadError(m_last_error);
    }

    return success;
}

bool BridgeConfig::saveToFile(const QString& filepath) const {
    QString config_path = filepath.isEmpty() ? m_config_file_path : filepath;

    if (config_path.isEmpty()) {
        QString app_dir = QCoreApplication::applicationDirPath();
        config_path = QDir(app_dir).filePath("bridge_config.json");
    }

    qInfo() << "保存配置文件:" << config_path;

    QFile config_file(config_path);
    if (!config_file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qCritical() << "无法打开配置文件进行写入:" << config_path;
        return false;
    }

    QJsonDocument json_doc(toJson());
    QByteArray json_data = json_doc.toJson(QJsonDocument::Indented);

    qint64 bytes_written = config_file.write(json_data);
    config_file.close();

    if (bytes_written != json_data.size()) {
        qCritical() << "写入配置文件失败，预期" << json_data.size() << "字节，实际写入" << bytes_written << "字节";
        return false;
    }

    qInfo() << "配置文件保存成功，大小:" << bytes_written << "字节";
    return true;
}

bool BridgeConfig::loadFromJson(const QJsonObject& json) {
    m_last_error.clear();

    // 加载 Vector 配置
    if (!loadVectorConfig(json)) {
        m_last_error = "Vector 配置加载失败: " + m_last_error;
        return false;
    }

    // 加载 ZLG CAN 配置
    if (!loadZlgcanConfig(json)) {
        m_last_error = "ZLG CAN 配置加载失败: " + m_last_error;
        return false;
    }

    // 加载桥接设置
    if (!loadBridgeSettings(json)) {
        m_last_error = "桥接设置加载失败: " + m_last_error;
        return false;
    }

    // 验证整体配置
    if (!validate()) {
        m_last_error = "配置验证失败: " + m_last_error;
        return false;
    }

    return true;
}

QJsonObject BridgeConfig::toJson() const {
    QJsonObject root_obj;

    // Vector 配置
    QJsonObject vector_obj = m_vector_config.toJson();
    root_obj["vector"] = vector_obj;

    // ZLG CAN 配置
    QJsonObject zlgcan_obj = m_zlgcan_config.toJson();
    root_obj["zlgcan"] = zlgcan_obj;

    // 桥接设置
    QJsonObject bridge_obj = m_bridge_settings.toJson();
    root_obj["bridge"] = bridge_obj;

    // 添加版本信息
    root_obj["config_version"] = "1.0";
    root_obj["config_description"] = "Vector XL Driver 与 ZLGCAN 桥接配置";

    return root_obj;
}

bool BridgeConfig::validate() {
    if (!m_vector_config.validate()) {
        m_last_error = "Vector 配置无效";
        return false;
    }

    if (!m_zlgcan_config.validate()) {
        m_last_error = "ZLG CAN 配置无效";
        return false;
    }

    if (!m_bridge_settings.validate()) {
        m_last_error = "桥接设置无效";
        return false;
    }

    // 检查通道映射中的通道是否在有效范围内
    // 这里可以添加更复杂的验证逻辑

    return true;
}

BridgeConfig* BridgeConfig::getDefaultConfig() {
    BridgeConfig* default_config = new BridgeConfig();

    // 默认 Vector 配置
    BridgeConfig::VectorConfig vector_config;
    vector_config.baud_rate = 500000;
    vector_config.enable_can_fd = true;
    vector_config.can_fd_mode_no_iso = false;
    vector_config.tx_batch_size = 32;
    vector_config.tx_flush_ms = 5;
    // 启用所有通道（空列表表示全部）
    vector_config.enabled_channels.clear();

    default_config->setVectorConfig(vector_config);

    // 默认 ZLG CAN 配置
    BridgeConfig::ZlgcanConfig zlgcan_config;
    zlgcan_config.driver_config.device_type = 41; // ZCAN_USBCANFD_200U
    zlgcan_config.driver_config.device_index = 0;
    zlgcan_config.driver_config.baud_rate = 500000;
    zlgcan_config.driver_config.enable_can_fd = true;
    zlgcan_config.driver_config.can_fd_arb_baud = 1000000;
    zlgcan_config.driver_config.can_fd_data_baud = 2000000;
    zlgcan_config.driver_config.auto_recovery = true;
    zlgcan_config.driver_config.tx_batch_size = 32;
    zlgcan_config.driver_config.tx_flush_ms = 5;
    zlgcan_config.driver_config.receive_timeout_ms = 10;
    zlgcan_config.driver_config.receive_buffer_size = 1000;
    // 启用所有通道（空列表表示全部）
    zlgcan_config.driver_config.enabled_channels.clear();

    default_config->setZlgcanConfig(zlgcan_config);

    // 默认桥接设置
    BridgeConfig::BridgeSettings bridge_settings;

    // 添加默认通道映射（一对一映射）
    BridgeConfig::ChannelMapping default_mapping;
    default_mapping.vector_channel = 0;
    default_mapping.zlgcan_channel = 0;
    default_mapping.bidirectional = true;
    default_mapping.filter_id_min = 0;
    default_mapping.filter_id_max = 0x7FF; // 标准帧 ID 范围
    default_mapping.enable_can_fd = true;
    default_mapping.enabled = true;

    bridge_settings.channel_mappings.append(default_mapping);
    bridge_settings.enable_logging = true;
    bridge_settings.log_level = "info";
    bridge_settings.error_recovery = true;
    bridge_settings.statistics_interval = 60;
    bridge_settings.max_queue_size = 1000;
    bridge_settings.queue_flush_interval = 100;

    default_config->setBridgeSettings(bridge_settings);

    return default_config;
}

bool BridgeConfig::createDefaultConfigFile(const QString& filepath) {
    BridgeConfig* default_config = getDefaultConfig();

    // 确保目录存在
    QFileInfo file_info(filepath);
    QDir config_dir = file_info.dir();
    if (!config_dir.exists()) {
        if (!config_dir.mkpath(".")) {
            qCritical() << "无法创建配置目录:" << config_dir.path();
            delete default_config;
            return false;
        }
    }

    bool result = default_config->saveToFile(filepath);
    delete default_config;
    return result;
}

bool BridgeConfig::loadVectorConfig(const QJsonObject& json) {
    QJsonObject vector_obj = json.value("vector").toObject();
    if (vector_obj.isEmpty()) {
        // 使用默认配置
        BridgeConfig* default_config = getDefaultConfig();
        m_vector_config = default_config->getVectorConfig();
        delete default_config;
        qInfo() << "Vector 配置使用默认值";
        return true;
    }

    return m_vector_config.loadFromJson(vector_obj);
}

bool BridgeConfig::loadZlgcanConfig(const QJsonObject& json) {
    QJsonObject zlgcan_obj = json.value("zlgcan").toObject();
    if (zlgcan_obj.isEmpty()) {
        // 使用默认配置
        BridgeConfig* default_config = getDefaultConfig();
        m_zlgcan_config = default_config->getZlgcanConfig();
        delete default_config;
        qInfo() << "ZLG CAN 配置使用默认值";
        return true;
    }

    return m_zlgcan_config.loadFromJson(zlgcan_obj);
}

bool BridgeConfig::loadBridgeSettings(const QJsonObject& json) {
    QJsonObject bridge_obj = json.value("bridge").toObject();
    if (bridge_obj.isEmpty()) {
        // 使用默认配置
        BridgeConfig* default_config = getDefaultConfig();
        m_bridge_settings = default_config->getBridgeSettings();
        delete default_config;
        qInfo() << "桥接设置使用默认值";
        return true;
    }

    return m_bridge_settings.loadFromJson(bridge_obj);
}
