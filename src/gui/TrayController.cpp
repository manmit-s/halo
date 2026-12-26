#include "gui/TrayController.h"

#include <QVariantMap>

namespace loq {

TrayController::TrayController(DaemonClient& client, const QIcon& icon, QObject* parent)
    : QObject(parent)
    , m_client(client)
    , m_trayAvailable(QSystemTrayIcon::isSystemTrayAvailable()) {
    if (!m_trayAvailable) {
        return;
    }

    m_menu = std::make_unique<QMenu>();
    m_profilesMenu = m_menu->addMenu(QStringLiteral("Profiles"));
    m_menu->addSeparator();

    m_powerAction = m_menu->addAction(QStringLiteral("Lights Off"));
    connect(m_powerAction, &QAction::triggered, this, [this]() {
        m_client.setPower(!m_client.powerOn());
    });

    m_menu->addSeparator();

    QAction* openAction = m_menu->addAction(QStringLiteral("Open Halo"));
    connect(openAction, &QAction::triggered, this, &TrayController::openRequested);

    QAction* quitAction = m_menu->addAction(QStringLiteral("Quit GUI"));
    connect(quitAction, &QAction::triggered, this, &TrayController::quitRequested);

    m_tray = std::make_unique<QSystemTrayIcon>(icon, this);
    m_tray->setToolTip(QStringLiteral("Halo"));
    m_tray->setContextMenu(m_menu.get());
    connect(m_tray.get(), &QSystemTrayIcon::activated, this, &TrayController::onActivated);

    connect(&m_client, &DaemonClient::profilesChanged, this, &TrayController::rebuildMenu);
    connect(&m_client, &DaemonClient::stateChanged, this, &TrayController::rebuildMenu);

    rebuildMenu();
    m_tray->show();
}

TrayController::~TrayController() = default;

void TrayController::rebuildMenu() {
    if (!m_trayAvailable || !m_profilesMenu || !m_powerAction) {
        return;
    }

    m_powerAction->setText(m_client.powerOn() ? QStringLiteral("Turn Lights Off") : QStringLiteral("Turn Lights On"));

    m_profilesMenu->clear();
    const QVariantList list = m_client.profiles();
    if (list.isEmpty()) {
        QAction* empty = m_profilesMenu->addAction(QStringLiteral("(No saved profiles)"));
        empty->setEnabled(false);
        return;
    }

    for (const QVariant& item : list) {
        const QString name = item.toMap().value(QStringLiteral("name")).toString();
        QAction* act = m_profilesMenu->addAction(name);
        connect(act, &QAction::triggered, this, [this, name]() {
            m_client.loadProfile(name);
        });
    }
}

void TrayController::onActivated(QSystemTrayIcon::ActivationReason reason) {
    if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
        emit openRequested();
    }
}

void TrayController::showFirstHideNotice() {
    if (!m_trayAvailable || !m_tray) {
        return;
    }
    m_tray->showMessage(
        QStringLiteral("Halo"),
        QStringLiteral("Minimized to tray. Quit in the tray closes only the window; the daemon keeps running."),
        QSystemTrayIcon::Information,
        5000);
}

} // namespace loq
