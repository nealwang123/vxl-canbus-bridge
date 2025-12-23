#pragma once

#define NOMINMAX
#include <windows.h>
#include <QString>
#include "vxlapi.h"
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <atomic>

class Driver {
public:
  Driver();
  ~Driver();

  // minimal init / finalize for now
  bool init(unsigned int baudRate = 500000, const QString &appName = QString("xlCANdemo"));
  void finalize();

  // expose channel list for selection
  const std::vector<XLaccess>& channels() const { return m_channels; }

  // enable notification after port and channels are configured
  bool enableNotification();

  // message notification handle (from xlSetNotification)
  HANDLE msgEvent() const { return m_msgEvent; }
  XLportHandle portHandle() const { return m_portHandle; }

  // minimal poll/tx stubs (for later expansion)
  XLstatus pollReceive(unsigned int *msgsrx, void *evt);
  // Poll CAN-FD specific receive (uses XLcanRxEvent)
  XLstatus pollCanReceive(XLcanRxEvent *evt);
  XLstatus transmitMsg(unsigned int txID, XLaccess xlChanIndex);
  // More convenient transmit wrapper accepting raw bytes
  XLstatus transmitRaw(unsigned int canId, const unsigned char *data, unsigned int dataLen, bool isFd, XLaccess xlChanIndex);
  // Asynchronous transmit (enqueue for batched sends)
  XLstatus transmitAsync(unsigned int canId, const unsigned char *data, unsigned int dataLen, bool isFd, XLaccess xlChanIndex);

  // enable/disable CAN-FD at runtime and configure channels
  bool enableCanFd(bool enable);

  // CAN FD support control (default: disabled)
  void setCanFdEnabled(bool en) { m_canFdEnabled = en; }
  bool canFdEnabled() const { return m_canFdEnabled; }
  // If true, configure CAN-FD in NO_ISO (Bosch) mode when supported
  void setCanFdModeNoIso(bool noIso) { m_canFdModeNoIso = noIso; }
  bool canFdModeNoIso() const { return m_canFdModeNoIso; }
  bool supportsCanFd() const { return m_canFdAvailable; }

  // Attempt to recover from invalid handle errors by reinitializing
  bool recoverIfInvalidHandle(XLstatus code);

  // TX batching params
  void setTxBatchParams(size_t batchSize, unsigned int flushMs) { m_txBatchSize = batchSize; m_txFlushMs = flushMs; }

private:
  HANDLE m_msgEvent;
  XLportHandle m_portHandle;
  bool m_initialized;
  // driver/config lists
  XLapiIDriverConfigV1 m_drvConfig;
  XLdeviceDrvConfigListV1 m_devConfig;
  XLchannelDrvConfigListV1 m_channelConfig;
  std::vector<XLaccess> m_channels;
  bool m_canFdEnabled;
  bool m_canFdAvailable;
  bool m_canFdModeNoIso;
  // per-channel metadata (parallel to m_channels)
  std::vector<unsigned int> m_channelInitPermissions;
  std::vector<unsigned int> m_channelCapabilities;

  // TX batching infrastructure
  struct TxMessage {
    unsigned int canId;
    bool isFd;
    unsigned int dataLen;
    unsigned char data[XL_CAN_MAX_DATA_LEN];
    XLaccess chan;
  };
  std::mutex m_txMutex;
  std::condition_variable m_txCv;
  std::deque<TxMessage> m_txQueue;
  std::thread m_txThread;
  std::atomic<bool> m_txRunning{false};
  size_t m_txBatchSize{32};
  unsigned int m_txFlushMs{5};
  bool startTxWorker();
  void stopTxWorker();
  

};
