#pragma once

#include "gui/DaemonClient.h"

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>

#include <memory>

namespace loq {

class TrayController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool trayAvailable READ trayAvailable CONSTANT)

public:
    explicit TrayController(DaemonClient& client, const QIcon& icon, QObject* parent = nullptr);
    ~TrayController() override;

    bool trayAvailable() const { return m_trayAvailable; }
    Q_INVOKABLE void showFirstHideNotice();

signals:
    void openRequested();
    void quitRequested();

private slots:
    void rebuildMenu();
    void onActivated(QSystemTrayIcon::ActivationReason reason);

private:
    DaemonClient& m_client;
    bool m_trayAvailable = false;
    std::unique_ptr<QSystemTrayIcon> m_tray;
    std::unique_ptr<QMenu> m_menu;
    QAction* m_powerAction = nullptr;
    QMenu* m_profilesMenu = nullptr;
};

} // namespace loq
