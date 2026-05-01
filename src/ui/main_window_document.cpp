#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMenu>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSet>
#include <QSpinBox>
#include <QStatusBar>
#include <QStringList>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/command/command_module.h"
#include "modules/document/document_module.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/document_state.h"
#include "modules/document/document_storage.h"
#include "modules/document/node_model.h"
#include "modules/project/project_config.h"
#include "modules/project/project_module.h"
#include "modules/project/project_operation_result.h"

void MainWindow::saveDocument()
{
    QString targetFilePath = context_.documentModule().currentFilePath();
    if (targetFilePath.isEmpty()) {
        QString suggestedDirectory = context_.projectModule().uiRootPath();
        if (!QDir(suggestedDirectory).exists()) {
            suggestedDirectory = context_.projectModule().resourceRootPath();
        }
        if (!QDir(suggestedDirectory).exists()) {
            suggestedDirectory = context_.projectModule().projectRootPath();
        }
        const QString suggestedPath = QDir(suggestedDirectory).filePath("untitled.ui.json");
        targetFilePath = QFileDialog::getSaveFileName(
            this,
            tr("Save UI"),
            suggestedPath,
            tr("UI Files (*.ui.json);;JSON Files (*.json)"));
        if (targetFilePath.isEmpty()) {
            return;
        }
    }

    if (!targetFilePath.endsWith(".ui.json", Qt::CaseInsensitive) &&
        !targetFilePath.endsWith(".json", Qt::CaseInsensitive)) {
        targetFilePath += ".ui.json";
    }

    if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
        QMessageBox::warning(this, tr("Save UI Failed"), tr("UI files must stay inside the current project."));
        return;
    }

    handleDocumentResult(context_.documentModule().saveDocument(targetFilePath), tr("Save UI Failed"));
}

void MainWindow::saveDocumentAs()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    QString suggestedPath = context_.documentModule().currentFilePath();
    if (suggestedPath.isEmpty()) {
        QString suggestedDirectory = context_.projectModule().uiRootPath();
        if (!QDir(suggestedDirectory).exists()) {
            suggestedDirectory = context_.projectModule().resourceRootPath();
        }
        if (!QDir(suggestedDirectory).exists()) {
            suggestedDirectory = context_.projectModule().projectRootPath();
        }
        suggestedPath = QDir(suggestedDirectory).filePath("untitled.ui.json");
    }

    QString targetFilePath = QFileDialog::getSaveFileName(
        this,
        tr("Save UI As"),
        suggestedPath,
        tr("UI Files (*.ui.json);;JSON Files (*.json)"));
    if (targetFilePath.isEmpty()) {
        return;
    }

    if (!targetFilePath.endsWith(".ui.json", Qt::CaseInsensitive) &&
        !targetFilePath.endsWith(".json", Qt::CaseInsensitive)) {
        targetFilePath += ".ui.json";
    }

    if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
        QMessageBox::warning(this, tr("Save UI Failed"), tr("UI files must stay inside the current project."));
        return;
    }

    handleDocumentResult(context_.documentModule().saveDocument(targetFilePath), tr("Save UI Failed"));
}

void MainWindow::closeDocument()
{
    DocumentModule &documentModule = context_.documentModule();
    if (!documentModule.hasOpenDocument()) {
        return;
    }

    if (documentModule.isDirty()) {
        const QMessageBox::StandardButton choice = QMessageBox::warning(
            this,
            tr("Close UI"),
            tr("The current UI document has unsaved changes."),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);

        if (choice == QMessageBox::Cancel) {
            return;
        }

        if (choice == QMessageBox::Save) {
            QString targetFilePath = documentModule.currentFilePath();
            if (targetFilePath.isEmpty()) {
                QString suggestedDirectory = context_.projectModule().uiRootPath();
                if (!QDir(suggestedDirectory).exists()) {
                    suggestedDirectory = context_.projectModule().resourceRootPath();
                }
                if (!QDir(suggestedDirectory).exists()) {
                    suggestedDirectory = context_.projectModule().projectRootPath();
                }
                targetFilePath = QFileDialog::getSaveFileName(
                    this,
                    tr("Save UI"),
                    QDir(suggestedDirectory).filePath("untitled.ui.json"),
                    tr("UI Files (*.ui.json);;JSON Files (*.json)"));
                if (targetFilePath.isEmpty()) {
                    return;
                }

                if (!targetFilePath.endsWith(".ui.json", Qt::CaseInsensitive) &&
                    !targetFilePath.endsWith(".json", Qt::CaseInsensitive)) {
                    targetFilePath += ".ui.json";
                }

                if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
                    QMessageBox::warning(
                        this,
                        tr("Save UI Failed"),
                        tr("UI files must stay inside the current project."));
                    return;
                }
            }

            const DocumentOperationResult saveResult = documentModule.saveDocument(targetFilePath);
            if (!saveResult.success) {
                QMessageBox::warning(this, tr("Save UI Failed"), saveResult.message);
                refreshUiState();
                return;
            }
        }
    }

    documentModule.clear();
    context_.commandModule().clear();
    statusBar()->showMessage(tr("UI document closed."), 3000);
    refreshUiState();
}

void MainWindow::recoverAutoSavedDocument()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString autosaveDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/autosave");
    const QDir autosaveDirectory(autosaveDirectoryPath);
    const QStringList backups = autosaveDirectory.entryList(QStringList{"*.autosave"}, QDir::Files, QDir::Time);
    if (backups.isEmpty()) {
        QMessageBox::information(this, tr("Recover Autosave"), tr("No autosave backups found."));
        return;
    }

    bool confirmed = false;
    const QString selectedBackup = QInputDialog::getItem(
        this,
        tr("Recover Autosave"),
        tr("Backup"),
        backups,
        0,
        false,
        &confirmed);
    if (!confirmed || selectedBackup.isEmpty()) {
        return;
    }

    const DocumentOperationResult result =
        context_.documentModule().openDocument(autosaveDirectory.filePath(selectedBackup));
    if (result.success) {
        context_.commandModule().clear();
    }
    handleDocumentResult(result, tr("Recover Autosave Failed"));
}

void MainWindow::exportDocument()
{
    const auto &project = context_.projectModule();
    if (!project.hasOpenProject()) {
        return;
    }

    if (context_.documentModule().hasOpenDocument() && context_.documentModule().isDirty()) {
        const QMessageBox::StandardButton saveChoice = QMessageBox::warning(
            this,
            tr("Unsaved Document"),
            tr("Current UI document has unsaved changes.\nSave before exporting all UI bundles?"),
            QMessageBox::Save | QMessageBox::Cancel,
            QMessageBox::Save);
        if (saveChoice != QMessageBox::Save) {
            statusBar()->showMessage(tr("Export cancelled."), 3000);
            return;
        }

        saveDocument();
        if (context_.documentModule().isDirty()) {
            statusBar()->showMessage(tr("Export cancelled because the current document was not saved."), 5000);
            return;
        }
    }

    if (!QDir(project.uiRootPath()).exists()) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("uiRoot is unavailable. Fix project settings before exporting."));
        return;
    }

    if (!project.resourceRootAvailable()) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("resourceRoot is unavailable. Fix project settings before exporting."));
        return;
    }

    QString defaultBundleRoot = project.exportRootPath();
    if (defaultBundleRoot.trimmed().isEmpty() || !QDir(defaultBundleRoot).exists()) {
        defaultBundleRoot = project.projectRootPath();
    }
    const QString bundleRootPath = QFileDialog::getExistingDirectory(
        this,
        tr("Export All UI Bundles"),
        defaultBundleRoot,
        QFileDialog::ShowDirsOnly);
    if (bundleRootPath.isEmpty()) {
        return;
    }

    auto normalizedAbsolutePath = [](const QString &path) {
        return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    };
    const QString normalizedBundleRootPath = normalizedAbsolutePath(bundleRootPath);
    QStringList protectedDirectories = {
        normalizedAbsolutePath(project.projectRootPath()),
        normalizedAbsolutePath(project.resourceRootPath()),
        normalizedAbsolutePath(project.uiRootPath())};
    if (protectedDirectories.contains(normalizedBundleRootPath)) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("Selected export directory is protected. Choose a dedicated bundle directory."));
        return;
    }

    QVector<QString> uiFilePaths;
    QDirIterator uiIterator(
        project.uiRootPath(),
        QStringList{"*.ui.json"},
        QDir::Files,
        QDirIterator::Subdirectories);
    while (uiIterator.hasNext()) {
        uiFilePaths.push_back(QFileInfo(uiIterator.next()).absoluteFilePath());
    }

    if (uiFilePaths.isEmpty()) {
        QMessageBox::information(
            this,
            tr("Export All UI Bundles"),
            tr("No UI files (*.ui.json) found under uiRoot."));
        return;
    }

    std::sort(uiFilePaths.begin(), uiFilePaths.end());

    QVector<BundleDocument> documents;
    documents.reserve(uiFilePaths.size());
    QHash<QString, QString> bundlePathOwners;
    QStringList loadFailures;
    QStringList bundlePathCollisions;
    QStringList absoluteIssues;
    QStringList outsideIssues;
    QStringList missingIssues;
    QSet<QString> allReferencedPaths;
    const QDir resourceRoot(project.resourceRootPath());
    for (const QString &uiFilePath : uiFilePaths) {
        DocumentState loadedState;
        const DocumentOperationResult loadResult = DocumentStorage::load(uiFilePath, &loadedState);
        if (!loadResult.success) {
            loadFailures << QString("%1 (%2)")
                               .arg(normalizedProjectRelativePath(project.projectRootPath(), uiFilePath), loadResult.message);
            continue;
        }

        QString bundleRelativeJsonPath = relativePathInsideDirectory(uiFilePath, project.resourceRootPath());
        if (bundleRelativeJsonPath.isEmpty()) {
            bundleRelativeJsonPath = QString("ui/%1").arg(QFileInfo(uiFilePath).fileName());
        }
        bundleRelativeJsonPath = normalizeResourcePath(bundleRelativeJsonPath);

        const QString existingOwner = bundlePathOwners.value(bundleRelativeJsonPath);
        if (!existingOwner.isEmpty() && existingOwner != uiFilePath) {
            bundlePathCollisions << QString("%1 <= %2, %3")
                                        .arg(bundleRelativeJsonPath,
                                             normalizedProjectRelativePath(project.projectRootPath(), existingOwner),
                                             normalizedProjectRelativePath(project.projectRootPath(), uiFilePath));
            continue;
        }
        bundlePathOwners.insert(bundleRelativeJsonPath, uiFilePath);

        QVector<MissingResourceRef> absoluteResources;
        QVector<MissingResourceRef> outsideResources;
        QVector<MissingResourceRef> missingResources;
        collectAbsoluteResourceRefs(loadedState.rootNodeModel, &absoluteResources);
        collectOutsideResourceRefs(loadedState.rootNodeModel, &outsideResources);
        collectMissingResourceRefs(loadedState.rootNodeModel, resourceRoot, &missingResources);

        auto appendIssueLines = [&project, &uiFilePath](const QVector<MissingResourceRef> &issues, QStringList *target) {
            if (target == nullptr) {
                return;
            }
            for (const MissingResourceRef &issue : issues) {
                target->push_back(QString("%1: %2.%3 -> %4")
                                      .arg(normalizedProjectRelativePath(project.projectRootPath(), uiFilePath),
                                           issue.nodeId,
                                           issue.fieldName,
                                           issue.resourcePath));
            }
        };
        appendIssueLines(absoluteResources, &absoluteIssues);
        appendIssueLines(outsideResources, &outsideIssues);
        appendIssueLines(missingResources, &missingIssues);

        QSet<QString> referencedPaths;
        collectReferencedResourcePaths(loadedState.rootNodeModel, &referencedPaths);
        allReferencedPaths.unite(referencedPaths);

        documents.push_back(BundleDocument{
            uiFilePath,
            normalizedProjectRelativePath(project.projectRootPath(), uiFilePath),
            bundleRelativeJsonPath,
            loadedState});
    }

    if (!loadFailures.isEmpty() || !bundlePathCollisions.isEmpty() ||
        !absoluteIssues.isEmpty() || !outsideIssues.isEmpty() || !missingIssues.isEmpty()) {
        QStringList details;
        auto appendTop = [&details](const QStringList &lines, int maxCount, const QString &header) {
            if (lines.isEmpty()) {
                return;
            }
            details << header;
            const int count = std::min(maxCount, static_cast<int>(lines.size()));
            for (int i = 0; i < count; ++i) {
                details << lines.at(i);
            }
        };
        appendTop(loadFailures, 20, tr("Load failures:"));
        appendTop(bundlePathCollisions, 20, tr("Bundle path collisions:"));
        appendTop(absoluteIssues, 20, tr("Absolute resource paths:"));
        appendTop(outsideIssues, 20, tr("Outside resourceRoot paths:"));
        appendTop(missingIssues, 20, tr("Missing resource files:"));

        QMessageBox::warning(
            this,
            tr("Export Validation"),
            tr("Export stopped.\nUI files scanned: %1\nLoad failures: %2\nBundle path collisions: %3\nAbsolute resource paths: %4\nOutside resourceRoot paths: %5\nMissing resource files: %6\n\n%7")
                .arg(uiFilePaths.size())
                .arg(loadFailures.size())
                .arg(bundlePathCollisions.size())
                .arg(absoluteIssues.size())
                .arg(outsideIssues.size())
                .arg(missingIssues.size())
                .arg(details.join('\n')));
        return;
    }

    if (documents.isEmpty()) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("No valid UI files found under uiRoot."));
        return;
    }

    const QDir bundleRoot(bundleRootPath);
    const QFileInfoList existingEntries =
        bundleRoot.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries, QDir::DirsFirst | QDir::Name);
    if (!existingEntries.isEmpty()) {
        const QMessageBox::StandardButton clearChoice = QMessageBox::warning(
            this,
            tr("Clear Export Directory"),
            tr("The selected export directory is not empty.\n\n%1\n\nClear all existing files before export?")
                .arg(QDir::toNativeSeparators(bundleRootPath)),
            QMessageBox::Yes | QMessageBox::Cancel,
            QMessageBox::Cancel);
        if (clearChoice != QMessageBox::Yes) {
            statusBar()->showMessage(tr("Export cancelled."), 3000);
            return;
        }

        QStringList clearFailures;
        if (!clearDirectoryContents(bundleRootPath, &clearFailures)) {
            QMessageBox::warning(
                this,
                tr("Export All UI Bundles Failed"),
                tr("Failed to clear export directory.\n\n%1")
                    .arg(clearFailures.join('\n')));
            return;
        }
    }

    QStringList saveFailures;
    for (const BundleDocument &document : documents) {
        const QString bundleJsonPath = QFileInfo(QDir(bundleRootPath).filePath(document.bundleRelativeJsonPath)).absoluteFilePath();
        const DocumentOperationResult saveResult = DocumentStorage::save(bundleJsonPath, document.state);
        if (!saveResult.success) {
            saveFailures << QString("%1 (%2)").arg(document.sourceProjectRelativePath, saveResult.message);
        }
    }
    if (!saveFailures.isEmpty()) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("Some UI files failed to export.\n\n%1")
                .arg(saveFailures.mid(0, 20).join('\n')));
        return;
    }

    const PublishBundleResult copyResult =
        copyReferencedResourcesToDirectory(allReferencedPaths, project.resourceRootPath(), bundleRootPath);
    const bool hasFailures = copyResult.missingResourceCount > 0 || !copyResult.copyFailedPaths.isEmpty();

    QStringList summaryLines;
    summaryLines << tr("Bundle root: %1").arg(QDir::toNativeSeparators(bundleRootPath));
    summaryLines << tr("UI files exported: %1").arg(documents.size());
    summaryLines << tr("Resources copied: %1").arg(copyResult.copiedResourceCount);
    if (copyResult.missingResourceCount > 0) {
        summaryLines << tr("Missing resources skipped: %1").arg(copyResult.missingResourceCount);
    }
    if (!copyResult.copyFailedPaths.isEmpty()) {
        summaryLines << tr("Resource copy failures: %1").arg(copyResult.copyFailedPaths.size());
    }
    summaryLines << tr("loadFromJson examples:");
    const int previewCount = std::min(20, static_cast<int>(documents.size()));
    for (int i = 0; i < previewCount; ++i) {
        summaryLines << QString("  %1").arg(documents.at(i).bundleRelativeJsonPath);
    }

    if (hasFailures) {
        QMessageBox::warning(this, tr("Export All UI Bundles"), summaryLines.join('\n'));
    } else {
        statusBar()->showMessage(tr("All UI bundles exported."), 5000);
        QMessageBox::information(this, tr("Export All UI Bundles"), summaryLines.join('\n'));
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(bundleRootPath));
}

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
    const QString targetParentNodeId = parentNodeId.isEmpty() ? hierarchyParentNodeId(documentModule) : parentNodeId;
    if (targetParentNodeId.isEmpty()) {
        return;
    }

    handleDocumentResult(
        context_.commandModule().addChildNode(targetParentNodeId, type),
        tr("Add Node Failed"));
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

void MainWindow::setDesignResolution()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Design Resolution"));
    auto *layout = new QFormLayout(&dialog);

    auto *widthSpin = new QSpinBox(&dialog);
    widthSpin->setRange(1, 100000);
    widthSpin->setValue(context_.documentModule().designWidth());

    auto *heightSpin = new QSpinBox(&dialog);
    heightSpin->setRange(1, 100000);
    heightSpin->setValue(context_.documentModule().designHeight());

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);

    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(tr("Width"), widthSpin);
    layout->addRow(tr("Height"), heightSpin);
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    handleDocumentResult(
        context_.commandModule().setDesignResolution(widthSpin->value(), heightSpin->value()),
        tr("Update Design Resolution Failed"));
}

void MainWindow::switchOrientation()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    const int width = context_.documentModule().designWidth();
    const int height = context_.documentModule().designHeight();
    if (width == height) {
        statusBar()->showMessage(tr("Square design resolution has no alternate orientation."), 3000);
        return;
    }

    handleDocumentResult(
        context_.commandModule().setDesignResolution(height, width),
        tr("Switch Orientation Failed"));
}

void MainWindow::showStaticPreview()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Static Preview - %1").arg(context_.documentModule().displayName()));
    dialog.resize(960, 640);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *preview = new CanvasView(&dialog);
    preview->setDocumentModule(&context_.documentModule());
    preview->setResourceRootPath(context_.projectModule().resourceRootPath());
    preview->setFitMode(CanvasView::FitMode::FitWindow);
    preview->setSafeAreaPreviewEnabled(safe_area_preview_action_->isChecked());
    preview->setNodeLabelsVisible(node_labels_action_->isChecked());
    layout->addWidget(preview);

    dialog.exec();
}

void MainWindow::selectRuntimePreviewResolutionDocumentDesign()
{
    runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::DocumentDesign;
    saveRuntimePreviewResolutionSettings();
    refreshRuntimePreviewResolutionActions();
    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

void MainWindow::selectRuntimePreviewResolutionPreset(const QSize &size, const QString &presetId)
{
    if (!size.isValid()) {
        return;
    }

    runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::Preset;
    runtime_preview_preset_size_ = size;
    runtime_preview_preset_id_ = presetId;
    saveRuntimePreviewResolutionSettings();
    refreshRuntimePreviewResolutionActions();
    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

void MainWindow::selectRuntimePreviewResolutionCustom()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Runtime Preview Resolution"));
    auto *layout = new QFormLayout(&dialog);

    const QSize initialSize = runtime_preview_custom_size_.isValid()
                                  ? runtime_preview_custom_size_
                                  : runtimePreviewFrameSize();

    auto *widthSpin = new QSpinBox(&dialog);
    widthSpin->setRange(1, kRuntimePreviewResolutionUpperBound);
    widthSpin->setValue(initialSize.width());

    auto *heightSpin = new QSpinBox(&dialog);
    heightSpin->setRange(1, kRuntimePreviewResolutionUpperBound);
    heightSpin->setValue(initialSize.height());

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);

    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(tr("Width"), widthSpin);
    layout->addRow(tr("Height"), heightSpin);
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        refreshRuntimePreviewResolutionActions();
        return;
    }

    runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::Custom;
    runtime_preview_custom_size_ = QSize(widthSpin->value(), heightSpin->value());
    saveRuntimePreviewResolutionSettings();
    refreshRuntimePreviewResolutionActions();
    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

QSize MainWindow::runtimePreviewFrameSize() const
{
    const QSize designSize(context_.documentModule().designWidth(), context_.documentModule().designHeight());
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Preset &&
        runtime_preview_preset_size_.isValid()) {
        return runtime_preview_preset_size_;
    }
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Custom &&
        runtime_preview_custom_size_.isValid()) {
        return runtime_preview_custom_size_;
    }
    return designSize.isValid() ? designSize : QSize(1280, 720);
}

QString MainWindow::runtimePreviewResolutionLabel() const
{
    const QSize size = runtimePreviewFrameSize();
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::DocumentDesign) {
        return tr("Design Size (%1 x %2)").arg(size.width()).arg(size.height());
    }
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Custom) {
        return tr("Custom (%1 x %2)").arg(size.width()).arg(size.height());
    }
    return QStringLiteral("%1 x %2").arg(size.width()).arg(size.height());
}

void MainWindow::loadRuntimePreviewResolutionSettings()
{
    QSettings settings;

    const int presetWidth = settings.value(kPreviewResolutionPresetWidthSettingsKey, 1280).toInt();
    const int presetHeight = settings.value(kPreviewResolutionPresetHeightSettingsKey, 720).toInt();
    if (presetWidth > 0 && presetHeight > 0) {
        runtime_preview_preset_size_ = QSize(presetWidth, presetHeight);
    }

    const int customWidth = settings.value(kPreviewResolutionCustomWidthSettingsKey, 1280).toInt();
    const int customHeight = settings.value(kPreviewResolutionCustomHeightSettingsKey, 720).toInt();
    if (customWidth > 0 && customHeight > 0) {
        runtime_preview_custom_size_ = QSize(customWidth, customHeight);
    }

    runtime_preview_preset_id_ = settings.value(kPreviewResolutionPresetIdSettingsKey, QStringLiteral("1280x720")).toString();
    const QString mode = settings.value(kPreviewResolutionModeSettingsKey, QStringLiteral("document")).toString();
    if (mode == "preset") {
        runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::Preset;
    } else if (mode == "custom") {
        runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::Custom;
    } else {
        runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::DocumentDesign;
    }
}

void MainWindow::saveRuntimePreviewResolutionSettings() const
{
    QSettings settings;
    QString mode = QStringLiteral("document");
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Preset) {
        mode = "preset";
    } else if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Custom) {
        mode = "custom";
    }

    settings.setValue(kPreviewResolutionModeSettingsKey, mode);
    settings.setValue(kPreviewResolutionPresetIdSettingsKey, runtime_preview_preset_id_);
    settings.setValue(kPreviewResolutionPresetWidthSettingsKey, runtime_preview_preset_size_.width());
    settings.setValue(kPreviewResolutionPresetHeightSettingsKey, runtime_preview_preset_size_.height());
    settings.setValue(kPreviewResolutionCustomWidthSettingsKey, runtime_preview_custom_size_.width());
    settings.setValue(kPreviewResolutionCustomHeightSettingsKey, runtime_preview_custom_size_.height());
}

void MainWindow::refreshRuntimePreviewResolutionActions()
{
    if (runtime_preview_resolution_document_action_ != nullptr) {
        runtime_preview_resolution_document_action_->setChecked(
            runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::DocumentDesign);
    }
    if (runtime_preview_resolution_custom_action_ != nullptr) {
        runtime_preview_resolution_custom_action_->setText(
            tr("Custom... (%1 x %2)").arg(runtime_preview_custom_size_.width()).arg(runtime_preview_custom_size_.height()));
        runtime_preview_resolution_custom_action_->setChecked(
            runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Custom);
    }

    if (runtime_preview_resolution_menu_ != nullptr) {
        const QList<QAction *> actions = runtime_preview_resolution_menu_->actions();
        for (QAction *action : actions) {
            if (action == nullptr || !action->property("runtimePreviewPreset").toBool()) {
                continue;
            }

            const int width = action->property("runtimePreviewWidth").toInt();
            const int height = action->property("runtimePreviewHeight").toInt();
            const QString presetId = action->property("runtimePreviewPresetId").toString();
            const bool selectedPreset = runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Preset &&
                                        runtime_preview_preset_size_ == QSize(width, height) &&
                                        (runtime_preview_preset_id_.isEmpty() || runtime_preview_preset_id_ == presetId);
            action->setChecked(selectedPreset);
        }
    }
}

void MainWindow::showRuntimePreview()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    auto &projectModule = context_.projectModule();
    if (!projectModule.hasOpenProject()) {
        QMessageBox::information(this, tr("Runtime Preview"), tr("Open a project before running runtime preview."));
        return;
    }

    if (!projectModule.resourceRootAvailable()) {
        QMessageBox::warning(
            this,
            tr("Runtime Preview"),
            tr("resourceRoot is unavailable. Fix project settings before runtime preview."));
        return;
    }

    const QString previewProgramPath = runtimePreviewProgramPath();
    if (!QFileInfo::exists(previewProgramPath)) {
        QMessageBox::warning(
            this,
            tr("Runtime Preview"),
            tr("Runtime preview executable was not found.\n\nExpected path:\n%1")
                .arg(previewProgramPath));
        return;
    }

    QString errorMessage;
    if (!prepareRuntimePreviewPaths(&errorMessage)) {
        QMessageBox::warning(this, tr("Runtime Preview"), errorMessage);
        return;
    }

    if (!exportRuntimePreviewSnapshot(&errorMessage)) {
        QMessageBox::warning(this, tr("Runtime Preview"), errorMessage);
        return;
    }

    if (!signalRuntimePreviewReload(&errorMessage)) {
        QMessageBox::warning(this, tr("Runtime Preview"), errorMessage);
        return;
    }

    bool startedNow = false;
    bool restarted = false;
    if (!ensureRuntimePreviewProcessRunning(&startedNow, &restarted, &errorMessage)) {
        QMessageBox::warning(this, tr("Runtime Preview"), errorMessage);
        return;
    }

    if (startedNow) {
        statusBar()->showMessage(
            restarted
                ? tr("Runtime preview restarted (PID %1).").arg(runtime_preview_process_->processId())
                : tr("Runtime preview started (PID %1).").arg(runtime_preview_process_->processId()),
            4000);
        return;
    }

    statusBar()->showMessage(tr("Runtime preview reloaded."), 4000);
}

bool MainWindow::prepareRuntimePreviewPaths(QString *errorMessage)
{
    const QString previewDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/preview");
    if (!QDir().mkpath(previewDirectoryPath)) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Failed to prepare runtime preview directory.\n\n%1").arg(previewDirectoryPath);
        }
        return false;
    }

    runtime_preview_snapshot_path_ = QDir(previewDirectoryPath).filePath("runtime_preview.ui.json");
    runtime_preview_control_file_path_ = QDir(previewDirectoryPath).filePath("runtime_preview.control.json");
    return true;
}

bool MainWindow::exportRuntimePreviewSnapshot(QString *errorMessage)
{
    const DocumentOperationResult exportResult =
        context_.documentModule().exportDocument(runtime_preview_snapshot_path_);
    if (exportResult.success) {
        return true;
    }

    if (errorMessage != nullptr) {
        *errorMessage = tr("Failed to export runtime preview snapshot.\n\n%1").arg(exportResult.message);
    }
    return false;
}

bool MainWindow::signalRuntimePreviewReload(QString *errorMessage)
{
    const QSize frameSize = runtimePreviewFrameSize();
    ++runtime_preview_reload_sequence_;
    QJsonObject controlObject;
    controlObject.insert("reloadSequence", QString::number(runtime_preview_reload_sequence_));
    controlObject.insert("jsonPath", QFileInfo(runtime_preview_snapshot_path_).absoluteFilePath());
    controlObject.insert("resourceRootPath", QFileInfo(context_.projectModule().resourceRootPath()).absoluteFilePath());
    controlObject.insert("designWidth", context_.documentModule().designWidth());
    controlObject.insert("designHeight", context_.documentModule().designHeight());
    controlObject.insert("frameWidth", frameSize.width());
    controlObject.insert("frameHeight", frameSize.height());
    controlObject.insert(
        "animationClipIndex",
        animation_clip_combo_ != nullptr ? std::max(0, animation_clip_combo_->currentIndex()) : 0);
    controlObject.insert("animationLoop", true);

    QFile controlFile(runtime_preview_control_file_path_);
    if (!controlFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Failed to write runtime preview control file.\n\n%1")
                                .arg(runtime_preview_control_file_path_);
        }
        return false;
    }

    controlFile.write(QJsonDocument(controlObject).toJson(QJsonDocument::Compact));
    controlFile.close();
    return true;
}

bool MainWindow::ensureRuntimePreviewProcessRunning(bool *startedNow, bool *restarted, QString *errorMessage)
{
    if (startedNow != nullptr) {
        *startedNow = false;
    }
    if (restarted != nullptr) {
        *restarted = false;
    }

    bool hadPreviousProcess = runtime_preview_process_ != nullptr;
    if (runtime_preview_process_ != nullptr &&
        runtime_preview_process_->state() == QProcess::Running) {
        if (runtime_preview_process_control_file_path_ ==
            QFileInfo(runtime_preview_control_file_path_).absoluteFilePath()) {
            return true;
        }
        stopRuntimePreviewProcess();
        hadPreviousProcess = true;
    }

    if (runtime_preview_process_ == nullptr) {
        runtime_preview_process_ = new QProcess(this);
    }

    runtime_preview_process_->setWorkingDirectory(QFileInfo(runtimePreviewProgramPath()).absolutePath());
    const QSize frameSize = runtimePreviewFrameSize();
    QStringList arguments;
    arguments << "--json" << QFileInfo(runtime_preview_snapshot_path_).absoluteFilePath();
    arguments << "--resource-root" << QFileInfo(context_.projectModule().resourceRootPath()).absoluteFilePath();
    arguments << "--width" << QString::number(context_.documentModule().designWidth());
    arguments << "--height" << QString::number(context_.documentModule().designHeight());
    arguments << "--frame-width" << QString::number(frameSize.width());
    arguments << "--frame-height" << QString::number(frameSize.height());
    arguments << "--control-file" << QFileInfo(runtime_preview_control_file_path_).absoluteFilePath();
    runtime_preview_process_control_file_path_ = QFileInfo(runtime_preview_control_file_path_).absoluteFilePath();
    runtime_preview_process_->start(runtimePreviewProgramPath(), arguments);

    if (!runtime_preview_process_->waitForStarted(5000)) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Failed to launch runtime preview executable.\n\n%1\n\n%2")
                                .arg(runtimePreviewProgramPath(), runtime_preview_process_->errorString());
        }
        return false;
    }

    if (startedNow != nullptr) {
        *startedNow = true;
    }
    if (restarted != nullptr) {
        *restarted = hadPreviousProcess;
    }
    return true;
}

void MainWindow::stopRuntimePreviewProcess()
{
    if (runtime_preview_process_ == nullptr) {
        return;
    }

    if (runtime_preview_process_->state() != QProcess::NotRunning) {
        runtime_preview_process_->terminate();
        if (!runtime_preview_process_->waitForFinished(2000)) {
            runtime_preview_process_->kill();
            runtime_preview_process_->waitForFinished(2000);
        }
    }

    runtime_preview_process_->deleteLater();
    runtime_preview_process_ = nullptr;
    runtime_preview_process_control_file_path_.clear();
}

