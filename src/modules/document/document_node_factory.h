#pragma once

#include <QJsonObject>
#include <QString>

class DocumentNodeFactory
{
public:
    static QStringList supportedNodeTypes();
    static bool isSupportedNodeType(const QString &type);
    static QJsonObject createNode(const QString &type);
};
