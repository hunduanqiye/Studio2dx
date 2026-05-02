#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "modules/document/node_model.h"
#include "modules/document/selection_state.h"

enum class DocumentAssetKind
{
    Scene,
    Prefab
};

struct DocumentState
{
    bool isOpen = false;
    bool isDirty = false;
    DocumentAssetKind assetKind = DocumentAssetKind::Scene;
    QString currentFilePath;
    QString assetName;
    int formatVersion = 1;
    int designWidth = 1280;
    int designHeight = 720;
    QJsonArray animations;
    QJsonObject rootNode;
    QByteArray rootNodeSnapshot;
    NodeModel rootNodeModel;
    SelectionState selection;
};
