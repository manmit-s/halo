#pragma once

#include "core/Packet.h"

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringView>
#include <QVector>

#include <array>

namespace loq {

inline constexpr int kCurrentSchemaVersion = 1;

struct State {
    int schemaVersion = kCurrentSchemaVersion;
    Effect effect = Effect::Static;
    int speed = 1;      // 1..4
    int brightness = 1; // 1 = low, 2 = high (default low)
    bool powerOn = true;
    std::array<Rgb, kZoneCount> zones = {
        Rgb{0xFF, 0xFF, 0xFF},
        Rgb{0xFF, 0xFF, 0xFF},
        Rgb{0xFF, 0xFF, 0xFF},
        Rgb{0xFF, 0xFF, 0xFF},
    };
    WaveDirection waveDirection = WaveDirection::LeftToRight;
    QJsonObject customEffectParams;

    bool operator==(const State&) const = default;

    static State safeDefault();
    PacketParams toPacketParams() const;
};

struct StateLoadResult {
    bool ok = false;
    bool unknownSchema = false;
    bool outOfRange = false;
    State state = State::safeDefault();
    QString error;
};

struct Profile {
    QString name;
    State state;

    bool operator==(const Profile&) const = default;
};

QString effectToString(Effect effect);
std::optional<Effect> effectFromString(QStringView text);

QString waveDirectionToString(WaveDirection dir);
std::optional<WaveDirection> waveDirectionFromString(QStringView text);

QJsonObject stateToJson(const State& state);
QByteArray stateToJsonBytes(const State& state, bool compact = false);
StateLoadResult stateFromJson(const QJsonObject& obj);
StateLoadResult stateFromJsonBytes(const QByteArray& data);

QJsonObject profilesToJson(const QVector<Profile>& profiles);
bool profilesFromJson(const QJsonObject& obj, QVector<Profile>& out, QString& error);

} // namespace loq
