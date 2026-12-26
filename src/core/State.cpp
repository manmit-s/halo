#include "core/State.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSet>

#include <cmath>

namespace loq {

namespace {

bool isExactInt(const QJsonValue& value, int& out) {
    if (!value.isDouble()) {
        return false;
    }
    const double d = value.toDouble();
    if (!std::isfinite(d) || std::floor(d) != d) {
        return false;
    }
    if (d < -2147483648.0 || d > 2147483647.0) {
        return false;
    }
    out = static_cast<int>(d);
    return true;
}

} // namespace

State State::safeDefault() {
    State s;
    s.schemaVersion = kCurrentSchemaVersion;
    s.effect = Effect::Static;
    s.speed = 1;
    s.brightness = 1; // low
    s.powerOn = true;
    s.zones.fill(Rgb{0xFF, 0xFF, 0xFF}); // white
    s.waveDirection = WaveDirection::LeftToRight;
    s.customEffectParams = QJsonObject{};
    return s;
}

PacketParams State::toPacketParams() const {
    PacketParams p;
    p.effect = effect;
    p.speed = speed;
    p.brightness = brightness;
    p.zones = zones;
    p.waveDirection = waveDirection;
    p.powerOn = powerOn;
    return p;
}

QString effectToString(Effect effect) {
    switch (effect) {
    case Effect::Static:
        return QStringLiteral("static");
    case Effect::Breath:
        return QStringLiteral("breath");
    case Effect::Wave:
        return QStringLiteral("wave");
    case Effect::Smooth:
        return QStringLiteral("smooth");
    }
    return QStringLiteral("static");
}

std::optional<Effect> effectFromString(QStringView text) {
    if (text == QStringLiteral("static")) {
        return Effect::Static;
    }
    if (text == QStringLiteral("breath")) {
        return Effect::Breath;
    }
    if (text == QStringLiteral("wave")) {
        return Effect::Wave;
    }
    if (text == QStringLiteral("smooth")) {
        return Effect::Smooth;
    }
    return std::nullopt;
}

QString waveDirectionToString(WaveDirection dir) {
    return (dir == WaveDirection::RightToLeft)
        ? QStringLiteral("rtl")
        : QStringLiteral("ltr");
}

std::optional<WaveDirection> waveDirectionFromString(QStringView text) {
    if (text == QStringLiteral("ltr")) {
        return WaveDirection::LeftToRight;
    }
    if (text == QStringLiteral("rtl")) {
        return WaveDirection::RightToLeft;
    }
    return std::nullopt;
}

QJsonObject stateToJson(const State& state) {
    QJsonArray colors;
    for (const auto& z : state.zones) {
        colors.append(QString::fromStdString(Packet::formatHexColor(z)));
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
    obj.insert(QStringLiteral("effect"), effectToString(state.effect));
    obj.insert(QStringLiteral("speed"), Packet::clampSpeed(state.speed));
    obj.insert(QStringLiteral("brightness"), Packet::clampBrightness(state.brightness));
    obj.insert(QStringLiteral("powerOn"), state.powerOn);
    obj.insert(QStringLiteral("zones"), colors);
    obj.insert(QStringLiteral("waveDirection"), waveDirectionToString(state.waveDirection));
    if (!state.customEffectParams.isEmpty()) {
        obj.insert(QStringLiteral("customEffectParams"), state.customEffectParams);
    }
    return obj;
}

QByteArray stateToJsonBytes(const State& state, bool compact) {
    QJsonDocument doc(stateToJson(state));
    return doc.toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented);
}

StateLoadResult stateFromJson(const QJsonObject& obj) {
    StateLoadResult res;

    int schema = 0;
    if (!obj.contains(QStringLiteral("schemaVersion"))
        || !isExactInt(obj.value(QStringLiteral("schemaVersion")), schema)) {
        res.error = QStringLiteral("Missing or invalid schemaVersion.");
        return res;
    }
    if (schema != kCurrentSchemaVersion) {
        res.unknownSchema = true;
        res.error = QStringLiteral("Unsupported schemaVersion: %1 (expected %2).")
                        .arg(schema)
                        .arg(kCurrentSchemaVersion);
        return res;
    }

    const QJsonValue effectVal = obj.value(QStringLiteral("effect"));
    if (!effectVal.isString()) {
        res.error = QStringLiteral("Missing or invalid 'effect' field.");
        return res;
    }
    const auto effect = effectFromString(effectVal.toString());
    if (!effect.has_value()) {
        res.error = QStringLiteral("Unknown effect '%1'.").arg(effectVal.toString());
        return res;
    }

    int speed = 0;
    if (!obj.contains(QStringLiteral("speed")) || !isExactInt(obj.value(QStringLiteral("speed")), speed)) {
        res.error = QStringLiteral("Missing or invalid 'speed' field.");
        return res;
    }
    if (speed < kMinSpeed || speed > kMaxSpeed) {
        res.outOfRange = true;
        res.error = QStringLiteral("Speed %1 is out of range [%2, %3].").arg(speed).arg(kMinSpeed).arg(kMaxSpeed);
        return res;
    }

    int brightness = 0;
    if (!obj.contains(QStringLiteral("brightness"))
        || !isExactInt(obj.value(QStringLiteral("brightness")), brightness)) {
        res.error = QStringLiteral("Missing or invalid 'brightness' field.");
        return res;
    }
    if (brightness < kMinBrightness || brightness > kMaxBrightness) {
        res.outOfRange = true;
        res.error = QStringLiteral("Brightness %1 is out of range [%2, %3].")
                        .arg(brightness)
                        .arg(kMinBrightness)
                        .arg(kMaxBrightness);
        return res;
    }

    const QJsonValue powerVal = obj.value(QStringLiteral("powerOn"));
    if (!powerVal.isBool()) {
        res.error = QStringLiteral("Missing or invalid 'powerOn' field.");
        return res;
    }

    const QJsonValue zonesVal = obj.value(QStringLiteral("zones"));
    if (!zonesVal.isArray()) {
        res.error = QStringLiteral("Missing or invalid 'zones' array.");
        return res;
    }
    const QJsonArray zonesArr = zonesVal.toArray();
    if (zonesArr.size() != static_cast<qsizetype>(kZoneCount)) {
        res.outOfRange = true;
        res.error = QStringLiteral("'zones' array must contain exactly %1 colours.").arg(kZoneCount);
        return res;
    }
    std::array<Rgb, kZoneCount> zones{};
    for (std::size_t i = 0; i < kZoneCount; ++i) {
        const QJsonValue zv = zonesArr.at(static_cast<qsizetype>(i));
        if (!zv.isString()) {
            res.error = QStringLiteral("Zone %1 colour is not a string.").arg(i + 1);
            return res;
        }
        const QString zs = zv.toString();
        if (!zs.startsWith(QLatin1Char('#'))) {
            res.error = QStringLiteral("Zone %1 colour '%2' must be #RRGGBB.").arg(i + 1).arg(zs);
            return res;
        }
        const auto parsed = Packet::parseHexColor(zs.toStdString());
        if (!parsed.has_value()) {
            res.error = QStringLiteral("Zone %1 colour '%2' is not valid #RRGGBB.").arg(i + 1).arg(zs);
            return res;
        }
        zones[i] = *parsed;
    }

    const QJsonValue dirVal = obj.value(QStringLiteral("waveDirection"));
    if (!dirVal.isString()) {
        res.error = QStringLiteral("Missing or invalid 'waveDirection' field.");
        return res;
    }
    const auto dir = waveDirectionFromString(dirVal.toString());
    if (!dir.has_value()) {
        res.error = QStringLiteral("Unknown waveDirection '%1' (expected 'ltr' or 'rtl').").arg(dirVal.toString());
        return res;
    }

    QJsonObject customParams;
    if (obj.contains(QStringLiteral("customEffectParams"))) {
        const QJsonValue cp = obj.value(QStringLiteral("customEffectParams"));
        if (!cp.isObject()) {
            res.error = QStringLiteral("'customEffectParams' must be a JSON object.");
            return res;
        }
        customParams = cp.toObject();
    }

    res.ok = true;
    res.state.schemaVersion = kCurrentSchemaVersion;
    res.state.effect = *effect;
    res.state.speed = speed;
    res.state.brightness = brightness;
    res.state.powerOn = powerVal.toBool();
    res.state.zones = zones;
    res.state.waveDirection = *dir;
    res.state.customEffectParams = customParams;
    return res;
}

StateLoadResult stateFromJsonBytes(const QByteArray& data) {
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        StateLoadResult res;
        res.error = QStringLiteral("JSON parse error: %1").arg(parseError.errorString());
        return res;
    }
    if (!doc.isObject()) {
        StateLoadResult res;
        res.error = QStringLiteral("Root JSON value must be an object.");
        return res;
    }
    return stateFromJson(doc.object());
}

QJsonObject profilesToJson(const QVector<Profile>& profiles) {
    QJsonArray arr;
    for (const auto& p : profiles) {
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), p.name);
        entry.insert(QStringLiteral("state"), stateToJson(p.state));
        arr.append(entry);
    }
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
    root.insert(QStringLiteral("profiles"), arr);
    return root;
}

bool profilesFromJson(const QJsonObject& obj, QVector<Profile>& out, QString& error) {
    int schema = 0;
    if (!obj.contains(QStringLiteral("schemaVersion"))
        || !isExactInt(obj.value(QStringLiteral("schemaVersion")), schema)
        || schema != kCurrentSchemaVersion) {
        error = QStringLiteral("Missing or unsupported profiles schemaVersion.");
        return false;
    }
    const QJsonValue arrVal = obj.value(QStringLiteral("profiles"));
    if (!arrVal.isArray()) {
        error = QStringLiteral("Missing or invalid 'profiles' array.");
        return false;
    }

    QVector<Profile> parsed;
    QSet<QString> seenNames;
    for (const QJsonValue& item : arrVal.toArray()) {
        if (!item.isObject()) {
            error = QStringLiteral("Profile entry must be an object.");
            return false;
        }
        const QJsonObject entry = item.toObject();
        const QString name = entry.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty()) {
            error = QStringLiteral("Profile name must not be empty.");
            return false;
        }
        if (seenNames.contains(name)) {
            error = QStringLiteral("Duplicate profile name '%1'.").arg(name);
            return false;
        }
        const QJsonValue stateVal = entry.value(QStringLiteral("state"));
        if (!stateVal.isObject()) {
            error = QStringLiteral("Profile '%1' is missing state object.").arg(name);
            return false;
        }
        const auto stateRes = stateFromJson(stateVal.toObject());
        if (!stateRes.ok) {
            error = QStringLiteral("Profile '%1' invalid: %2").arg(name, stateRes.error);
            return false;
        }
        seenNames.insert(name);
        parsed.push_back(Profile{name, stateRes.state});
    }

    out = std::move(parsed);
    return true;
}

} // namespace loq
