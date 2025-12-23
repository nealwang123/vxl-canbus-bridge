#include <QCoreApplication>
#include <QThread>
#include <QTimer>
#include <QDebug>
#include <QWinEventNotifier>
#include <QCommandLineParser>

#include "driver.h"
#include "bridge.h"
#include "vxlservice.h"
#include "appcontroller.h"
#include "bridge_controller.h"

void setupCommandLineParser(QCommandLineParser& parser) {
    parser.setApplicationDescription("Vector XL Driver and ZLGCAN Bridge Application");
    
    // 帮助选项
    parser.addHelpOption();
    
    // 版本选项
    parser.addVersionOption();
    
    // 配置选项
    QCommandLineOption configOption(QStringList() << "c" << "config",
                                   "Path to bridge configuration file",
                                   "config_file");
    parser.addOption(configOption);
    
    // 桥接模式选项
    QCommandLineOption bridgeModeOption("bridge-mode",
                                       "Bridge operation mode: 'vector-only', 'zlgcan-only', 'full-bridge' (default: full-bridge)",
                                       "mode",
                                       "full-bridge");
    parser.addOption(bridgeModeOption);
    
    // 自测选项
    QCommandLineOption selfTestOption(QStringList() << "t" << "selftest",
                                      "Run self-test and exit");
    parser.addOption(selfTestOption);
    
    // 批处理参数
    QCommandLineOption batchSizeOption("batch-size",
                                      "Transmit batch size (default: 64)",
                                      "size",
                                      "64");
    parser.addOption(batchSizeOption);
    
    QCommandLineOption flushMsOption("flush-ms",
                                    "Transmit flush interval in milliseconds (default: 2)",
                                    "ms",
                                    "2");
    parser.addOption(flushMsOption);
    
    // 统计间隔
    QCommandLineOption statsIntervalOption("stats-interval",
                                          "Statistics print interval in seconds (default: 60)",
                                          "seconds",
                                          "60");
    parser.addOption(statsIntervalOption);
    
    // 日志级别
    QCommandLineOption logLevelOption("log-level",
                                     "Log level: 'debug', 'info', 'warning', 'error' (default: info)",
                                     "level",
                                     "info");
    parser.addOption(logLevelOption);
}

int main(int argc, char *argv[])
{
    QCoreApplication a(argc, argv);
    
    // 注册跨线程信号槽使用的元类型
    // 注册两种名称以确保 Qt 能正确识别类型
    qRegisterMetaType<ZlgcanSimpleDriver::ReceivedFrame>("ZlgcanSimpleDriver::ReceivedFrame");
    qRegisterMetaType<ZlgcanSimpleDriver::ReceivedFrame>("ReceivedFrame");
    
    // 设置应用信息
    QCoreApplication::setApplicationName("xlCANdemo Bridge");
    QCoreApplication::setApplicationVersion("1.0.0");
    QCoreApplication::setOrganizationName("Vector");
    
    // 解析命令行
    QCommandLineParser parser;
    setupCommandLineParser(parser);
    parser.process(a);
    
    QString config_file = parser.value("config");
    QString bridge_mode = parser.value("bridge-mode");
    bool self_test = parser.isSet("selftest");
    size_t batch_size = parser.value("batch-size").toULong();
    unsigned int flush_ms = parser.value("flush-ms").toUInt();
    unsigned int stats_interval = parser.value("stats-interval").toUInt();
    QString log_level = parser.value("log-level");
    
    qInfo() << "========================================";
    qInfo() << "Vector XL Driver and ZLGCAN Bridge";
    qInfo() << "Version: 1.0.0";
    qInfo() << "========================================";
    qInfo() << "Configuration:";
    qInfo() << "  Config file:" << (config_file.isEmpty() ? "default" : config_file);
    qInfo() << "  Bridge mode:" << bridge_mode;
    qInfo() << "  Self test:" << (self_test ? "enabled" : "disabled");
    qInfo() << "  Batch size:" << batch_size;
    qInfo() << "  Flush interval:" << flush_ms << "ms";
    qInfo() << "  Stats interval:" << stats_interval << "s";
    qInfo() << "  Log level:" << log_level;
    qInfo() << "========================================";
    
    // 根据模式选择控制器
    if (bridge_mode == "vector-only" || bridge_mode == "legacy") {
        // 兼容模式：使用原始的 AppController
        qInfo() << "Running in Vector-only (legacy) mode";
        
        AppController ctrl;
        if (!ctrl.init(self_test, batch_size, flush_ms)) {
            qCritical() << "App init failed";
            return 1;
        }
        ctrl.start();
        
        int ret = a.exec();
        qInfo() << "Application exiting with code:" << ret;
        return ret;
    } else {
        // 桥接模式：使用 BridgeController
        qInfo() << "Running in bridge mode:" << bridge_mode;
        
        BridgeController bridge_ctrl;
        if (!bridge_ctrl.initialize(parser)) {
            qCritical() << "Bridge controller initialization failed";
            return 1;
        }
        
        if (!bridge_ctrl.start()) {
            qCritical() << "Bridge controller start failed";
            return 1;
        }
        
        // 连接退出信号
        QObject::connect(&bridge_ctrl, &BridgeController::quitRequested,
                        &a, &QCoreApplication::quit);
        
        int ret = a.exec();
        
        // 停止桥接控制器
        bridge_ctrl.stop();
        
        qInfo() << "========================================";
        qInfo() << "Bridge application exiting with code:" << ret;
        qInfo() << "========================================";
        
        return ret;
    }
}

#include "main.moc"
