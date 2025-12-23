#include "appcontroller.h"
#include <QCoreApplication>
#include <QTimer>
#include <QDebug>

AppController::AppController(QObject *parent) : QObject(parent)
{
  m_service = new VxlService(this);
  connect(m_service, &VxlService::bridgeError, this, &AppController::onBridgeError);
}

AppController::~AppController()
{
  if (m_service) {
    m_service->finalize();
  }
}

bool AppController::init(bool selftest, size_t batchSize, unsigned int flushMs)
{
  m_selftest = selftest;
  m_batchSize = batchSize;
  m_flushMs = flushMs;

  if (!m_service->init()) return false;
  // Apply TX batching params
  m_service->setTxBatchParams(m_batchSize, m_flushMs);
  if (!m_service->enableNotification()) {
    qInfo() << "Notification not enabled yet (will enable after port finalization).";
  }
  return true;
}

void AppController::start()
{
  if (m_selftest) {
    // schedule a burst of FD frames then quit
    QTimer::singleShot(200, [this]() {
      const auto chs = m_service->channels();
      if (!chs.empty() && m_service->canFdEnabled()) {
        SimpleCanFrame f; f.id = 0x123; f.fd = true; f.dlc = 15; f.data.resize(64);
        for (int i = 0; i < 64; ++i) f.data[i] = (char)i;
        for (int i = 0; i < 100; ++i) m_service->transmitAsync(f.id+i, (const unsigned char*)f.data.constData(), f.data.size(), f.fd, chs[0]);
        qInfo() << "Selftest: enqueued 100 CAN-FD frames on ch" << (qulonglong)chs[0];
      }
    });
    QTimer::singleShot(2000, qApp, &QCoreApplication::quit);
  }
}

void AppController::onBridgeError(const QString &what)
{
  qWarning() << "Bridge error:" << what;
}
