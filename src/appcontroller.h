#pragma once

#include <QObject>
#include "vxlservice.h"

class AppController : public QObject {
  Q_OBJECT
public:
  explicit AppController(QObject *parent = nullptr);
  ~AppController();

  bool init(bool selftest, size_t batchSize = 64, unsigned int flushMs = 2);
  void start();

signals:
  void quitRequested();

private slots:
  void onBridgeError(const QString &what);

private:
  VxlService *m_service{nullptr};
  bool m_selftest{false};
  size_t m_batchSize{64};
  unsigned int m_flushMs{2};
};
