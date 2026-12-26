#include "daemon/SleepMonitor.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDebug>

namespace loq {

SleepMonitor::SleepMonitor(QObject* parent)
    : QObject(parent) {
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        qWarning().noquote() << QStringLiteral("System D-Bus unavailable; sleep/resume monitoring disabled: %1")
                                    .arg(bus.lastError().message());
        return;
    }

    m_active = bus.connect(
        QStringLiteral("org.freedesktop.login1"),
        QStringLiteral("/org/freedesktop/login1"),
        QStringLiteral("org.freedesktop.login1.Manager"),
        QStringLiteral("PrepareForSleep"),
        this,
        SLOT(onPrepareForSleep(bool)));

    if (!m_active) {
        qWarning().noquote() << QStringLiteral("Failed to subscribe to logind PrepareForSleep: %1")
                                    .arg(bus.lastError().message());
    } else {
        qInfo().noquote() << QStringLiteral("Subscribed to org.freedesktop.login1.Manager.PrepareForSleep.");
    }
}

void SleepMonitor::onPrepareForSleep(bool goingToSleep) {
    emit prepareForSleep(goingToSleep);
}

} // namespace loq
