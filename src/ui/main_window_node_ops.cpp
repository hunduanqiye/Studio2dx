#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAction>
#include <QDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>

#include <algorithm>

#include "app/application_context.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"

void MainWindow::deleteSelectedNode()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || selectedNode->nodeId == "root") {
        return;
    }

    if (QMessageBox::question(
            this,
            tr("Delete Node"),
            tr("Delete node \"%1\"?").arg(selectedNode->name)) != QMessageBox::Yes) {
        return;
    }

    const DocumentOperationResult result = context_.commandModule().deleteNode(selectedNode->nodeId);
    handleDocumentResult(result, tr("Delete Node Failed"));
}

void MainWindow::cutSelectedNode()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || selectedNode->nodeId == "root") {
        return;
    }

    copied_node_ = selectedNode->rawObject;
    has_copied_node_ = true;
    handleDocumentResult(
        context_.commandModule().deleteNode(selectedNode->nodeId),
        tr("Cut Node Failed"));
}

void MainWindow::copySelectedNode()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || selectedNode->nodeId == "root") {
        return;
    }

    copied_node_ = selectedNode->rawObject;
    has_copied_node_ = true;
    refreshUiState();
    statusBar()->showMessage(tr("Node copied."), 3000);
}

void MainWindow::pasteNode()
{
    if (!has_copied_node_ || !context_.documentModule().hasOpenDocument()) {
        return;
    }

    DocumentModule &documentModule = context_.documentModule();
    handleDocumentResult(
        context_.commandModule().insertChildNode(hierarchyParentNodeId(documentModule), copied_node_),
        tr("Paste Node Failed"));
}

void MainWindow::groupSelectedNodes()
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    struct SelectedNodeRef
    {
        QString nodeId;
        int siblingIndex = -1;
        QJsonObject rawObject;
    };

    QVector<SelectedNodeRef> selectedNodes;
    QString parentNodeId;
    for (const QString &nodeId : context_.documentModule().selection().selectedNodeIds) {
        if (nodeId == "root") {
            continue;
        }

        const NodeModel *node = findNodeById(*rootNode, nodeId);
        const NodeModel *parentNode = findParentNodeById(*rootNode, nodeId);
        if (node == nullptr || parentNode == nullptr) {
            continue;
        }

        if (parentNodeId.isEmpty()) {
            parentNodeId = parentNode->nodeId;
        } else if (parentNodeId != parentNode->nodeId) {
            statusBar()->showMessage(tr("Only sibling nodes can be grouped."), 3000);
            return;
        }

        const int separatorIndex = nodeId.lastIndexOf('/');
        selectedNodes.push_back({nodeId, nodeId.mid(separatorIndex + 1).toInt(), node->rawObject});
    }

    if (selectedNodes.size() < 2) {
        statusBar()->showMessage(tr("Select at least two sibling nodes to group."), 3000);
        return;
    }

    std::sort(selectedNodes.begin(), selectedNodes.end(), [](const SelectedNodeRef &left, const SelectedNodeRef &right) {
        return left.siblingIndex < right.siblingIndex;
    });

    QJsonArray groupChildren;
    for (const SelectedNodeRef &node : selectedNodes) {
        groupChildren.append(node.rawObject);
    }

    QJsonObject groupObject = DocumentNodeFactory::createNode("Node");
    groupObject.insert("name", "Group");
    groupObject.insert("children", groupChildren);

    for (auto it = selectedNodes.crbegin(); it != selectedNodes.crend(); ++it) {
        const DocumentOperationResult deleteResult = context_.commandModule().deleteNode(it->nodeId);
        if (!deleteResult.success) {
            handleDocumentResult(deleteResult, tr("Group Nodes Failed"));
            return;
        }
    }

    handleDocumentResult(
        context_.commandModule().insertChildNode(parentNodeId, groupObject),
        tr("Group Nodes Failed"));
}

void MainWindow::ungroupSelectedNode()
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (rootNode == nullptr || selectedNode == nullptr || selectedNode->nodeId == "root") {
        return;
    }

    const NodeModel *parentNode = findParentNodeById(*rootNode, selectedNode->nodeId);
    if (parentNode == nullptr || selectedNode->children.isEmpty()) {
        statusBar()->showMessage(tr("Select a group node with children to ungroup."), 3000);
        return;
    }

    QVector<QJsonObject> childObjects;
    for (const NodeModel &child : selectedNode->children) {
        QJsonObject childObject = child.rawObject;
        QJsonObject transform = childObject.value("transform").toObject();
        transform.insert("x", transform.value("x").toDouble() + selectedNode->x);
        transform.insert("y", transform.value("y").toDouble() + selectedNode->y);
        childObject.insert("transform", transform);
        childObjects.push_back(childObject);
    }

    const DocumentOperationResult deleteResult = context_.commandModule().deleteNode(selectedNode->nodeId);
    if (!deleteResult.success) {
        handleDocumentResult(deleteResult, tr("Ungroup Node Failed"));
        return;
    }

    for (const QJsonObject &childObject : childObjects) {
        const DocumentOperationResult insertResult = context_.commandModule().insertChildNode(parentNode->nodeId, childObject);
        if (!insertResult.success) {
            handleDocumentResult(insertResult, tr("Ungroup Node Failed"));
            return;
        }
    }

    refreshUiState();
}

void MainWindow::batchRenameSelectedNodes()
{
    QStringList nodeIds = context_.documentModule().selection().selectedNodeIds;
    nodeIds.removeAll("root");
    if (nodeIds.isEmpty()) {
        return;
    }

    bool confirmed = false;
    const QString baseName = QInputDialog::getText(
        this,
        tr("Batch Rename"),
        tr("Base Name"),
        QLineEdit::Normal,
        tr("Node"),
        &confirmed).trimmed();
    if (!confirmed || baseName.isEmpty()) {
        return;
    }

    int index = 1;
    for (const QString &nodeId : nodeIds) {
        const DocumentOperationResult result =
            context_.commandModule().renameNode(nodeId, QString("%1_%2").arg(baseName).arg(index++));
        if (!result.success) {
            handleDocumentResult(result, tr("Batch Rename Failed"));
            return;
        }
    }

    refreshUiState();
}

void MainWindow::configureFavoriteProperties()
{
    QSettings settings;
    const QString currentValue =
        settings.value("inspector/favoriteProperties", QStringList{"Name", "X", "Y", "Width", "Height"}).toStringList().join(", ");

    bool confirmed = false;
    const QString value = QInputDialog::getText(
        this,
        tr("Favorite Properties"),
        tr("Property names"),
        QLineEdit::Normal,
        currentValue,
        &confirmed);
    if (!confirmed) {
        return;
    }

    QStringList favoriteProperties;
    for (const QString &part : value.split(',', Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty() && !favoriteProperties.contains(trimmed)) {
            favoriteProperties.push_back(trimmed);
        }
    }

    settings.setValue("inspector/favoriteProperties", favoriteProperties);
    refreshUiState();
}

void MainWindow::resetSelectedNodeToDefaults()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || selectedNode->nodeId == "root") {
        return;
    }

    const QString nodeId = selectedNode->nodeId;
    const QJsonObject defaults = DocumentNodeFactory::createNode(selectedNode->type);
    auto apply = [this](const DocumentOperationResult &result, const QString &title) {
        if (!result.success) {
            handleDocumentResult(result, title);
            return false;
        }
        return true;
    };
    auto objectField = [&defaults](const QString &fieldName) {
        return defaults.value(fieldName).toObject();
    };

    if (!apply(context_.commandModule().renameNode(nodeId, defaults.value("name").toString(selectedNode->type)), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeBusinessId(nodeId, defaults.value("id").toString()), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeTag(nodeId, defaults.value("tag").toInt()), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeZOrder(nodeId, defaults.value("zOrder").toInt()), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().moveNode(nodeId, 0.0, 0.0), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeScaleX(nodeId, 1.0), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeScaleY(nodeId, 1.0), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeRotation(nodeId, 0.0), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeWidth(nodeId, objectField("size").value("width").toDouble()), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeHeight(nodeId, objectField("size").value("height").toDouble()), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeAnchorX(nodeId, objectField("anchor").value("x").toDouble(0.5)), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeAnchorY(nodeId, objectField("anchor").value("y").toDouble(0.5)), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeVisible(nodeId, defaults.value("visible").toBool(true)), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeBoolField(nodeId, "locked", defaults.value("locked").toBool(false)), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeBoolField(
                   nodeId,
                   "cascadeOpacityEnabled",
                   defaults.value("cascadeOpacityEnabled").toBool(false)),
               tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeOpacity(nodeId, defaults.value("opacity").toInt(255)), tr("Reset Defaults Failed")) ||
        !apply(context_.commandModule().setNodeCustomData(nodeId, defaults.value("customData").toObject()), tr("Reset Defaults Failed"))) {
        return;
    }

    if (selectedNode->type == "Sprite") {
        apply(context_.commandModule().setNodeResource(nodeId, defaults.value("resource").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeObjectField(nodeId, "color", objectField("color")), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeBoolField(nodeId, "flipX", defaults.value("flipX").toBool()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeBoolField(nodeId, "flipY", defaults.value("flipY").toBool()), tr("Reset Defaults Failed"));
    } else if (selectedNode->type == "ImageView") {
        apply(context_.commandModule().setNodeResource(nodeId, defaults.value("resource").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeBoolField(nodeId, "scale9Enabled", defaults.value("scale9Enabled").toBool()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeObjectField(nodeId, "capInsets", objectField("capInsets")), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeObjectField(nodeId, "color", objectField("color")), tr("Reset Defaults Failed"));
    } else if (selectedNode->type == "Button") {
        apply(context_.commandModule().setButtonNormalResource(nodeId, defaults.value("normalResource").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setButtonPressedResource(nodeId, defaults.value("pressedResource").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setButtonDisabledResource(nodeId, defaults.value("disabledResource").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeBoolField(nodeId, "scale9Enabled", defaults.value("scale9Enabled").toBool()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeObjectField(nodeId, "capInsets", objectField("capInsets")), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setButtonTitleText(nodeId, defaults.value("titleText").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeStringField(nodeId, "titleFontName", defaults.value("titleFontName").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeIntField(nodeId, "titleFontSize", defaults.value("titleFontSize").toInt(24)), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeObjectField(nodeId, "titleColor", objectField("titleColor")), tr("Reset Defaults Failed"));
    } else if (selectedNode->type == "Label") {
        apply(context_.commandModule().setNodeText(nodeId, defaults.value("text").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeStringField(nodeId, "fontName", defaults.value("fontName").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeIntField(nodeId, "fontSize", defaults.value("fontSize").toInt(24)), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeStringField(nodeId, "horizontalAlign", defaults.value("horizontalAlign").toString("center")), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeStringField(nodeId, "verticalAlign", defaults.value("verticalAlign").toString("center")), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeObjectField(nodeId, "color", objectField("color")), tr("Reset Defaults Failed"));
    } else if (selectedNode->type == "Layout") {
        apply(context_.commandModule().setNodeBoolField(nodeId, "clippingEnabled", defaults.value("clippingEnabled").toBool()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setLayoutBackgroundResource(nodeId, defaults.value("backgroundResource").toString()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeBoolField(nodeId, "backgroundScale9Enabled", defaults.value("backgroundScale9Enabled").toBool()), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeObjectField(nodeId, "backgroundCapInsets", objectField("backgroundCapInsets")), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeStringField(nodeId, "layoutType", defaults.value("layoutType").toString("absolute")), tr("Reset Defaults Failed"));
        apply(context_.commandModule().setNodeObjectField(nodeId, "padding", objectField("padding")), tr("Reset Defaults Failed"));
    }

    refreshUiState();
}

void MainWindow::findReplaceNodeNames()
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Find and Replace Node Names"));
    auto *layout = new QFormLayout(&dialog);
    auto *findEdit = new QLineEdit(&dialog);
    auto *replaceEdit = new QLineEdit(&dialog);
    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("Replace"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);
    layout->addRow(tr("Find"), findEdit);
    layout->addRow(tr("Replace With"), replaceEdit);
    layout->addRow(buttonRow);
    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || findEdit->text().isEmpty()) {
        return;
    }

    QVector<NodeNameMatch> matches;
    collectNodeNameMatches(*rootNode, findEdit->text(), &matches);
    int renamedCount = 0;
    for (const NodeNameMatch &node : matches) {
        const QString nextName = node.name;
        const DocumentOperationResult result = context_.commandModule().renameNode(
            node.nodeId,
            QString(nextName).replace(findEdit->text(), replaceEdit->text(), Qt::CaseInsensitive));
        if (result.success) {
            ++renamedCount;
        } else {
            handleDocumentResult(result, tr("Find and Replace Failed"));
            return;
        }
    }

    refreshUiState();
    statusBar()->showMessage(tr("Renamed %1 node(s).").arg(renamedCount), 4000);
}

void MainWindow::selectAllNodes()
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    QStringList nodeIds;
    collectSelectableNodeIds(*rootNode, &nodeIds);
    if (nodeIds.isEmpty()) {
        return;
    }

    if (context_.documentModule().selectNodes(nodeIds, nodeIds.back())) {
        refreshUiState();
    }
}

void MainWindow::addChildNode()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    const QStringList types = availableCreateNodeTypes();
    const QString type = QInputDialog::getItem(
        this,
        tr("Add Node"),
        tr("Control Type"),
        types,
        0,
        false);
    if (type.isEmpty()) {
        return;
    }

    addChildNodeOfType(type);
}

void MainWindow::addChildNodeOfType(const QString &type, const QString &parentNodeId)
{
    if (!context_.documentModule().hasOpenDocument() || type.trimmed().isEmpty()) {
        return;
    }

    DocumentModule &documentModule = context_.documentModule();
    QString targetParentNodeId = parentNodeId.isEmpty() ? hierarchyParentNodeId(documentModule) : parentNodeId;
    if (targetParentNodeId.trimmed().isEmpty()) {
        targetParentNodeId = QStringLiteral("root");
    }

    const DocumentOperationResult result = context_.commandModule().addChildNode(targetParentNodeId, type);
    handleDocumentResult(result, tr("Add Node Failed"));
    if (!result.success) {
        return;
    }

    const QString createdNodeId = context_.documentModule().selection().primaryNodeId;
    statusBar()->showMessage(
        tr("Created %1 under %2 (new node: %3).")
            .arg(type, targetParentNodeId, createdNodeId),
        5000);
}

void MainWindow::populateCreateNodeMenu(QMenu *menu, const QString &parentNodeId)
{
    if (menu == nullptr) {
        return;
    }

    const QStringList types = availableCreateNodeTypes();
    for (const QString &type : types) {
        QAction *action = menu->addAction(type);
        connect(action, &QAction::triggered, this, [this, type, parentNodeId]() {
            addChildNodeOfType(type, parentNodeId);
        });
    }
}

void MainWindow::renameSelectedNode()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    bool confirmed = false;
    const QString newName = QInputDialog::getText(
        this,
        tr("Rename Node"),
        tr("Node Name"),
        QLineEdit::Normal,
        selectedNode->name,
        &confirmed);
    if (!confirmed) {
        return;
    }

    handleDocumentResult(
        context_.commandModule().renameNode(selectedNode->nodeId, newName),
        tr("Rename Node Failed"));
}

void MainWindow::toggleSelectedNodeLock()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || selectedNode->nodeId == "root") {
        return;
    }

    handleDocumentResult(
        context_.commandModule().setNodeBoolField(selectedNode->nodeId, "locked", !selectedNode->locked),
        tr("Update Lock Failed"));
}

void MainWindow::toggleSelectedNodeVisibility()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || selectedNode->nodeId == "root") {
        return;
    }

    handleDocumentResult(
        context_.commandModule().setNodeVisible(selectedNode->nodeId, !selectedNode->visible),
        tr("Update Visibility Failed"));
}
