#include "modules/command/command_module.h"

#include <QFileInfo>

#include "modules/document/document_module.h"
#include "modules/document/node_model.h"

#include <cmath>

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

bool isSupportedImageResourcePath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == "png" || suffix == "jpg" || suffix == "jpeg" || suffix == "bmp" || suffix == "webp";
}

bool isParticlePlistResourcePath(const QString &path)
{
    return QFileInfo(path).suffix().toLower() == "plist";
}

bool isValidNodePosition(double x, double y)
{
    return std::isfinite(x) && std::isfinite(y);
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
    command.childIndex = childIndex(command.nodeId);
    if (const NodeModel *node = findNodeById(command.nodeId)) {
        command.nodeObject = node->rawObject;
    }

    undo_stack_.push_back(command);
    redo_stack_.clear();
    return result;
}

DocumentOperationResult CommandModule::addSpriteNode(
    const QString &parentNodeId,
    const QString &resource,
    double x,
    double y)
{
    DocumentOperationResult result = document_module_.addChildNode(parentNodeId, "Sprite");
    if (!result.success) {
        return result;
    }

    const QString nodeId = document_module_.selection().primaryNodeId;
    result = document_module_.setNodePosition(nodeId, x, y);
    if (!result.success) {
        return result;
    }

    result = document_module_.setNodeResource(nodeId, resource);
    if (!result.success) {
        return result;
    }

    EditorCommand command;
    command.type = EditorCommand::Type::AddNode;
    command.parentNodeId = parentNodeId;
    command.nodeType = "Sprite";
    command.nodeId = nodeId;
    command.childIndex = childIndex(nodeId);
    if (const NodeModel *node = findNodeById(nodeId)) {
        command.nodeObject = node->rawObject;
    }

    undo_stack_.push_back(command);
    redo_stack_.clear();
    return makeSuccessResult("Sprite node added.");
}

DocumentOperationResult CommandModule::insertChildNode(const QString &parentNodeId, const QJsonObject &nodeObject)
{
    DocumentOperationResult result = document_module_.insertChildNode(parentNodeId, 999999999, nodeObject);
    if (!result.success) {
        return result;
    }

    EditorCommand command;
    command.type = EditorCommand::Type::AddNode;
    command.parentNodeId = parentNodeId;
    command.nodeType = nodeObject.value("type").toString("Node");
    command.nodeId = document_module_.selection().primaryNodeId;
    command.childIndex = childIndex(command.nodeId);
    if (const NodeModel *node = findNodeById(command.nodeId)) {
        command.nodeObject = node->rawObject;
    }

    undo_stack_.push_back(command);
    redo_stack_.clear();
    return makeSuccessResult("Node pasted.");
}

DocumentOperationResult CommandModule::replaceNodeObject(const QString &nodeId, const QJsonObject &nodeObject)
{
    if (nodeId == "root") {
        return makeFailureResult("Replacing the root node is not allowed.");
    }

    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (!nodeObject.value("type").isString()) {
        return makeFailureResult("Replacement node must contain a node type.");
    }

    if (node->rawObject == nodeObject) {
        return makeSuccessResult("Node unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::ReplaceNodeObject;
    command.nodeId = nodeId;
    command.oldObject = node->rawObject;
    command.newObject = nodeObject;

    const DocumentOperationResult result = document_module_.replaceNodeObject(nodeId, nodeObject);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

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

DocumentOperationResult CommandModule::moveNodeToParent(
    const QString &nodeId,
    const QString &targetParentNodeId,
    int targetIndex)
{
    if (nodeId == "root") {
        return makeFailureResult("Moving the root node is not allowed.");
    }

    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    EditorCommand command;
    command.type = EditorCommand::Type::MoveNodeHierarchy;
    command.nodeId = nodeId;
    command.oldParentNodeId = parentNodeId(nodeId);
    command.oldChildIndex = childIndex(nodeId);
    command.newParentNodeId = targetParentNodeId;
    command.newChildIndex = targetIndex;

    const DocumentOperationResult result =
        document_module_.moveNodeToParent(nodeId, targetParentNodeId, targetIndex);
    if (result.success && result.message != "Node hierarchy unchanged.") {
        command.nodeId = document_module_.selection().primaryNodeId;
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

    if (!isValidNodePosition(x, y)) {
        return makeFailureResult(QString("Invalid node position for %1.").arg(nodeId));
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

DocumentOperationResult CommandModule::moveNodes(const QVector<NodePositionChange> &changes)
{
    if (changes.isEmpty()) {
        return makeSuccessResult("Node positions unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::MoveNodes;
    command.selectedNodeIds = document_module_.selection().selectedNodeIds;
    command.primaryNodeId = document_module_.selection().primaryNodeId;

    for (const NodePositionChange &change : changes) {
        const NodeModel *node = findNodeById(change.nodeId);
        if (node == nullptr) {
            return makeFailureResult(QString("Node not found: %1").arg(change.nodeId));
        }

        if (!isValidNodePosition(change.x, change.y)) {
            return makeFailureResult(QString("Invalid node position for %1.").arg(change.nodeId));
        }

        if (node->x == change.x && node->y == change.y) {
            continue;
        }

        command.oldPositions.push_back(NodePositionChange{change.nodeId, node->x, node->y});
        command.newPositions.push_back(change);
    }

    if (command.newPositions.isEmpty()) {
        return makeSuccessResult("Node positions unchanged.");
    }

    const DocumentOperationResult result =
        applyNodePositions(command.newPositions, command.selectedNodeIds, command.primaryNodeId);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
        return makeSuccessResult("Node positions updated.");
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

DocumentOperationResult CommandModule::setNodeBusinessId(const QString &nodeId, const QString &businessId)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (node->id == businessId) {
        return makeSuccessResult("Node business id unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetBusinessId;
    command.nodeId = nodeId;
    command.oldString = node->id;
    command.newString = businessId;

    const DocumentOperationResult result = document_module_.setNodeBusinessId(nodeId, businessId);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeText(const QString &nodeId, const QString &text)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QString oldText = node->rawObject.value("text").toString();
    if (oldText == text) {
        return makeSuccessResult("Node text unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetNodeText;
    command.nodeId = nodeId;
    command.oldString = oldText;
    command.newString = text;

    const DocumentOperationResult result = document_module_.setNodeText(nodeId, text);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeResource(const QString &nodeId, const QString &resource)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QString oldResource = node->rawObject.value("resource").toString();
    if (oldResource == resource) {
        return makeSuccessResult("Node resource unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetNodeResource;
    command.nodeId = nodeId;
    command.oldString = oldResource;
    command.newString = resource;

    const DocumentOperationResult result = document_module_.setNodeResource(nodeId, resource);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setButtonTitleText(const QString &nodeId, const QString &titleText)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QString oldTitleText = node->rawObject.value("titleText").toString();
    if (oldTitleText == titleText) {
        return makeSuccessResult("Button title text unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetButtonTitleText;
    command.nodeId = nodeId;
    command.oldString = oldTitleText;
    command.newString = titleText;

    const DocumentOperationResult result = document_module_.setButtonTitleText(nodeId, titleText);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setButtonNormalResource(const QString &nodeId, const QString &normalResource)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QString oldNormalResource = node->rawObject.value("normalResource").toString();
    if (oldNormalResource == normalResource) {
        return makeSuccessResult("Button normal resource unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetButtonNormalResource;
    command.nodeId = nodeId;
    command.oldString = oldNormalResource;
    command.newString = normalResource;

    const DocumentOperationResult result = document_module_.setButtonNormalResource(nodeId, normalResource);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setButtonPressedResource(const QString &nodeId, const QString &pressedResource)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QString oldPressedResource = node->rawObject.value("pressedResource").toString();
    if (oldPressedResource == pressedResource) {
        return makeSuccessResult("Button pressed resource unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetButtonPressedResource;
    command.nodeId = nodeId;
    command.oldString = oldPressedResource;
    command.newString = pressedResource;

    const DocumentOperationResult result = document_module_.setButtonPressedResource(nodeId, pressedResource);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setButtonDisabledResource(const QString &nodeId, const QString &disabledResource)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QString oldDisabledResource = node->rawObject.value("disabledResource").toString();
    if (oldDisabledResource == disabledResource) {
        return makeSuccessResult("Button disabled resource unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetButtonDisabledResource;
    command.nodeId = nodeId;
    command.oldString = oldDisabledResource;
    command.newString = disabledResource;

    const DocumentOperationResult result = document_module_.setButtonDisabledResource(nodeId, disabledResource);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setLayoutBackgroundResource(const QString &nodeId, const QString &backgroundResource)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QString oldBackgroundResource = node->rawObject.value("backgroundResource").toString();
    if (oldBackgroundResource == backgroundResource) {
        return makeSuccessResult("Layout background resource unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetLayoutBackgroundResource;
    command.nodeId = nodeId;
    command.oldString = oldBackgroundResource;
    command.newString = backgroundResource;

    const DocumentOperationResult result =
        document_module_.setLayoutBackgroundResource(nodeId, backgroundResource);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeStringField(
    const QString &nodeId,
    const QString &fieldName,
    const QString &value)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QString oldValue = node->rawObject.value(fieldName).toString();
    if (oldValue == value) {
        return makeSuccessResult(QString("Node %1 unchanged.").arg(fieldName));
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetStringField;
    command.nodeId = nodeId;
    command.fieldName = fieldName;
    command.oldString = oldValue;
    command.newString = value;

    const DocumentOperationResult result = document_module_.setNodeStringField(nodeId, fieldName, value);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeBoolField(const QString &nodeId, const QString &fieldName, bool value)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const bool oldValue = node->rawObject.value(fieldName).toBool();
    if (oldValue == value) {
        return makeSuccessResult(QString("Node %1 unchanged.").arg(fieldName));
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetBoolField;
    command.nodeId = nodeId;
    command.fieldName = fieldName;
    command.oldVisible = oldValue;
    command.newVisible = value;

    const DocumentOperationResult result = document_module_.setNodeBoolField(nodeId, fieldName, value);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeIntField(const QString &nodeId, const QString &fieldName, int value)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const int oldValue = node->rawObject.value(fieldName).toInt();
    if (oldValue == value) {
        return makeSuccessResult(QString("Node %1 unchanged.").arg(fieldName));
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetIntField;
    command.nodeId = nodeId;
    command.fieldName = fieldName;
    command.oldInt = oldValue;
    command.newInt = value;

    const DocumentOperationResult result = document_module_.setNodeIntField(nodeId, fieldName, value);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeObjectField(
    const QString &nodeId,
    const QString &fieldName,
    const QJsonObject &value)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QJsonObject oldValue = node->rawObject.value(fieldName).toObject();
    if (oldValue == value) {
        return makeSuccessResult(QString("Node %1 unchanged.").arg(fieldName));
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetObjectField;
    command.nodeId = nodeId;
    command.fieldName = fieldName;
    command.oldObject = oldValue;
    command.newObject = value;

    const DocumentOperationResult result = document_module_.setNodeObjectField(nodeId, fieldName, value);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::replaceResource(const QString &nodeId, const QString &resource)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    if (node->type == "Sprite" || node->type == "ImageView") {
        return setNodeResource(nodeId, resource);
    }
    if (node->type == "Button") {
        return setButtonNormalResource(nodeId, resource);
    }
    if (node->type == "Layout" || node->type == "ScrollView") {
        return setLayoutBackgroundResource(nodeId, resource);
    }
    if (node->type == "LoadingBar") {
        return setNodeStringField(nodeId, "resource", resource);
    }
    if (node->type == "Slider") {
        return setNodeStringField(nodeId, "barResource", resource);
    }
    if (node->type == "CheckBox") {
        return setNodeStringField(nodeId, "backgroundResource", resource);
    }
    if (node->type == "ParticleSystem") {
        if (isParticlePlistResourcePath(resource)) {
            return setNodeStringField(nodeId, "plistResource", resource);
        }
        if (isSupportedImageResourcePath(resource)) {
            return setNodeStringField(nodeId, "textureResource", resource);
        }
        return makeFailureResult(
            QString("ParticleSystem only accepts image or plist resources: %1").arg(resource));
    }

    return makeFailureResult(QString("Node type does not support resource replacement: %1").arg(node->type));
}

DocumentOperationResult CommandModule::setDesignResolution(int width, int height)
{
    if (document_module_.designWidth() == width && document_module_.designHeight() == height) {
        return makeSuccessResult("Design resolution unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetDesignResolution;
    command.oldInt = document_module_.designWidth();
    command.oldInt2 = document_module_.designHeight();
    command.newInt = width;
    command.newInt2 = height;

    const DocumentOperationResult result = document_module_.setDesignResolution(width, height);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeTag(const QString &nodeId, int tag)
{
    return setIntProperty(EditorCommand::Type::SetTag, nodeId, tag);
}

DocumentOperationResult CommandModule::setNodesTag(const QStringList &nodeIds, int tag)
{
    return setIntPropertyForNodes(EditorCommand::Type::SetTag, nodeIds, tag);
}

DocumentOperationResult CommandModule::setNodeZOrder(const QString &nodeId, int zOrder)
{
    return setIntProperty(EditorCommand::Type::SetZOrder, nodeId, zOrder);
}

DocumentOperationResult CommandModule::setNodesZOrder(const QStringList &nodeIds, int zOrder)
{
    return setIntPropertyForNodes(EditorCommand::Type::SetZOrder, nodeIds, zOrder);
}

DocumentOperationResult CommandModule::setNodeCustomData(const QString &nodeId, const QJsonObject &customData)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const QJsonObject oldCustomData = node->rawObject.value("customData").toObject();
    if (oldCustomData == customData) {
        return makeSuccessResult("Node customData unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetCustomData;
    command.nodeId = nodeId;
    command.oldObject = oldCustomData;
    command.newObject = customData;

    const DocumentOperationResult result = document_module_.setNodeCustomData(nodeId, customData);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setNodeVisible(const QString &nodeId, bool visible)
{
    return setBoolProperty(EditorCommand::Type::SetVisible, nodeId, visible);
}

DocumentOperationResult CommandModule::setNodesVisible(const QStringList &nodeIds, bool visible)
{
    return setBoolPropertyForNodes(EditorCommand::Type::SetVisible, nodeIds, visible);
}

DocumentOperationResult CommandModule::setNodeOpacity(const QString &nodeId, int opacity)
{
    return setIntProperty(EditorCommand::Type::SetOpacity, nodeId, opacity);
}

DocumentOperationResult CommandModule::setNodesOpacity(const QStringList &nodeIds, int opacity)
{
    return setIntPropertyForNodes(EditorCommand::Type::SetOpacity, nodeIds, opacity);
}

DocumentOperationResult CommandModule::setNodeScaleX(const QString &nodeId, double scaleX)
{
    return setDoubleProperty(EditorCommand::Type::SetScaleX, nodeId, scaleX);
}

DocumentOperationResult CommandModule::setNodesScaleX(const QStringList &nodeIds, double scaleX)
{
    return setDoublePropertyForNodes(EditorCommand::Type::SetScaleX, nodeIds, scaleX);
}

DocumentOperationResult CommandModule::setNodeScaleY(const QString &nodeId, double scaleY)
{
    return setDoubleProperty(EditorCommand::Type::SetScaleY, nodeId, scaleY);
}

DocumentOperationResult CommandModule::setNodesScaleY(const QStringList &nodeIds, double scaleY)
{
    return setDoublePropertyForNodes(EditorCommand::Type::SetScaleY, nodeIds, scaleY);
}

DocumentOperationResult CommandModule::setNodeRotation(const QString &nodeId, double rotation)
{
    return setDoubleProperty(EditorCommand::Type::SetRotation, nodeId, rotation);
}

DocumentOperationResult CommandModule::setNodesRotation(const QStringList &nodeIds, double rotation)
{
    return setDoublePropertyForNodes(EditorCommand::Type::SetRotation, nodeIds, rotation);
}

DocumentOperationResult CommandModule::setNodeWidth(const QString &nodeId, double width)
{
    return setDoubleProperty(EditorCommand::Type::SetWidth, nodeId, width);
}

DocumentOperationResult CommandModule::setNodesWidth(const QStringList &nodeIds, double width)
{
    return setDoublePropertyForNodes(EditorCommand::Type::SetWidth, nodeIds, width);
}

DocumentOperationResult CommandModule::setNodeHeight(const QString &nodeId, double height)
{
    return setDoubleProperty(EditorCommand::Type::SetHeight, nodeId, height);
}

DocumentOperationResult CommandModule::setNodesHeight(const QStringList &nodeIds, double height)
{
    return setDoublePropertyForNodes(EditorCommand::Type::SetHeight, nodeIds, height);
}

DocumentOperationResult CommandModule::setNodeAnchorX(const QString &nodeId, double anchorX)
{
    return setDoubleProperty(EditorCommand::Type::SetAnchorX, nodeId, anchorX);
}

DocumentOperationResult CommandModule::setNodesAnchorX(const QStringList &nodeIds, double anchorX)
{
    return setDoublePropertyForNodes(EditorCommand::Type::SetAnchorX, nodeIds, anchorX);
}

DocumentOperationResult CommandModule::setNodeAnchorY(const QString &nodeId, double anchorY)
{
    return setDoubleProperty(EditorCommand::Type::SetAnchorY, nodeId, anchorY);
}

DocumentOperationResult CommandModule::setAnimations(const QJsonArray &animations)
{
    const QJsonArray oldAnimations = document_module_.animations();
    if (oldAnimations == animations) {
        return makeSuccessResult("Timeline unchanged.");
    }

    EditorCommand command;
    command.type = EditorCommand::Type::SetAnimations;
    command.oldArray = oldAnimations;
    command.newArray = animations;

    const DocumentOperationResult result = document_module_.setAnimations(animations);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }
    return result;
}

DocumentOperationResult CommandModule::setNodesAnchorY(const QStringList &nodeIds, double anchorY)
{
    return setDoublePropertyForNodes(EditorCommand::Type::SetAnchorY, nodeIds, anchorY);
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
    } else if (command.type == EditorCommand::Type::MoveNodeHierarchy) {
        result = document_module_.moveNodeToParent(command.nodeId, command.oldParentNodeId, command.oldChildIndex);
        if (result.success) {
            command.nodeId = document_module_.selection().primaryNodeId;
        }
    } else if (command.type == EditorCommand::Type::ReplaceNodeObject) {
        result = document_module_.replaceNodeObject(command.nodeId, command.oldObject);
    } else if (command.type == EditorCommand::Type::MoveNode) {
        result = document_module_.setNodePosition(command.nodeId, command.oldX, command.oldY);
    } else if (command.type == EditorCommand::Type::MoveNodes) {
        result = applyNodePositions(command.oldPositions, command.selectedNodeIds, command.primaryNodeId);
    } else if (command.type == EditorCommand::Type::RenameNode) {
        result = document_module_.renameNode(command.nodeId, command.oldName);
    } else if (command.type == EditorCommand::Type::SetBusinessId) {
        result = document_module_.setNodeBusinessId(command.nodeId, command.oldString);
    } else if (command.type == EditorCommand::Type::SetNodeText) {
        result = document_module_.setNodeText(command.nodeId, command.oldString);
    } else if (command.type == EditorCommand::Type::SetNodeResource) {
        result = document_module_.setNodeResource(command.nodeId, command.oldString);
    } else if (command.type == EditorCommand::Type::SetButtonTitleText) {
        result = document_module_.setButtonTitleText(command.nodeId, command.oldString);
    } else if (command.type == EditorCommand::Type::SetButtonNormalResource) {
        result = document_module_.setButtonNormalResource(command.nodeId, command.oldString);
    } else if (command.type == EditorCommand::Type::SetButtonPressedResource) {
        result = document_module_.setButtonPressedResource(command.nodeId, command.oldString);
    } else if (command.type == EditorCommand::Type::SetButtonDisabledResource) {
        result = document_module_.setButtonDisabledResource(command.nodeId, command.oldString);
    } else if (command.type == EditorCommand::Type::SetLayoutBackgroundResource) {
        result = document_module_.setLayoutBackgroundResource(command.nodeId, command.oldString);
    } else if (command.type == EditorCommand::Type::SetStringField) {
        result = document_module_.setNodeStringField(command.nodeId, command.fieldName, command.oldString);
    } else if (command.type == EditorCommand::Type::SetBoolField) {
        result = document_module_.setNodeBoolField(command.nodeId, command.fieldName, command.oldVisible);
    } else if (command.type == EditorCommand::Type::SetIntField) {
        result = document_module_.setNodeIntField(command.nodeId, command.fieldName, command.oldInt);
    } else if (command.type == EditorCommand::Type::SetObjectField) {
        result = document_module_.setNodeObjectField(command.nodeId, command.fieldName, command.oldObject);
    } else if (command.type == EditorCommand::Type::SetDesignResolution) {
        result = document_module_.setDesignResolution(command.oldInt, command.oldInt2);
    } else if (command.type == EditorCommand::Type::SetAnimations) {
        result = document_module_.setAnimations(command.oldArray);
    } else if (command.type == EditorCommand::Type::SetTag) {
        result = document_module_.setNodeTag(command.nodeId, command.oldInt);
    } else if (command.type == EditorCommand::Type::SetZOrder) {
        result = document_module_.setNodeZOrder(command.nodeId, command.oldInt);
    } else if (command.type == EditorCommand::Type::SetCustomData) {
        result = document_module_.setNodeCustomData(command.nodeId, command.oldObject);
    } else if (command.type == EditorCommand::Type::SetVisible) {
        result = document_module_.setNodeVisible(command.nodeId, command.oldVisible);
    } else if (command.type == EditorCommand::Type::SetOpacity) {
        result = document_module_.setNodeOpacity(command.nodeId, command.oldOpacity);
    } else if (command.type == EditorCommand::Type::SetBatchInt) {
        result = makeSuccessResult("Undo.");
        for (int i = 0; i < command.nodeIds.size(); ++i) {
            result = applyIntProperty(command.propertyType, command.nodeIds.at(i), command.oldInts.at(i));
            if (!result.success) {
                break;
            }
        }
        if (result.success) {
            document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
        }
    } else if (command.type == EditorCommand::Type::SetBatchBool) {
        result = makeSuccessResult("Undo.");
        for (int i = 0; i < command.nodeIds.size(); ++i) {
            result = applyBoolProperty(command.propertyType, command.nodeIds.at(i), command.oldBools.at(i));
            if (!result.success) {
                break;
            }
        }
        if (result.success) {
            document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
        }
    } else if (command.type == EditorCommand::Type::SetBatchDouble) {
        result = makeSuccessResult("Undo.");
        for (int i = 0; i < command.nodeIds.size(); ++i) {
            result = applyDoubleProperty(command.propertyType, command.nodeIds.at(i), command.oldDoubles.at(i));
            if (!result.success) {
                break;
            }
        }
        if (result.success) {
            document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
        }
    } else {
        result = applyDoubleProperty(command.type, command.nodeId, command.oldDouble);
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
        result = document_module_.insertChildNode(command.parentNodeId, command.childIndex, command.nodeObject);
        if (result.success) {
            command.nodeId = document_module_.selection().primaryNodeId;
        }
    } else if (command.type == EditorCommand::Type::DeleteNode) {
        result = document_module_.deleteNode(command.nodeId);
    } else if (command.type == EditorCommand::Type::MoveNodeHierarchy) {
        result = document_module_.moveNodeToParent(command.nodeId, command.newParentNodeId, command.newChildIndex);
        if (result.success) {
            command.nodeId = document_module_.selection().primaryNodeId;
        }
    } else if (command.type == EditorCommand::Type::ReplaceNodeObject) {
        result = document_module_.replaceNodeObject(command.nodeId, command.newObject);
    } else if (command.type == EditorCommand::Type::MoveNode) {
        result = document_module_.setNodePosition(command.nodeId, command.newX, command.newY);
    } else if (command.type == EditorCommand::Type::MoveNodes) {
        result = applyNodePositions(command.newPositions, command.selectedNodeIds, command.primaryNodeId);
    } else if (command.type == EditorCommand::Type::RenameNode) {
        result = document_module_.renameNode(command.nodeId, command.newName);
    } else if (command.type == EditorCommand::Type::SetBusinessId) {
        result = document_module_.setNodeBusinessId(command.nodeId, command.newString);
    } else if (command.type == EditorCommand::Type::SetNodeText) {
        result = document_module_.setNodeText(command.nodeId, command.newString);
    } else if (command.type == EditorCommand::Type::SetNodeResource) {
        result = document_module_.setNodeResource(command.nodeId, command.newString);
    } else if (command.type == EditorCommand::Type::SetButtonTitleText) {
        result = document_module_.setButtonTitleText(command.nodeId, command.newString);
    } else if (command.type == EditorCommand::Type::SetButtonNormalResource) {
        result = document_module_.setButtonNormalResource(command.nodeId, command.newString);
    } else if (command.type == EditorCommand::Type::SetButtonPressedResource) {
        result = document_module_.setButtonPressedResource(command.nodeId, command.newString);
    } else if (command.type == EditorCommand::Type::SetButtonDisabledResource) {
        result = document_module_.setButtonDisabledResource(command.nodeId, command.newString);
    } else if (command.type == EditorCommand::Type::SetLayoutBackgroundResource) {
        result = document_module_.setLayoutBackgroundResource(command.nodeId, command.newString);
    } else if (command.type == EditorCommand::Type::SetStringField) {
        result = document_module_.setNodeStringField(command.nodeId, command.fieldName, command.newString);
    } else if (command.type == EditorCommand::Type::SetBoolField) {
        result = document_module_.setNodeBoolField(command.nodeId, command.fieldName, command.newVisible);
    } else if (command.type == EditorCommand::Type::SetIntField) {
        result = document_module_.setNodeIntField(command.nodeId, command.fieldName, command.newInt);
    } else if (command.type == EditorCommand::Type::SetObjectField) {
        result = document_module_.setNodeObjectField(command.nodeId, command.fieldName, command.newObject);
    } else if (command.type == EditorCommand::Type::SetDesignResolution) {
        result = document_module_.setDesignResolution(command.newInt, command.newInt2);
    } else if (command.type == EditorCommand::Type::SetAnimations) {
        result = document_module_.setAnimations(command.newArray);
    } else if (command.type == EditorCommand::Type::SetTag) {
        result = document_module_.setNodeTag(command.nodeId, command.newInt);
    } else if (command.type == EditorCommand::Type::SetZOrder) {
        result = document_module_.setNodeZOrder(command.nodeId, command.newInt);
    } else if (command.type == EditorCommand::Type::SetCustomData) {
        result = document_module_.setNodeCustomData(command.nodeId, command.newObject);
    } else if (command.type == EditorCommand::Type::SetVisible) {
        result = document_module_.setNodeVisible(command.nodeId, command.newVisible);
    } else if (command.type == EditorCommand::Type::SetOpacity) {
        result = document_module_.setNodeOpacity(command.nodeId, command.newOpacity);
    } else if (command.type == EditorCommand::Type::SetBatchInt) {
        result = makeSuccessResult("Redo.");
        for (int i = 0; i < command.nodeIds.size(); ++i) {
            result = applyIntProperty(command.propertyType, command.nodeIds.at(i), command.newInts.at(i));
            if (!result.success) {
                break;
            }
        }
        if (result.success) {
            document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
        }
    } else if (command.type == EditorCommand::Type::SetBatchBool) {
        result = makeSuccessResult("Redo.");
        for (int i = 0; i < command.nodeIds.size(); ++i) {
            result = applyBoolProperty(command.propertyType, command.nodeIds.at(i), command.newBools.at(i));
            if (!result.success) {
                break;
            }
        }
        if (result.success) {
            document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
        }
    } else if (command.type == EditorCommand::Type::SetBatchDouble) {
        result = makeSuccessResult("Redo.");
        for (int i = 0; i < command.nodeIds.size(); ++i) {
            result = applyDoubleProperty(command.propertyType, command.nodeIds.at(i), command.newDoubles.at(i));
            if (!result.success) {
                break;
            }
        }
        if (result.success) {
            document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
        }
    } else {
        result = applyDoubleProperty(command.type, command.nodeId, command.newDouble);
    }
    if (result.success) {
        undo_stack_.push_back(command);
        return makeSuccessResult("Redo.");
    }

    redo_stack_.push_back(command);
    return result;
}

DocumentOperationResult CommandModule::repeatLast()
{
    if (undo_stack_.isEmpty()) {
        return makeFailureResult("There is no command to repeat.");
    }

    const EditorCommand command = undo_stack_.last();
    if (command.type == EditorCommand::Type::AddNode) {
        DocumentOperationResult result = insertChildNode(command.parentNodeId, command.nodeObject);
        if (result.success) {
            return makeSuccessResult("Last add command repeated.");
        }
        return result;
    }

    if (command.type == EditorCommand::Type::MoveNode) {
        const NodeModel *node = findNodeById(command.nodeId);
        if (node == nullptr) {
            return makeFailureResult(QString("Node not found: %1").arg(command.nodeId));
        }

        return moveNode(
            command.nodeId,
            node->x + command.newX - command.oldX,
            node->y + command.newY - command.oldY);
    }

    if (command.type == EditorCommand::Type::MoveNodes) {
        QVector<NodePositionChange> repeatedChanges;
        for (int i = 0; i < command.newPositions.size(); ++i) {
            const NodePositionChange &newPosition = command.newPositions.at(i);
            const NodePositionChange &oldPosition = command.oldPositions.at(i);
            const NodeModel *node = findNodeById(newPosition.nodeId);
            if (node == nullptr) {
                continue;
            }

            repeatedChanges.push_back(NodePositionChange{
                newPosition.nodeId,
                node->x + newPosition.x - oldPosition.x,
                node->y + newPosition.y - oldPosition.y});
        }

        return moveNodes(repeatedChanges);
    }

    return makeFailureResult("The last command cannot be repeated.");
}

bool CommandModule::canUndo() const
{
    return !undo_stack_.isEmpty();
}

bool CommandModule::canRedo() const
{
    return !redo_stack_.isEmpty();
}

QStringList CommandModule::historyLabels() const
{
    auto commandTypeLabel = [](EditorCommand::Type type) {
        if (type == EditorCommand::Type::AddNode) {
            return QString("Add Node");
        }
        if (type == EditorCommand::Type::DeleteNode) {
            return QString("Delete Node");
        }
        if (type == EditorCommand::Type::MoveNodeHierarchy) {
            return QString("Move Hierarchy");
        }
        if (type == EditorCommand::Type::ReplaceNodeObject) {
            return QString("Replace Node");
        }
        if (type == EditorCommand::Type::MoveNode || type == EditorCommand::Type::MoveNodes) {
            return QString("Move");
        }
        if (type == EditorCommand::Type::RenameNode) {
            return QString("Rename");
        }
        if (type == EditorCommand::Type::SetBatchInt ||
            type == EditorCommand::Type::SetBatchBool ||
            type == EditorCommand::Type::SetBatchDouble) {
            return QString("Batch Property");
        }
        if (type == EditorCommand::Type::SetAnimations) {
            return QString("Edit Timeline");
        }
        return QString("Set Property");
    };

    QStringList labels;
    for (int i = 0; i < undo_stack_.size(); ++i) {
        const EditorCommand &command = undo_stack_.at(i);
        labels << QString("%1. %2 %3")
                      .arg(i + 1)
                      .arg(commandTypeLabel(command.type), command.nodeId);
    }

    if (!redo_stack_.isEmpty()) {
        labels << "Redo stack";
        for (int i = redo_stack_.size() - 1; i >= 0; --i) {
            const EditorCommand &command = redo_stack_.at(i);
            labels << QString("  %1 %2").arg(commandTypeLabel(command.type), command.nodeId);
        }
    }

    return labels;
}

void CommandModule::clear()
{
    undo_stack_.clear();
    redo_stack_.clear();
}

DocumentOperationResult CommandModule::setIntProperty(EditorCommand::Type type, const QString &nodeId, int value)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const int oldValue = intPropertyValue(type, *node);
    if (oldValue == value) {
        return makeSuccessResult("Node property unchanged.");
    }

    EditorCommand command;
    command.type = type;
    command.nodeId = nodeId;
    command.oldInt = oldValue;
    command.newInt = value;
    if (type == EditorCommand::Type::SetOpacity) {
        command.oldOpacity = oldValue;
        command.newOpacity = value;
    }

    const DocumentOperationResult result = applyIntProperty(type, nodeId, value);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setIntPropertyForNodes(
    EditorCommand::Type type,
    const QStringList &nodeIds,
    int value)
{
    EditorCommand command;
    command.type = EditorCommand::Type::SetBatchInt;
    command.propertyType = type;
    command.selectedNodeIds = document_module_.selection().selectedNodeIds;
    command.primaryNodeId = document_module_.selection().primaryNodeId;

    for (const QString &nodeId : nodeIds) {
        const NodeModel *node = findNodeById(nodeId);
        if (node == nullptr || node->nodeId == "root") {
            continue;
        }

        const int oldValue = intPropertyValue(type, *node);
        if (oldValue == value) {
            continue;
        }

        command.nodeIds.push_back(nodeId);
        command.oldInts.push_back(oldValue);
        command.newInts.push_back(value);
    }

    if (command.nodeIds.isEmpty()) {
        return makeSuccessResult("Node properties unchanged.");
    }

    DocumentOperationResult result = makeSuccessResult("Node properties updated.");
    for (int i = 0; i < command.nodeIds.size(); ++i) {
        result = applyIntProperty(type, command.nodeIds.at(i), command.newInts.at(i));
        if (!result.success) {
            return result;
        }
    }

    document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
    undo_stack_.push_back(command);
    redo_stack_.clear();
    return makeSuccessResult("Node properties updated.");
}

DocumentOperationResult CommandModule::applyIntProperty(EditorCommand::Type type, const QString &nodeId, int value)
{
    if (type == EditorCommand::Type::SetTag) {
        return document_module_.setNodeTag(nodeId, value);
    }
    if (type == EditorCommand::Type::SetZOrder) {
        return document_module_.setNodeZOrder(nodeId, value);
    }
    if (type == EditorCommand::Type::SetOpacity) {
        return document_module_.setNodeOpacity(nodeId, value);
    }

    return makeFailureResult("Unsupported int property command.");
}

int CommandModule::intPropertyValue(EditorCommand::Type type, const NodeModel &node) const
{
    if (type == EditorCommand::Type::SetTag) {
        return node.tag;
    }
    if (type == EditorCommand::Type::SetZOrder) {
        return node.zOrder;
    }
    if (type == EditorCommand::Type::SetOpacity) {
        return node.opacity;
    }

    return 0;
}

DocumentOperationResult CommandModule::setBoolProperty(EditorCommand::Type type, const QString &nodeId, bool value)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const bool oldValue = boolPropertyValue(type, *node);
    if (oldValue == value) {
        return makeSuccessResult("Node property unchanged.");
    }

    EditorCommand command;
    command.type = type;
    command.nodeId = nodeId;
    command.oldVisible = oldValue;
    command.newVisible = value;

    const DocumentOperationResult result = applyBoolProperty(type, nodeId, value);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setBoolPropertyForNodes(
    EditorCommand::Type type,
    const QStringList &nodeIds,
    bool value)
{
    EditorCommand command;
    command.type = EditorCommand::Type::SetBatchBool;
    command.propertyType = type;
    command.selectedNodeIds = document_module_.selection().selectedNodeIds;
    command.primaryNodeId = document_module_.selection().primaryNodeId;

    for (const QString &nodeId : nodeIds) {
        const NodeModel *node = findNodeById(nodeId);
        if (node == nullptr || node->nodeId == "root") {
            continue;
        }

        const bool oldValue = boolPropertyValue(type, *node);
        if (oldValue == value) {
            continue;
        }

        command.nodeIds.push_back(nodeId);
        command.oldBools.push_back(oldValue);
        command.newBools.push_back(value);
    }

    if (command.nodeIds.isEmpty()) {
        return makeSuccessResult("Node properties unchanged.");
    }

    DocumentOperationResult result = makeSuccessResult("Node properties updated.");
    for (int i = 0; i < command.nodeIds.size(); ++i) {
        result = applyBoolProperty(type, command.nodeIds.at(i), command.newBools.at(i));
        if (!result.success) {
            return result;
        }
    }

    document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
    undo_stack_.push_back(command);
    redo_stack_.clear();
    return makeSuccessResult("Node properties updated.");
}

DocumentOperationResult CommandModule::applyBoolProperty(EditorCommand::Type type, const QString &nodeId, bool value)
{
    if (type == EditorCommand::Type::SetVisible) {
        return document_module_.setNodeVisible(nodeId, value);
    }

    return makeFailureResult("Unsupported bool property command.");
}

bool CommandModule::boolPropertyValue(EditorCommand::Type type, const NodeModel &node) const
{
    if (type == EditorCommand::Type::SetVisible) {
        return node.visible;
    }

    return false;
}

DocumentOperationResult CommandModule::setDoubleProperty(EditorCommand::Type type, const QString &nodeId, double value)
{
    const NodeModel *node = findNodeById(nodeId);
    if (node == nullptr) {
        return makeFailureResult(QString("Node not found: %1").arg(nodeId));
    }

    const double oldValue = doublePropertyValue(type, *node);
    if (oldValue == value) {
        return makeSuccessResult("Node property unchanged.");
    }

    EditorCommand command;
    command.type = type;
    command.nodeId = nodeId;
    command.oldDouble = oldValue;
    command.newDouble = value;

    const DocumentOperationResult result = applyDoubleProperty(type, nodeId, value);
    if (result.success) {
        undo_stack_.push_back(command);
        redo_stack_.clear();
    }

    return result;
}

DocumentOperationResult CommandModule::setDoublePropertyForNodes(
    EditorCommand::Type type,
    const QStringList &nodeIds,
    double value)
{
    EditorCommand command;
    command.type = EditorCommand::Type::SetBatchDouble;
    command.propertyType = type;
    command.selectedNodeIds = document_module_.selection().selectedNodeIds;
    command.primaryNodeId = document_module_.selection().primaryNodeId;

    for (const QString &nodeId : nodeIds) {
        const NodeModel *node = findNodeById(nodeId);
        if (node == nullptr || node->nodeId == "root") {
            continue;
        }

        const double oldValue = doublePropertyValue(type, *node);
        if (oldValue == value) {
            continue;
        }

        command.nodeIds.push_back(nodeId);
        command.oldDoubles.push_back(oldValue);
        command.newDoubles.push_back(value);
    }

    if (command.nodeIds.isEmpty()) {
        return makeSuccessResult("Node properties unchanged.");
    }

    DocumentOperationResult result = makeSuccessResult("Node properties updated.");
    for (int i = 0; i < command.nodeIds.size(); ++i) {
        result = applyDoubleProperty(type, command.nodeIds.at(i), command.newDoubles.at(i));
        if (!result.success) {
            return result;
        }
    }

    document_module_.selectNodes(command.selectedNodeIds, command.primaryNodeId);
    undo_stack_.push_back(command);
    redo_stack_.clear();
    return makeSuccessResult("Node properties updated.");
}

DocumentOperationResult CommandModule::applyNodePositions(
    const QVector<NodePositionChange> &positions,
    const QStringList &selectedNodeIds,
    const QString &primaryNodeId)
{
    for (const NodePositionChange &position : positions) {
        const DocumentOperationResult result =
            document_module_.setNodePosition(position.nodeId, position.x, position.y);
        if (!result.success) {
            return result;
        }
    }

    if (!selectedNodeIds.isEmpty()) {
        document_module_.selectNodes(selectedNodeIds, primaryNodeId);
    }

    return makeSuccessResult("Node positions updated.");
}

DocumentOperationResult CommandModule::applyDoubleProperty(EditorCommand::Type type, const QString &nodeId, double value)
{
    if (type == EditorCommand::Type::SetScaleX) {
        return document_module_.setNodeScaleX(nodeId, value);
    }
    if (type == EditorCommand::Type::SetScaleY) {
        return document_module_.setNodeScaleY(nodeId, value);
    }
    if (type == EditorCommand::Type::SetRotation) {
        return document_module_.setNodeRotation(nodeId, value);
    }
    if (type == EditorCommand::Type::SetWidth) {
        return document_module_.setNodeWidth(nodeId, value);
    }
    if (type == EditorCommand::Type::SetHeight) {
        return document_module_.setNodeHeight(nodeId, value);
    }
    if (type == EditorCommand::Type::SetAnchorX) {
        return document_module_.setNodeAnchorX(nodeId, value);
    }
    if (type == EditorCommand::Type::SetAnchorY) {
        return document_module_.setNodeAnchorY(nodeId, value);
    }

    return makeFailureResult("Unsupported double property command.");
}

double CommandModule::doublePropertyValue(EditorCommand::Type type, const NodeModel &node) const
{
    if (type == EditorCommand::Type::SetScaleX) {
        return node.scaleX;
    }
    if (type == EditorCommand::Type::SetScaleY) {
        return node.scaleY;
    }
    if (type == EditorCommand::Type::SetRotation) {
        return node.rotation;
    }
    if (type == EditorCommand::Type::SetWidth) {
        return node.width;
    }
    if (type == EditorCommand::Type::SetHeight) {
        return node.height;
    }
    if (type == EditorCommand::Type::SetAnchorX) {
        return node.anchorX;
    }
    if (type == EditorCommand::Type::SetAnchorY) {
        return node.anchorY;
    }

    return 0.0;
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
