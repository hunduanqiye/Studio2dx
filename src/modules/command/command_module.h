#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector>

#include "modules/document/document_operation_result.h"

class DocumentModule;
struct NodeModel;

class CommandModule
{
public:
    explicit CommandModule(DocumentModule &documentModule);

    DocumentOperationResult addChildNode(const QString &parentNodeId, const QString &type);
    DocumentOperationResult deleteNode(const QString &nodeId);
    DocumentOperationResult moveNode(const QString &nodeId, double x, double y);
    DocumentOperationResult moveNodeX(const QString &nodeId, double x);
    DocumentOperationResult moveNodeY(const QString &nodeId, double y);
    DocumentOperationResult renameNode(const QString &nodeId, const QString &newName);
    DocumentOperationResult setNodeVisible(const QString &nodeId, bool visible);
    DocumentOperationResult setNodeOpacity(const QString &nodeId, int opacity);
    DocumentOperationResult undo();
    DocumentOperationResult redo();
    bool canUndo() const;
    bool canRedo() const;
    void clear();

private:
    struct EditorCommand
    {
        enum class Type
        {
            AddNode,
            DeleteNode,
            MoveNode,
            RenameNode,
            SetVisible,
            SetOpacity
        };

        Type type = Type::AddNode;
        QString nodeId;
        QString parentNodeId;
        QString nodeType;
        int childIndex = -1;
        QJsonObject nodeObject;
        double oldX = 0.0;
        double oldY = 0.0;
        double newX = 0.0;
        double newY = 0.0;
        QString oldName;
        QString newName;
        bool oldVisible = true;
        bool newVisible = true;
        int oldOpacity = 255;
        int newOpacity = 255;
    };

    QString parentNodeId(const QString &nodeId) const;
    int childIndex(const QString &nodeId) const;
    const NodeModel *findNodeById(const QString &nodeId) const;
    const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId) const;

    DocumentModule &document_module_;
    QVector<EditorCommand> undo_stack_;
    QVector<EditorCommand> redo_stack_;
};
