#pragma once

#include <QObject>
#include <QString>
#include <QSharedPointer>
#include <QByteArray>
#include <QHash>

// Minimal frame representation (avoid QCanBus dependency to keep small)
struct SimpleCanFrame {
  unsigned int id;
  bool extended;
  bool fd;
  unsigned int dlc;
  QByteArray data;
};

class VxlQtBridge : public QObject {
  Q_OBJECT
public:
  explicit VxlQtBridge(QObject *parent = nullptr);
  ~VxlQtBridge();

  // Map a vxl channel (numeric index) to a logical name (for display/logging)
  void mapChannel(quint64 ch, const QString &name);

signals:
  // Emitted when a frame from vxl is received
  // Use quint64 for channel index in the public Qt API to avoid tying the header to vxlapi types
  void vxlFrameReceived(const SimpleCanFrame &frame, quint64 channelIndex);
  // Emitted on error
  void bridgeError(const QString &what);
  // Emitted when an external component requests to send a frame via vxl
  void sendRequested(const SimpleCanFrame &frame, quint64 channelIndex);

public slots:
  // Called by app when it wants to send a frame out via vxl
  void sendToVxl(const SimpleCanFrame &frame, quint64 channelIndex);

private:
  QHash<quint64, QString> m_map;
};
