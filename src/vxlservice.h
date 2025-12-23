#pragma once

#include <QObject>
#include <QWinEventNotifier>
#include "driver.h"
#include "bridge.h"
#include <QVector>

class VxlService : public QObject {
  Q_OBJECT
public:
  explicit VxlService(QObject *parent = nullptr);
  ~VxlService();

  bool init();
  void finalize();

  bool enableNotification();
  HANDLE msgEvent() const { return m_driver.msgEvent(); }

  // forward useful driver helpers
  void setTxBatchParams(size_t batchSize, unsigned int flushMs) { m_driver.setTxBatchParams(batchSize, flushMs); }
  bool canFdEnabled() const { return m_driver.canFdEnabled(); }
  const std::vector<XLaccess>& channels() const { return m_driver.channels(); }
  // Compatibility API: provide Qt-friendly channels list and legacy adapter-style send
  QVector<quint64> channelsQ() const;
  Q_SLOT void sendFrame(const SimpleCanFrame &frame, quint64 channelIndex);
  XLstatus transmitAsync(unsigned int canId, const unsigned char *data, unsigned int dataLen, bool isFd, XLaccess xlChanIndex) { return m_driver.transmitAsync(canId, data, dataLen, isFd, xlChanIndex); }
  bool recoverIfInvalidHandle(XLstatus st) { return m_driver.recoverIfInvalidHandle(st); }

signals:
  void vxlFrameReceived(const SimpleCanFrame &frame, quint64 channelIndex);
  void bridgeError(const QString &what);
  // Compatibility signals (matching legacy VxlAdapter)
  void frameReceived(const SimpleCanFrame &frame, quint64 channelIndex);
  void adapterError(const QString &what);

private slots:
  void handleNotifierActivated(HANDLE h);

private:
  Driver m_driver;
  VxlQtBridge m_bridge;
  QWinEventNotifier *m_notifier{nullptr};
};
