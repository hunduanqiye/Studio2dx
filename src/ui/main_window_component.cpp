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
#include <QMimeData>
#include <QPushButton>
#include <QStatusBar>
#include <QUrl>

#include "app/application_context.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/node_model.h"
#include "ui/component_panel.h"
#include "ui/dnd_constants.h"
#include "ui/main_window_helpers.h"

void MainWindow::setupComponentDock()
{
    component_dock_ = new QDockWidget(tr("Components"), this);
    component_dock_->setObjectName("ComponentDock");
    component_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    component_panel_ = new ComponentPanel(component_dock_);
    connect(component_panel_->insertButton(), &QPushButton::clicked, this, &MainWindow::insertPrefabTemplate);
    connect(component_panel_->syncButton(), &QPushButton::clicked, this, &MainWindow::syncPrefabInstances);
    connect(component_panel_->templateList(), &QListWidget::itemDoubleClicked, this, &MainWindow::insertPrefabTemplate);
    component_dock_->setWidget(component_panel_);
    addDockWidget(Qt::RightDockWidgetArea, component_dock_);
    window_menu_->addAction(component_dock_->toggleViewAction());
}

QString MainWindow::createUniquePrefabFilePath(const QString &targetDirectoryPath, const QString &nodeName) const
{
    QDir targetDirectory(targetDirectoryPath);
    if (!targetDirectory.exists() && !QDir().mkpath(targetDirectory.absolutePath())) {
        return QString();
    }

    const QString baseName = safePrefabBaseName(nodeName);
    for (int suffix = 0; suffix < 10000; ++suffix) {
        const QString fileName = suffix == 0
                                     ? QString("%1.prefab.json").arg(baseName)
                                     : QString("%1_%2.prefab.json").arg(baseName).arg(suffix);
        const QString candidatePath = targetDirectory.filePath(fileName);
        if (!QFileInfo::exists(candidatePath)) {
            return QFileInfo(candidatePath).absoluteFilePath();
        }
    }

    return QString();
}

QString MainWindow::createPrefabFromNodeIdAtDirectory(
    const QString &nodeId,
    const QString &targetDirectoryPath,
    QString *errorMessage)
{
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }

    if (!context_.projectModule().hasOpenProject() || !context_.documentModule().hasOpenDocument() ||
        !context_.documentModule().isSceneDocument()) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Prefab drag save is only available while editing a Scene/UI document.");
        }
        return QString();
    }

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    const NodeModel *selectedNode =
        rootNode != nullptr ? findNodeById(*rootNode, nodeId.trimmed()) : nullptr;
    if (selectedNode == nullptr || selectedNode->nodeId == "root") {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Select a non-root node before saving prefab.");
        }
        return QString();
    }

    const QString filePath = createUniquePrefabFilePath(targetDirectoryPath, selectedNode->name);
    if (filePath.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Could not allocate a prefab file name in target directory.");
        }
        return QString();
    }

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Could not write prefab file.");
        }
        return QString();
    }

    QJsonObject prefabObject;
    prefabObject.insert("formatVersion", 1);
    prefabObject.insert("type", "Prefab");
    prefabObject.insert("name", selectedNode->name);
    const QJsonArray prefabAnimations = context_.documentModule().isPrefabDocument()
                                            ? context_.documentModule().animations()
                                            : remapPrefabAnimationsForRootNode(
                                                  context_.documentModule().animations(),
                                                  selectedNode->nodeId);
    prefabObject.insert("animations", prefabAnimations);
    prefabObject.insert("rootNode", selectedNode->rawObject);
    file.write(QJsonDocument(prefabObject).toJson(QJsonDocument::Indented));
    file.close();

    refreshComponentTemplates();
    return filePath;
}

QString MainWindow::prefabFilePathFromMimeData(const QMimeData *mimeData) const
{
    if (mimeData == nullptr || !context_.projectModule().hasOpenProject()) {
        return QString();
    }

    QStringList candidates;
    if (mimeData->hasFormat(kPrefabImportMimeType)) {
        const QString encoded = QString::fromUtf8(mimeData->data(kPrefabImportMimeType));
        const QStringList lines = encoded.split('\n', Qt::SkipEmptyParts);
        for (QString line : lines) {
            line = line.trimmed();
            if (!line.isEmpty()) {
                candidates.push_back(line);
            }
        }
    }

    if (mimeData->hasUrls()) {
        for (const QUrl &url : mimeData->urls()) {
            if (url.isLocalFile()) {
                candidates.push_back(url.toLocalFile());
            }
        }
    }

    if (mimeData->hasText()) {
        const QStringList lines = mimeData->text().split('\n', Qt::SkipEmptyParts);
        for (QString line : lines) {
            line = line.trimmed();
            if (line.isEmpty()) {
                continue;
            }
            const QUrl url(line);
            if (url.isValid() && url.isLocalFile()) {
                candidates.push_back(url.toLocalFile());
            } else {
                candidates.push_back(line);
            }
        }
    }

    const QString projectRootPath = context_.projectModule().projectRootPath();
    for (const QString &candidate : candidates) {
        if (candidate.trimmed().isEmpty()) {
            continue;
        }

        QString absolutePath = candidate;
        if (!QDir::isAbsolutePath(absolutePath)) {
            absolutePath = QDir(projectRootPath).filePath(absolutePath);
        }
        absolutePath = QFileInfo(absolutePath).absoluteFilePath();
        if (!absolutePath.endsWith(".prefab.json", Qt::CaseInsensitive)) {
            continue;
        }
        if (!isPathInsideDirectory(absolutePath, projectRootPath)) {
            continue;
        }
        const QFileInfo fileInfo(absolutePath);
        if (!fileInfo.exists() || !fileInfo.isFile()) {
            continue;
        }
        return absolutePath;
    }

    return QString();
}

DocumentOperationResult MainWindow::insertPrefabTemplateFromFile(
    const QString &filePath,
    const QString &targetParentNodeId,
    int targetIndex,
    int *insertedCount)
{
    if (insertedCount != nullptr) {
        *insertedCount = 0;
    }

    if (!context_.projectModule().hasOpenProject() ||
        !context_.documentModule().hasOpenDocument() ||
        !context_.documentModule().isSceneDocument()) {
        DocumentOperationResult result;
        result.success = false;
        result.message = tr("Prefab insertion is only available while editing a Scene/UI document.");
        return result;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        DocumentOperationResult result;
        result.success = false;
        result.message = tr("Could not read prefab file.");
        return result;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        DocumentOperationResult result;
        result.success = false;
        result.message = tr("Prefab file must contain one node object.");
        return result;
    }

    const QJsonObject templateObject = document.object();
    const QString relativeTemplatePath =
        normalizedProjectRelativePath(context_.projectModule().projectRootPath(), filePath);
    const QString templateType = templateObject.value("type").toString("RawNode");
    QJsonArray nodes = templateObject.value("nodes").toArray();
    if (nodes.isEmpty()) {
        const QJsonObject nodeObject =
            templateObject.value("rootNode").isObject() ? templateObject.value("rootNode").toObject() : templateObject;
        if (!nodeObject.value("type").isString()) {
            DocumentOperationResult result;
            result.success = false;
            result.message = tr("Prefab rootNode must contain a node type.");
            return result;
        }
        nodes.append(nodeObject);
    }

    int insertedCountLocal = 0;
    const QString resolvedParentNodeId = targetParentNodeId.trimmed().isEmpty()
                                             ? hierarchyParentNodeId(context_.documentModule())
                                             : targetParentNodeId.trimmed();
    for (int nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex) {
        const QJsonValue value = nodes.at(nodeIndex);
        if (!value.isObject()) {
            continue;
        }

        QJsonObject nodeObject = value.toObject();
        if (!nodeObject.value("type").isString()) {
            DocumentOperationResult result;
            result.success = false;
            result.message = tr("Every prefab node must contain a node type.");
            return result;
        }
        nodeObject = nodeObjectWithTemplateInstance(nodeObject, relativeTemplatePath, templateType, nodeIndex);

        DocumentOperationResult result;
        if (targetIndex == 999999999) {
            result = context_.commandModule().insertChildNode(resolvedParentNodeId, nodeObject);
        } else {
            result = context_.commandModule().insertChildNodeAt(
                resolvedParentNodeId,
                targetIndex + insertedCountLocal,
                nodeObject);
        }
        if (!result.success) {
            return result;
        }
        ++insertedCountLocal;
    }

    if (insertedCountLocal == 0) {
        DocumentOperationResult result;
        result.success = false;
        result.message = tr("Prefab file does not contain valid node objects.");
        return result;
    }

    if (insertedCount != nullptr) {
        *insertedCount = insertedCountLocal;
    }

    DocumentOperationResult result;
    result.success = true;
    result.message = tr("Inserted %1 node(s) from prefab.").arg(insertedCountLocal);
    return result;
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
            tr("Insert Prefab"),
            templateDirectoryPath,
            tr("Prefab Files (*.prefab.json *.component.json *.fragment.json);;JSON Files (*.json)"));
    }
    if (filePath.isEmpty()) {
        return;
    }

    int insertedCount = 0;
    const DocumentOperationResult result = insertPrefabTemplateFromFile(
        filePath,
        hierarchyParentNodeId(context_.documentModule()),
        999999999,
        &insertedCount);
    if (!result.success) {
        QMessageBox::warning(this, tr("Insert Prefab Failed"), result.message);
        refreshUiState();
        return;
    }

    statusBar()->showMessage(result.message, 5000);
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
        statusBar()->showMessage(tr("No prefab instances found in current document."), 3000);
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
        tr("Prefab instance sync completed. Synced: %1, skipped: %2.").arg(syncedCount).arg(skippedCount),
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
        const bool isPrefab = displayName.endsWith(".prefab.json", Qt::CaseInsensitive);
        const bool isLegacyComponent = displayName.endsWith(".component.json", Qt::CaseInsensitive);
        const bool isLegacyFragment = displayName.endsWith(".fragment.json", Qt::CaseInsensitive);
        if (isPrefab) {
            displayName.chop(QStringLiteral(".prefab.json").size());
        } else if (isLegacyComponent) {
            displayName.chop(QStringLiteral(".component.json").size());
        } else if (isLegacyFragment) {
            displayName.chop(QStringLiteral(".fragment.json").size());
        }

        const QString kind = isPrefab ? tr("Prefab") : tr("Legacy");
        auto *item = new QListWidgetItem(QString("[%1] %2").arg(kind, displayName), component_panel_->templateList());
        item->setData(kTemplatePathRole, fileInfo.absoluteFilePath());
        item->setData(kTemplateKindRole, kind);
        item->setToolTip(fileInfo.absoluteFilePath());
    }
}
