#pragma once

#include "core/State.h"

#include <QObject>
#include <QString>
#include <QTimer>

#include <optional>

namespace loq {

inline constexpr int kStateSaveDebounceMs = 250;

struct StateLoadOutcome {
    State state = State::safeDefault();
    bool missing = false;
    bool usedDefault = false;
    bool backedUp = false;
    QString backupPath;
    QString warning;
};

struct ProfilesLoadOutcome {
    QVector<Profile> profiles;
    bool missing = false;
    bool backedUp = false;
    QString backupPath;
    QString warning;
};

class StateStore final : public QObject {
    Q_OBJECT

public:
    explicit StateStore(const QString& statePath = defaultStatePath(), QObject* parent = nullptr);
    ~StateStore() override;

    static QString defaultConfigDir();
    static QString defaultStatePath();
    static QString defaultProfilesPath();

    QString statePath() const { return m_statePath; }
    QString profilesPath() const;

    StateLoadOutcome load();
    bool saveNow(const State& state);
    void scheduleSave(const State& state, int debounceMs = kStateSaveDebounceMs);
    bool flush();
    bool hasPendingSave() const { return m_pendingState.has_value(); }

    ProfilesLoadOutcome loadProfiles() const;
    bool saveProfilesNow(const QVector<Profile>& profiles) const;

private:
    static bool backupCorruptFile(const QString& path, QString& backupPathOut, QString& errorOut);
    static bool atomicWriteFile(const QString& path, const QByteArray& bytes, QString& errorOut);

    QString m_statePath;
    QTimer m_debounceTimer;
    std::optional<State> m_pendingState;
};

} // namespace loq
