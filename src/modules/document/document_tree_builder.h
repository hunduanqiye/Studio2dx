#pragma once

#include <QJsonObject>

#include "modules/document/node_model.h"

class DocumentTreeBuilder
{
public:
    static NodeModel buildTree(const QJsonObject &rootNodeObject);
};
