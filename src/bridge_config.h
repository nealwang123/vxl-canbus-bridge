#pragma once

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFile>
#include <QVector>
#include "zlgcan_simple_driver.h"

class BridgeConfig : public QObject {
    Q_OBJECT
public:
    explicit BridgeConfig(QObject* parent = nullptr);
    
    // 配置结构定义
    struct VectorConfig {
        unsigned int baud_rate = 500000;
        bool enable_can_fd = true;
        bool can_fd_mode_no_iso = false;
        size_t tx_batch_size = 32;
        unsigned int tx_flush_ms = 5;
        QVector<unsigned int> enabled_channels; // 启用的通道列表，空表示全部
        
        // 从 JSON 加载
        bool loadFromJson(const QJsonObject& json);
        // 保存到 JSON
        QJsonObject toJson() const;
        // 验证配置
        bool validate();
    };
    
    struct ZlgcanConfig {
        ZlgcanSimpleDriver::Config driver_config;
        
        // 从 JSON 加载
        bool loadFromJson(const QJsonObject& json);
        // 保存到 JSON
        QJsonObject toJson() const;
        // 验证配置
        bool validate();
    };
    
    struct ChannelMapping {
        unsigned int vector_channel = 0;
        unsigned int zlgcan_channel = 0;
        bool bidirectional = true;
        unsigned int filter_id_min = 0;
        unsigned int filter_id_max = 0x7FF;
        bool enable_can_fd = true;
        bool enabled = true;
        
        // 验证映射是否有效
        bool isValid() const {
            return filter_id_min <= filter_id_max;
        }
        
        // 检查 CAN ID 是否通过过滤
        bool passesFilter(unsigned int can_id) const {
            return can_id >= filter_id_min && can_id <= filter_id_max;
        }
        
        // 从 JSON 加载
        bool loadFromJson(const QJsonObject& json);
        // 保存到 JSON
        QJsonObject toJson() const;
    };
    
    struct BridgeSettings {
        QVector<ChannelMapping> channel_mappings;
        bool enable_logging = true;
        QString log_level = "info";
        bool error_recovery = true;
        unsigned int statistics_interval = 60; // 秒
        unsigned int max_queue_size = 1000;
        unsigned int queue_flush_interval = 100; // 毫秒
        
        // 从 JSON 加载
        bool loadFromJson(const QJsonObject& json);
        // 保存到 JSON
        QJsonObject toJson() const;
        // 验证配置
        bool validate();
        
        // 根据 Vector 通道查找映射
        QVector<const ChannelMapping*> findMappingsByVectorChannel(unsigned int channel) const;
        
        // 根据 ZLG CAN 通道查找映射
        QVector<const ChannelMapping*> findMappingsByZlgcanChannel(unsigned int channel) const;
        
        // 检查是否有双向映射
        bool hasBidirectionalMappings() const;
    };
    
    // 加载配置文件
    bool loadFromFile(const QString& filepath);
    
    // 保存配置文件
    bool saveToFile(const QString& filepath) const;
    
    // 从 JSON 对象加载
    bool loadFromJson(const QJsonObject& json);
    
    // 转换为 JSON 对象
    QJsonObject toJson() const;
    
    // 验证配置
    bool validate();
    
    // 获取默认配置（当文件不存在时使用）
    static BridgeConfig* getDefaultConfig();
    
    // 配置访问器
    const VectorConfig& getVectorConfig() const { return m_vector_config; }
    const ZlgcanConfig& getZlgcanConfig() const { return m_zlgcan_config; }
    const BridgeSettings& getBridgeSettings() const { return m_bridge_settings; }
    
    // 设置配置
    void setVectorConfig(const VectorConfig& config) { m_vector_config = config; }
    void setZlgcanConfig(const ZlgcanConfig& config) { m_zlgcan_config = config; }
    void setBridgeSettings(const BridgeSettings& settings) { m_bridge_settings = settings; }
    
    // 获取配置文件的绝对路径
    QString getConfigFilePath() const { return m_config_file_path; }
    
    // 检查配置是否已加载
    bool isLoaded() const { return m_loaded; }
    
    // 获取错误信息
    QString getLastError() const { return m_last_error; }
    
    // 创建默认配置文件
    static bool createDefaultConfigFile(const QString& filepath);
    
    // 禁用拷贝构造函数和赋值运算符
    BridgeConfig(const BridgeConfig&) = delete;
    BridgeConfig& operator=(const BridgeConfig&) = delete;
    
signals:
    void configChanged();
    void configLoadError(const QString& error);
    
private:
    VectorConfig m_vector_config;
    ZlgcanConfig m_zlgcan_config;
    BridgeSettings m_bridge_settings;
    
    QString m_config_file_path;
    bool m_loaded = false;
    QString m_last_error;
    
    // 从 JSON 加载各个部分
    bool loadVectorConfig(const QJsonObject& json);
    bool loadZlgcanConfig(const QJsonObject& json);
    bool loadBridgeSettings(const QJsonObject& json);
};

// 内联实现一些简单的方法
inline bool BridgeConfig::VectorConfig::loadFromJson(const QJsonObject& json) {
    baud_rate = json.value("baud_rate").toInt(baud_rate);
    enable_can_fd = json.value("enable_can_fd").toBool(enable_can_fd);
    can_fd_mode_no_iso = json.value("can_fd_mode_no_iso").toBool(can_fd_mode_no_iso);
    tx_batch_size = static_cast<size_t>(json.value("tx_batch_size").toInt(static_cast<int>(tx_batch_size)));
    tx_flush_ms = json.value("tx_flush_ms").toInt(tx_flush_ms);
    
    enabled_channels.clear();
    QJsonArray channels_array = json.value("enabled_channels").toArray();
    for (const QJsonValue& val : channels_array) {
        enabled_channels.append(val.toInt());
    }
    
    return validate();
}

inline QJsonObject BridgeConfig::VectorConfig::toJson() const {
    QJsonObject json;
    json["baud_rate"] = static_cast<int>(baud_rate);
    json["enable_can_fd"] = enable_can_fd;
    json["can_fd_mode_no_iso"] = can_fd_mode_no_iso;
    json["tx_batch_size"] = static_cast<int>(tx_batch_size);
    json["tx_flush_ms"] = static_cast<int>(tx_flush_ms);
    
    QJsonArray channels_array;
    for (unsigned int channel : enabled_channels) {
        channels_array.append(static_cast<int>(channel));
    }
    json["enabled_channels"] = channels_array;
    
    return json;
}

inline bool BridgeConfig::VectorConfig::validate() {
    if (baud_rate == 0) return false;
    if (tx_batch_size == 0) return false;
    return true;
}

inline bool BridgeConfig::ZlgcanConfig::loadFromJson(const QJsonObject& json) {
    driver_config.device_type = json.value("device_type").toInt(driver_config.device_type);
    driver_config.device_index = json.value("device_index").toInt(driver_config.device_index);
    driver_config.baud_rate = json.value("baud_rate").toInt(driver_config.baud_rate);
    driver_config.enable_can_fd = json.value("enable_can_fd").toBool(driver_config.enable_can_fd);
    driver_config.can_fd_arb_baud = json.value("can_fd_arb_baud").toInt(driver_config.can_fd_arb_baud);
    driver_config.can_fd_data_baud = json.value("can_fd_data_baud").toInt(driver_config.can_fd_data_baud);
    driver_config.auto_recovery = json.value("auto_recovery").toBool(driver_config.auto_recovery);
    driver_config.tx_batch_size = static_cast<size_t>(json.value("tx_batch_size").toInt(static_cast<int>(driver_config.tx_batch_size)));
    driver_config.tx_flush_ms = json.value("tx_flush_ms").toInt(driver_config.tx_flush_ms);
    driver_config.receive_timeout_ms = json.value("receive_timeout_ms").toInt(driver_config.receive_timeout_ms);
    driver_config.receive_buffer_size = static_cast<size_t>(json.value("receive_buffer_size").toInt(static_cast<int>(driver_config.receive_buffer_size)));
    
    driver_config.enabled_channels.clear();
    QJsonArray channels_array = json.value("enabled_channels").toArray();
    for (const QJsonValue& val : channels_array) {
        driver_config.enabled_channels.push_back(val.toInt());
    }
    
    return validate();
}

inline QJsonObject BridgeConfig::ZlgcanConfig::toJson() const {
    QJsonObject json;
    json["device_type"] = static_cast<int>(driver_config.device_type);
    json["device_index"] = static_cast<int>(driver_config.device_index);
    json["baud_rate"] = static_cast<int>(driver_config.baud_rate);
    json["enable_can_fd"] = driver_config.enable_can_fd;
    json["can_fd_arb_baud"] = static_cast<int>(driver_config.can_fd_arb_baud);
    json["can_fd_data_baud"] = static_cast<int>(driver_config.can_fd_data_baud);
    json["auto_recovery"] = driver_config.auto_recovery;
    json["tx_batch_size"] = static_cast<int>(driver_config.tx_batch_size);
    json["tx_flush_ms"] = static_cast<int>(driver_config.tx_flush_ms);
    json["receive_timeout_ms"] = driver_config.receive_timeout_ms;
    json["receive_buffer_size"] = static_cast<int>(driver_config.receive_buffer_size);
    
    QJsonArray channels_array;
    for (unsigned int channel : driver_config.enabled_channels) {
        channels_array.append(static_cast<int>(channel));
    }
    json["enabled_channels"] = channels_array;
    
    return json;
}

inline bool BridgeConfig::ZlgcanConfig::validate() {
    return driver_config.validate();
}

inline bool BridgeConfig::ChannelMapping::loadFromJson(const QJsonObject& json) {
    vector_channel = json.value("vector_channel").toInt(vector_channel);
    zlgcan_channel = json.value("zlgcan_channel").toInt(zlgcan_channel);
    bidirectional = json.value("bidirectional").toBool(bidirectional);
    filter_id_min = json.value("filter_id_min").toInt(filter_id_min);
    filter_id_max = json.value("filter_id_max").toInt(filter_id_max);
    enable_can_fd = json.value("enable_can_fd").toBool(enable_can_fd);
    enabled = json.value("enabled").toBool(enabled);
    
    return isValid();
}

inline QJsonObject BridgeConfig::ChannelMapping::toJson() const {
    QJsonObject json;
    json["vector_channel"] = static_cast<int>(vector_channel);
    json["zlgcan_channel"] = static_cast<int>(zlgcan_channel);
    json["bidirectional"] = bidirectional;
    json["filter_id_min"] = static_cast<int>(filter_id_min);
    json["filter_id_max"] = static_cast<int>(filter_id_max);
    json["enable_can_fd"] = enable_can_fd;
    json["enabled"] = enabled;
    
    return json;
}

inline bool BridgeConfig::BridgeSettings::loadFromJson(const QJsonObject& json) {
    channel_mappings.clear();
    QJsonArray mappings_array = json.value("channel_mappings").toArray();
    for (const QJsonValue& val : mappings_array) {
        ChannelMapping mapping;
        if (mapping.loadFromJson(val.toObject())) {
            channel_mappings.append(mapping);
        }
    }
    
    enable_logging = json.value("enable_logging").toBool(enable_logging);
    log_level = json.value("log_level").toString(log_level);
    error_recovery = json.value("error_recovery").toBool(error_recovery);
    statistics_interval = json.value("statistics_interval").toInt(statistics_interval);
    max_queue_size = json.value("max_queue_size").toInt(max_queue_size);
    queue_flush_interval = json.value("queue_flush_interval").toInt(queue_flush_interval);
    
    return validate();
}

inline QJsonObject BridgeConfig::BridgeSettings::toJson() const {
    QJsonObject json;
    
    QJsonArray mappings_array;
    for (const ChannelMapping& mapping : channel_mappings) {
        mappings_array.append(mapping.toJson());
    }
    json["channel_mappings"] = mappings_array;
    
    json["enable_logging"] = enable_logging;
    json["log_level"] = log_level;
    json["error_recovery"] = error_recovery;
    json["statistics_interval"] = static_cast<int>(statistics_interval);
    json["max_queue_size"] = static_cast<int>(max_queue_size);
    json["queue_flush_interval"] = static_cast<int>(queue_flush_interval);
    
    return json;
}

inline bool BridgeConfig::BridgeSettings::validate() {
    // 检查映射是否有效
    for (const ChannelMapping& mapping : channel_mappings) {
        if (!mapping.isValid()) {
            return false;
        }
    }
    
    // 检查是否有重复映射
    QSet<QPair<unsigned int, unsigned int>> mapping_pairs;
    for (const ChannelMapping& mapping : channel_mappings) {
        QPair<unsigned int, unsigned int> pair(mapping.vector_channel, mapping.zlgcan_channel);
        if (mapping_pairs.contains(pair)) {
            return false;
        }
        mapping_pairs.insert(pair);
    }
    
    return true;
}

inline QVector<const BridgeConfig::ChannelMapping*> BridgeConfig::BridgeSettings::findMappingsByVectorChannel(unsigned int channel) const {
    QVector<const ChannelMapping*> result;
    for (const ChannelMapping& mapping : channel_mappings) {
        if (mapping.enabled && mapping.vector_channel == channel) {
            result.append(&mapping);
        }
    }
    return result;
}

inline QVector<const BridgeConfig::ChannelMapping*> BridgeConfig::BridgeSettings::findMappingsByZlgcanChannel(unsigned int channel) const {
    QVector<const ChannelMapping*> result;
    for (const ChannelMapping& mapping : channel_mappings) {
        if (mapping.enabled && mapping.zlgcan_channel == channel) {
            result.append(&mapping);
        }
    }
    return result;
}

inline bool BridgeConfig::BridgeSettings::hasBidirectionalMappings() const {
    for (const ChannelMapping& mapping : channel_mappings) {
        if (mapping.enabled && mapping.bidirectional) {
            return true;
        }
    }
    return false;
}
