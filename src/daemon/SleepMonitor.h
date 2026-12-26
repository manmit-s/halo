#pragma once

#include <QObject>

namespace loq {

class SleepMonitor final : public QObject {
    Q_OBJECT

public:
    explicit SleepMonitor(QObject* parent = nullptr);

    bool isActive() const { return m_active; }

signals:
    void prepareForSleep(bool goingToSleep);

private slots:
    void onPrepareForSleep(bool goingToSleep);

private:
    bool m_active = false;
};

} // namespace loq
