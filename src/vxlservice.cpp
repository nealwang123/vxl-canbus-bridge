#include "vxlservice.h"
#include <QTimer>
#include <QDebug>

namespace {
// Helper structure to hold extracted CAN frame information
struct ExtractedCanFrame {
  SimpleCanFrame frame;
  quint64 channelIndex;
  quint64 timestamp;
  bool isCanFdEvent;
};

// Helper function to extract CAN frame from XLcanRxEvent (CAN-FD)
bool extractCanFrameFromCanFdEvent(const XLcanRxEvent& canEvt, ExtractedCanFrame& result) {
  if (canEvt.tag != XL_CAN_EV_TAG_RX_OK) {
    return false;
  }
  
  const auto& msg = canEvt.tagData.canRxOkMsg;
  unsigned int id = msg.canId;
  unsigned int flags = msg.msgFlags;
  unsigned int dlc = msg.dlc;
  
  // Calculate data length
  unsigned int len = 0;
  if (flags & XL_CAN_RXMSG_FLAG_EDL) {
    len = CANFD_GET_NUM_DATABYTES(dlc, 1, 0);
  } else {
    len = dlc <= 8 ? dlc : 8;
  }
  
  // Build SimpleCanFrame
  SimpleCanFrame f;
  f.id = id;
  f.fd = (flags & XL_CAN_RXMSG_FLAG_EDL);
  f.dlc = dlc;
  f.extended = false;
  f.data.clear();
  for (unsigned int i = 0; i < len && i < XL_CAN_MAX_DATA_LEN; ++i) {
    f.data.append((char)msg.data[i]);
  }
  
  result.frame = f;
  result.channelIndex = canEvt.channelIndex;
  result.timestamp = canEvt.timeStampSync;
  result.isCanFdEvent = true;
  
  return true;
}

// Helper function to extract CAN frame from XLevent (classic CAN)
bool extractCanFrameFromClassicEvent(const XLevent& xlEvent, ExtractedCanFrame& result) {
  if (xlEvent.tag != XL_CAN_EV_TAG_RX_OK) {
    return false;
  }
  
  const auto& msg = xlEvent.tagData.msg;
  unsigned int id = msg.id;
  unsigned int flags = msg.flags;
  unsigned int dlc = msg.dlc;
  
  // Calculate data length
  unsigned int len = 0;
  if (flags & XL_CAN_RXMSG_FLAG_EDL) {
    len = CANFD_GET_NUM_DATABYTES(dlc, 1, 0);
  } else {
    len = dlc <= 8 ? dlc : 8;
  }
  
  // Build SimpleCanFrame
  SimpleCanFrame f;
  f.id = id;
  f.fd = (flags & XL_CAN_RXMSG_FLAG_EDL);
  f.dlc = dlc;
  f.extended = false;
  f.data.clear();
  for (unsigned int i = 0; i < len && i < XL_CAN_MAX_DATA_LEN; ++i) {
    f.data.append((char)msg.data[i]);
  }
  
  result.frame = f;
  result.channelIndex = xlEvent.chanIndex;
  result.timestamp = xlEvent.timeStamp;
  result.isCanFdEvent = false;
  
  return true;
}

// Helper function to check if a frame should be dropped due to CAN-FD mismatch
bool shouldDropFrame(unsigned int flags, bool canFdEnabled) {
  return (flags & XL_CAN_RXMSG_FLAG_EDL) && !canFdEnabled;
}

// Helper function to log received frame
void logReceivedFrame(const ExtractedCanFrame& frameInfo) {
  const auto& f = frameInfo.frame;
  // 减少日志输出频率，改为调试级别，每10帧输出一次
  static int frameCount = 0;
  frameCount++;
  
  if (frameCount % 10 == 0) {
    QString prefix = frameInfo.isCanFdEvent ? "CAN-FD RX" : "CAN RX";
    qInfo() << QString("%1: ch=%2, id=0x%3, len=%4")
      .arg(prefix)
      .arg((int)frameInfo.channelIndex)
      .arg(QString("%1").arg(f.id, 3, 16, QChar('0')).toUpper())
      .arg(f.data.size());
  } else {
    // 其他帧只输出到调试级别
    qDebug() << QString("RX frame: ch=%1, id=0x%2, len=%3")
      .arg((int)frameInfo.channelIndex)
      .arg(QString("%1").arg(f.id, 3, 16, QChar('0')).toUpper())
      .arg(f.data.size());
  }
}

// Helper function to process CAN-FD event
bool processCanFdEvent(XLcanRxEvent& event, Driver& driver) {
  XLstatus st = driver.pollCanReceive(&event);
  if (st == XL_ERR_QUEUE_IS_EMPTY) {
    return false; // No more events
  }
  
  if (st != XL_SUCCESS) {
    qWarning() << "CanReceive error:" << st;
    if (driver.recoverIfInvalidHandle(st)) {
      qInfo() << "Driver recovered from invalid handle";
    }
    return false; // Error, stop processing
  }
  
  // Check if it's an RX_OK event
  if (event.tag != XL_CAN_EV_TAG_RX_OK) {
    const char* s = xlCanGetEventString(&event);
    if (s) {
      // 对于TX_OK事件，减少日志输出频率
      static int txEventCount = 0;
      txEventCount++;
      
      if (event.tag == XL_CAN_EV_TAG_TX_OK) {
        // 每10个TX_OK事件输出一次
        if (txEventCount % 10 == 0) {
          qDebug() << "Vector TX_OK event:" << s;
        }
      } else {
        // 对于其他非RX_OK事件（如错误事件），仍然输出
        qDebug() << "Vector event:" << s;
      }
    }
    return true; // Processed non-RX_OK event, continue
  }
  
  // Extract frame information
  ExtractedCanFrame frameInfo;
  if (!extractCanFrameFromCanFdEvent(event, frameInfo)) {
    return true; // Should not happen for RX_OK events
  }
  
  // Check if frame should be dropped due to CAN-FD mismatch
  unsigned int flags = event.tagData.canRxOkMsg.msgFlags;
  if (shouldDropFrame(flags, driver.canFdEnabled())) {
    qWarning() << "Dropped CAN-FD RX message (CAN FD disabled)";
    return true; // Dropped, continue
  }
  
  // Log and emit frame
  logReceivedFrame(frameInfo);
  
  return true; // Successfully processed
}

// Helper function to process classic CAN event
bool processClassicEvent(XLevent& event, Driver& driver) {
  unsigned int msgsrx = 1;
  XLstatus st = driver.pollReceive(&msgsrx, &event);
  if (st == XL_ERR_QUEUE_IS_EMPTY) {
    return false; // No more events
  }
  
  if (st != XL_SUCCESS) {
    qWarning() << "Receive error:" << st;
    if (driver.recoverIfInvalidHandle(st)) {
      qInfo() << "Driver recovered from invalid handle";
    }
    return false; // Error, stop processing
  }
  
  // Check if it's an RX_OK event
  if (event.tag != XL_CAN_EV_TAG_RX_OK) {
    const char* s = xlGetEventString(&event);
    if (s) {
      qDebug() << "Vector classic event:" << s;  // 改为调试级别输出
    }
    return true; // Processed non-RX_OK event, continue
  }
  
  // Extract frame information
  ExtractedCanFrame frameInfo;
  if (!extractCanFrameFromClassicEvent(event, frameInfo)) {
    return true; // Should not happen for RX_OK events
  }
  
  // Check if frame should be dropped due to CAN-FD mismatch
  unsigned int flags = event.tagData.msg.flags;
  if (shouldDropFrame(flags, driver.canFdEnabled())) {
    qWarning() << "Dropped CAN-FD RX message (CAN FD disabled)";
    return true; // Dropped, continue
  }
  
  // Log and emit frame
  logReceivedFrame(frameInfo);
  
  return true; // Successfully processed
}
} // anonymous namespace

VxlService::VxlService(QObject *parent) : QObject(parent)
{
  // forward received frames to bridge signal so UI can attach to bridge if desired
  connect(this, &VxlService::vxlFrameReceived, &m_bridge, &VxlQtBridge::vxlFrameReceived);
  connect(&m_bridge, &VxlQtBridge::bridgeError, this, &VxlService::bridgeError);
  // connect bridge send requests to driver
  connect(&m_bridge, &VxlQtBridge::sendRequested, this, [this](const SimpleCanFrame &f, quint64 ch){
    XLstatus st = m_driver.transmitAsync(f.id, (const unsigned char*)f.data.constData(), f.data.size(), f.fd, (XLaccess)ch);
    if (st != XL_SUCCESS) {
      qWarning() << "Driver transmit enqueue failed:" << st;
      emit bridgeError(QString("Driver transmit enqueue failed: %1").arg((int)st));
      // compatibility signal for legacy adapter users
      emit adapterError(QString("Driver transmit enqueue failed: %1").arg((int)st));
    }
  });
}

VxlService::~VxlService()
{
  finalize();
}

bool VxlService::init()
{
  if (!m_driver.init()) return false;

  // Map channels in bridge for display
  for (const auto &ch : m_driver.channels()) {
    m_bridge.mapChannel((quint64)ch, QString("ch_%1").arg((qulonglong)ch));
  }

  return true;
}

void VxlService::finalize()
{
  if (m_notifier) {
    m_notifier->setEnabled(false);
    delete m_notifier;
    m_notifier = nullptr;
  }
  m_driver.finalize();
}

bool VxlService::enableNotification()
{
  if (!m_driver.enableNotification()) return false;
  HANDLE h = m_driver.msgEvent();
  if (!h) return false;
  if (!m_notifier) {
    m_notifier = new QWinEventNotifier(h, this);
    connect(m_notifier, &QWinEventNotifier::activated, this, &VxlService::handleNotifierActivated);
    m_notifier->setEnabled(true);
  }
  return true;
}

QVector<quint64> VxlService::channelsQ() const
{
  QVector<quint64> out;
  for (const auto &c : m_driver.channels()) out.append((qulonglong)c);
  return out;
}

void VxlService::sendFrame(const SimpleCanFrame &frame, quint64 channelIndex)
{
  // compatibility slot: forwards to async transmit and emits adapterError on failure
  XLstatus st = m_driver.transmitAsync(frame.id, (const unsigned char*)frame.data.constData(), frame.data.size(), frame.fd, (XLaccess)channelIndex);
  if (st != XL_SUCCESS) {
    qWarning() << "VxlService::sendFrame failed:" << st;
    emit adapterError(QString("VxlService::sendFrame failed: %1").arg((int)st));
  }
}

void VxlService::handleNotifierActivated(HANDLE)
{
  // Poll driver for events and emit vxlFrameReceived
  if (m_driver.supportsCanFd()) {
    XLcanRxEvent canEvt;
    while (true) {
      // Process CAN-FD event
      bool continueProcessing = processCanFdEvent(canEvt, m_driver);
      
      if (!continueProcessing) break;
      
      // If we processed an RX_OK event, emit signals
      if (canEvt.tag == XL_CAN_EV_TAG_RX_OK) {
        ExtractedCanFrame frameInfo;
        if (extractCanFrameFromCanFdEvent(canEvt, frameInfo)) {
          // Special check for test message (id=0x123 with 64 bytes)
          if (frameInfo.frame.id == 0x123 && frameInfo.frame.data.size() == 64) {
            qInfo() << "Detected expected CAN-FD 64-byte message id=0x123";
          }
          emit vxlFrameReceived(frameInfo.frame, frameInfo.channelIndex);
          emit frameReceived(frameInfo.frame, frameInfo.channelIndex);
        }
      }
    }
  }
  else {
    XLevent xlEvent;
    while (true) {
      // Process classic CAN event
      bool continueProcessing = processClassicEvent(xlEvent, m_driver);
      
      if (!continueProcessing) break;
      
      // If we processed an RX_OK event, emit signals
      if (xlEvent.tag == XL_CAN_EV_TAG_RX_OK) {
        ExtractedCanFrame frameInfo;
        if (extractCanFrameFromClassicEvent(xlEvent, frameInfo)) {
          // Special check for test message (id=0x123 with 64 bytes)
          if (frameInfo.frame.id == 0x123 && frameInfo.frame.data.size() == 64) {
            qInfo() << "Detected expected CAN-FD 64-byte message id=0x123";
          }
          emit vxlFrameReceived(frameInfo.frame, frameInfo.channelIndex);
          emit frameReceived(frameInfo.frame, frameInfo.channelIndex);
        }
      }
    }
  }
}
