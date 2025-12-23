#include "driver.h"
#include <stdio.h>
#include <algorithm>
#include <map>

Driver::Driver()
  : m_msgEvent(NULL)
  , m_portHandle(XL_INVALID_PORTHANDLE)
  , m_initialized(false)
  , m_canFdEnabled(false) // will enable during init explicitly
  , m_canFdAvailable(false)
  , m_canFdModeNoIso(false)
{
}

Driver::~Driver() {
  finalize();
}

bool Driver::init(unsigned int /*baudRate*/, const QString &/*appName*/) {
  XLstatus xlStatus = xlOpenDriver();
  if (xlStatus != XL_SUCCESS) {
    printf("xlOpenDriver failed: %s\n", xlGetErrorString(xlStatus));
    return false;
  }
  // Create driver config first so we can detect CAN-FD capabilities and choose
  // the appropriate port interface version and RX queue size (matching xlCANdemo.c behavior)
  xlStatus = xlCreateDriverConfig(XL_IDRIVER_CONFIG_VERSION_1, (struct XLIDriverConfig*)&m_drvConfig);
  if (xlStatus != XL_SUCCESS) {
    printf("xlCreateDriverConfig failed: %s\n", xlGetErrorString(xlStatus));
    xlCloseDriver();
    return false;
  }

  xlStatus = m_drvConfig.fctGetDeviceConfig(m_drvConfig.configHandle, &m_devConfig);
  if (xlStatus != XL_SUCCESS) {
    printf("fctGetDeviceConfig failed: %s\n", xlGetErrorString(xlStatus));
    xlDestroyDriverConfig(m_drvConfig.configHandle);
    xlCloseDriver();
    return false;
  }

  xlStatus = m_drvConfig.fctGetChannelConfig(m_drvConfig.configHandle, &m_channelConfig);
  if (xlStatus != XL_SUCCESS) {
    printf("fctGetChannelConfig failed: %s\n", xlGetErrorString(xlStatus));
    xlDestroyDriverConfig(m_drvConfig.configHandle);
    xlCloseDriver();
    return false;
  }

  // scan channels for CAN-FD capability to pick interface/version
  for (unsigned int devIdx = 0; devIdx < m_devConfig.count; ++devIdx) {
    const XLdeviceDrvConfigV1* device = &m_devConfig.item[devIdx];
    for (unsigned int ch = 0; ch < device->channelList.count; ++ch) {
      const XLchannelDrvConfigV1* channel = &device->channelList.item[ch];
      if (channel->channelBusActiveCapabilities & XL_BUS_TYPE_CAN) {
        if ((channel->channelCapabilities & XL_CHANNEL_FLAG_EX1_CANFD_ISO_SUPPORT) ||
            (channel->channelCapabilities & XL_CHANNEL_FLAG_EX1_CANFD_BOSCH_SUPPORT) ||
            (channel->channelCapabilities & XL_CHANNEL_FLAG_CANFD_ISO_SUPPORT) ||
            (channel->channelCapabilities & XL_CHANNEL_FLAG_CANFD_BOSCH_SUPPORT)) {
          m_canFdAvailable = true;
        }
      }
    }
  }

  // Create a port using FD-capable config when available (matches sample behavior)
  const unsigned int RX_QUEUE_SIZE = 4096;
  const unsigned int RX_QUEUE_SIZE_FD = 16384;
  unsigned int rxQueue = m_canFdAvailable ? RX_QUEUE_SIZE_FD : RX_QUEUE_SIZE;
  unsigned int interfaceVer = m_canFdAvailable ? XL_INTERFACE_VERSION_V4 : XL_INTERFACE_VERSION_V3;
  xlStatus = xlCreatePort(&m_portHandle, "xlCANdemo_qt6", rxQueue, interfaceVer, XL_BUS_TYPE_CAN);
  if (xlStatus != XL_SUCCESS) {
    printf("xlCreatePort failed: %s\n", xlGetErrorString(xlStatus));
    xlDestroyDriverConfig(m_drvConfig.configHandle);
    xlCloseDriver();
    return false;
  } else {
    printf("xlCreatePort succeeded, PH=0x%llx (rxQueue=%u, IF=%u)\n", (unsigned long long)m_portHandle, rxQueue, interfaceVer);
  }

  // Notifications (xlSetNotification) should be enabled after port finalization and
  // channels are added. Call enableNotification() later when ready.

  m_initialized = true;

  // Add CAN channels to port
  for (unsigned int devIdx = 0; devIdx < m_devConfig.count; ++devIdx) {
    const XLdeviceDrvConfigV1* device = &m_devConfig.item[devIdx];
    for (unsigned int ch = 0; ch < device->channelList.count; ++ch) {
      const XLchannelDrvConfigV1* channel = &device->channelList.item[ch];
      if (channel->channelBusActiveCapabilities & XL_BUS_TYPE_CAN) {
        // detect CAN-FD capability
        if ((channel->channelCapabilities & XL_CHANNEL_FLAG_EX1_CANFD_ISO_SUPPORT) ||
            (channel->channelCapabilities & XL_CHANNEL_FLAG_EX1_CANFD_BOSCH_SUPPORT) ||
            (channel->channelCapabilities & XL_CHANNEL_FLAG_CANFD_ISO_SUPPORT) ||
            (channel->channelCapabilities & XL_CHANNEL_FLAG_CANFD_BOSCH_SUPPORT)) {
          m_canFdAvailable = true;
          // note: CAN-FD enabled by default
          printf("Note: channel %u supports CAN FD\n", channel->channelIndex);
        }
        unsigned int permission = 0;
        xlStatus = xlAddChannelToPort(m_portHandle, channel->channelIndex, 1, &permission, XL_BUS_TYPE_CAN);
        if (xlStatus == XL_SUCCESS) {
          printf("Added channel %u to port\n", channel->channelIndex);
          m_channels.push_back(channel->channelIndex);
          m_channelInitPermissions.push_back(permission);
          m_channelCapabilities.push_back(channel->channelCapabilities);
        }
      }
    }
  }

  if (m_channels.empty()) {
    printf("No CAN channels found or added to port\n");
    xlDestroyDriverConfig(m_drvConfig.configHandle);
    xlClosePort(m_portHandle);
    xlCloseDriver();
    return false;
  }

  // Print channel summary (index, channel id, initPermission, capabilities)
  printf("Channel summary:\n");
  for (size_t i = 0; i < m_channels.size(); ++i) {
    printf("  idx=%zu ch=%llu initPerm=%u caps=0x%08x\n", i, (unsigned long long)m_channels[i], m_channelInitPermissions[i], m_channelCapabilities[i]);
  }

  // Finalize port
  xlStatus = xlFinalizePort(m_portHandle);
  if (xlStatus != XL_SUCCESS) {
    printf("xlFinalizePort failed: %s\n", xlGetErrorString(xlStatus));
    xlDestroyDriverConfig(m_drvConfig.configHandle);
    xlClosePort(m_portHandle);
    xlCloseDriver();
    return false;
  }

  // If CAN-FD capable channels exist, configure them now (we enable by default)
  if (m_canFdAvailable) {
    if (!enableCanFd(true)) {
      printf("Warning: enabling CAN-FD failed\n");
      // continue, but CAN-FD may not be active
    }
  }

  // Enable notification now that port is finalized
  if (!enableNotification()) {
    printf("enableNotification failed after finalize\n");
    // continue but warn
  }

  // Activate all channels so we can receive
  xlStatus = xlActivateChannel(m_portHandle, XL_USE_ALL_CHANNELS, XL_BUS_TYPE_CAN, XL_ACTIVATE_RESET_CLOCK);
  if (xlStatus != XL_SUCCESS) {
    printf("xlActivateChannel failed: %s\n", xlGetErrorString(xlStatus));
    // continue; user may not have init permission
  }

  return true;
}

bool Driver::enableNotification() {
  if (!m_initialized) return false;
  XLstatus xlStatus = xlSetNotification(m_portHandle, &m_msgEvent, 1);
  if (xlStatus != XL_SUCCESS) {
    printf("xlSetNotification failed: %s\n", xlGetErrorString(xlStatus));
    return false;
  }
  // start TX worker after notifications are enabled and port is usable
  startTxWorker();
  return true;
}

void Driver::finalize() {
  if (!m_initialized) return;
  // stop TX worker first
  stopTxWorker();
  // Deactivate and close port
  xlDeactivateChannel(m_portHandle, XL_USE_ALL_CHANNELS);
  if (m_portHandle != XL_INVALID_PORTHANDLE) {
    xlClosePort(m_portHandle);
    m_portHandle = XL_INVALID_PORTHANDLE;
  }
  // destroy driver config
  if (m_drvConfig.configHandle) {
    xlDestroyDriverConfig(m_drvConfig.configHandle);
  }
  xlCloseDriver();
  m_initialized = false;
}

XLstatus Driver::pollReceive(unsigned int *msgsrx, void *evt) {
  if (!m_initialized) return XL_ERR_INVALID_PORT;
  // Assume evt points to XLevent or XLcanRxEvent depending on configuration
  // If port was created for CAN-FD (V4), prefer xlReceive for legacy XLevent
  // and xlCanReceive for CAN-FD specific events. The caller should choose
  // the appropriate poll method. Here we keep backward compatibility and
  // call xlReceive.
  return xlReceive(m_portHandle, msgsrx, (XLevent*)evt);
}

XLstatus Driver::pollCanReceive(XLcanRxEvent *evt) {
  if (!m_initialized) return XL_ERR_INVALID_PORT;
  if (!m_canFdAvailable) return XL_ERR_NOT_IMPLEMENTED;
  return xlCanReceive(m_portHandle, evt);
}

XLstatus Driver::transmitMsg(unsigned int /*txID*/, XLaccess /*xlChanIndex*/) {
  // Minimal stub kept for compatibility
  return XL_SUCCESS;
}

XLstatus Driver::transmitRaw(unsigned int canId, const unsigned char *data, unsigned int dataLen, bool isFd, XLaccess xlChanIndex) {
  if (!m_initialized) return XL_ERR_INVALID_PORT;
  if (isFd) {
    // Build XLcanTxEvent with EDL and DLC appropriate
    XLcanTxEvent txEvt;
    memset(&txEvt, 0, sizeof(txEvt));
    txEvt.tag = XL_CAN_EV_TAG_TX_MSG;
    txEvt.tagData.canMsg.canId = canId;
    txEvt.tagData.canMsg.msgFlags = XL_CAN_TXMSG_FLAG_EDL | XL_CAN_TXMSG_FLAG_BRS;
    // convert dataLen to DLC (up to 15 for 64 bytes)
    unsigned char dlc = (unsigned char)(dataLen <= 8 ? dataLen : 15);
    txEvt.tagData.canMsg.dlc = dlc;
    unsigned int copyLen = (unsigned int)std::min<size_t>(dataLen, XL_CAN_MAX_DATA_LEN);
    for (unsigned int i = 0; i < copyLen; ++i) txEvt.tagData.canMsg.data[i] = data[i];
    unsigned int cntSent = 0;
    XLstatus st = xlCanTransmitEx(m_portHandle, xlChanIndex, 1, &cntSent, &txEvt);
    return st;
  } else {
    // Legacy XLevent
    XLevent xlEvt;
    memset(&xlEvt, 0, sizeof(xlEvt));
    xlEvt.tag = XL_TRANSMIT_MSG;
    xlEvt.tagData.msg.id = canId;
    xlEvt.tagData.msg.dlc = (unsigned char)(dataLen <=8 ? dataLen : 8);
    xlEvt.tagData.msg.flags = 0;
    unsigned int copyLen = (unsigned int)std::min<size_t>(dataLen, 8u);
    for (unsigned int i = 0; i < copyLen; ++i) xlEvt.tagData.msg.data[i] = data[i];
    unsigned int n = 1;
    XLstatus st = xlCanTransmit(m_portHandle, xlChanIndex, &n, &xlEvt);
    return st;
  }
}

XLstatus Driver::transmitAsync(unsigned int canId, const unsigned char *data, unsigned int dataLen, bool isFd, XLaccess xlChanIndex) {
  if (!m_initialized) return XL_ERR_INVALID_PORT;
  TxMessage m;
  m.canId = canId;
  m.isFd = isFd;
  m.dataLen = (unsigned int)std::min<size_t>(dataLen, XL_CAN_MAX_DATA_LEN);
  m.chan = xlChanIndex;
  memset(m.data, 0, XL_CAN_MAX_DATA_LEN);
  if (data && m.dataLen) memcpy(m.data, data, m.dataLen);

  {
    std::lock_guard<std::mutex> lk(m_txMutex);
    m_txQueue.push_back(m);
  }
  m_txCv.notify_one();
  return XL_SUCCESS;
}

bool Driver::enableCanFd(bool enable) {
  if (enable == m_canFdEnabled) return true;
  if (enable && !m_canFdAvailable) {
    printf("Cannot enable CAN FD: no channel with CAN FD capability found\n");
    return false;
  }

  // Deactivate channels before changing configuration
  xlDeactivateChannel(m_portHandle, XL_USE_ALL_CHANNELS);

  bool ok = true;
  if (enable) {
    // configure each channel that supports CAN FD and where we have init permission
    for (size_t i = 0; i < m_channels.size(); ++i) {
      unsigned int chCaps = m_channelCapabilities[i];
      if ((chCaps & XL_CHANNEL_FLAG_EX1_CANFD_ISO_SUPPORT) ||
          (chCaps & XL_CHANNEL_FLAG_EX1_CANFD_BOSCH_SUPPORT) ||
          (chCaps & XL_CHANNEL_FLAG_CANFD_ISO_SUPPORT) ||
          (chCaps & XL_CHANNEL_FLAG_CANFD_BOSCH_SUPPORT)) {
        if (m_channelInitPermissions[i] == 0) {
          printf("Skipping channel %u: no init permission\n", m_channels[i]);
          continue;
        }
        XLcanFdConf fdParams;
        memset(&fdParams, 0, sizeof(fdParams));
        // default values (based on example)
        fdParams.arbitrationBitRate = 1000000;
        fdParams.tseg1Abr = 6;
        fdParams.tseg2Abr = 3;
        fdParams.sjwAbr = 2;
        fdParams.dataBitRate = fdParams.arbitrationBitRate * 2;
        fdParams.tseg1Dbr = 6;
        fdParams.tseg2Dbr = 3;
        fdParams.sjwDbr = 2;
        // no-ISO option only if BOSCH support present (leave off by default)
        if (chCaps & XL_CHANNEL_FLAG_EX1_CANFD_BOSCH_SUPPORT) {
          // If user requested no-ISO (Bosch) mode, set option accordingly
          if (m_canFdModeNoIso) {
            fdParams.options = CANFD_CONFOPT_NO_ISO;
          }
        }
        XLstatus st = xlCanFdSetConfiguration(m_portHandle, m_channels[i], &fdParams);
        if (st != XL_SUCCESS) {
          printf("xlCanFdSetConfiguration failed for channel %u: %s\n", m_channels[i], xlGetErrorString(st));
          ok = false;
        } else {
          printf("Configured CAN-FD on channel %u (AB=%u DB=%u)\n", m_channels[i], fdParams.arbitrationBitRate, fdParams.dataBitRate);
        }
      }
    }
  }

  // Reactivate channels
  XLstatus st2 = xlActivateChannel(m_portHandle, XL_USE_ALL_CHANNELS, XL_BUS_TYPE_CAN, XL_ACTIVATE_RESET_CLOCK);
  if (st2 != XL_SUCCESS) {
    printf("xlActivateChannel failed after CAN-FD change: %s\n", xlGetErrorString(st2));
    ok = false;
  }

  m_canFdEnabled = enable;
  return ok;
}

bool Driver::startTxWorker() {
  if (m_txRunning.load()) return true;
  m_txRunning.store(true);
  m_txThread = std::thread([this]() {
    while (m_txRunning.load()) {
      std::vector<TxMessage> batch;
      {
        std::unique_lock<std::mutex> lk(this->m_txMutex);
        if (this->m_txQueue.size() < this->m_txBatchSize) {
          this->m_txCv.wait_for(lk, std::chrono::milliseconds(this->m_txFlushMs));
        }
        size_t n = std::min<size_t>(this->m_txQueue.size(), this->m_txBatchSize);
        for (size_t i = 0; i < n; ++i) { batch.push_back(std::move(this->m_txQueue.front())); this->m_txQueue.pop_front(); }
      }
      if (batch.empty()) continue;

      // Group by channel
      std::map<XLaccess, std::vector<XLcanTxEvent>> groups;
      for (const auto &msg : batch) {
        XLcanTxEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.tag = XL_CAN_EV_TAG_TX_MSG;
        ev.tagData.canMsg.canId = msg.canId;
        if (msg.isFd) ev.tagData.canMsg.msgFlags = XL_CAN_TXMSG_FLAG_EDL | XL_CAN_TXMSG_FLAG_BRS;
        else ev.tagData.canMsg.msgFlags = 0;
        unsigned char dlc = (unsigned char)(msg.dataLen <= 8 ? msg.dataLen : 15);
        ev.tagData.canMsg.dlc = dlc;
        unsigned int copyLen = (unsigned int)std::min<size_t>(msg.dataLen, XL_CAN_MAX_DATA_LEN);
        for (unsigned int i = 0; i < copyLen; ++i) ev.tagData.canMsg.data[i] = msg.data[i];
        groups[msg.chan].push_back(std::move(ev));
      }

      // Transmit per channel
      for (auto &g : groups) {
        XLaccess ch = g.first;
        auto &vec = g.second;
        unsigned int sent = 0;
        XLstatus st = xlCanTransmitEx(m_portHandle, ch, (unsigned int)vec.size(), &sent, vec.data());
        if (st != XL_SUCCESS) {
          printf("xlCanTransmitEx failed on channel %llu: %s\n", (unsigned long long)ch, xlGetErrorString(st));
        }
      }
    }

    // flush remaining messages before exit
    std::vector<TxMessage> rem;
    {
      std::lock_guard<std::mutex> lk(this->m_txMutex);
      while (!this->m_txQueue.empty()) { rem.push_back(std::move(this->m_txQueue.front())); this->m_txQueue.pop_front(); }
    }
    if (!rem.empty()) {
      std::map<XLaccess, std::vector<XLcanTxEvent>> groups;
      for (const auto &msg : rem) {
        XLcanTxEvent ev; memset(&ev,0,sizeof(ev)); ev.tag = XL_CAN_EV_TAG_TX_MSG; ev.tagData.canMsg.canId = msg.canId;
        if (msg.isFd) ev.tagData.canMsg.msgFlags = XL_CAN_TXMSG_FLAG_EDL | XL_CAN_TXMSG_FLAG_BRS; else ev.tagData.canMsg.msgFlags = 0;
        unsigned char dlc = (unsigned char)(msg.dataLen <= 8 ? msg.dataLen : 15);
        ev.tagData.canMsg.dlc = dlc; unsigned int copyLen = (unsigned int)std::min<size_t>(msg.dataLen, XL_CAN_MAX_DATA_LEN);
        for (unsigned int i = 0; i < copyLen; ++i) ev.tagData.canMsg.data[i] = msg.data[i];
        groups[msg.chan].push_back(std::move(ev));
      }
      for (auto &g : groups) {
        unsigned int sent = 0; XLstatus st = xlCanTransmitEx(m_portHandle, g.first, (unsigned int)g.second.size(), &sent, g.second.data());
        if (st != XL_SUCCESS) printf("xlCanTransmitEx flush failed on channel %llu: %s\n", (unsigned long long)g.first, xlGetErrorString(st));
      }
    }

  });
  return true;
}

void Driver::stopTxWorker() {
  if (!m_txRunning.load()) return;
  m_txRunning.store(false);
  m_txCv.notify_all();
  if (m_txThread.joinable()) m_txThread.join();
}

bool Driver::recoverIfInvalidHandle(XLstatus code) {
  if (code != XL_ERR_INVALID_HANDLE) return false;
  printf("Recovering from XL_ERR_INVALID_HANDLE: reinitializing driver...\n");
  // Attempt simple re-init: finalize and init again
  finalize();
  bool ok = init();
  if (!ok) printf("Driver re-init failed during recovery\n");
  return ok;
}
