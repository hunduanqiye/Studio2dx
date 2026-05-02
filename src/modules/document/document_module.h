#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"
#include "modules/document/selection_state.h"
#include "modules/document/document_state.h"

class DocumentModule
{
public:
    DocumentModule();

    DocumentOperationResult newDocument();
    DocumentOperationResult openDocument(const QString &filePath);
    DocumentOperationResult saveDocument(const QString &filePath = QString());
    DocumentOperationResult exportDocument(const QString &filePath) const;

    const DocumentState &state() const;
    bool hasOpenDocument() const;
    bool isDirty() const;
    QString currentFilePath() const;
    DocumentAssetKind assetKind() const;
    bool isSceneDocument() const;
    bool isPrefabDocument() const;
    QString assetName() const;
    int formatVersion() const;
    int designWidth() const;
    int designHeight() const;
    const QJsonArray &animations() const;
    DocumentOperationResult setDesignResolution(int width, int height);
    DocumentOperationResult setAnimations(const QJsonArray &animations);
    QString displayName() const;
    const NodeModel *rootNodeModel() const;
    const NodeModel *selectedNode() const;
    const SelectionState &selection() const;

    DocumentOperationResult addChildNode(const QString &parentNodeId, const QString &type);
    DocumentOperationResult insertChildNode(const QString &parentNodeId, int index, const QJsonObject &childObject);
    DocumentOperationResult replaceNodeObject(const QString &nodeId, const QJsonObject &nodeObject);
    DocumentOperationResult moveNodeToParent(const QString &nodeId, const QString &targetParentNodeId, int targetIndex);
    DocumentOperationResult renameNode(const QString &nodeId, const QString &newName);
    DocumentOperationResult deleteNode(const QString &nodeId);
    DocumentOperationResult setNodeBusinessId(const QString &nodeId, const QString &businessId);
    DocumentOperationResult setNodeText(const QString &nodeId, const QString &text);
    DocumentOperationResult setNodeResource(const QString &nodeId, const QString &resource);
    DocumentOperationResult setButtonTitleText(const QString &nodeId, const QString &titleText);
    DocumentOperationResult setButtonNormalResource(const QString &nodeId, const QString &normalResource);
    DocumentOperationResult setButtonPressedResource(const QString &nodeId, const QString &pressedResource);
    DocumentOperationResult setButtonDisabledResource(const QString &nodeId, const QString &disabledResource);
    DocumentOperationResult setLayoutBackgroundResource(const QString &nodeId, const QString &backgroundResource);
    DocumentOperationResult setNodeStringField(const QString &nodeId, const QString &fieldName, const QString &value);
    DocumentOperationResult setNodeBoolField(const QString &nodeId, const QString &fieldName, bool value);
    DocumentOperationResult setNodeIntField(const QString &nodeId, const QString &fieldName, int value);
    DocumentOperationResult setNodeObjectField(const QString &nodeId, const QString &fieldName, const QJsonObject &value);
    DocumentOperationResult setNodeTag(const QString &nodeId, int tag);
    DocumentOperationResult setNodeZOrder(const QString &nodeId, int zOrder);
    DocumentOperationResult setNodeCustomData(const QString &nodeId, const QJsonObject &customData);
    DocumentOperationResult setNodeVisible(const QString &nodeId, bool visible);
    DocumentOperationResult setNodeOpacity(const QString &nodeId, int opacity);
    DocumentOperationResult setNodePosition(const QString &nodeId, double x, double y);
    DocumentOperationResult setNodePositionX(const QString &nodeId, double x);
    DocumentOperationResult setNodePositionY(const QString &nodeId, double y);
    DocumentOperationResult setNodeScaleX(const QString &nodeId, double scaleX);
    DocumentOperationResult setNodeScaleY(const QString &nodeId, double scaleY);
    DocumentOperationResult setNodeRotation(const QString &nodeId, double rotation);
    DocumentOperationResult setNodeWidth(const QString &nodeId, double width);
    DocumentOperationResult setNodeHeight(const QString &nodeId, double height);
    DocumentOperationResult setNodeAnchorX(const QString &nodeId, double anchorX);
    DocumentOperationResult setNodeAnchorY(const QString &nodeId, double anchorY);

    bool selectSingleNode(const QString &nodeId);
    bool selectNodes(const QStringList &nodeIds, const QString &primaryNodeId);
    bool toggleNodeSelection(const QString &nodeId);
    void clearSelection();

    void clear();

private:
    bool renameNodeInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth, const QString &newName);
    bool addChildNodeInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth, const QJsonObject &childObject);
    bool insertChildNodeInObject(
        QJsonObject *nodeObject,
        const QStringList &pathParts,
        int depth,
        int index,
        const QJsonObject &childObject);
    bool replaceNodeInObject(
        QJsonObject *nodeObject,
        const QStringList &pathParts,
        int depth,
        const QJsonObject &replacementObject);
    bool deleteNodeInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth);
    bool setStringFieldInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth, const QString &fieldName, const QString &value);
    bool setBoolFieldInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth, const QString &fieldName, bool value);
    bool setIntFieldInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth, const QString &fieldName, int value);
    bool setObjectFieldInObject(
        QJsonObject *nodeObject,
        const QStringList &pathParts,
        int depth,
        const QString &fieldName,
        const QJsonObject &value);
    bool setTransformDoubleFieldInObject(
        QJsonObject *nodeObject,
        const QStringList &pathParts,
        int depth,
        const QString &fieldName,
        double value);
    bool setNestedDoubleFieldInObject(
        QJsonObject *nodeObject,
        const QStringList &pathParts,
        int depth,
        const QString &objectFieldName,
        const QString &fieldName,
        double value);
    int childCountAtNode(const QJsonObject &nodeObject, const QStringList &pathParts, int depth) const;
    QString parentNodeId(const QString &nodeId) const;
    QString rebuildDocumentTree(const QString &preferredSelectionNodeId = QString());
    bool restoreRootNodeFromSnapshot();
    void updateRootNodeSnapshot();
    bool nodeExists(const QString &nodeId) const;
    const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId) const;
    void initializeSelection();

    DocumentState state_;
};
