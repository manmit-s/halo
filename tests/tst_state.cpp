#include <QtTest/QtTest>

#include "core/State.h"
#include "core/StateStore.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace loq;

class StateTest final : public QObject {
    Q_OBJECT

private slots:
    void roundTripValidState() {
        State s;
        s.schemaVersion = kCurrentSchemaVersion;
        s.effect = Effect::Wave;
        s.speed = 3;
        s.brightness = 2;
        s.powerOn = false;
        s.zones = {
            Rgb{0x12, 0x34, 0x56},
            Rgb{0xAA, 0xBB, 0xCC},
            Rgb{0x00, 0xFF, 0x11},
            Rgb{0xFE, 0xDC, 0xBA},
        };
        s.waveDirection = WaveDirection::RightToLeft;
        s.customEffectParams.insert(QStringLiteral("preset"), QStringLiteral("none"));

        const QByteArray json = stateToJsonBytes(s);
        const StateLoadResult parsed = stateFromJsonBytes(json);
        QVERIFY2(parsed.ok, qPrintable(parsed.error));
        QCOMPARE(parsed.state, s);
    }

    void missingFileReturnsSafeDefaultWithoutBackup() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("state.json"));
        StateStore store(path);

        const StateLoadOutcome outcome = store.load();
        QVERIFY(outcome.missing);
        QVERIFY(outcome.usedDefault);
        QVERIFY(!outcome.backedUp);
        QCOMPARE(outcome.state, State::safeDefault());
        QCOMPARE(outcome.state.effect, Effect::Static);
        QCOMPARE(outcome.state.brightness, 1);
        QCOMPARE(outcome.state.zones[0], (Rgb{0xFF, 0xFF, 0xFF}));
        QVERIFY(!QFile::exists(path + QStringLiteral(".bak")));
    }

    void corruptFileBacksUpAndReturnsSafeDefault() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("state.json"));
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("{ not valid json !!!");
        }

        StateStore store(path);
        const StateLoadOutcome outcome = store.load();
        QVERIFY(!outcome.missing);
        QVERIFY(outcome.usedDefault);
        QVERIFY(outcome.backedUp);
        QCOMPARE(outcome.state, State::safeDefault());
        QVERIFY(QFile::exists(path + QStringLiteral(".bak")));
        QVERIFY(!QFile::exists(path));
    }

    void unknownSchemaVersionBacksUpAndReturnsSafeDefault() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("state.json"));

        State s = State::safeDefault();
        QJsonObject obj = stateToJson(s);
        obj.insert(QStringLiteral("schemaVersion"), 99);
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(obj).toJson());
        }

        StateStore store(path);
        const StateLoadOutcome outcome = store.load();
        QVERIFY(outcome.usedDefault);
        QVERIFY(outcome.backedUp);
        QCOMPARE(outcome.state, State::safeDefault());
        QVERIFY(QFile::exists(path + QStringLiteral(".bak")));
    }

    void outOfRangeFieldsRejected() {
        QJsonObject base = stateToJson(State::safeDefault());

        QJsonObject badSpeed = base;
        badSpeed.insert(QStringLiteral("speed"), 5);
        const auto r1 = stateFromJson(badSpeed);
        QVERIFY(!r1.ok);
        QVERIFY(r1.outOfRange);

        QJsonObject badBright = base;
        badBright.insert(QStringLiteral("brightness"), 0);
        const auto r2 = stateFromJson(badBright);
        QVERIFY(!r2.ok);
        QVERIFY(r2.outOfRange);

        QJsonObject badEffect = base;
        badEffect.insert(QStringLiteral("effect"), QStringLiteral("rainbow"));
        QVERIFY(!stateFromJson(badEffect).ok);

        QJsonObject badDir = base;
        badDir.insert(QStringLiteral("waveDirection"), QStringLiteral("up"));
        QVERIFY(!stateFromJson(badDir).ok);

        QJsonObject badColor = base;
        QJsonArray zones{QStringLiteral("#FFFFFF"), QStringLiteral("FFFFFF"), QStringLiteral("#000000"), QStringLiteral("#123456")};
        badColor.insert(QStringLiteral("zones"), zones);
        QVERIFY(!stateFromJson(badColor).ok);

        QJsonObject badZoneCount = base;
        badZoneCount.insert(QStringLiteral("zones"), QJsonArray{QStringLiteral("#FFFFFF")});
        const auto r3 = stateFromJson(badZoneCount);
        QVERIFY(!r3.ok);
        QVERIFY(r3.outOfRange);
    }

    void debouncedSaveAndFlushWriteAtomically() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("nested/state.json"));
        StateStore store(path);

        State s1 = State::safeDefault();
        s1.zones.fill(Rgb{0xFF, 0x00, 0x00});
        State s2 = State::safeDefault();
        s2.zones.fill(Rgb{0x00, 0xFF, 0x00});
        s2.brightness = 2;

        store.scheduleSave(s1, 5000);
        store.scheduleSave(s2, 5000);
        QVERIFY(store.hasPendingSave());
        QVERIFY(!QFile::exists(path));

        QVERIFY(store.flush());
        QVERIFY(!store.hasPendingSave());
        QVERIFY(QFile::exists(path));

        const StateLoadOutcome loaded = store.load();
        QVERIFY(!loaded.usedDefault);
        QCOMPARE(loaded.state, s2);
    }

    void profilesRoundTripAndValidation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        StateStore store(dir.filePath(QStringLiteral("state.json")));

        State red = State::safeDefault();
        red.zones.fill(Rgb{0xFF, 0x00, 0x00});
        State blue = State::safeDefault();
        blue.zones.fill(Rgb{0x00, 0x00, 0xFF});

        const QVector<Profile> profiles = {
            Profile{QStringLiteral("Crimson"), red},
            Profile{QStringLiteral("Arctic"), blue},
        };
        QVERIFY(store.saveProfilesNow(profiles));
        const ProfilesLoadOutcome loaded = store.loadProfiles();
        QVERIFY(!loaded.missing);
        QVERIFY(!loaded.backedUp);
        QCOMPARE(loaded.profiles, profiles);

        QJsonObject dup = profilesToJson({
            Profile{QStringLiteral("Same"), red},
            Profile{QStringLiteral("Same"), blue},
        });
        QVector<Profile> out;
        QString err;
        QVERIFY(!profilesFromJson(dup, out, err));
    }
};

QTEST_MAIN(StateTest)
#include "tst_state.moc"
