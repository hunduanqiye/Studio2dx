#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector>

struct NodeModel
{
    QString nodeId;
    QString type;
    QString name;
    QString id;
    int tag = 0;
    double x = 0.0;
    double y = 0.0;
    bool visible = true;
    int opacity = 255;
    int zOrder = 0;
    QJsonObject rawObject;
    QVector<NodeModel> children;
};
