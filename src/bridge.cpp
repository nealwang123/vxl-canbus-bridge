#include "bridge.h"
#include <QDebug>
#include "driver.h"

VxlQtBridge::VxlQtBridge(QObject *parent)
  : QObject(parent)
{
}

VxlQtBridge::~VxlQtBridge() {}

void VxlQtBridge::mapChannel(quint64 ch, const QString &name) {
  m_map.insert(ch, name);
}

void VxlQtBridge::sendToVxl(const SimpleCanFrame &frame, XLaccess channelIndex) {
  // For now just log; actual transmit will be performed by Driver::transmitMsg
  qInfo() << "Bridge: sendToVxl ch=" << channelIndex << " id=0x" << QString::number(frame.id,16)
          << " fd=" << frame.fd << " dlc=" << frame.dlc;
  // forward to any connected handler (main will connect to this signal)
  emit sendRequested(frame, (quint64)channelIndex);
}
