#pragma once

#include <QString>
#include <QVector>

#include "modules/document/document_operation_result.h"

class DocumentModule;
struct NodeModel;

class CommandModule
{
public:
    explicit CommandModule(DocumentModule &documentModule);

    DocumentOperationResult moveNode(const QString &nodeId, double x, double y);
    DocumentOperationResult moveNodeX(const QString &nodeId, double x);
    DocumentOperationResult moveNodeY(const QString &nodeId, double y);
    DocumentOperationResult undo();
    DocumentOperationResult redo();
    bool canUndo() const;
    bool canRedo() const;
    void clear();

private:
    struct MoveNodeCommand
    {
        QString nodeId;
        double oldX = 0.0;
        double oldY = 0.0;
        double newX = 0.0;
        double newY = 0.0;
    };

    const NodeModel *findNodeById(const QString &nodeId) const;
    const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId) const;

    DocumentModule &document_module_;
    QVector<MoveNodeCommand> undo_stack_;
    QVector<MoveNodeCommand> redo_stack_;
};
