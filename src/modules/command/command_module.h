#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "modules/document/document_operation_result.h"

class DocumentModule;
struct NodeModel;

struct NodePositionChange
{
    QString nodeId;
    double x = 0.0;
    double y = 0.0;
};

class CommandModule
{
public:
    explicit CommandModule(DocumentModule &documentModule);

    DocumentOperationResult addChildNode(const QString &parentNodeId, const QString &type);
    DocumentOperationResult addSpriteNode(
        const QString &parentNodeId,
        const QString &resource,
        double x,
        double y);
    DocumentOperationResult insertChildNodeAt(const QString &parentNodeId, int targetIndex, const QJsonObject &nodeObject);
    DocumentOperationResult insertChildNode(const QString &parentNodeId, const QJsonObject &nodeObject);
    DocumentOperationResult replaceNodeObject(const QString &nodeId, const QJsonObject &nodeObject);
    DocumentOperationResult deleteNode(const QString &nodeId);
    DocumentOperationResult moveNodeToParent(const QString &nodeId, const QString &targetParentNodeId, int targetIndex);
    DocumentOperationResult moveNode(const QString &nodeId, double x, double y);
    DocumentOperationResult moveNodes(const QVector<NodePositionChange> &changes);
    DocumentOperationResult moveNodeX(const QString &nodeId, double x);
    DocumentOperationResult moveNodeY(const QString &nodeId, double y);
    DocumentOperationResult renameNode(const QString &nodeId, const QString &newName);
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
    DocumentOperationResult replaceResource(const QString &nodeId, const QString &resource);
    DocumentOperationResult setDesignResolution(int width, int height);
    DocumentOperationResult setAnimations(const QJsonArray &animations);
    DocumentOperationResult setNodeTag(const QString &nodeId, int tag);
    DocumentOperationResult setNodesTag(const QStringList &nodeIds, int tag);
    DocumentOperationResult setNodeZOrder(const QString &nodeId, int zOrder);
    DocumentOperationResult setNodesZOrder(const QStringList &nodeIds, int zOrder);
    DocumentOperationResult setNodeCustomData(const QString &nodeId, const QJsonObject &customData);
    DocumentOperationResult setNodeVisible(const QString &nodeId, bool visible);
    DocumentOperationResult setNodesVisible(const QStringList &nodeIds, bool visible);
    DocumentOperationResult setNodeOpacity(const QString &nodeId, int opacity);
    DocumentOperationResult setNodesOpacity(const QStringList &nodeIds, int opacity);
    DocumentOperationResult setNodeScaleX(const QString &nodeId, double scaleX);
    DocumentOperationResult setNodesScaleX(const QStringList &nodeIds, double scaleX);
    DocumentOperationResult setNodeScaleY(const QString &nodeId, double scaleY);
    DocumentOperationResult setNodesScaleY(const QStringList &nodeIds, double scaleY);
    DocumentOperationResult setNodeRotation(const QString &nodeId, double rotation);
    DocumentOperationResult setNodesRotation(const QStringList &nodeIds, double rotation);
    DocumentOperationResult setNodeWidth(const QString &nodeId, double width);
    DocumentOperationResult setNodesWidth(const QStringList &nodeIds, double width);
    DocumentOperationResult setNodeHeight(const QString &nodeId, double height);
    DocumentOperationResult setNodesHeight(const QStringList &nodeIds, double height);
    DocumentOperationResult setNodeAnchorX(const QString &nodeId, double anchorX);
    DocumentOperationResult setNodesAnchorX(const QStringList &nodeIds, double anchorX);
    DocumentOperationResult setNodeAnchorY(const QString &nodeId, double anchorY);
    DocumentOperationResult setNodesAnchorY(const QStringList &nodeIds, double anchorY);
    DocumentOperationResult undo();
    DocumentOperationResult redo();
    DocumentOperationResult repeatLast();
    bool canUndo() const;
    bool canRedo() const;
    QStringList historyLabels() const;
    void clear();

private:
    struct EditorCommand
    {
        enum class Type
        {
            AddNode,
            DeleteNode,
            MoveNodeHierarchy,
            ReplaceNodeObject,
            MoveNode,
            MoveNodes,
            RenameNode,
            SetBusinessId,
            SetNodeText,
            SetNodeResource,
            SetButtonTitleText,
            SetButtonNormalResource,
            SetButtonPressedResource,
            SetButtonDisabledResource,
            SetLayoutBackgroundResource,
            SetStringField,
            SetBoolField,
            SetIntField,
            SetObjectField,
            SetDesignResolution,
            SetAnimations,
            SetTag,
            SetZOrder,
            SetCustomData,
            SetVisible,
            SetOpacity,
            SetScaleX,
            SetScaleY,
            SetRotation,
            SetWidth,
            SetHeight,
            SetAnchorX,
            SetAnchorY,
            SetBatchInt,
            SetBatchBool,
            SetBatchDouble
        };

        Type type = Type::AddNode;
        QString nodeId;
        QString parentNodeId;
        QString oldParentNodeId;
        QString newParentNodeId;
        QString nodeType;
        int childIndex = -1;
        int oldChildIndex = -1;
        int newChildIndex = -1;
        QJsonObject nodeObject;
        QJsonObject oldObject;
        QJsonObject newObject;
        QJsonArray oldArray;
        QJsonArray newArray;
        QVector<NodePositionChange> oldPositions;
        QVector<NodePositionChange> newPositions;
        QStringList selectedNodeIds;
        QString primaryNodeId;
        double oldX = 0.0;
        double oldY = 0.0;
        double newX = 0.0;
        double newY = 0.0;
        QString oldName;
        QString newName;
        QString oldString;
        QString newString;
        QString fieldName;
        int oldInt = 0;
        int newInt = 0;
        int oldInt2 = 0;
        int newInt2 = 0;
        bool oldVisible = true;
        bool newVisible = true;
        int oldOpacity = 255;
        int newOpacity = 255;
        double oldDouble = 0.0;
        double newDouble = 0.0;
        Type propertyType = Type::AddNode;
        QStringList nodeIds;
        QVector<int> oldInts;
        QVector<int> newInts;
        QVector<bool> oldBools;
        QVector<bool> newBools;
        QVector<double> oldDoubles;
        QVector<double> newDoubles;
    };

    DocumentOperationResult setIntProperty(EditorCommand::Type type, const QString &nodeId, int value);
    DocumentOperationResult setIntPropertyForNodes(
        EditorCommand::Type type,
        const QStringList &nodeIds,
        int value);
    DocumentOperationResult applyIntProperty(EditorCommand::Type type, const QString &nodeId, int value);
    int intPropertyValue(EditorCommand::Type type, const NodeModel &node) const;
    DocumentOperationResult setBoolProperty(EditorCommand::Type type, const QString &nodeId, bool value);
    DocumentOperationResult setBoolPropertyForNodes(
        EditorCommand::Type type,
        const QStringList &nodeIds,
        bool value);
    DocumentOperationResult applyBoolProperty(EditorCommand::Type type, const QString &nodeId, bool value);
    bool boolPropertyValue(EditorCommand::Type type, const NodeModel &node) const;
    DocumentOperationResult setDoubleProperty(EditorCommand::Type type, const QString &nodeId, double value);
    DocumentOperationResult setDoublePropertyForNodes(
        EditorCommand::Type type,
        const QStringList &nodeIds,
        double value);
    DocumentOperationResult applyNodePositions(
        const QVector<NodePositionChange> &positions,
        const QStringList &selectedNodeIds,
        const QString &primaryNodeId);
    DocumentOperationResult applyDoubleProperty(EditorCommand::Type type, const QString &nodeId, double value);
    double doublePropertyValue(EditorCommand::Type type, const NodeModel &node) const;
    QString parentNodeId(const QString &nodeId) const;
    int childIndex(const QString &nodeId) const;
    const NodeModel *findNodeById(const QString &nodeId) const;
    const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId) const;
    void recordCommand(const EditorCommand &command);
    void discardCommandStack(QVector<EditorCommand> &stack);

    DocumentModule &document_module_;
    QVector<EditorCommand> undo_stack_;
    QVector<EditorCommand> redo_stack_;
};

