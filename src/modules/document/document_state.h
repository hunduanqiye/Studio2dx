#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "modules/document/node_model.h"
#include "modules/document/selection_state.h"

struct DocumentState
{
    bool isOpen = false;
    bool isDirty = false;
    QString currentFilePath;
    int formatVersion = 1;
    int designWidth = 1280;
    int designHeight = 720;
    QJsonArray animations;
    QJsonObject rootNode;
    NodeModel rootNodeModel;
    SelectionState selection;
};
