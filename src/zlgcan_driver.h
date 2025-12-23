#pragma once

#define NOMINMAX
#include <windows.h>
#include <QString>
#include "../zlgcan/zlgcan_x64/zlgcan.h"
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <atomic>

class ZlgcanDriver {
public:
    ZlgcanDriver();
    ~ZlgcanDriver();

    // Lifecycle management / 生命周期管理
    bool init(unsigned int baudRate = 500000, const QString &appName = QString("zlgcan_bridge"));
    void finalize();

    // Channel management / 通道管理
    const std::vector<UINT>& channels() const { return m_channels; }
    bool enableNotification();

    // Frame transmission / 帧传输
    ZCAN_RET_STATUS transmitAsync(unsigned int canId, const unsigned char *data, 
                                 unsigned int dataLen, bool isFd, UINT channelIndex);

    // Frame reception / 帧接收
    ZCAN_RET_STATUS pollReceive(ZCAN_Receive_Data *pReceive, UINT len, int waitTime = 0);
    ZCAN_RET_STATUS pollReceiveFD(ZCAN_ReceiveFD_Data *pReceive, UINT len, int waitTime = 0);

    // Configuration / 配置
    bool canFdEnabled() const { return m_canFdEnabled; }
    void setCanFdEnabled(bool enabled) { m_canFdEnabled = enabled; }

    // Error recovery / 错误恢复
    bool recoverIfDeviceError(ZCAN_RET_STATUS status);

    // Batching configuration / 批处理配置
    void setTxBatchParams(size_t batchSize, unsigned int flushMs);

    // Error string conversion / 错误字符串转换
    static QString getErrorString(ZCAN_RET_STATUS status);

private:
    DEVICE_HANDLE m_deviceHandle;
    std::vector<CHANNEL_HANDLE> m_channelHandles;
    std::vector<UINT> m_channels;
    bool m_canFdEnabled;
    bool m_initialized;

    // Device information / 设备信息
    ZCAN_DEVICE_INFO m_deviceInfo;

    // Async transmission infrastructure / 异步传输基础设施
    struct TxMessage {
        unsigned int canId;
        bool isFd;
        unsigned int dataLen;
        unsigned char data[CANFD_MAX_DLEN];
        UINT channelIndex;
    };

    std::thread m_txThread;
    std::mutex m_txMutex;
    std::condition_variable m_txCv;
    std::deque<TxMessage> m_txQueue;
    std::atomic<bool> m_txRunning{false};
    size_t m_txBatchSize{32};
    unsigned int m_txFlushMs{5};

    // Internal methods / 内部方法
    bool startTxWorker();
    void stopTxWorker();
    bool initializeChannels();
    bool configureChannel(UINT channelIndex, CHANNEL_HANDLE channelHandle);
};