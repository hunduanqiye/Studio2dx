#include "ui/main_window.h"

#include <QComboBox>
#include <QDateTime>
#include <QDockWidget>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMenu>
#include <QPushButton>
#include <QStatusBar>

#include "app/application_context.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/node_model.h"
#include "ui/component_panel.h"
#include "ui/main_window_helpers.h"

void MainWindow::setupComponentDock()
{
    component_dock_ = new QDockWidget(tr("Components"), this);
    component_dock_->setObjectName("ComponentDock");
    component_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    component_panel_ = new ComponentPanel(component_dock_);
    connect(component_panel_->savePrefabButton(), &QPushButton::clicked, this, &MainWindow::saveSelectedAsPrefab);
    connect(component_panel_->saveTemplateButton(), &QPushButton::clicked, this, &MainWindow::saveComponentTemplate);
    connect(component_panel_->saveFragmentButton(), &QPushButton::clicked, this, &MainWindow::saveNodeFragment);
    connect(component_panel_->insertButton(), &QPushButton::clicked, this, &MainWindow::insertPrefabTemplate);
    connect(component_panel_->syncButton(), &QPushButton::clicked, this, &MainWindow::syncPrefabInstances);
    connect(component_panel_->templateList(), &QListWidget::itemDoubleClicked, this, &MainWindow::insertPrefabTemplate);
    component_dock_->setWidget(component_panel_);
    addDockWidget(Qt::RightDockWidgetArea, component_dock_);
    window_menu_->addAction(component_dock_->toggleViewAction());
}

void MainWindow::saveSelectedAsPrefab()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || selectedNode->nodeId == "root" || !context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString templateDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/templates");
    QDir().mkpath(templateDirectoryPath);
    const QString defaultName = QString("%1.prefab.json").arg(selectedNode->name);
    const QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Save Prefab"),
        QDir(templateDirectoryPath).filePath(defaultName),
        tr("Prefab Files (*.prefab.json);;JSON Files (*.json)"));
    if (filePath.isEmpty()) {
        return;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Save Prefab Failed"), tr("Could not write prefab file."));
        return;
    }
    QJsonObject prefabObject;
    prefabObject.insert("formatVersion", 1);
    prefabObject.insert("type", "Prefab");
    prefabObject.insert("name", selectedNode->name);
    prefabObject.insert("rootNode", selectedNode->rawObject);
    file.write(QJsonDocument(prefabObject).toJson(QJsonDocument::Indented));
    file.close();

    refreshComponentTemplates();
    statusBar()->showMessage(tr("Prefab saved."), 3000);
}

void MainWindow::exportTeamSharedTemplate()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || selectedNode->nodeId == "root" || !context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString sharedTemplateDirectory =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/shared_templates");
    QDir().mkpath(sharedTemplateDirectory);
    const QString filePath = QDir(sharedTemplateDirectory).filePath(QString("%1.shared.json").arg(selectedNode->name));
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Team Shared Template"), tr("Could not write shared template."));
        return;
    }

    QJsonObject sharedTemplate;
    sharedTemplate.insert("formatVersion", 1);
    sharedTemplate.insert("type", "TeamSharedTemplate");
    sharedTemplate.insert("name", selectedNode->name);
    sharedTemplate.insert("exportedAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    sharedTemplate.insert("rootNode", selectedNode->rawObject);
    file.write(QJsonDocument(sharedTemplate).toJson(QJsonDocument::Indented));
    file.close();
    statusBar()->showMessage(tr("Team shared template written: %1.").arg(filePath), 5000);
}

void MainWindow::saveComponentTemplate()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    const bool useSelectedNode = selectedNode != nullptr && selectedNode->nodeId != "root";
    QString componentType;
    QJsonObject rootNode;
    QString defaultName;
    bool ok = false;
    if (useSelectedNode) {
        componentType = selectedNode->type;
        rootNode = selectedNode->rawObject;
        defaultName = QString("%1Template").arg(selectedNode->name);
    } else {
        const QStringList types = DocumentNodeFactory::supportedNodeTypes();
        componentType = QInputDialog::getItem(
            this,
            tr("New Component Template"),
            tr("Root node type:"),
            types,
            0,
            false,
            &ok);
        if (!ok || componentType.isEmpty()) {
            return;
        }
        rootNode = DocumentNodeFactory::createNode(componentType);
        defaultName = QString("%1Template").arg(componentType);
    }

    const QString templateName = QInputDialog::getText(
        this,
        tr("New Component Template"),
        tr("Template name:"),
        QLineEdit::Normal,
        defaultName,
        &ok);
    if (!ok || templateName.trimmed().isEmpty()) {
        return;
    }

    if (!useSelectedNode) {
        rootNode.insert("name", templateName.trimmed());
    }

    QJsonObject templateObject;
    templateObject.insert("formatVersion", 1);
    templateObject.insert("type", "ComponentTemplate");
    templateObject.insert("name", templateName.trimmed());
    templateObject.insert("componentType", componentType);
    templateObject.insert("rootNode", rootNode);

    const QString templateDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/templates");
    QDir().mkpath(templateDirectoryPath);
    const QString filePath =
        QDir(templateDirectoryPath).filePath(QString("%1.component.json").arg(safeTemplateBaseName(templateName)));

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Save Component Template Failed"), tr("Could not write component template file."));
        return;
    }

    file.write(QJsonDocument(templateObject).toJson(QJsonDocument::Indented));
    file.close();

    refreshComponentTemplates();
    statusBar()->showMessage(tr("Component template saved."), 3000);
}

void MainWindow::saveNodeFragment()
{
    if (!context_.projectModule().hasOpenProject() || !context_.documentModule().hasOpenDocument()) {
        return;
    }

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    QStringList selectedNodeIds = context_.documentModule().selection().selectedNodeIds;
    selectedNodeIds.removeAll("root");
    if (selectedNodeIds.isEmpty()) {
        return;
    }

    QStringList topLevelSelection;
    for (const QString &nodeId : selectedNodeIds) {
        bool hasSelectedAncestor = false;
        for (const QString &candidateAncestor : selectedNodeIds) {
            if (candidateAncestor != nodeId && nodeId.startsWith(candidateAncestor + "/")) {
                hasSelectedAncestor = true;
                break;
            }
        }
        if (!hasSelectedAncestor) {
            topLevelSelection.push_back(nodeId);
        }
    }

    QJsonArray nodes;
    QStringList nodeNames;
    for (const QString &nodeId : topLevelSelection) {
        const NodeModel *node = findNodeById(*rootNode, nodeId);
        if (node == nullptr) {
            continue;
        }
        nodes.append(node->rawObject);
        nodeNames.push_back(node->name);
    }

    if (nodes.isEmpty()) {
        return;
    }

    const QString defaultName =
        nodes.size() == 1 ? QString("%1Fragment").arg(nodeNames.first()) : QStringLiteral("NodeFragment");
    bool ok = false;
    const QString fragmentName = QInputDialog::getText(
        this,
        tr("Save Node Fragment"),
        tr("Fragment name:"),
        QLineEdit::Normal,
        defaultName,
        &ok);
    if (!ok || fragmentName.trimmed().isEmpty()) {
        return;
    }

    QJsonObject fragmentObject;
    fragmentObject.insert("formatVersion", 1);
    fragmentObject.insert("type", "NodeFragment");
    fragmentObject.insert("name", fragmentName.trimmed());
    fragmentObject.insert("nodes", nodes);
    if (nodes.size() == 1 && nodes.at(0).isObject()) {
        fragmentObject.insert("rootNode", nodes.at(0).toObject());
    }

    const QString templateDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/templates");
    QDir().mkpath(templateDirectoryPath);
    const QString filePath =
        QDir(templateDirectoryPath).filePath(QString("%1.fragment.json").arg(safeTemplateBaseName(fragmentName)));

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Save Node Fragment Failed"), tr("Could not write node fragment file."));
        return;
    }

    file.write(QJsonDocument(fragmentObject).toJson(QJsonDocument::Indented));
    file.close();

    refreshComponentTemplates();
    statusBar()->showMessage(tr("Node fragment saved."), 3000);
}

void MainWindow::insertPrefabTemplate()
{
    if (!context_.projectModule().hasOpenProject() || !context_.documentModule().hasOpenDocument()) {
        return;
    }

    const QString templateDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/templates");
    QString filePath;
    if (component_panel_ != nullptr && component_panel_->templateList() != nullptr &&
        component_panel_->templateList()->currentItem() != nullptr) {
        filePath = component_panel_->templateList()->currentItem()->data(kTemplatePathRole).toString();
    }
    if (filePath.isEmpty()) {
        filePath = QFileDialog::getOpenFileName(
            this,
            tr("Insert Component"),
            templateDirectoryPath,
            tr("Template Files (*.prefab.json *.component.json *.fragment.json);;JSON Files (*.json)"));
    }
    if (filePath.isEmpty()) {
        return;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Insert Component Failed"), tr("Could not read template file."));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        QMessageBox::warning(this, tr("Insert Component Failed"), tr("Template file must contain one node object."));
        return;
    }

    const QJsonObject templateObject = document.object();
    const QString relativeTemplatePath =
        normalizedProjectRelativePath(context_.projectModule().projectRootPath(), filePath);
    const QString templateType = templateObject.value("type").toString("RawNode");
    DocumentModule &documentModule = context_.documentModule();
    const QString targetParentNodeId = hierarchyParentNodeId(documentModule);
    QJsonArray nodes = templateObject.value("nodes").toArray();
    if (nodes.isEmpty()) {
        const QJsonObject nodeObject =
            templateObject.value("rootNode").isObject() ? templateObject.value("rootNode").toObject() : templateObject;
        if (!nodeObject.value("type").isString()) {
            QMessageBox::warning(this, tr("Insert Component Failed"), tr("Template rootNode must contain a node type."));
            return;
        }
        nodes.append(nodeObject);
    }

    int insertedCount = 0;
    for (int nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex) {
        const QJsonValue value = nodes.at(nodeIndex);
        if (!value.isObject()) {
            continue;
        }

        QJsonObject nodeObject = value.toObject();
        if (!nodeObject.value("type").isString()) {
            QMessageBox::warning(this, tr("Insert Component Failed"), tr("Every fragment node must contain a node type."));
            refreshUiState();
            return;
        }
        nodeObject = nodeObjectWithTemplateInstance(nodeObject, relativeTemplatePath, templateType, nodeIndex);

        const DocumentOperationResult result =
            context_.commandModule().insertChildNode(targetParentNodeId, nodeObject);
        if (!result.success) {
            QMessageBox::warning(this, tr("Insert Component Failed"), result.message);
            refreshUiState();
            return;
        }
        ++insertedCount;
    }

    statusBar()->showMessage(tr("Inserted %1 node(s) from template.").arg(insertedCount), 5000);
    refreshUiState();
}

void MainWindow::syncPrefabInstances()
{
    if (!context_.projectModule().hasOpenProject() || !context_.documentModule().hasOpenDocument()) {
        return;
    }

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    QVector<TemplateInstanceRef> refs;
    collectTemplateInstanceRefs(*rootNode, &refs);
    if (refs.isEmpty()) {
        statusBar()->showMessage(tr("No template instances found in current document."), 3000);
        return;
    }

    int syncedCount = 0;
    int skippedCount = 0;
    const QDir projectRoot(context_.projectModule().projectRootPath());
    for (const TemplateInstanceRef &ref : refs) {
        const QString templateFilePath = QFileInfo(ref.sourcePath).isAbsolute()
                                             ? ref.sourcePath
                                             : projectRoot.filePath(ref.sourcePath);
        QFile file(templateFilePath);
        if (!file.open(QIODevice::ReadOnly)) {
            ++skippedCount;
            continue;
        }

        QJsonParseError parseError;
        const QJsonDocument templateDocument = QJsonDocument::fromJson(file.readAll(), &parseError);
        file.close();
        if (parseError.error != QJsonParseError::NoError || !templateDocument.isObject()) {
            ++skippedCount;
            continue;
        }

        const QJsonObject templateObject = templateDocument.object();
        QJsonObject templateNode;
        const QJsonArray nodes = templateObject.value("nodes").toArray();
        if (!nodes.isEmpty()) {
            if (ref.nodeIndex < 0 || ref.nodeIndex >= nodes.size() || !nodes.at(ref.nodeIndex).isObject()) {
                ++skippedCount;
                continue;
            }
            templateNode = nodes.at(ref.nodeIndex).toObject();
        } else {
            templateNode =
                templateObject.value("rootNode").isObject() ? templateObject.value("rootNode").toObject() : templateObject;
        }

        if (!templateNode.value("type").isString()) {
            ++skippedCount;
            continue;
        }

        const NodeModel *currentRoot = context_.documentModule().rootNodeModel();
        const NodeModel *currentNode = currentRoot != nullptr ? findNodeById(*currentRoot, ref.nodeId) : nullptr;
        if (currentNode == nullptr) {
            ++skippedCount;
            continue;
        }

        QJsonObject replacementNode = templateNode;
        if (currentNode->rawObject.value("transform").isObject()) {
            replacementNode.insert("transform", currentNode->rawObject.value("transform").toObject());
        }
        QJsonObject customData = replacementNode.value("customData").toObject();
        customData.insert("templateInstance", ref.instanceObject);
        replacementNode.insert("customData", customData);

        const DocumentOperationResult result =
            context_.commandModule().replaceNodeObject(ref.nodeId, replacementNode);
        if (result.success) {
            ++syncedCount;
        } else {
            ++skippedCount;
        }
    }

    statusBar()->showMessage(
        tr("Template instance sync completed. Synced: %1, skipped: %2.").arg(syncedCount).arg(skippedCount),
        5000);
    refreshUiState();
}

void MainWindow::refreshComponentTemplates()
{
    if (component_panel_ == nullptr || component_panel_->templateList() == nullptr) {
        return;
    }

    component_panel_->templateList()->clear();
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString templateDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/templates");
    QDir templateDirectory(templateDirectoryPath);
    if (!templateDirectory.exists()) {
        return;
    }

    const QFileInfoList files = templateDirectory.entryInfoList(
        {"*.prefab.json", "*.component.json", "*.fragment.json"},
        QDir::Files,
        QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &fileInfo : files) {
        QString displayName = fileInfo.fileName();
        const bool isComponent = displayName.endsWith(".component.json", Qt::CaseInsensitive);
        const bool isFragment = displayName.endsWith(".fragment.json", Qt::CaseInsensitive);
        if (isComponent) {
            displayName.chop(QStringLiteral(".component.json").size());
        } else if (isFragment) {
            displayName.chop(QStringLiteral(".fragment.json").size());
        } else if (displayName.endsWith(".prefab.json", Qt::CaseInsensitive)) {
            displayName.chop(QStringLiteral(".prefab.json").size());
        }

        const QString kind = isComponent ? tr("Component") : (isFragment ? tr("Fragment") : tr("Prefab"));
        auto *item = new QListWidgetItem(QString("[%1] %2").arg(kind, displayName), component_panel_->templateList());
        item->setData(kTemplatePathRole, fileInfo.absoluteFilePath());
        item->setData(kTemplateKindRole, kind);
        item->setToolTip(fileInfo.absoluteFilePath());
    }
}
