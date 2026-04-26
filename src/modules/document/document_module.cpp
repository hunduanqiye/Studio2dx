#include "modules/document/document_module.h"

#include <QFileInfo>

#include "modules/document/document_tree_builder.h"
#include "modules/document/document_storage.h"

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

DocumentModule::DocumentModule() = default;

DocumentOperationResult DocumentModule::newDocument()
{
    DocumentState newState;
    newState.isOpen = true;
    newState.isDirty = true;
    newState.currentFilePath.clear();
    newState.formatVersion = 1;
    newState.designWidth = 1280;
    newState.designHeight = 720;
    newState.rootNode = DocumentStorage::createDefaultRootNode(newState.designWidth, newState.designHeight);
    newState.rootNodeModel = DocumentTreeBuilder::buildTree(newState.rootNode);

    state_ = newState;
    initializeSelection();
    return makeSuccessResult("New UI document created.");
}

DocumentOperationResult DocumentModule::openDocument(const QString &filePath)
{
    DocumentState loadedState;
    const DocumentOperationResult loadResult = DocumentStorage::load(filePath, &loadedState);
    if (!loadResult.success) {
        return loadResult;
    }

    state_ = loadedState;
    initializeSelection();
    return loadResult;
}

DocumentOperationResult DocumentModule::saveDocument(const QString &filePath)
{
    QString targetFilePath = filePath.trimmed();
    if (targetFilePath.isEmpty()) {
        targetFilePath = state_.currentFilePath;
    }

    if (targetFilePath.isEmpty()) {
        return makeFailureResult("No target file path was provided for saving.");
    }

    const DocumentOperationResult saveResult = DocumentStorage::save(targetFilePath, state_);
    if (!saveResult.success) {
        return saveResult;
    }

    state_.currentFilePath = QFileInfo(targetFilePath).absoluteFilePath();
    state_.isDirty = false;
    return saveResult;
}

const DocumentState &DocumentModule::state() const
{
    return state_;
}

bool DocumentModule::hasOpenDocument() const
{
    return state_.isOpen;
}

bool DocumentModule::isDirty() const
{
    return state_.isDirty;
}

QString DocumentModule::currentFilePath() const
{
    return state_.currentFilePath;
}

int DocumentModule::formatVersion() const
{
    return state_.formatVersion;
}

int DocumentModule::designWidth() const
{
    return state_.designWidth;
}

int DocumentModule::designHeight() const
{
    return state_.designHeight;
}

QString DocumentModule::displayName() const
{
    if (!state_.currentFilePath.isEmpty()) {
        return QFileInfo(state_.currentFilePath).fileName();
    }

    if (state_.isOpen) {
        return "Untitled.ui.json";
    }

    return QString();
}

const NodeModel *DocumentModule::rootNodeModel() const
{
    if (!state_.isOpen) {
        return nullptr;
    }

    return &state_.rootNodeModel;
}

const NodeModel *DocumentModule::selectedNode() const
{
    if (!state_.isOpen || state_.selection.primaryNodeId.isEmpty()) {
        return nullptr;
    }

    return findNodeById(state_.rootNodeModel, state_.selection.primaryNodeId);
}

const SelectionState &DocumentModule::selection() const
{
    return state_.selection;
}

bool DocumentModule::selectSingleNode(const QString &nodeId)
{
    if (!state_.isOpen) {
        return false;
    }

    if (findNodeById(state_.rootNodeModel, nodeId) == nullptr) {
        return false;
    }

    state_.selection.selectedNodeIds = {nodeId};
    state_.selection.primaryNodeId = nodeId;
    return true;
}

void DocumentModule::clearSelection()
{
    state_.selection = SelectionState{};
}

void DocumentModule::clear()
{
    state_ = DocumentState{};
}

const NodeModel *DocumentModule::findNodeById(const NodeModel &node, const QString &nodeId) const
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

void DocumentModule::initializeSelection()
{
    if (!state_.isOpen) {
        state_.selection = SelectionState{};
        return;
    }

    state_.selection.selectedNodeIds = {state_.rootNodeModel.nodeId};
    state_.selection.primaryNodeId = state_.rootNodeModel.nodeId;
}
