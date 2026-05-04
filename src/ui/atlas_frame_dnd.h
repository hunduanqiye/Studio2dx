#pragma once

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include "ui/dnd_constants.h"

struct AtlasFrameMimePayload
{
    QString atlasPath;
    QString frameName;
};

inline QByteArray encodeAtlasFrameMimeData(const AtlasFrameMimePayload &payload)
{
    QJsonObject object;
    object.insert("atlasPath", payload.atlasPath);
    object.insert("frameName", payload.frameName);
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

inline bool decodeAtlasFrameMimeData(const QByteArray &data, AtlasFrameMimePayload *payload)
{
    if (payload == nullptr) {
        return false;
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return false;
    }

    const QJsonObject object = document.object();
    const QString atlasPath = object.value("atlasPath").toString().trimmed();
    const QString frameName = object.value("frameName").toString().trimmed();
    if (atlasPath.isEmpty() || frameName.isEmpty()) {
        return false;
    }

    payload->atlasPath = atlasPath;
    payload->frameName = frameName;
    return true;
}
