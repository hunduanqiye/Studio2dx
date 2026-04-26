#include "modules/command/command_module.h"

#include "modules/document/document_module.h"
#include "modules/document/node_model.h"

namespace
{
DocumentOperationResult makeFailureResult(const QString &message)
{
    DocumentOperationResult result;
    result.success = false;
    result.message = message;
    return result;
}

DocumentOperationResult makeSuccessResult(const QString &message)
{
    DocumentOperationResult result;
    result.success = true;
    result.message = message;
    return result;
}
}

CommandModule::CommandModule(DocumentModule &documentModule)
    : document_module_(documentModule)
{
}

DocumentOperationResult CommandModule::moveNode(const QString &nodeId, double x, double y)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (node->x == x && node->y == y) {
        return makeSuccessResult("Node position unchanged.");
    }

    MoveNodeCommand command;
    command.nodeId = nodeId;
    command.oldX = node->x;
    command.oldY = node->y;
    command.newX = x;
    command.newY = y;

    const DocumentOperationResult result = document_module_.setNodePosition(nodeId, x, y);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::moveNodeX(const QString &nodeId, double x)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    return moveNode(nodeId, x, node->y);
}

DocumentOperationResult CommandModule::moveNodeY(const QString &nodeId, double y)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    return moveNode(nodeId, node->x, y);
}

DocumentOperationResult CommandModule::undo()
{
    if (undo_stack_.isEmpty()) {
        return makeFailureResult("There is no command to undo.");
    }

    const MoveNodeCommand command = undo_stack_.takeLast();
    const DocumentOperationResult result =
        document_module_.setNodePosition(command.nodeId, command.oldX, command.oldY);
    if (result.success) {
        redo_stack_.push_back(command);
        return makeSuccessResult("Undo move node.");
    }

    undo_stack_.push_back(command);
    return result;
}

DocumentOperationResult CommandModule::redo()
{
    if (redo_stack_.isEmpty()) {
        return makeFailureResult("There is no command to redo.");
    }

    const MoveNodeCommand command = redo_stack_.takeLast();
    const DocumentOperationResult result =
        document_module_.setNodePosition(command.nodeId, command.newX, command.newY);
    if (result.success) {
        undo_stack_.push_back(command);
        return makeSuccessResult("Redo move node.");
    }

    redo_stack_.push_back(command);
    return result;
}

bool CommandModule::canUndo() const
{
    return !undo_stack_.isEmpty();
}

bool CommandModule::canRedo() const
{
    return !redo_stack_.isEmpty();
}

void CommandModule::clear()
{
    undo_stack_.clear();
    redo_stack_.clear();
}

const NodeModel *CommandModule::findNodeById(const QString &nodeId) const
{
    const NodeModel *rootNode = document_module_.rootNodeModel();
    if (rootNode == nullptr) {
        return nullptr;
    }

    return findNodeById(*rootNode, nodeId);
}

const NodeModel *CommandModule::findNodeById(const NodeModel &node, const QString &nodeId) const
{
    if (node.nodeId == nodeId) {
        return &node;
    }

    for (const NodeModel &child : node.children) {
        const NodeModel *match = findNodeById(child, nodeId);
        if (match != nullptr) {
            return match;
        }
    }

    return nullptr;
}
