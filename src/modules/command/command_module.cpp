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

DocumentOperationResult CommandModule::addChildNode(const QString &parentNodeId, const QString &type)
{
    const DocumentOperationResult result = document_module_.addChildNode(parentNodeId, type);
    if (!result.success) {
        return result;
    }

    EditorCommand command;
    command.type = EditorCommand::Type::AddNode;
    command.parentNodeId = parentNodeId;
    command.nodeType = type;
    command.nodeId = document_module_.selection().primaryNodeId;

    undo_stack_.push_back(command);
    redo_stack_.clear();
    return result;
}

DocumentOperationResult CommandModule::deleteNode(const QString &nodeId)
{
    if (nodeId == "root") {
        return makeFailureResult("Deleting the root node is not allowed.");
    }

    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    EditorCommand command;
    command.type = EditorCommand::Type::DeleteNode;
    command.nodeId = nodeId;
    command.parentNodeId = parentNodeId(nodeId);
    command.childIndex = childIndex(nodeId);
    command.nodeObject = node->rawObject;

    const DocumentOperationResult result = document_module_.deleteNode(nodeId);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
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

    EditorCommand command;
    command.type = EditorCommand::Type::MoveNode;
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

DocumentOperationResult CommandModule::renameNode(const QString &nodeId, const QString &newName)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (node->name == newName.trimmed()) {
        return makeSuccessResult("Node name unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::RenameNode;
    command.nodeId = nodeId;
    command.oldName = node->name;
    command.newName = newName.trimmed();

    const DocumentOperationResult result = document_module_.renameNode(nodeId, newName);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeVisible(const QString &nodeId, bool visible)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (node->visible == visible) {
        return makeSuccessResult("Node visibility unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetVisible;
    command.nodeId = nodeId;
    command.oldVisible = node->visible;
    command.newVisible = visible;

    const DocumentOperationResult result = document_module_.setNodeVisible(nodeId, visible);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeOpacity(const QString &nodeId, int opacity)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (node->opacity == opacity) {
        return makeSuccessResult("Node opacity unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetOpacity;
    command.nodeId = nodeId;
    command.oldOpacity = node->opacity;
    command.newOpacity = opacity;

    const DocumentOperationResult result = document_module_.setNodeOpacity(nodeId, opacity);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::undo()
{
    if (undo_stack_.isEmpty()) {
        return makeFailureResult("There is no command to undo.");
    }

    EditorCommand command = undo_stack_.takeLast();
    DocumentOperationResult result;
    if (command.type == EditorCommand::Type::AddNode) {
        result = document_module_.deleteNode(command.nodeId);
    } else if (command.type == EditorCommand::Type::DeleteNode) {
        result = document_module_.insertChildNode(command.parentNodeId, command.childIndex, command.nodeObject);
        if (result.success) {
            command.nodeId = document_module_.selection().primaryNodeId;
        }
    } else if (command.type == EditorCommand::Type::MoveNode) {
        result = document_module_.setNodePosition(command.nodeId, command.oldX, command.oldY);
    } else if (command.type == EditorCommand::Type::RenameNode) {
        result = document_module_.renameNode(command.nodeId, command.oldName);
    } else if (command.type == EditorCommand::Type::SetVisible) {
        result = document_module_.setNodeVisible(command.nodeId, command.oldVisible);
    } else {
        result = document_module_.setNodeOpacity(command.nodeId, command.oldOpacity);
    }
    if (result.success) {
        redo_stack_.push_back(command);
        return makeSuccessResult("Undo.");
    }

    undo_stack_.push_back(command);
    return result;
}

DocumentOperationResult CommandModule::redo()
{
    if (redo_stack_.isEmpty()) {
        return makeFailureResult("There is no command to redo.");
    }

    EditorCommand command = redo_stack_.takeLast();
    DocumentOperationResult result;
    if (command.type == EditorCommand::Type::AddNode) {
        result = document_module_.addChildNode(command.parentNodeId, command.nodeType);
        if (result.success) {
            command.nodeId = document_module_.selection().primaryNodeId;
        }
    } else if (command.type == EditorCommand::Type::DeleteNode) {
        result = document_module_.deleteNode(command.nodeId);
    } else if (command.type == EditorCommand::Type::MoveNode) {
        result = document_module_.setNodePosition(command.nodeId, command.newX, command.newY);
    } else if (command.type == EditorCommand::Type::RenameNode) {
        result = document_module_.renameNode(command.nodeId, command.newName);
    } else if (command.type == EditorCommand::Type::SetVisible) {
        result = document_module_.setNodeVisible(command.nodeId, command.newVisible);
    } else {
        result = document_module_.setNodeOpacity(command.nodeId, command.newOpacity);
    }
    if (result.success) {
        undo_stack_.push_back(command);
        return makeSuccessResult("Redo.");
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

QString CommandModule::parentNodeId(const QString &nodeId) const
{
    const int separatorIndex = nodeId.lastIndexOf('/');
    if (separatorIndex <= 0) {
        return QString();
    }

    return nodeId.left(separatorIndex);
}

int CommandModule::childIndex(const QString &nodeId) const
{
    const int separatorIndex = nodeId.lastIndexOf('/');
    if (separatorIndex < 0 || separatorIndex + 1 >= nodeId.size()) {
        return -1;
    }

    return nodeId.mid(separatorIndex + 1).toInt();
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
