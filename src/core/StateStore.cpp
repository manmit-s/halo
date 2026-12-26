#include "core/StateStore.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

namespace loq {

QString StateStore::defaultConfigDir() {
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty()) {
        base = QDir::homePath() + QStringLiteral("/.config");
    }
    return base + QStringLiteral("/halo");
}

QString StateStore::defaultStatePath() {
    return defaultConfigDir() + QStringLiteral("/state.json");
}

QString StateStore::defaultProfilesPath() {
    return defaultConfigDir() + QStringLiteral("/profiles.json");
}

QString StateStore::profilesPath() const {
    return QFileInfo(m_statePath).dir().filePath(QStringLiteral("profiles.json"));
}

StateStore::StateStore(const QString& statePath, QObject* parent)
    : QObject(parent)
    , m_statePath(statePath) {
    m_debounceTimer.setSingleShot(true);
    connect(&m_debounceTimer, &QTimer::timeout, this, [this]() {
        flush();
    });
}

StateStore::~StateStore() {
    flush();
}

bool StateStore::backupCorruptFile(const QString& path, QString& backupPathOut, QString& errorOut) {
    const QString bakPath = path + QStringLiteral(".bak");
    if (QFile::exists(bakPath) && !QFile::remove(bakPath)) {
        errorOut = QStringLiteral("Failed to replace existing backup file %1.").arg(bakPath);
        return false;
    }
    if (!QFile::rename(path, bakPath)) {
        errorOut = QStringLiteral("Failed to rename corrupt file %1 to %2.").arg(path, bakPath);
        return false;
    }
    backupPathOut = bakPath;
    return true;
}

bool StateStore::atomicWriteFile(const QString& path, const QByteArray& bytes, QString& errorOut) {
    const QDir dir = QFileInfo(path).dir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        errorOut = QStringLiteral("Failed to create config directory %1.").arg(dir.path());
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        errorOut = QStringLiteral("Failed to open %1 for atomic write: %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        errorOut = QStringLiteral("Failed to write %1: %2").arg(path, file.errorString());
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        errorOut = QStringLiteral("Failed to commit %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

StateLoadOutcome StateStore::load() {
    StateLoadOutcome outcome;
    QFile file(m_statePath);
    if (!file.exists()) {
        outcome.missing = true;
        outcome.usedDefault = true;
        outcome.state = State::safeDefault();
        return outcome;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        outcome.usedDefault = true;
        outcome.state = State::safeDefault();
        outcome.warning = QStringLiteral("Could not open %1: %2. Using safe default.")
                              .arg(m_statePath, file.errorString());
        qWarning().noquote() << outcome.warning;
        return outcome;
    }

    const QByteArray bytes = file.readAll();
    file.close();

    const StateLoadResult parsed = stateFromJsonBytes(bytes);
    if (!parsed.ok) {
        outcome.usedDefault = true;
        outcome.state = State::safeDefault();

        QString bakPath;
        QString bakErr;
        if (backupCorruptFile(m_statePath, bakPath, bakErr)) {
            outcome.backedUp = true;
            outcome.backupPath = bakPath;
            outcome.warning = QStringLiteral("Invalid state file %1 (%2). Moved to %3 and using safe default.")
                                  .arg(m_statePath, parsed.error, bakPath);
        } else {
            outcome.warning = QStringLiteral("Invalid state file %1 (%2). Backup failed (%3). Using safe default.")
                                  .arg(m_statePath, parsed.error, bakErr);
        }
        qWarning().noquote() << outcome.warning;
        return outcome;
    }

    outcome.state = parsed.state;
    return outcome;
}

bool StateStore::saveNow(const State& state) {
    m_debounceTimer.stop();
    m_pendingState.reset();

    QString err;
    const QByteArray bytes = stateToJsonBytes(state, false);
    if (!atomicWriteFile(m_statePath, bytes, err)) {
        qWarning().noquote() << err;
        return false;
    }
    return true;
}

void StateStore::scheduleSave(const State& state, int debounceMs) {
    m_pendingState = state;
    m_debounceTimer.start(debounceMs);
}

bool StateStore::flush() {
    m_debounceTimer.stop();
    if (!m_pendingState.has_value()) {
        return true;
    }
    const State toWrite = *m_pendingState;
    m_pendingState.reset();
    return saveNow(toWrite);
}

ProfilesLoadOutcome StateStore::loadProfiles() const {
    ProfilesLoadOutcome outcome;
    const QString path = profilesPath();
    QFile file(path);
    if (!file.exists()) {
        outcome.missing = true;
        return outcome;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        outcome.warning = QStringLiteral("Could not open %1: %2.").arg(path, file.errorString());
        qWarning().noquote() << outcome.warning;
        return outcome;
    }

    const QByteArray bytes = file.readAll();
    file.close();

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    QString err;
    bool valid = (parseError.error == QJsonParseError::NoError && doc.isObject());
    if (!valid) {
        err = (parseError.error != QJsonParseError::NoError)
            ? QStringLiteral("JSON parse error: %1").arg(parseError.errorString())
            : QStringLiteral("Root JSON value must be an object.");
    } else {
        valid = profilesFromJson(doc.object(), outcome.profiles, err);
    }

    if (!valid) {
        outcome.profiles.clear();
        QString bakPath;
        QString bakErr;
        if (backupCorruptFile(path, bakPath, bakErr)) {
            outcome.backedUp = true;
            outcome.backupPath = bakPath;
            outcome.warning = QStringLiteral("Invalid profiles file %1 (%2). Moved to %3.")
                                  .arg(path, err, bakPath);
        } else {
            outcome.warning = QStringLiteral("Invalid profiles file %1 (%2). Backup failed (%3).")
                                  .arg(path, err, bakErr);
        }
        qWarning().noquote() << outcome.warning;
    }
    return outcome;
}

bool StateStore::saveProfilesNow(const QVector<Profile>& profiles) const {
    QString err;
    const QByteArray bytes = QJsonDocument(profilesToJson(profiles)).toJson(QJsonDocument::Indented);
    if (!atomicWriteFile(profilesPath(), bytes, err)) {
        qWarning().noquote() << err;
        return false;
    }
    return true;
}

} // namespace loq
