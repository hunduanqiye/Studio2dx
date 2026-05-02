#pragma once

#include <QJsonObject>
#include <QString>
#include <QTypeInfo>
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
    double scaleX = 1.0;
    double scaleY = 1.0;
    double rotation = 0.0;
    double width = 0.0;
    double height = 0.0;
    double anchorX = 0.5;
    double anchorY = 0.5;
    bool visible = true;
    bool locked = false;
    bool abnormal = false;
    QString abnormalReason;
    int opacity = 255;
    bool cascadeOpacityEnabled = false;
    int zOrder = 0;
    QJsonObject rawObject;
    QVector<NodeModel> children;
};

Q_DECLARE_TYPEINFO(NodeModel, Q_COMPLEX_TYPE);
