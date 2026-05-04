#include "modules/document/document_module.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QFileInfo>
#include <new>
#include <utility>

#include "modules/document/document_node_factory.h"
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

QStringList splitNodePath(const QString &nodeId)
{
    return nodeId.split('/', Qt::SkipEmptyParts);
}

QString joinNodePath(const QStringList &pathParts)
{
    return pathParts.join('/');
}

QString adjustNodeIdAfterRemoving(const QString &removedNodeId, const QString &nodeId)
{
    const QStringList removedParts = splitNodePath(removedNodeId);
    QStringList nodeParts = splitNodePath(nodeId);
    const int removedIndexDepth = removedParts.size() - 1;
    if (removedIndexDepth <= 0 || nodeParts.size() <= removedIndexDepth) {
        return nodeId;
    }

    for (int i = 0; i < removedIndexDepth; ++i) {
        if (nodeParts.at(i) != removedParts.at(i)) {
            return nodeId;
        }
    }

    const int removedIndex = removedParts.at(removedIndexDepth).toInt();
    const int nodeIndex = nodeParts.at(removedIndexDepth).toInt();
    if (nodeIndex > removedIndex) {
        nodeParts[removedIndexDepth] = QString::number(nodeIndex - 1);
    }

    return joinNodePath(nodeParts);
}

QString normalizeResourcePathValue(const QString &value)
{
    QString normalized = QDir::cleanPath(value.trimmed());
    normalized.replace('\\', '/');
    return normalized;
}

bool isPathOutsideResourceRoot(const QString &value)
{
    return value == ".." || value.startsWith("../");
}

DocumentOperationResult normalizeRelativeResourcePath(const QString &value, QString *normalizedValue)
{
    if (normalizedValue == nullptr) {
        return makeFailureResult("Internal error: normalized resource path output is null.");
    }

    const QString normalized = normalizeResourcePathValue(value);
    if (normalized.isEmpty()) {
        *normalizedValue = QString();
        return makeSuccessResult("Resource path cleared.");
    }

    if (QDir::isAbsolutePath(normalized)) {
        return makeFailureResult("Resource path must be relative, absolute paths are not allowed.");
    }

    if (isPathOutsideResourceRoot(normalized)) {
        return makeFailureResult("Resource path cannot point outside resourceRoot.");
    }

    *normalizedValue = normalized;
    return makeSuccessResult("Resource path normalized.");
}

bool isResourcePathFieldName(const QString &fieldName)
{
    return fieldName == "resource" ||
           fieldName == "resourceAtlas" ||
           fieldName == "normalResource" ||
           fieldName == "normalResourceAtlas" ||
           fieldName == "pressedResource" ||
           fieldName == "pressedResourceAtlas" ||
           fieldName == "disabledResource" ||
           fieldName == "disabledResourceAtlas" ||
           fieldName == "backgroundResource" ||
           fieldName == "backgroundResourceAtlas" ||
           fieldName == "backgroundSelectedResource" ||
           fieldName == "backgroundSelectedResourceAtlas" ||
           fieldName == "crossResource" ||
           fieldName == "crossResourceAtlas" ||
           fieldName == "backgroundDisabledResource" ||
           fieldName == "backgroundDisabledResourceAtlas" ||
           fieldName == "crossDisabledResource" ||
           fieldName == "crossDisabledResourceAtlas" ||
           fieldName == "barResource" ||
           fieldName == "barResourceAtlas" ||
           fieldName == "progressResource" ||
           fieldName == "progressResourceAtlas" ||
           fieldName == "thumbResource" ||
           fieldName == "thumbResourceAtlas" ||
           fieldName == "plistResource" ||
           fieldName == "textureResource";
}

QString atlasFieldNameForResourceField(const QString &fieldName)
{
    return fieldName + "Atlas";
}

QString frameFieldNameForResourceField(const QString &fieldName)
{
    return fieldName + "Frame";
}

bool supportsAtlasForResourceField(const QString &fieldName)
{
    return fieldName == "resource" ||
           fieldName == "normalResource" ||
           fieldName == "pressedResource" ||
           fieldName == "disabledResource" ||
           fieldName == "backgroundResource" ||
           fieldName == "backgroundSelectedResource" ||
           fieldName == "crossResource" ||
           fieldName == "backgroundDisabledResource" ||
           fieldName == "crossDisabledResource" ||
           fieldName == "barResource" ||
           fieldName == "progressResource" ||
           fieldName == "thumbResource";
}

void replaceNodeModelWithoutDestroying(NodeModel *target, NodeModel value)
{
    if (target == nullptr) {
        return;
    }

    // Stability guard: old NodeModel can be corrupted in crash-recovery paths.
    // Overwrite in place to bypass destructor of the previous tree.
    new (target) NodeModel(std::move(value));
}

}

DocumentModule::DocumentModule() = default;

DocumentOperationResult DocumentModule::newDocument()
{
    DocumentState newState;
    newState.isOpen = true;
    newState.isDirty = true;
    newState.assetKind = DocumentAssetKind::Scene;
    newState.currentFilePath.clear();
    newState.assetName.clear();
    newState.formatVersion = 1;
    newState.designWidth = 1280;
    newState.designHeight = 720;
    newState.rootNode = DocumentStorage::createDefaultRootNode(newState.designWidth, newState.designHeight);
    newState.rootNodeModel = DocumentTreeBuilder::buildTree(newState.rootNode);

    state_ = std::move(newState);
    updateRootNodeSnapshot();
    initializeSelection();
    return makeSuccessResult("New Scene/UI document created.");
}

DocumentOperationResult DocumentModule::openDocument(const QString &filePath)
{
    DocumentState loadedState;
    const DocumentOperationResult loadResult = DocumentStorage::load(filePath, &loadedState);
    if (!loadResult.success) {
        return loadResult;
    }

    state_ = std::move(loadedState);
    updateRootNodeSnapshot();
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
    if (state_.assetKind == DocumentAssetKind::Prefab) {
        state_.assetName = QFileInfo(targetFilePath).completeBaseName();
    }
    state_.isDirty = false;
    return saveResult;
}

DocumentOperationResult DocumentModule::exportDocument(const QString &filePath) const
{
    return DocumentStorage::save(filePath, state_);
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

DocumentAssetKind DocumentModule::assetKind() const
{
    return state_.assetKind;
}

bool DocumentModule::isSceneDocument() const
{
    return state_.assetKind == DocumentAssetKind::Scene;
}

bool DocumentModule::isPrefabDocument() const
{
    return state_.assetKind == DocumentAssetKind::Prefab;
}

QString DocumentModule::assetName() const
{
    return state_.assetName;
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

const QJsonArray &DocumentModule::animations() const
{
    return state_.animations;
}

DocumentOperationResult DocumentModule::setDesignResolution(int width, int height)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }
    if (state_.assetKind == DocumentAssetKind::Prefab) {
        return makeFailureResult("Design resolution is unavailable for prefab assets.");
    }

    if (width <= 0 || height <= 0) {
        return makeFailureResult("Design resolution width and height must be positive.");
    }

    if (state_.designWidth == width && state_.designHeight == height) {
        return makeSuccessResult("Design resolution unchanged.");
    }

    state_.designWidth = width;
    state_.designHeight = height;
    state_.isDirty = true;
    return makeSuccessResult(QString("Design resolution set to %1 x %2.").arg(width).arg(height));
}

DocumentOperationResult DocumentModule::setAnimations(const QJsonArray &animations)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    if (state_.animations == animations) {
        return makeSuccessResult("Timeline unchanged.");
    }

    state_.animations = animations;
    state_.isDirty = true;
    return makeSuccessResult("Timeline updated.");
}

QString DocumentModule::displayName() const
{
    if (!state_.currentFilePath.isEmpty()) {
        return QFileInfo(state_.currentFilePath).fileName();
    }

    if (state_.isOpen) {
        return state_.assetKind == DocumentAssetKind::Prefab ? "Untitled.prefab.json" : "Untitled.scene.json";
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

DocumentOperationResult DocumentModule::addChildNode(const QString &parentNodeId, const QString &type)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    if (!DocumentNodeFactory::isSupportedNodeType(type)) {
        return makeFailureResult(QString("Unsupported node type: %1").arg(type));
    }
    if (!restoreRootNodeFromSnapshot()) {
        return makeFailureResult("Document root data is invalid.");
    }

    QString targetParentId = parentNodeId.trimmed();
    if (targetParentId.isEmpty()) {
        targetParentId = QStringLiteral("root");
    }

    int previousChildCount = childCountAtNode(state_.rootNode, splitNodePath(targetParentId), 0);
    if (previousChildCount < 0) {
        targetParentId = QStringLiteral("root");
        previousChildCount = childCountAtNode(state_.rootNode, splitNodePath(targetParentId), 0);
        if (previousChildCount < 0) {
            return makeFailureResult("Root node not found.");
        }
    }

    const QJsonObject childObject = DocumentNodeFactory::createNode(type);
    if (!addChildNodeInObject(&state_.rootNode, splitNodePath(targetParentId), 0, childObject)) {
        return makeFailureResult(QString("Failed to add child node under: %1").arg(targetParentId));
    }

    state_.isDirty = true;
    const QString newNodeId = QString("%1/%2").arg(targetParentId).arg(previousChildCount);
    rebuildDocumentTree(newNodeId);
    return makeSuccessResult(QString("%1 node added.").arg(type));
}

DocumentOperationResult DocumentModule::insertChildNode(
    const QString &parentNodeId,
    int index,
    const QJsonObject &childObject)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }
    if (!restoreRootNodeFromSnapshot()) {
        return makeFailureResult("Document root data is invalid.");
    }

    QString targetParentId = parentNodeId.trimmed();
    if (targetParentId.isEmpty()) {
        targetParentId = QStringLiteral("root");
    }

    int childCount = childCountAtNode(state_.rootNode, splitNodePath(targetParentId), 0);
    if (childCount < 0) {
        targetParentId = QStringLiteral("root");
        childCount = childCountAtNode(state_.rootNode, splitNodePath(targetParentId), 0);
        if (childCount < 0) {
            return makeFailureResult("Root node not found.");
        }
    }

    int insertIndex = index;
    if (insertIndex < 0) {
        insertIndex = 0;
    } else if (insertIndex > childCount) {
        insertIndex = childCount;
    }

    if (!insertChildNodeInObject(&state_.rootNode, splitNodePath(targetParentId), 0, insertIndex, childObject)) {
        return makeFailureResult(QString("Failed to insert child node under: %1").arg(targetParentId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(QString("%1/%2").arg(targetParentId).arg(insertIndex));
    return makeSuccessResult("Node inserted.");
}

DocumentOperationResult DocumentModule::replaceNodeObject(const QString &nodeId, const QJsonObject &nodeObject)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    if (nodeId == state_.rootNodeModel.nodeId) {
        return makeFailureResult("Replacing the root node is not allowed.");
    }

    if (!nodeObject.value("type").isString()) {
        return makeFailureResult("Replacement node must contain a node type.");
    }

    if (!nodeExists(nodeId)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (!replaceNodeInObject(&state_.rootNode, splitNodePath(nodeId), 0, nodeObject)) {
        return makeFailureResult(QString("Failed to replace node: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Node replaced.");
}

DocumentOperationResult DocumentModule::moveNodeToParent(
    const QString &nodeId,
    const QString &targetParentNodeId,
    int targetIndex)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    if (nodeId == state_.rootNodeModel.nodeId) {
        return makeFailureResult("Moving the root node is not allowed.");
    }

    const NodeModel *sourceNode = findNodeById(state_.rootNodeModel, nodeId);
    if (sourceNode == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    QString targetParentId = targetParentNodeId;
    if (targetParentId.isEmpty()) {
        targetParentId = state_.rootNodeModel.nodeId;
    }

    if (!nodeExists(targetParentId)) {
        return makeFailureResult(QString("Target parent node not found: %1").arg(targetParentId));
    }

    if (targetParentId == nodeId || targetParentId.startsWith(nodeId + '/')) {
        return makeFailureResult("Cannot move a node under itself or one of its descendants.");
    }

    const QString sourceParentId = parentNodeId(nodeId);
    const int sourceIndex = splitNodePath(nodeId).last().toInt();
    const int targetChildCount = childCountAtNode(state_.rootNode, splitNodePath(targetParentId), 0);
    if (sourceParentId.isEmpty() || sourceIndex < 0 || targetChildCount < 0) {
        return makeFailureResult("Invalid node move target.");
    }

    int insertIndex = targetIndex;
    if (insertIndex < 0) {
        insertIndex = 0;
    } else if (insertIndex > targetChildCount) {
        insertIndex = targetChildCount;
    }

    if (sourceParentId == targetParentId && insertIndex > sourceIndex) {
        --insertIndex;
    }

    if (sourceParentId == targetParentId && insertIndex == sourceIndex) {
        return makeSuccessResult("Node hierarchy unchanged.");
    }

    const QJsonObject movedObject = sourceNode->rawObject;
    QJsonObject nextRoot = state_.rootNode;
    if (!deleteNodeInObject(&nextRoot, splitNodePath(nodeId), 0)) {
        return makeFailureResult(QString("Failed to remove node: %1").arg(nodeId));
    }

    const QString adjustedTargetParentId = adjustNodeIdAfterRemoving(nodeId, targetParentId);
    const int adjustedChildCount = childCountAtNode(nextRoot, splitNodePath(adjustedTargetParentId), 0);
    if (adjustedChildCount < 0) {
        return makeFailureResult(QString("Target parent node not found: %1").arg(targetParentId));
    }

    if (insertIndex > adjustedChildCount) {
        insertIndex = adjustedChildCount;
    }

    if (!insertChildNodeInObject(&nextRoot, splitNodePath(adjustedTargetParentId), 0, insertIndex, movedObject)) {
        return makeFailureResult(QString("Failed to insert node under: %1").arg(targetParentId));
    }

    state_.rootNode = std::move(nextRoot);
    state_.isDirty = true;
    rebuildDocumentTree(QString("%1/%2").arg(adjustedTargetParentId).arg(insertIndex));
    return makeSuccessResult("Node hierarchy updated.");
}

DocumentOperationResult DocumentModule::renameNode(const QString &nodeId, const QString &newName)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const QString trimmedName = newName.trimmed();
    if (trimmedName.isEmpty()) {
        return makeFailureResult("Node name cannot be empty.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->name == trimmedName) {
        return makeSuccessResult("Node name unchanged.");
    }

    if (!renameNodeInObject(&state_.rootNode, splitNodePath(nodeId), 0, trimmedName)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node renamed to %1.").arg(trimmedName));
}

DocumentOperationResult DocumentModule::deleteNode(const QString &nodeId)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    if (nodeId == state_.rootNodeModel.nodeId) {
        return makeFailureResult("Deleting the root node is not allowed.");
    }

    const QStringList pathParts = splitNodePath(nodeId);
    if (pathParts.size() < 2) {
        return makeFailureResult(QString("Invalid node id: %1").arg(nodeId));
    }

    const QString parentId = parentNodeId(nodeId);
    const int deleteIndex = pathParts.last().toInt();
    const int siblingCount = childCountAtNode(state_.rootNode, splitNodePath(parentId), 0);
    if (siblingCount <= 0) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (!deleteNodeInObject(&state_.rootNode, pathParts, 0)) {
        return makeFailureResult(QString("Failed to delete node: %1").arg(nodeId));
    }

    QString nextSelection = parentId;
    if (deleteIndex + 1 < siblingCount) {
        nextSelection = QString("%1/%2").arg(parentId).arg(deleteIndex);
    } else if (deleteIndex - 1 >= 0) {
        nextSelection = QString("%1/%2").arg(parentId).arg(deleteIndex - 1);
    }

    state_.isDirty = true;
    rebuildDocumentTree(nextSelection);
    return makeSuccessResult("Node deleted.");
}

DocumentOperationResult DocumentModule::setNodeBusinessId(const QString &nodeId, const QString &businessId)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->id == businessId) {
        return makeSuccessResult("Node business id unchanged.");
    }

    if (!setStringFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "id", businessId)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Node business id updated.");
}

DocumentOperationResult DocumentModule::setNodeText(const QString &nodeId, const QString &text)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value("text").toString() == text) {
        return makeSuccessResult("Node text unchanged.");
    }

    if (!setStringFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "text", text)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Node text updated.");
}

DocumentOperationResult DocumentModule::setNodeResource(const QString &nodeId, const QString &resource)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    QString normalizedResource;
    const DocumentOperationResult normalizeResult = normalizeRelativeResourcePath(resource, &normalizedResource);
    if (!normalizeResult.success) {
        return normalizeResult;
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value("resource").toString() == normalizedResource) {
        return makeSuccessResult("Node resource unchanged.");
    }

    const QStringList pathParts = splitNodePath(nodeId);
    if (!setStringFieldInObject(&state_.rootNode, pathParts, 0, "resource", normalizedResource)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "resourceAtlas", "");
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "resourceFrame", "");

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Node resource updated.");
}

DocumentOperationResult DocumentModule::setButtonTitleText(const QString &nodeId, const QString &titleText)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value("titleText").toString() == titleText) {
        return makeSuccessResult("Button title text unchanged.");
    }

    if (!setStringFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "titleText", titleText)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Button title text updated.");
}

DocumentOperationResult DocumentModule::setButtonNormalResource(const QString &nodeId, const QString &normalResource)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    QString normalizedResource;
    const DocumentOperationResult normalizeResult = normalizeRelativeResourcePath(normalResource, &normalizedResource);
    if (!normalizeResult.success) {
        return normalizeResult;
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value("normalResource").toString() == normalizedResource) {
        return makeSuccessResult("Button normal resource unchanged.");
    }

    const QStringList pathParts = splitNodePath(nodeId);
    if (!setStringFieldInObject(&state_.rootNode, pathParts, 0, "normalResource", normalizedResource)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "normalResourceAtlas", "");
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "normalResourceFrame", "");

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Button normal resource updated.");
}

DocumentOperationResult DocumentModule::setButtonPressedResource(const QString &nodeId, const QString &pressedResource)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    QString normalizedResource;
    const DocumentOperationResult normalizeResult = normalizeRelativeResourcePath(pressedResource, &normalizedResource);
    if (!normalizeResult.success) {
        return normalizeResult;
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value("pressedResource").toString() == normalizedResource) {
        return makeSuccessResult("Button pressed resource unchanged.");
    }

    const QStringList pathParts = splitNodePath(nodeId);
    if (!setStringFieldInObject(&state_.rootNode, pathParts, 0, "pressedResource", normalizedResource)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "pressedResourceAtlas", "");
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "pressedResourceFrame", "");

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Button pressed resource updated.");
}

DocumentOperationResult DocumentModule::setButtonDisabledResource(const QString &nodeId, const QString &disabledResource)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    QString normalizedResource;
    const DocumentOperationResult normalizeResult = normalizeRelativeResourcePath(disabledResource, &normalizedResource);
    if (!normalizeResult.success) {
        return normalizeResult;
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value("disabledResource").toString() == normalizedResource) {
        return makeSuccessResult("Button disabled resource unchanged.");
    }

    const QStringList pathParts = splitNodePath(nodeId);
    if (!setStringFieldInObject(&state_.rootNode, pathParts, 0, "disabledResource", normalizedResource)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "disabledResourceAtlas", "");
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "disabledResourceFrame", "");

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Button disabled resource updated.");
}

DocumentOperationResult DocumentModule::setLayoutBackgroundResource(const QString &nodeId, const QString &backgroundResource)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    QString normalizedResource;
    const DocumentOperationResult normalizeResult = normalizeRelativeResourcePath(backgroundResource, &normalizedResource);
    if (!normalizeResult.success) {
        return normalizeResult;
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr &&
        existingNode->rawObject.value("backgroundResource").toString() == normalizedResource) {
        return makeSuccessResult("Layout background resource unchanged.");
    }

    const QStringList pathParts = splitNodePath(nodeId);
    if (!setStringFieldInObject(&state_.rootNode, pathParts, 0, "backgroundResource", normalizedResource)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "backgroundResourceAtlas", "");
    setStringFieldInObject(&state_.rootNode, pathParts, 0, "backgroundResourceFrame", "");

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Layout background resource updated.");
}

DocumentOperationResult DocumentModule::setNodeStringField(
    const QString &nodeId,
    const QString &fieldName,
    const QString &value)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    QString normalizedValue = value;
    if (isResourcePathFieldName(fieldName)) {
        const DocumentOperationResult normalizeResult = normalizeRelativeResourcePath(value, &normalizedValue);
        if (!normalizeResult.success) {
            return normalizeResult;
        }
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value(fieldName).toString() == normalizedValue) {
        return makeSuccessResult(QString("Node %1 unchanged.").arg(fieldName));
    }

    const QStringList pathParts = splitNodePath(nodeId);
    if (!setStringFieldInObject(&state_.rootNode, pathParts, 0, fieldName, normalizedValue)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (supportsAtlasForResourceField(fieldName)) {
        setStringFieldInObject(&state_.rootNode, pathParts, 0, atlasFieldNameForResourceField(fieldName), "");
        setStringFieldInObject(&state_.rootNode, pathParts, 0, frameFieldNameForResourceField(fieldName), "");
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node %1 updated.").arg(fieldName));
}

DocumentOperationResult DocumentModule::setNodeBoolField(
    const QString &nodeId,
    const QString &fieldName,
    bool value)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value(fieldName).toBool() == value) {
        return makeSuccessResult(QString("Node %1 unchanged.").arg(fieldName));
    }

    if (!setBoolFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, fieldName, value)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node %1 updated.").arg(fieldName));
}

DocumentOperationResult DocumentModule::setNodeIntField(
    const QString &nodeId,
    const QString &fieldName,
    int value)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value(fieldName).toInt() == value) {
        return makeSuccessResult(QString("Node %1 unchanged.").arg(fieldName));
    }

    if (!setIntFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, fieldName, value)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node %1 updated.").arg(fieldName));
}

DocumentOperationResult DocumentModule::setNodeObjectField(
    const QString &nodeId,
    const QString &fieldName,
    const QJsonObject &value)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value(fieldName).toObject() == value) {
        return makeSuccessResult(QString("Node %1 unchanged.").arg(fieldName));
    }

    if (!setObjectFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, fieldName, value)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node %1 updated.").arg(fieldName));
}

DocumentOperationResult DocumentModule::setNodeTag(const QString &nodeId, int tag)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->tag == tag) {
        return makeSuccessResult("Node tag unchanged.");
    }

    if (!setIntFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "tag", tag)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node tag set to %1.").arg(tag));
}

DocumentOperationResult DocumentModule::setNodeZOrder(const QString &nodeId, int zOrder)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->zOrder == zOrder) {
        return makeSuccessResult("Node zOrder unchanged.");
    }

    if (!setIntFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "zOrder", zOrder)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node zOrder set to %1.").arg(zOrder));
}

DocumentOperationResult DocumentModule::setNodeCustomData(const QString &nodeId, const QJsonObject &customData)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rawObject.value("customData").toObject() == customData) {
        return makeSuccessResult("Node customData unchanged.");
    }

    if (!setObjectFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "customData", customData)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult("Node customData updated.");
}

DocumentOperationResult DocumentModule::setNodeVisible(const QString &nodeId, bool visible)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->visible == visible) {
        return makeSuccessResult("Node visibility unchanged.");
    }

    if (!setBoolFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "visible", visible)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node visibility set to %1.").arg(visible ? "true" : "false"));
}

DocumentOperationResult DocumentModule::setNodeOpacity(const QString &nodeId, int opacity)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    if (opacity < 0 || opacity > 255) {
        return makeFailureResult("Opacity must be in the range 0-255.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->opacity == opacity) {
        return makeSuccessResult("Node opacity unchanged.");
    }

    if (!setIntFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "opacity", opacity)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node opacity set to %1.").arg(opacity));
}

DocumentOperationResult DocumentModule::setNodePosition(const QString &nodeId, double x, double y)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->x == x && existingNode->y == y) {
        return makeSuccessResult("Node position unchanged.");
    }

    const QStringList pathParts = splitNodePath(nodeId);
    if (!setTransformDoubleFieldInObject(&state_.rootNode, pathParts, 0, "x", x)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (!setTransformDoubleFieldInObject(&state_.rootNode, pathParts, 0, "y", y)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node position set to %1, %2.").arg(x).arg(y));
}

DocumentOperationResult DocumentModule::setNodePositionX(const QString &nodeId, double x)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->x == x) {
        return makeSuccessResult("Node X unchanged.");
    }

    if (!setTransformDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "x", x)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node X set to %1.").arg(x));
}

DocumentOperationResult DocumentModule::setNodePositionY(const QString &nodeId, double y)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->y == y) {
        return makeSuccessResult("Node Y unchanged.");
    }

    if (!setTransformDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "y", y)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node Y set to %1.").arg(y));
}

DocumentOperationResult DocumentModule::setNodeScaleX(const QString &nodeId, double scaleX)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->scaleX == scaleX) {
        return makeSuccessResult("Node scaleX unchanged.");
    }

    if (!setTransformDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "scaleX", scaleX)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node scaleX set to %1.").arg(scaleX));
}

DocumentOperationResult DocumentModule::setNodeScaleY(const QString &nodeId, double scaleY)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->scaleY == scaleY) {
        return makeSuccessResult("Node scaleY unchanged.");
    }

    if (!setTransformDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "scaleY", scaleY)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node scaleY set to %1.").arg(scaleY));
}

DocumentOperationResult DocumentModule::setNodeRotation(const QString &nodeId, double rotation)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->rotation == rotation) {
        return makeSuccessResult("Node rotation unchanged.");
    }

    if (!setTransformDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "rotation", rotation)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node rotation set to %1.").arg(rotation));
}

DocumentOperationResult DocumentModule::setNodeWidth(const QString &nodeId, double width)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->width == width) {
        return makeSuccessResult("Node width unchanged.");
    }

    if (!setNestedDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "size", "width", width)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node width set to %1.").arg(width));
}

DocumentOperationResult DocumentModule::setNodeHeight(const QString &nodeId, double height)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->height == height) {
        return makeSuccessResult("Node height unchanged.");
    }

    if (!setNestedDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "size", "height", height)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node height set to %1.").arg(height));
}

DocumentOperationResult DocumentModule::setNodeAnchorX(const QString &nodeId, double anchorX)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->anchorX == anchorX) {
        return makeSuccessResult("Node anchorX unchanged.");
    }

    if (!setNestedDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "anchor", "x", anchorX)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node anchorX set to %1.").arg(anchorX));
}

DocumentOperationResult DocumentModule::setNodeAnchorY(const QString &nodeId, double anchorY)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open document.");
    }

    const NodeModel *existingNode = findNodeById(state_.rootNodeModel, nodeId);
    if (existingNode != nullptr && existingNode->anchorY == anchorY) {
        return makeSuccessResult("Node anchorY unchanged.");
    }

    if (!setNestedDoubleFieldInObject(&state_.rootNode, splitNodePath(nodeId), 0, "anchor", "y", anchorY)) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    state_.isDirty = true;
    rebuildDocumentTree(nodeId);
    return makeSuccessResult(QString("Node anchorY set to %1.").arg(anchorY));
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

bool DocumentModule::selectNodes(const QStringList &nodeIds, const QString &primaryNodeId)
{
    if (!state_.isOpen || nodeIds.isEmpty()) {
        return false;
    }

    QStringList validNodeIds;
    for (const QString &nodeId : nodeIds) {
        if (!validNodeIds.contains(nodeId) && findNodeById(state_.rootNodeModel, nodeId) != nullptr) {
            validNodeIds.push_back(nodeId);
        }
    }

    if (validNodeIds.isEmpty()) {
        return false;
    }

    QString resolvedPrimaryNodeId = primaryNodeId;
    if (!validNodeIds.contains(resolvedPrimaryNodeId)) {
        resolvedPrimaryNodeId = validNodeIds.back();
    }

    state_.selection.selectedNodeIds = validNodeIds;
    state_.selection.primaryNodeId = resolvedPrimaryNodeId;
    return true;
}

bool DocumentModule::toggleNodeSelection(const QString &nodeId)
{
    if (!state_.isOpen || findNodeById(state_.rootNodeModel, nodeId) == nullptr) {
        return false;
    }

    QStringList selectedNodeIds = state_.selection.selectedNodeIds;
    if (selectedNodeIds.contains(nodeId)) {
        selectedNodeIds.removeAll(nodeId);
        if (selectedNodeIds.isEmpty()) {
            clearSelection();
            return true;
        }

        const QString primaryNodeId =
            state_.selection.primaryNodeId == nodeId ? selectedNodeIds.back() : state_.selection.primaryNodeId;
        return selectNodes(selectedNodeIds, primaryNodeId);
    }

    selectedNodeIds.push_back(nodeId);
    return selectNodes(selectedNodeIds, nodeId);
}

void DocumentModule::clearSelection()
{
    state_.selection = SelectionState{};
}

void DocumentModule::clear()
{
    state_ = DocumentState{};
}

bool DocumentModule::renameNodeInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QString &newName)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        nodeObject->insert("name", newName);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childObject = children.at(childIndex).toObject();
    if (!renameNodeInObject(&childObject, pathParts, depth + 1, newName)) {
        return false;
    }

    children[childIndex] = childObject;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::addChildNodeInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QJsonObject &childObject)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        QJsonArray children = nodeObject->value("children").toArray();
        children.append(childObject);
        nodeObject->insert("children", children);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childNode = children.at(childIndex).toObject();
    if (!addChildNodeInObject(&childNode, pathParts, depth + 1, childObject)) {
        return false;
    }

    children[childIndex] = childNode;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::insertChildNodeInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    int index,
    const QJsonObject &childObject)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        QJsonArray children = nodeObject->value("children").toArray();
        children.insert(index, childObject);
        nodeObject->insert("children", children);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childNode = children.at(childIndex).toObject();
    if (!insertChildNodeInObject(&childNode, pathParts, depth + 1, index, childObject)) {
        return false;
    }

    children[childIndex] = childNode;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::replaceNodeInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QJsonObject &replacementObject)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        *nodeObject = replacementObject;
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childObject = children.at(childIndex).toObject();
    if (!replaceNodeInObject(&childObject, pathParts, depth + 1, replacementObject)) {
        return false;
    }

    children[childIndex] = childObject;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::deleteNodeInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth)
{
    if (nodeObject == nullptr || depth >= pathParts.size() - 1) {
        return false;
    }

    if (depth == pathParts.size() - 2) {
        QJsonArray children = nodeObject->value("children").toArray();
        const int childIndex = pathParts.last().toInt();
        if (childIndex < 0 || childIndex >= children.size()) {
            return false;
        }

        children.removeAt(childIndex);
        nodeObject->insert("children", children);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childObject = children.at(childIndex).toObject();
    if (!deleteNodeInObject(&childObject, pathParts, depth + 1)) {
        return false;
    }

    children[childIndex] = childObject;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::setStringFieldInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QString &fieldName,
    const QString &value)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        nodeObject->insert(fieldName, value);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childObject = children.at(childIndex).toObject();
    if (!setStringFieldInObject(&childObject, pathParts, depth + 1, fieldName, value)) {
        return false;
    }

    children[childIndex] = childObject;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::setBoolFieldInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QString &fieldName,
    bool value)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        nodeObject->insert(fieldName, value);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childObject = children.at(childIndex).toObject();
    if (!setBoolFieldInObject(&childObject, pathParts, depth + 1, fieldName, value)) {
        return false;
    }

    children[childIndex] = childObject;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::setIntFieldInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QString &fieldName,
    int value)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        nodeObject->insert(fieldName, value);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childObject = children.at(childIndex).toObject();
    if (!setIntFieldInObject(&childObject, pathParts, depth + 1, fieldName, value)) {
        return false;
    }

    children[childIndex] = childObject;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::setObjectFieldInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QString &fieldName,
    const QJsonObject &value)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        nodeObject->insert(fieldName, value);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childObject = children.at(childIndex).toObject();
    if (!setObjectFieldInObject(&childObject, pathParts, depth + 1, fieldName, value)) {
        return false;
    }

    children[childIndex] = childObject;
    nodeObject->insert("children", children);
    return true;
}

bool DocumentModule::setTransformDoubleFieldInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QString &fieldName,
    double value)
{
    return setNestedDoubleFieldInObject(nodeObject, pathParts, depth, "transform", fieldName, value);
}

bool DocumentModule::setNestedDoubleFieldInObject(
    QJsonObject *nodeObject,
    const QStringList &pathParts,
    int depth,
    const QString &objectFieldName,
    const QString &fieldName,
    double value)
{
    if (nodeObject == nullptr || depth >= pathParts.size()) {
        return false;
    }

    if (depth == pathParts.size() - 1) {
        QJsonObject nestedObject = nodeObject->value(objectFieldName).toObject();
        nestedObject.insert(fieldName, value);
        nodeObject->insert(objectFieldName, nestedObject);
        return true;
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    QJsonArray children = nodeObject->value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return false;
    }

    QJsonObject childObject = children.at(childIndex).toObject();
    if (!setNestedDoubleFieldInObject(&childObject, pathParts, depth + 1, objectFieldName, fieldName, value)) {
        return false;
    }

    children[childIndex] = childObject;
    nodeObject->insert("children", children);
    return true;
}

int DocumentModule::childCountAtNode(const QJsonObject &nodeObject, const QStringList &pathParts, int depth) const
{
    if (depth >= pathParts.size()) {
        return -1;
    }

    if (depth == pathParts.size() - 1) {
        return nodeObject.value("children").toArray().size();
    }

    const int childIndex = pathParts.at(depth + 1).toInt();
    const QJsonArray children = nodeObject.value("children").toArray();
    if (childIndex < 0 || childIndex >= children.size() || !children.at(childIndex).isObject()) {
        return -1;
    }

    return childCountAtNode(children.at(childIndex).toObject(), pathParts, depth + 1);
}

QString DocumentModule::parentNodeId(const QString &nodeId) const
{
    const int separatorIndex = nodeId.lastIndexOf('/');
    if (separatorIndex <= 0) {
        return QString();
    }

    return nodeId.left(separatorIndex);
}

QString DocumentModule::rebuildDocumentTree(const QString &preferredSelectionNodeId)
{
    updateRootNodeSnapshot();
    state_.rootNodeModel = DocumentTreeBuilder::buildTree(state_.rootNode);

    QString resolvedSelection = preferredSelectionNodeId;
    if (resolvedSelection.isEmpty() || !nodeExists(resolvedSelection)) {
        resolvedSelection = state_.rootNodeModel.nodeId;
    }

    state_.selection.selectedNodeIds = QStringList{resolvedSelection};
    state_.selection.primaryNodeId = resolvedSelection;
    return resolvedSelection;
}

bool DocumentModule::restoreRootNodeFromSnapshot()
{
    const int safeWidth = state_.designWidth > 0 ? state_.designWidth : 1280;
    const int safeHeight = state_.designHeight > 0 ? state_.designHeight : 720;

    const auto isValidRootNode = [](const QJsonObject &object) {
        return object.value("children").isArray();
    };

    if (!state_.rootNodeSnapshot.isEmpty()) {
        QJsonParseError parseError;
        const QJsonDocument snapshotDocument = QJsonDocument::fromJson(state_.rootNodeSnapshot, &parseError);
        if (parseError.error == QJsonParseError::NoError && snapshotDocument.isObject()) {
            const QJsonObject snapshotRoot = snapshotDocument.object();
            if (isValidRootNode(snapshotRoot)) {
                state_.rootNode = snapshotRoot;
                return true;
            }
        }
    }

    const QJsonObject fallbackRoot = DocumentStorage::createDefaultRootNode(safeWidth, safeHeight);
    state_.rootNode = fallbackRoot;
    updateRootNodeSnapshot();
    replaceNodeModelWithoutDestroying(&state_.rootNodeModel, DocumentTreeBuilder::buildTree(fallbackRoot));
    state_.selection.selectedNodeIds = QStringList{QStringLiteral("root")};
    state_.selection.primaryNodeId = QStringLiteral("root");
    state_.isDirty = true;
    return true;
}

void DocumentModule::updateRootNodeSnapshot()
{
    state_.rootNodeSnapshot = QJsonDocument(state_.rootNode).toJson(QJsonDocument::Compact);
}

bool DocumentModule::nodeExists(const QString &nodeId) const
{
    if (!state_.isOpen) {
        return false;
    }

    return findNodeById(state_.rootNodeModel, nodeId) != nullptr;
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

    state_.selection.selectedNodeIds = QStringList{state_.rootNodeModel.nodeId};
    state_.selection.primaryNodeId = state_.rootNodeModel.nodeId;
}
