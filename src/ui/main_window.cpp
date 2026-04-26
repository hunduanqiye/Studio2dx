#include "ui/main_window.h"

#include <QAction>
#include <QAbstractItemView>
#include <QActionGroup>
#include <QDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QFrame>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QStatusBar>
#include <QStringList>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/node_model.h"
#include "modules/document/document_operation_result.h"
#include "modules/project/project_config.h"
#include "modules/project/project_operation_result.h"

MainWindow::MainWindow(ApplicationContext &context, QWidget *parent)
    : QMainWindow(parent), context_(context)
{
    setupWindow();
    setupMenus();
    setupStatusBar();
    setupCentralCanvas();
    setupOutputDock();
    setupHierarchyDock();
    setupInspectorDock();
    setupResourceDock();
    setupAutoSave();
    initializeFutureWorkspaceHooks();
    refreshUiState();
    updateModuleSummary();
}

void MainWindow::createProject()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Select Project Root"), QString(), QFileDialog::ShowDirsOnly);
    if (directory.isEmpty()) {
        return;
    }

    handleProjectResult(context_.projectModule().createProject(directory), tr("Create Project Failed"));
}

void MainWindow::createDocument()
{
    const DocumentOperationResult result = context_.documentModule().newDocument();
    if (result.success) {
        context_.commandModule().clear();
    }
    handleDocumentResult(result, tr("New UI Failed"));
}

namespace
{
bool isSupportedImageResourcePath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == "png" || suffix == "jpg" || suffix == "jpeg" || suffix == "bmp" || suffix == "webp";
}

class ResourceFileSystemModel : public QFileSystemModel
{
public:
    using QFileSystemModel::QFileSystemModel;

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
    {
        if (role == Qt::DecorationRole && index.column() == 0) {
            const QFileInfo info = fileInfo(index);
            const QString absolutePath = info.absoluteFilePath();
            if (info.isFile() && isSupportedImageResourcePath(absolutePath)) {
                const QString cacheKey =
                    QString("%1:%2:%3").arg(absolutePath).arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size());
                const auto cached = thumbnail_cache_.constFind(cacheKey);
                if (cached != thumbnail_cache_.constEnd()) {
                    return *cached;
                }

                const QPixmap pixmap(absolutePath);
                if (!pixmap.isNull()) {
                    const QIcon icon(pixmap.scaled(QSize(48, 48), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    thumbnail_cache_.insert(cacheKey, icon);
                    return icon;
                }
            }
        }

        return QFileSystemModel::data(index, role);
    }

private:
    mutable QHash<QString, QIcon> thumbnail_cache_;
};

QString hierarchyParentNodeId(DocumentModule &documentModule)
{
    const NodeModel *selectedNode = documentModule.selectedNode();
    if (selectedNode != nullptr) {
        return selectedNode->nodeId;
    }

    const NodeModel *rootNode = documentModule.rootNodeModel();
    return rootNode != nullptr ? rootNode->nodeId : QString();
}

class HierarchyTreeWidget : public QTreeWidget
{
public:
    explicit HierarchyTreeWidget(QWidget *parent = nullptr)
        : QTreeWidget(parent)
    {
    }

    void setMoveNodeHandler(std::function<void(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex)> handler)
    {
        move_node_handler_ = std::move(handler);
    }

protected:
    void dropEvent(QDropEvent *event) override
    {
        if (!move_node_handler_) {
            event->ignore();
            return;
        }

        const QList<QTreeWidgetItem *> selected = selectedItems();
        if (selected.size() != 1) {
            event->ignore();
            return;
        }

        QTreeWidgetItem *sourceItem = selected.first();
        QTreeWidgetItem *targetItem = itemAt(event->position().toPoint());
        if (sourceItem == nullptr || targetItem == nullptr) {
            move_node_handler_(sourceItem->data(0, Qt::UserRole).toString(), "root", 999999999);
            event->acceptProposedAction();
            return;
        }

        QString targetParentNodeId;
        int targetIndex = 999999999;
        const auto position = dropIndicatorPosition();
        if (position == QAbstractItemView::OnItem) {
            targetParentNodeId = targetItem->data(0, Qt::UserRole).toString();
            targetIndex = targetItem->childCount();
        } else {
            QTreeWidgetItem *parentItem = targetItem->parent();
            targetParentNodeId =
                parentItem != nullptr ? parentItem->data(0, Qt::UserRole).toString() : QStringLiteral("root");
            targetIndex = parentItem != nullptr ? parentItem->indexOfChild(targetItem) : indexOfTopLevelItem(targetItem);
            if (position == QAbstractItemView::BelowItem) {
                ++targetIndex;
            }
        }

        move_node_handler_(sourceItem->data(0, Qt::UserRole).toString(), targetParentNodeId, targetIndex);
        event->acceptProposedAction();
    }

private:
    std::function<void(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex)> move_node_handler_;
};

const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId)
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

const NodeModel *findParentNodeById(const NodeModel &node, const QString &nodeId)
{
    for (const NodeModel &child : node.children) {
        if (child.nodeId == nodeId) {
            return &node;
        }

        const NodeModel *match = findParentNodeById(child, nodeId);
        if (match != nullptr) {
            return match;
        }
    }

    return nullptr;
}

struct ResourceField
{
    QString fieldName;
    QString resourcePath;
};

struct MissingResourceRef
{
    QString nodeId;
    QString fieldName;
    QString resourcePath;
};

QVector<ResourceField> resourceFieldsForNode(const NodeModel &node)
{
    QVector<ResourceField> fields;
    if (node.type == "Sprite" || node.type == "ImageView") {
        fields.push_back({"resource", node.rawObject.value("resource").toString()});
    } else if (node.type == "Button") {
        fields.push_back({"normalResource", node.rawObject.value("normalResource").toString()});
        fields.push_back({"pressedResource", node.rawObject.value("pressedResource").toString()});
        fields.push_back({"disabledResource", node.rawObject.value("disabledResource").toString()});
    } else if (node.type == "Layout") {
        fields.push_back({"backgroundResource", node.rawObject.value("backgroundResource").toString()});
    }
    return fields;
}

void collectMissingResourceRefs(
    const NodeModel &node,
    const QDir &resourceRoot,
    QVector<MissingResourceRef> *missingResources)
{
    if (missingResources == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        if (field.resourcePath.trimmed().isEmpty()) {
            continue;
        }

        if (!QFileInfo(resourceRoot.filePath(field.resourcePath)).exists()) {
            missingResources->push_back({node.nodeId, field.fieldName, field.resourcePath});
        }
    }

    for (const NodeModel &child : node.children) {
        collectMissingResourceRefs(child, resourceRoot, missingResources);
    }
}

void collectSelectableNodeIds(const NodeModel &node, QStringList *nodeIds)
{
    if (node.nodeId != "root") {
        nodeIds->push_back(node.nodeId);
    }

    for (const NodeModel &child : node.children) {
        collectSelectableNodeIds(child, nodeIds);
    }
}
}

void MainWindow::openDocument()
{
    const QString startDirectory = context_.projectModule().uiRootPath();
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Open UI"),
        startDirectory,
        tr("UI Files (*.ui.json);;JSON Files (*.json)"));
    if (filePath.isEmpty()) {
        return;
    }

    if (!isPathInsideDirectory(filePath, startDirectory)) {
        QMessageBox::warning(this, tr("Open UI Failed"), tr("UI files must be opened from the current project's uiRoot."));
        return;
    }

    const DocumentOperationResult result = context_.documentModule().openDocument(filePath);
    if (result.success) {
        context_.commandModule().clear();
    }
    handleDocumentResult(result, tr("Open UI Failed"));
}

void MainWindow::openProject()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Open Project Root"), QString(), QFileDialog::ShowDirsOnly);
    if (directory.isEmpty()) {
        return;
    }

    handleProjectResult(context_.projectModule().openProject(directory), tr("Open Project Failed"));
}

void MainWindow::openRecentProject(const QString &projectRootPath)
{
    if (projectRootPath.isEmpty()) {
        return;
    }

    if (!QFileInfo(projectRootPath).isDir()) {
        QSettings settings;
        QStringList recentProjects = settings.value("recentProjects").toStringList();
        recentProjects.removeAll(projectRootPath);
        settings.setValue("recentProjects", recentProjects);
        refreshRecentProjectsMenu();
        QMessageBox::warning(this, tr("Open Project Failed"), tr("Recent project path no longer exists."));
        return;
    }

    handleProjectResult(context_.projectModule().openProject(projectRootPath), tr("Open Project Failed"));
}

void MainWindow::editProjectSettings()
{
    ProjectModule &projectModule = context_.projectModule();
    if (!projectModule.hasOpenProject()) {
        return;
    }

    const ProjectConfig config = projectModule.currentConfig();
    const QDir projectRoot(projectModule.projectRootPath());

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Project Settings"));
    auto *layout = new QFormLayout(&dialog);

    auto *projectNameEdit = new QLineEdit(config.projectName, &dialog);
    auto *uiRootEdit = new QLineEdit(config.uiRoot, &dialog);
    auto *resourceRootEdit = new QLineEdit(config.resourceRoot, &dialog);
    auto *exportRootEdit = new QLineEdit(config.exportRoot, &dialog);

    auto makePathRow = [&](QLineEdit *edit, const QString &title) {
        auto *row = new QWidget(&dialog);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(6);

        auto *browseButton = new QPushButton(tr("Browse"), row);
        rowLayout->addWidget(edit, 1);
        rowLayout->addWidget(browseButton);

        connect(browseButton, &QPushButton::clicked, this, [this, edit, title, projectRoot]() {
            const QString selectedPath = QFileDialog::getExistingDirectory(
                this,
                title,
                projectRoot.filePath(edit->text()),
                QFileDialog::ShowDirsOnly);
            if (selectedPath.isEmpty()) {
                return;
            }

            if (!isPathInsideDirectory(selectedPath, projectRoot.absolutePath())) {
                QMessageBox::warning(
                    this,
                    tr("Project Settings"),
                    tr("Project paths must stay inside the project root."));
                return;
            }

            QString relativePath = projectRoot.relativeFilePath(QFileInfo(selectedPath).absoluteFilePath());
            relativePath = QDir::cleanPath(relativePath);
            relativePath.replace('\\', '/');
            edit->setText(relativePath);
        });

        return row;
    };

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);

    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(tr("Project Name"), projectNameEdit);
    layout->addRow(tr("UI Root"), makePathRow(uiRootEdit, tr("Select UI Root")));
    layout->addRow(tr("Resource Root"), makePathRow(resourceRootEdit, tr("Select Resource Root")));
    layout->addRow(tr("Export Root"), makePathRow(exportRootEdit, tr("Select Export Root")));
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    ProjectConfig nextConfig;
    nextConfig.projectVersion = config.projectVersion;
    nextConfig.projectName = projectNameEdit->text().trimmed();
    nextConfig.uiRoot = QDir::fromNativeSeparators(uiRootEdit->text().trimmed());
    nextConfig.resourceRoot = QDir::fromNativeSeparators(resourceRootEdit->text().trimmed());
    nextConfig.exportRoot = QDir::fromNativeSeparators(exportRootEdit->text().trimmed());

    const auto isValidRelativeProjectPath = [](const QString &path) {
        return !path.isEmpty() &&
               QDir::isRelativePath(path) &&
               path != "." &&
               path != ".." &&
               !path.startsWith("../") &&
               !path.contains("/../");
    };

    if (nextConfig.projectName.isEmpty() ||
        !isValidRelativeProjectPath(nextConfig.uiRoot) ||
        !isValidRelativeProjectPath(nextConfig.resourceRoot) ||
        !isValidRelativeProjectPath(nextConfig.exportRoot)) {
        QMessageBox::warning(
            this,
            tr("Project Settings"),
            tr("Project name cannot be empty and project paths must be relative paths inside the project root."));
        return;
    }

    handleProjectResult(projectModule.updateProjectConfig(nextConfig), tr("Save Project Settings Failed"));
}

void MainWindow::saveDocument()
{
    QString targetFilePath = context_.documentModule().currentFilePath();
    if (targetFilePath.isEmpty()) {
        const QString suggestedPath = QDir(context_.projectModule().uiRootPath()).filePath("untitled.ui.json");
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

    if (!isPathInsideDirectory(targetFilePath, context_.projectModule().uiRootPath())) {
        QMessageBox::warning(this, tr("Save UI Failed"), tr("UI files must be saved inside the current project's uiRoot."));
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
        suggestedPath = QDir(context_.projectModule().uiRootPath()).filePath("untitled.ui.json");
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

    if (!isPathInsideDirectory(targetFilePath, context_.projectModule().uiRootPath())) {
        QMessageBox::warning(this, tr("Save UI Failed"), tr("UI files must be saved inside the current project's uiRoot."));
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
                targetFilePath = QFileDialog::getSaveFileName(
                    this,
                    tr("Save UI"),
                    QDir(context_.projectModule().uiRootPath()).filePath("untitled.ui.json"),
                    tr("UI Files (*.ui.json);;JSON Files (*.json)"));
                if (targetFilePath.isEmpty()) {
                    return;
                }

                if (!targetFilePath.endsWith(".ui.json", Qt::CaseInsensitive) &&
                    !targetFilePath.endsWith(".json", Qt::CaseInsensitive)) {
                    targetFilePath += ".ui.json";
                }

                if (!isPathInsideDirectory(targetFilePath, context_.projectModule().uiRootPath())) {
                    QMessageBox::warning(
                        this,
                        tr("Save UI Failed"),
                        tr("UI files must be saved inside the current project's uiRoot."));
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

void MainWindow::exportDocument()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    const auto &project = context_.projectModule();
    if (rootNode != nullptr && project.resourceRootAvailable()) {
        QVector<MissingResourceRef> missingResources;
        collectMissingResourceRefs(*rootNode, QDir(project.resourceRootPath()), &missingResources);
        if (!missingResources.isEmpty()) {
            const QMessageBox::StandardButton choice = QMessageBox::warning(
                this,
                tr("Export Validation"),
                tr("This UI has %1 missing resource references. Export anyway?").arg(missingResources.size()),
                QMessageBox::Ok | QMessageBox::Cancel,
                QMessageBox::Cancel);
            if (choice != QMessageBox::Ok) {
                statusBar()->showMessage(tr("Export cancelled due to validation warnings."), 3000);
                return;
            }
        }
    }

    QString exportFileName = context_.documentModule().displayName();
    if (exportFileName.isEmpty()) {
        exportFileName = "untitled.ui.json";
    }

    const QString suggestedPath = QDir(context_.projectModule().exportRootPath()).filePath(exportFileName);
    QString targetFilePath = QFileDialog::getSaveFileName(
        this,
        tr("Export UI JSON"),
        suggestedPath,
        tr("UI Files (*.ui.json);;JSON Files (*.json)"));
    if (targetFilePath.isEmpty()) {
        return;
    }

    if (!targetFilePath.endsWith(".ui.json", Qt::CaseInsensitive) &&
        !targetFilePath.endsWith(".json", Qt::CaseInsensitive)) {
        targetFilePath += ".ui.json";
    }

    handleDocumentResult(context_.documentModule().exportDocument(targetFilePath), tr("Export UI Failed"));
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
    layout->addWidget(preview);

    dialog.exec();
}

void MainWindow::setupWindow()
{
    resize(1280, 800);
    setMinimumSize(960, 640);
    updateWindowTitle();
}

void MainWindow::setupMenus()
{
    file_menu_ = menuBar()->addMenu(tr("&File"));
    edit_menu_ = menuBar()->addMenu(tr("&Edit"));
    view_menu_ = menuBar()->addMenu(tr("&View"));
    help_menu_ = menuBar()->addMenu(tr("&Help"));

    new_project_action_ = file_menu_->addAction(tr("New Project"));
    open_project_action_ = file_menu_->addAction(tr("Open Project"));
    recent_projects_menu_ = file_menu_->addMenu(tr("Recent Projects"));
    project_settings_action_ = file_menu_->addAction(tr("Project Settings"), this, &MainWindow::editProjectSettings);
    file_menu_->addSeparator();
    new_ui_action_ = file_menu_->addAction(tr("New UI"));
    open_ui_action_ = file_menu_->addAction(tr("Open UI"));
    save_action_ = file_menu_->addAction(tr("Save"));
    save_action_->setShortcut(QKeySequence::Save);
    save_as_action_ = file_menu_->addAction(tr("Save As"), this, &MainWindow::saveDocumentAs);
    save_as_action_->setShortcut(QKeySequence::SaveAs);
    close_ui_action_ = file_menu_->addAction(tr("Close UI"), this, &MainWindow::closeDocument);
    export_action_ = file_menu_->addAction(tr("Export UI JSON"));
    file_menu_->addSeparator();
    file_menu_->addAction(tr("Exit"), this, &QWidget::close);

    undo_action_ = edit_menu_->addAction(tr("Undo"), [this]() {
        handleDocumentResult(context_.commandModule().undo(), tr("Undo Failed"));
    });
    undo_action_->setShortcut(QKeySequence::Undo);
    redo_action_ = edit_menu_->addAction(tr("Redo"), [this]() {
        handleDocumentResult(context_.commandModule().redo(), tr("Redo Failed"));
    });
    redo_action_->setShortcut(QKeySequence::Redo);
    edit_menu_->addSeparator();
    copy_action_ = edit_menu_->addAction(tr("Copy"), this, &MainWindow::copySelectedNode);
    copy_action_->setShortcut(QKeySequence::Copy);
    paste_action_ = edit_menu_->addAction(tr("Paste"), this, &MainWindow::pasteNode);
    paste_action_->setShortcut(QKeySequence::Paste);
    delete_action_ = edit_menu_->addAction(tr("Delete"), this, &MainWindow::deleteSelectedNode);
    delete_action_->setShortcut(QKeySequence::Delete);
    select_all_action_ = edit_menu_->addAction(tr("Select All"), this, &MainWindow::selectAllNodes);
    select_all_action_->setShortcut(QKeySequence::SelectAll);
    edit_menu_->addSeparator();
    center_node_action_ = edit_menu_->addAction(tr("Center In Parent"), [this]() {
        alignSelectedNodes("parentCenter");
    });
    edit_menu_->addSeparator();
    align_menu_ = edit_menu_->addMenu(tr("Align"));
    align_left_action_ = align_menu_->addAction(tr("Left"), [this]() {
        alignSelectedNodes("left");
    });
    align_right_action_ = align_menu_->addAction(tr("Right"), [this]() {
        alignSelectedNodes("right");
    });
    align_top_action_ = align_menu_->addAction(tr("Top"), [this]() {
        alignSelectedNodes("top");
    });
    align_bottom_action_ = align_menu_->addAction(tr("Bottom"), [this]() {
        alignSelectedNodes("bottom");
    });
    align_horizontal_center_action_ = align_menu_->addAction(tr("Horizontal Center"), [this]() {
        alignSelectedNodes("horizontalCenter");
    });
    align_vertical_center_action_ = align_menu_->addAction(tr("Vertical Center"), [this]() {
        alignSelectedNodes("verticalCenter");
    });
    align_menu_->addSeparator();
    distribute_horizontal_action_ = align_menu_->addAction(tr("Distribute Horizontally"), [this]() {
        alignSelectedNodes("horizontalDistribute");
    });
    distribute_vertical_action_ = align_menu_->addAction(tr("Distribute Vertically"), [this]() {
        alignSelectedNodes("verticalDistribute");
    });
    align_menu_->addSeparator();
    parent_align_left_action_ = align_menu_->addAction(tr("Parent Left"), [this]() {
        alignSelectedNodes("parentLeft");
    });
    parent_align_right_action_ = align_menu_->addAction(tr("Parent Right"), [this]() {
        alignSelectedNodes("parentRight");
    });
    parent_align_top_action_ = align_menu_->addAction(tr("Parent Top"), [this]() {
        alignSelectedNodes("parentTop");
    });
    parent_align_bottom_action_ = align_menu_->addAction(tr("Parent Bottom"), [this]() {
        alignSelectedNodes("parentBottom");
    });
    parent_align_horizontal_center_action_ = align_menu_->addAction(tr("Parent Horizontal Center"), [this]() {
        alignSelectedNodes("parentHorizontalCenter");
    });
    parent_align_vertical_center_action_ = align_menu_->addAction(tr("Parent Vertical Center"), [this]() {
        alignSelectedNodes("parentVerticalCenter");
    });

    view_menu_->addAction(tr("Reset Workspace"), [this]() {
        showPlaceholderMessage("Workspace docking hooks are reserved for a later step.");
    });
    view_menu_->addAction(tr("Design Resolution"), this, &MainWindow::setDesignResolution);
    switch_orientation_action_ = view_menu_->addAction(tr("Switch Orientation"), this, &MainWindow::switchOrientation);
    static_preview_action_ = view_menu_->addAction(tr("Static Preview"), this, &MainWindow::showStaticPreview);
    safe_area_preview_action_ = view_menu_->addAction(tr("Safe Area Preview"), [this](bool checked) {
        canvas_view_->setSafeAreaPreviewEnabled(checked);
    });
    safe_area_preview_action_->setCheckable(true);
    view_menu_->addSeparator();

    auto *fitModeGroup = new QActionGroup(this);
    fitModeGroup->setExclusive(true);
    fit_free_action_ = view_menu_->addAction(tr("Free Zoom"), [this]() {
        canvas_view_->setFitMode(CanvasView::FitMode::Free);
    });
    fit_window_action_ = view_menu_->addAction(tr("Fit Window"), [this]() {
        canvas_view_->setFitMode(CanvasView::FitMode::FitWindow);
    });
    fit_width_action_ = view_menu_->addAction(tr("Fit Width"), [this]() {
        canvas_view_->setFitMode(CanvasView::FitMode::FitWidth);
    });
    fit_height_action_ = view_menu_->addAction(tr("Fit Height"), [this]() {
        canvas_view_->setFitMode(CanvasView::FitMode::FitHeight);
    });
    for (QAction *action : {fit_free_action_, fit_window_action_, fit_width_action_, fit_height_action_}) {
        action->setCheckable(true);
        fitModeGroup->addAction(action);
    }
    fit_free_action_->setChecked(true);

    help_menu_->addAction(tr("About"), [this]() {
        showPlaceholderMessage("CocosEditor skeleton is running. Core editor features come next.");
    });

    connect(new_project_action_, &QAction::triggered, this, &MainWindow::createProject);
    connect(open_project_action_, &QAction::triggered, this, &MainWindow::openProject);
    connect(new_ui_action_, &QAction::triggered, this, &MainWindow::createDocument);
    connect(open_ui_action_, &QAction::triggered, this, &MainWindow::openDocument);
    connect(save_action_, &QAction::triggered, this, &MainWindow::saveDocument);
    connect(export_action_, &QAction::triggered, this, &MainWindow::exportDocument);
    refreshRecentProjectsMenu();
}

void MainWindow::setupStatusBar()
{
    statusBar()->showMessage("Ready. ProjectModule and DocumentModule are attached.", 3000);
}

void MainWindow::setupCentralCanvas()
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    canvas_view_ = new CanvasView(central);
    canvas_view_->setDocumentModule(&context_.documentModule());
    canvas_view_->setSelectionHandlers(
        [this](const QString &nodeId, bool toggleSelection) {
            const bool selected = toggleSelection
                                      ? context_.documentModule().toggleNodeSelection(nodeId)
                                      : context_.documentModule().selectSingleNode(nodeId);
            if (selected) {
                refreshUiState();
            }
        },
        [this](const QStringList &nodeIds, const QString &primaryNodeId) {
            if (context_.documentModule().selectNodes(nodeIds, primaryNodeId)) {
                refreshUiState();
            }
        },
        [this]() {
            context_.documentModule().clearSelection();
            refreshUiState();
        });
    canvas_view_->setMoveNodeHandler([this](const QString &nodeId, double x, double y) {
        handleDocumentResult(context_.commandModule().moveNode(nodeId, x, y), tr("Move Node Failed"));
    });
    canvas_view_->setMoveNodesHandler([this](const QVector<QString> &nodeIds, const QVector<QPointF> &positions) {
        QVector<NodePositionChange> changes;
        const int count = std::min(nodeIds.size(), positions.size());
        for (int i = 0; i < count; ++i) {
            changes.push_back(NodePositionChange{nodeIds.at(i), positions.at(i).x(), positions.at(i).y()});
        }
        handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Move Nodes Failed"));
    });
    canvas_view_->setCreateSpriteFromResourceHandler([this](const QString &resourcePath, double x, double y) {
        const NodeModel *rootNode = context_.documentModule().rootNodeModel();
        const QString parentNodeId = rootNode != nullptr ? rootNode->nodeId : QString();
        handleDocumentResult(
            context_.commandModule().addSpriteNode(parentNodeId, resourcePath, x, y),
            tr("Create Sprite Failed"));
    });
    canvas_view_->setReplaceResourceHandler([this](const QString &nodeId, const QString &resourcePath) {
        handleDocumentResult(
            context_.commandModule().replaceResource(nodeId, resourcePath),
            tr("Replace Resource Failed"));
    });

    layout->addWidget(canvas_view_, 1);
    setCentralWidget(central);
}

void MainWindow::setupOutputDock()
{
    output_dock_ = new QDockWidget(tr("Output"), this);
    module_summary_label_ = new QLabel(output_dock_);
    module_summary_label_->setContentsMargins(10, 6, 10, 6);
    module_summary_label_->setWordWrap(true);
    module_summary_label_->setFrameShape(QFrame::StyledPanel);
    output_dock_->setWidget(module_summary_label_);
    addDockWidget(Qt::BottomDockWidgetArea, output_dock_);
    view_menu_->addAction(output_dock_->toggleViewAction());
}

void MainWindow::setupHierarchyDock()
{
    hierarchy_dock_ = new QDockWidget(tr("Hierarchy"), this);
    auto *container = new QWidget(hierarchy_dock_);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->setContentsMargins(0, 0, 0, 0);
    buttonRow->setSpacing(6);

    add_node_button_ = new QPushButton(tr("Add"), container);
    rename_node_button_ = new QPushButton(tr("Rename"), container);
    toggle_lock_button_ = new QPushButton(tr("Lock"), container);
    toggle_visibility_button_ = new QPushButton(tr("Hide"), container);
    delete_node_button_ = new QPushButton(tr("Delete"), container);

    connect(add_node_button_, &QPushButton::clicked, this, [this]() {
        const QString type = QInputDialog::getItem(
            this,
            tr("Add Node"),
            tr("Control Type"),
            DocumentNodeFactory::supportedNodeTypes(),
            0,
            false);
        if (type.isEmpty()) {
            return;
        }

        DocumentModule &documentModule = context_.documentModule();
        handleDocumentResult(
            context_.commandModule().addChildNode(hierarchyParentNodeId(documentModule), type),
            tr("Add Node Failed"));
    });

    connect(rename_node_button_, &QPushButton::clicked, this, [this]() {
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
    });

    connect(delete_node_button_, &QPushButton::clicked, this, &MainWindow::deleteSelectedNode);
    connect(toggle_lock_button_, &QPushButton::clicked, this, [this]() {
        const NodeModel *selectedNode = context_.documentModule().selectedNode();
        if (selectedNode == nullptr || selectedNode->nodeId == "root") {
            return;
        }

        handleDocumentResult(
            context_.commandModule().setNodeBoolField(selectedNode->nodeId, "locked", !selectedNode->locked),
            tr("Update Lock Failed"));
    });
    connect(toggle_visibility_button_, &QPushButton::clicked, this, [this]() {
        const NodeModel *selectedNode = context_.documentModule().selectedNode();
        if (selectedNode == nullptr || selectedNode->nodeId == "root") {
            return;
        }

        handleDocumentResult(
            context_.commandModule().setNodeVisible(selectedNode->nodeId, !selectedNode->visible),
            tr("Update Visibility Failed"));
    });

    buttonRow->addWidget(add_node_button_);
    buttonRow->addWidget(rename_node_button_);
    buttonRow->addWidget(toggle_lock_button_);
    buttonRow->addWidget(toggle_visibility_button_);
    buttonRow->addWidget(delete_node_button_);
    buttonRow->addStretch();

    hierarchy_search_edit_ = new QLineEdit(container);
    hierarchy_search_edit_->setPlaceholderText(tr("Search nodes"));
    connect(hierarchy_search_edit_, &QLineEdit::textChanged, this, &MainWindow::applyHierarchyFilter);

    auto *hierarchyTree = new HierarchyTreeWidget(container);
    hierarchy_tree_ = hierarchyTree;
    hierarchy_tree_->setHeaderLabels({tr("Node"), tr("Type")});
    hierarchy_tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    hierarchy_tree_->setDragEnabled(true);
    hierarchy_tree_->setAcceptDrops(true);
    hierarchy_tree_->setDropIndicatorShown(true);
    hierarchy_tree_->setDragDropMode(QAbstractItemView::DragDrop);
    hierarchy_tree_->setDefaultDropAction(Qt::MoveAction);
    hierarchyTree->setMoveNodeHandler([this](const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex) {
        moveHierarchyNode(sourceNodeId, targetParentNodeId, targetIndex);
    });
    connect(hierarchy_tree_, &QTreeWidget::itemSelectionChanged, this, &MainWindow::onHierarchySelectionChanged);

    layout->addLayout(buttonRow);
    layout->addWidget(hierarchy_search_edit_);
    layout->addWidget(hierarchy_tree_);
    hierarchy_dock_->setWidget(container);
    addDockWidget(Qt::LeftDockWidgetArea, hierarchy_dock_);
    view_menu_->addAction(hierarchy_dock_->toggleViewAction());
}

void MainWindow::setupInspectorDock()
{
    inspector_dock_ = new QDockWidget(tr("Inspector"), this);
    inspector_content_ = new QWidget(inspector_dock_);
    inspector_form_layout_ = new QFormLayout(inspector_content_);
    inspector_form_layout_->setContentsMargins(12, 12, 12, 12);
    inspector_form_layout_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    inspector_dock_->setWidget(inspector_content_);
    addDockWidget(Qt::RightDockWidgetArea, inspector_dock_);
    view_menu_->addAction(inspector_dock_->toggleViewAction());
}

void MainWindow::setupResourceDock()
{
    resource_dock_ = new QDockWidget(tr("Resources"), this);
    auto *container = new QWidget(resource_dock_);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *refreshButton = new QPushButton(tr("Refresh"), container);
    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::updateResourcePanel);

    apply_resource_button_ = new QPushButton(tr("Apply to Selected"), container);
    connect(apply_resource_button_, &QPushButton::clicked, this, &MainWindow::applySelectedResourceToSelectedNode);

    repair_resources_button_ = new QPushButton(tr("Repair Missing"), container);
    connect(repair_resources_button_, &QPushButton::clicked, this, &MainWindow::repairMissingResources);

    resource_search_edit_ = new QLineEdit(container);
    resource_search_edit_->setPlaceholderText(tr("Search resources"));

    resource_model_ = new ResourceFileSystemModel(resource_dock_);
    resource_model_->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);

    resource_filter_model_ = new QSortFilterProxyModel(resource_dock_);
    resource_filter_model_->setSourceModel(resource_model_);
    resource_filter_model_->setFilterCaseSensitivity(Qt::CaseInsensitive);
    resource_filter_model_->setFilterKeyColumn(0);
    resource_filter_model_->setRecursiveFilteringEnabled(true);
    connect(resource_search_edit_, &QLineEdit::textChanged, this, [this](const QString &text) {
        resource_filter_model_->setFilterFixedString(text);
        updateResourcePanel();
    });

    resource_tree_ = new QTreeView(container);
    resource_tree_->setModel(resource_filter_model_);
    resource_tree_->setHeaderHidden(false);
    resource_tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    resource_tree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    resource_tree_->setDragEnabled(true);
    resource_tree_->setIconSize(QSize(48, 48));
    connect(resource_tree_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        updateResourcePreview();
    });

    resource_preview_label_ = new QLabel(tr("No resource selected."), container);
    resource_preview_label_->setFrameShape(QFrame::StyledPanel);
    resource_preview_label_->setMinimumHeight(140);
    resource_preview_label_->setAlignment(Qt::AlignCenter);
    resource_preview_label_->setWordWrap(true);

    layout->addWidget(refreshButton);
    layout->addWidget(apply_resource_button_);
    layout->addWidget(repair_resources_button_);
    layout->addWidget(resource_search_edit_);
    layout->addWidget(resource_tree_);
    layout->addWidget(resource_preview_label_);
    resource_dock_->setWidget(container);
    addDockWidget(Qt::LeftDockWidgetArea, resource_dock_);
    view_menu_->addAction(resource_dock_->toggleViewAction());
}

void MainWindow::setupAutoSave()
{
    auto_save_timer_ = new QTimer(this);
    auto_save_timer_->setInterval(30000);
    connect(auto_save_timer_, &QTimer::timeout, this, &MainWindow::autoSaveDocument);
    auto_save_timer_->start();
}

void MainWindow::initializeFutureWorkspaceHooks()
{
    setDockNestingEnabled(true);
}

void MainWindow::refreshUiState()
{
    const bool hasProject = context_.projectModule().hasOpenProject();
    const bool hasDocument = context_.documentModule().hasOpenDocument();
    const bool documentDirty = context_.documentModule().isDirty();
    project_settings_action_->setEnabled(hasProject);
    new_ui_action_->setEnabled(hasProject);
    open_ui_action_->setEnabled(hasProject);
    save_action_->setEnabled(hasProject && hasDocument && documentDirty);
    save_as_action_->setEnabled(hasProject && hasDocument);
    close_ui_action_->setEnabled(hasDocument);
    export_action_->setEnabled(hasProject && hasDocument);
    undo_action_->setEnabled(hasDocument && context_.commandModule().canUndo());
    redo_action_->setEnabled(hasDocument && context_.commandModule().canRedo());
    copy_action_->setEnabled(
        hasDocument &&
        context_.documentModule().selectedNode() != nullptr &&
        context_.documentModule().selectedNode()->nodeId != "root");
    paste_action_->setEnabled(hasDocument && has_copied_node_);
    delete_action_->setEnabled(
        hasDocument &&
        context_.documentModule().selectedNode() != nullptr &&
        context_.documentModule().selectedNode()->nodeId != "root");
    select_all_action_->setEnabled(hasDocument);
    switch_orientation_action_->setEnabled(hasDocument);
    static_preview_action_->setEnabled(hasDocument);
    safe_area_preview_action_->setEnabled(hasDocument);
    fit_free_action_->setEnabled(hasDocument);
    fit_window_action_->setEnabled(hasDocument);
    fit_width_action_->setEnabled(hasDocument);
    fit_height_action_->setEnabled(hasDocument);
    const bool canAlign = hasDocument && context_.documentModule().selection().selectedNodeIds.size() > 1;
    const bool canDistribute = hasDocument && context_.documentModule().selection().selectedNodeIds.size() > 2;
    const bool canParentAlign =
        hasDocument &&
        context_.documentModule().selectedNode() != nullptr &&
        context_.documentModule().selectedNode()->nodeId != "root";
    align_menu_->setEnabled(canAlign || canParentAlign);
    align_left_action_->setEnabled(canAlign);
    align_right_action_->setEnabled(canAlign);
    align_top_action_->setEnabled(canAlign);
    align_bottom_action_->setEnabled(canAlign);
    align_horizontal_center_action_->setEnabled(canAlign);
    align_vertical_center_action_->setEnabled(canAlign);
    distribute_horizontal_action_->setEnabled(canDistribute);
    distribute_vertical_action_->setEnabled(canDistribute);
    parent_align_left_action_->setEnabled(canParentAlign);
    parent_align_right_action_->setEnabled(canParentAlign);
    parent_align_top_action_->setEnabled(canParentAlign);
    parent_align_bottom_action_->setEnabled(canParentAlign);
    parent_align_horizontal_center_action_->setEnabled(canParentAlign);
    parent_align_vertical_center_action_->setEnabled(canParentAlign);
    center_node_action_->setEnabled(canParentAlign);
    hierarchy_dock_->setEnabled(hasDocument);
    inspector_dock_->setEnabled(hasDocument);
    resource_dock_->setEnabled(hasProject && context_.projectModule().resourceRootAvailable());
    apply_resource_button_->setEnabled(
        hasDocument &&
        hasProject &&
        context_.projectModule().resourceRootAvailable() &&
        context_.documentModule().selectedNode() != nullptr);
    repair_resources_button_->setEnabled(
        hasDocument &&
        hasProject &&
        context_.projectModule().resourceRootAvailable());
    add_node_button_->setEnabled(hasDocument);
    rename_node_button_->setEnabled(hasDocument && context_.documentModule().selectedNode() != nullptr);
    toggle_lock_button_->setEnabled(
        hasDocument &&
        context_.documentModule().selectedNode() != nullptr &&
        context_.documentModule().selectedNode()->nodeId != "root");
    if (context_.documentModule().selectedNode() != nullptr) {
        toggle_lock_button_->setText(context_.documentModule().selectedNode()->locked ? tr("Unlock") : tr("Lock"));
    }
    toggle_visibility_button_->setEnabled(
        hasDocument &&
        context_.documentModule().selectedNode() != nullptr &&
        context_.documentModule().selectedNode()->nodeId != "root");
    if (context_.documentModule().selectedNode() != nullptr) {
        toggle_visibility_button_->setText(context_.documentModule().selectedNode()->visible ? tr("Hide") : tr("Show"));
    }
    delete_node_button_->setEnabled(
        hasDocument &&
        context_.documentModule().selectedNode() != nullptr &&
        context_.documentModule().selectedNode()->nodeId != "root");
    populateHierarchyTree();
    syncHierarchySelection();
    updateInspectorPanel();
    updateResourcePanel();
    updateWindowTitle();
    updateModuleSummary();
    if (canvas_view_ != nullptr) {
        canvas_view_->setResourceRootPath(context_.projectModule().resourceRootPath());
        canvas_view_->refresh();
    }
}

bool MainWindow::isPathInsideDirectory(const QString &filePath, const QString &directoryPath) const
{
    const QString absoluteFilePath = QFileInfo(filePath).absoluteFilePath();
    const QDir directory(directoryPath);
    const QString relativePath = directory.relativeFilePath(absoluteFilePath);
    return !relativePath.startsWith("../") && relativePath != "..";
}

void MainWindow::populateHierarchyTree()
{
    hierarchy_tree_->blockSignals(true);
    hierarchy_tree_->clear();

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode != nullptr) {
        auto *rootItem = new QTreeWidgetItem();
        populateHierarchyTreeItem(rootItem, *rootNode);
        hierarchy_tree_->addTopLevelItem(rootItem);
        rootItem->setExpanded(true);
    }

    hierarchy_tree_->blockSignals(false);
    applyHierarchyFilter();
}

void MainWindow::populateHierarchyTreeItem(QTreeWidgetItem *parentItem, const NodeModel &node)
{
    parentItem->setText(0, node.name);
    parentItem->setText(1, node.locked ? tr("%1 [locked]").arg(node.type) : node.type);
    parentItem->setData(0, Qt::UserRole, node.nodeId);
    parentItem->setToolTip(0, node.locked ? tr("Locked nodes are skipped by canvas hit testing and box selection.") : QString());

    for (const NodeModel &child : node.children) {
        auto *childItem = new QTreeWidgetItem(parentItem);
        populateHierarchyTreeItem(childItem, child);
    }
}

void MainWindow::applyHierarchyFilter()
{
    if (hierarchy_tree_ == nullptr || hierarchy_search_edit_ == nullptr) {
        return;
    }

    const QString filterText = hierarchy_search_edit_->text().trimmed();
    for (int i = 0; i < hierarchy_tree_->topLevelItemCount(); ++i) {
        applyHierarchyFilterToItem(hierarchy_tree_->topLevelItem(i), filterText);
    }
}

bool MainWindow::applyHierarchyFilterToItem(QTreeWidgetItem *item, const QString &filterText)
{
    if (item == nullptr) {
        return false;
    }

    bool childMatched = false;
    for (int i = 0; i < item->childCount(); ++i) {
        childMatched = applyHierarchyFilterToItem(item->child(i), filterText) || childMatched;
    }

    const QString nodeText = QString("%1 %2 %3")
                                 .arg(item->text(0), item->text(1), item->data(0, Qt::UserRole).toString());
    const bool selfMatched = filterText.isEmpty() || nodeText.contains(filterText, Qt::CaseInsensitive);
    const bool matched = selfMatched || childMatched;
    item->setHidden(!matched);
    if (!filterText.isEmpty() && childMatched) {
        item->setExpanded(true);
    }
    return matched;
}

void MainWindow::syncHierarchySelection()
{
    hierarchy_tree_->blockSignals(true);
    hierarchy_tree_->clearSelection();

    const QString primaryNodeId = context_.documentModule().selection().primaryNodeId;
    const QStringList selectedNodeIds = context_.documentModule().selection().selectedNodeIds;
    if (!selectedNodeIds.isEmpty()) {
        QList<QTreeWidgetItem *> items =
            hierarchy_tree_->findItems(QString(), Qt::MatchContains | Qt::MatchRecursive, 0);
        for (QTreeWidgetItem *item : items) {
            const QString nodeId = item->data(0, Qt::UserRole).toString();
            if (selectedNodeIds.contains(nodeId)) {
                item->setSelected(true);
            }

            if (nodeId == primaryNodeId) {
                hierarchy_tree_->setCurrentItem(item);
            }
        }
    }

    hierarchy_tree_->blockSignals(false);
}

void MainWindow::updateInspectorPanel()
{
    while (inspector_form_layout_->rowCount() > 0) {
        inspector_form_layout_->removeRow(0);
    }

    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        inspector_form_layout_->addRow(tr("State"), new QLabel(tr("No node selected."), inspector_content_));
        return;
    }

    const QStringList selectedNodeIds = context_.documentModule().selection().selectedNodeIds;
    if (selectedNodeIds.size() > 1) {
        const NodeModel *rootNode = context_.documentModule().rootNodeModel();
        QVector<const NodeModel *> selectedNodes;
        QStringList editableNodeIds;
        for (const QString &nodeId : selectedNodeIds) {
            const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
            if (node == nullptr || node->nodeId == "root") {
                continue;
            }
            selectedNodes.push_back(node);
            editableNodeIds.push_back(node->nodeId);
        }

        if (selectedNodes.isEmpty()) {
            inspector_form_layout_->addRow(tr("State"), new QLabel(tr("No editable nodes selected."), inspector_content_));
            return;
        }

        auto *stateLabel = new QLabel(tr("%1 nodes selected").arg(selectedNodes.size()), inspector_content_);

        QString typeLabel = selectedNodes.first()->type;
        for (const NodeModel *node : selectedNodes) {
            if (node->type != typeLabel) {
                typeLabel = tr("Mixed");
                break;
            }
        }

        auto *visibleCheck = new QCheckBox(inspector_content_);
        visibleCheck->setTristate(true);
        bool firstVisible = selectedNodes.first()->visible;
        bool mixedVisible = false;
        for (const NodeModel *node : selectedNodes) {
            mixedVisible = mixedVisible || node->visible != firstVisible;
        }
        visibleCheck->setCheckState(mixedVisible ? Qt::PartiallyChecked : (firstVisible ? Qt::Checked : Qt::Unchecked));
        connect(visibleCheck, &QCheckBox::checkStateChanged, this, [this, editableNodeIds](Qt::CheckState state) {
            if (state == Qt::PartiallyChecked) {
                return;
            }
            handleDocumentResult(
                context_.commandModule().setNodesVisible(editableNodeIds, state == Qt::Checked),
                tr("Update Visibility Failed"));
        });

        auto *opacitySpin = new QSpinBox(inspector_content_);
        opacitySpin->setRange(0, 255);
        opacitySpin->setKeyboardTracking(false);
        opacitySpin->setValue(selectedNode->opacity);
        connect(opacitySpin, &QSpinBox::valueChanged, this, [this, editableNodeIds](int value) {
            handleDocumentResult(
                context_.commandModule().setNodesOpacity(editableNodeIds, value),
                tr("Update Opacity Failed"));
        });

        auto *tagSpin = new QSpinBox(inspector_content_);
        tagSpin->setRange(-999999999, 999999999);
        tagSpin->setKeyboardTracking(false);
        tagSpin->setValue(selectedNode->tag);
        connect(tagSpin, &QSpinBox::valueChanged, this, [this, editableNodeIds](int value) {
            handleDocumentResult(
                context_.commandModule().setNodesTag(editableNodeIds, value),
                tr("Update Tag Failed"));
        });

        auto *zOrderSpin = new QSpinBox(inspector_content_);
        zOrderSpin->setRange(-999999999, 999999999);
        zOrderSpin->setKeyboardTracking(false);
        zOrderSpin->setValue(selectedNode->zOrder);
        connect(zOrderSpin, &QSpinBox::valueChanged, this, [this, editableNodeIds](int value) {
            handleDocumentResult(
                context_.commandModule().setNodesZOrder(editableNodeIds, value),
                tr("Update Z Order Failed"));
        });

        auto makeDoubleSpin = [this](double value) {
            auto *spin = new QDoubleSpinBox(inspector_content_);
            spin->setRange(-999999.0, 999999.0);
            spin->setDecimals(3);
            spin->setKeyboardTracking(false);
            spin->setValue(value);
            return spin;
        };

        auto *xSpin = makeDoubleSpin(selectedNode->x);
        connect(xSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            QVector<NodePositionChange> changes;
            const NodeModel *rootNode = context_.documentModule().rootNodeModel();
            for (const QString &nodeId : editableNodeIds) {
                const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
                if (node != nullptr) {
                    changes.push_back(NodePositionChange{nodeId, value, node->y});
                }
            }
            handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Update Position X Failed"));
        });

        auto *ySpin = makeDoubleSpin(selectedNode->y);
        connect(ySpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            QVector<NodePositionChange> changes;
            const NodeModel *rootNode = context_.documentModule().rootNodeModel();
            for (const QString &nodeId : editableNodeIds) {
                const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
                if (node != nullptr) {
                    changes.push_back(NodePositionChange{nodeId, node->x, value});
                }
            }
            handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Update Position Y Failed"));
        });

        auto *scaleXSpin = makeDoubleSpin(selectedNode->scaleX);
        connect(scaleXSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            handleDocumentResult(context_.commandModule().setNodesScaleX(editableNodeIds, value), tr("Update Scale X Failed"));
        });

        auto *scaleYSpin = makeDoubleSpin(selectedNode->scaleY);
        connect(scaleYSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            handleDocumentResult(context_.commandModule().setNodesScaleY(editableNodeIds, value), tr("Update Scale Y Failed"));
        });

        auto *rotationSpin = makeDoubleSpin(selectedNode->rotation);
        connect(rotationSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            handleDocumentResult(context_.commandModule().setNodesRotation(editableNodeIds, value), tr("Update Rotation Failed"));
        });

        auto *widthSpin = makeDoubleSpin(selectedNode->width);
        connect(widthSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            handleDocumentResult(context_.commandModule().setNodesWidth(editableNodeIds, value), tr("Update Width Failed"));
        });

        auto *heightSpin = makeDoubleSpin(selectedNode->height);
        connect(heightSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            handleDocumentResult(context_.commandModule().setNodesHeight(editableNodeIds, value), tr("Update Height Failed"));
        });

        auto *anchorXSpin = makeDoubleSpin(selectedNode->anchorX);
        anchorXSpin->setRange(-999.0, 999.0);
        connect(anchorXSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            handleDocumentResult(context_.commandModule().setNodesAnchorX(editableNodeIds, value), tr("Update Anchor X Failed"));
        });

        auto *anchorYSpin = makeDoubleSpin(selectedNode->anchorY);
        anchorYSpin->setRange(-999.0, 999.0);
        connect(anchorYSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
            handleDocumentResult(context_.commandModule().setNodesAnchorY(editableNodeIds, value), tr("Update Anchor Y Failed"));
        });

        inspector_form_layout_->addRow(tr("State"), stateLabel);
        inspector_form_layout_->addRow(tr("Type"), new QLabel(typeLabel, inspector_content_));
        inspector_form_layout_->addRow(tr("Tag"), tagSpin);
        inspector_form_layout_->addRow(tr("Z Order"), zOrderSpin);
        inspector_form_layout_->addRow(tr("X"), xSpin);
        inspector_form_layout_->addRow(tr("Y"), ySpin);
        inspector_form_layout_->addRow(tr("Scale X"), scaleXSpin);
        inspector_form_layout_->addRow(tr("Scale Y"), scaleYSpin);
        inspector_form_layout_->addRow(tr("Rotation"), rotationSpin);
        inspector_form_layout_->addRow(tr("Width"), widthSpin);
        inspector_form_layout_->addRow(tr("Height"), heightSpin);
        inspector_form_layout_->addRow(tr("Anchor X"), anchorXSpin);
        inspector_form_layout_->addRow(tr("Anchor Y"), anchorYSpin);
        inspector_form_layout_->addRow(tr("Visible"), visibleCheck);
        inspector_form_layout_->addRow(tr("Opacity"), opacitySpin);
        return;
    }

    auto *nameEdit = new QLineEdit(selectedNode->name, inspector_content_);
    connect(nameEdit, &QLineEdit::editingFinished, this, [this, nameEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().renameNode(nodeId, nameEdit->text()),
            tr("Rename Node Failed"));
    });

    auto *visibleCheck = new QCheckBox(inspector_content_);
    visibleCheck->setChecked(selectedNode->visible);
    connect(visibleCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeVisible(nodeId, checked),
            tr("Update Visibility Failed"));
    });

    auto *lockedCheck = new QCheckBox(inspector_content_);
    lockedCheck->setChecked(selectedNode->locked);
    lockedCheck->setEnabled(selectedNode->nodeId != "root");
    connect(lockedCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "locked", checked),
            tr("Update Lock Failed"));
    });

    auto *opacitySpin = new QSpinBox(inspector_content_);
    opacitySpin->setRange(0, 255);
    opacitySpin->setKeyboardTracking(false);
    opacitySpin->setValue(selectedNode->opacity);
    connect(opacitySpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeOpacity(nodeId, value),
            tr("Update Opacity Failed"));
    });

    auto *idEdit = new QLineEdit(selectedNode->id, inspector_content_);
    connect(idEdit, &QLineEdit::editingFinished, this, [this, idEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setNodeBusinessId(nodeId, idEdit->text()),
            tr("Update Business ID Failed"));
    });

    auto *tagSpin = new QSpinBox(inspector_content_);
    tagSpin->setRange(-999999999, 999999999);
    tagSpin->setKeyboardTracking(false);
    tagSpin->setValue(selectedNode->tag);
    connect(tagSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeTag(nodeId, value),
            tr("Update Tag Failed"));
    });

    auto *zOrderSpin = new QSpinBox(inspector_content_);
    zOrderSpin->setRange(-999999999, 999999999);
    zOrderSpin->setKeyboardTracking(false);
    zOrderSpin->setValue(selectedNode->zOrder);
    connect(zOrderSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeZOrder(nodeId, value),
            tr("Update Z Order Failed"));
    });

    auto *xSpin = new QDoubleSpinBox(inspector_content_);
    xSpin->setRange(-999999.0, 999999.0);
    xSpin->setDecimals(2);
    xSpin->setKeyboardTracking(false);
    xSpin->setValue(selectedNode->x);
    connect(xSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().moveNodeX(nodeId, value),
            tr("Update Position X Failed"));
    });

    auto *ySpin = new QDoubleSpinBox(inspector_content_);
    ySpin->setRange(-999999.0, 999999.0);
    ySpin->setDecimals(2);
    ySpin->setKeyboardTracking(false);
    ySpin->setValue(selectedNode->y);
    connect(ySpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().moveNodeY(nodeId, value),
            tr("Update Position Y Failed"));
    });

    auto *scaleXSpin = new QDoubleSpinBox(inspector_content_);
    scaleXSpin->setRange(-9999.0, 9999.0);
    scaleXSpin->setDecimals(3);
    scaleXSpin->setKeyboardTracking(false);
    scaleXSpin->setValue(selectedNode->scaleX);
    connect(scaleXSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeScaleX(nodeId, value),
            tr("Update Scale X Failed"));
    });

    auto *scaleYSpin = new QDoubleSpinBox(inspector_content_);
    scaleYSpin->setRange(-9999.0, 9999.0);
    scaleYSpin->setDecimals(3);
    scaleYSpin->setKeyboardTracking(false);
    scaleYSpin->setValue(selectedNode->scaleY);
    connect(scaleYSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeScaleY(nodeId, value),
            tr("Update Scale Y Failed"));
    });

    auto *rotationSpin = new QDoubleSpinBox(inspector_content_);
    rotationSpin->setRange(-360000.0, 360000.0);
    rotationSpin->setDecimals(2);
    rotationSpin->setKeyboardTracking(false);
    rotationSpin->setValue(selectedNode->rotation);
    connect(rotationSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeRotation(nodeId, value),
            tr("Update Rotation Failed"));
    });

    auto *widthSpin = new QDoubleSpinBox(inspector_content_);
    widthSpin->setRange(-999999.0, 999999.0);
    widthSpin->setDecimals(2);
    widthSpin->setKeyboardTracking(false);
    widthSpin->setValue(selectedNode->width);
    connect(widthSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeWidth(nodeId, value),
            tr("Update Width Failed"));
    });

    auto *heightSpin = new QDoubleSpinBox(inspector_content_);
    heightSpin->setRange(-999999.0, 999999.0);
    heightSpin->setDecimals(2);
    heightSpin->setKeyboardTracking(false);
    heightSpin->setValue(selectedNode->height);
    connect(heightSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeHeight(nodeId, value),
            tr("Update Height Failed"));
    });

    auto *anchorXSpin = new QDoubleSpinBox(inspector_content_);
    anchorXSpin->setRange(-999.0, 999.0);
    anchorXSpin->setDecimals(3);
    anchorXSpin->setKeyboardTracking(false);
    anchorXSpin->setValue(selectedNode->anchorX);
    connect(anchorXSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeAnchorX(nodeId, value),
            tr("Update Anchor X Failed"));
    });

    auto *anchorYSpin = new QDoubleSpinBox(inspector_content_);
    anchorYSpin->setRange(-999.0, 999.0);
    anchorYSpin->setDecimals(3);
    anchorYSpin->setKeyboardTracking(false);
    anchorYSpin->setValue(selectedNode->anchorY);
    connect(anchorYSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeAnchorY(nodeId, value),
            tr("Update Anchor Y Failed"));
    });

    inspector_form_layout_->addRow(tr("Name"), nameEdit);
    inspector_form_layout_->addRow(tr("Type"), new QLabel(selectedNode->type, inspector_content_));
    inspector_form_layout_->addRow(tr("Node ID"), new QLabel(selectedNode->nodeId, inspector_content_));
    inspector_form_layout_->addRow(tr("Business ID"), idEdit);
    inspector_form_layout_->addRow(tr("Tag"), tagSpin);
    inspector_form_layout_->addRow(tr("Z Order"), zOrderSpin);
    inspector_form_layout_->addRow(tr("X"), xSpin);
    inspector_form_layout_->addRow(tr("Y"), ySpin);
    inspector_form_layout_->addRow(tr("Scale X"), scaleXSpin);
    inspector_form_layout_->addRow(tr("Scale Y"), scaleYSpin);
    inspector_form_layout_->addRow(tr("Rotation"), rotationSpin);
    inspector_form_layout_->addRow(tr("Width"), widthSpin);
    inspector_form_layout_->addRow(tr("Height"), heightSpin);
    inspector_form_layout_->addRow(tr("Anchor X"), anchorXSpin);
    inspector_form_layout_->addRow(tr("Anchor Y"), anchorYSpin);
    inspector_form_layout_->addRow(tr("Visible"), visibleCheck);
    inspector_form_layout_->addRow(tr("Locked"), lockedCheck);
    inspector_form_layout_->addRow(tr("Opacity"), opacitySpin);

    auto makeColorEditor = [this, nodeId = selectedNode->nodeId](const QJsonObject &source, const QString &fieldName) {
        QJsonObject color = source.value(fieldName).toObject();
        auto *container = new QWidget(inspector_content_);
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);

        auto makeChannelSpin = [container](int value) {
            auto *spin = new QSpinBox(container);
            spin->setRange(0, 255);
            spin->setKeyboardTracking(false);
            spin->setValue(value);
            return spin;
        };

        auto *redSpin = makeChannelSpin(color.value("r").toInt(255));
        auto *greenSpin = makeChannelSpin(color.value("g").toInt(255));
        auto *blueSpin = makeChannelSpin(color.value("b").toInt(255));

        layout->addWidget(new QLabel(tr("R"), container));
        layout->addWidget(redSpin);
        layout->addWidget(new QLabel(tr("G"), container));
        layout->addWidget(greenSpin);
        layout->addWidget(new QLabel(tr("B"), container));
        layout->addWidget(blueSpin);

        auto updateColor = [this, nodeId, fieldName, redSpin, greenSpin, blueSpin]() {
            QJsonObject nextColor;
            nextColor.insert("r", redSpin->value());
            nextColor.insert("g", greenSpin->value());
            nextColor.insert("b", blueSpin->value());
            handleDocumentResult(
                context_.commandModule().setNodeObjectField(nodeId, fieldName, nextColor),
                tr("Update Color Failed"));
        };
        connect(redSpin, &QSpinBox::valueChanged, this, updateColor);
        connect(greenSpin, &QSpinBox::valueChanged, this, updateColor);
        connect(blueSpin, &QSpinBox::valueChanged, this, updateColor);
        return container;
    };

    auto makeInsetsEditor = [this, nodeId = selectedNode->nodeId](
                                const QJsonObject &source,
                                const QString &fieldName,
                                const QString &failureTitle) {
        QJsonObject insets = source.value(fieldName).toObject();
        auto *container = new QWidget(inspector_content_);
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);

        auto makeInsetSpin = [container](int value) {
            auto *spin = new QSpinBox(container);
            spin->setRange(-999999, 999999);
            spin->setKeyboardTracking(false);
            spin->setValue(value);
            return spin;
        };

        auto *leftSpin = makeInsetSpin(insets.value("left").toInt(0));
        auto *topSpin = makeInsetSpin(insets.value("top").toInt(0));
        auto *rightSpin = makeInsetSpin(insets.value("right").toInt(0));
        auto *bottomSpin = makeInsetSpin(insets.value("bottom").toInt(0));

        layout->addWidget(new QLabel(tr("L"), container));
        layout->addWidget(leftSpin);
        layout->addWidget(new QLabel(tr("T"), container));
        layout->addWidget(topSpin);
        layout->addWidget(new QLabel(tr("R"), container));
        layout->addWidget(rightSpin);
        layout->addWidget(new QLabel(tr("B"), container));
        layout->addWidget(bottomSpin);

        auto updateInsets = [this, nodeId, fieldName, failureTitle, leftSpin, topSpin, rightSpin, bottomSpin]() {
            QJsonObject nextInsets;
            nextInsets.insert("left", leftSpin->value());
            nextInsets.insert("top", topSpin->value());
            nextInsets.insert("right", rightSpin->value());
            nextInsets.insert("bottom", bottomSpin->value());
            handleDocumentResult(
                context_.commandModule().setNodeObjectField(nodeId, fieldName, nextInsets),
                failureTitle);
        };
        connect(leftSpin, &QSpinBox::valueChanged, this, updateInsets);
        connect(topSpin, &QSpinBox::valueChanged, this, updateInsets);
        connect(rightSpin, &QSpinBox::valueChanged, this, updateInsets);
        connect(bottomSpin, &QSpinBox::valueChanged, this, updateInsets);
        return container;
    };

    auto makeStringCombo = [this, nodeId = selectedNode->nodeId](
                               const QString &fieldName,
                               const QStringList &values,
                               const QString &currentValue,
                               const QString &failureTitle) {
        auto *combo = new QComboBox(inspector_content_);
        combo->addItems(values);
        const int currentIndex = values.indexOf(currentValue);
        combo->setCurrentIndex(currentIndex >= 0 ? currentIndex : 0);
        connect(combo, &QComboBox::currentTextChanged, this, [this, nodeId, fieldName, failureTitle](const QString &value) {
            handleDocumentResult(
                context_.commandModule().setNodeStringField(nodeId, fieldName, value),
                failureTitle);
        });
        return combo;
    };

    if (selectedNode->type == "Label") {
        auto *textEdit = new QLineEdit(selectedNode->rawObject.value("text").toString(), inspector_content_);
        connect(textEdit, &QLineEdit::editingFinished, this, [this, textEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setNodeText(nodeId, textEdit->text()),
                tr("Update Text Failed"));
        });
        inspector_form_layout_->addRow(tr("Text"), textEdit);

        auto *fontNameEdit = new QLineEdit(selectedNode->rawObject.value("fontName").toString(), inspector_content_);
        connect(fontNameEdit, &QLineEdit::editingFinished, this, [this, fontNameEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setNodeStringField(nodeId, "fontName", fontNameEdit->text()),
                tr("Update Font Name Failed"));
        });
        auto *fontSizeSpin = new QSpinBox(inspector_content_);
        fontSizeSpin->setRange(1, 9999);
        fontSizeSpin->setKeyboardTracking(false);
        fontSizeSpin->setValue(selectedNode->rawObject.value("fontSize").toInt(24));
        connect(fontSizeSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "fontSize", value),
                tr("Update Font Size Failed"));
        });
        inspector_form_layout_->addRow(tr("Font Name"), fontNameEdit);
        inspector_form_layout_->addRow(tr("Font Size"), fontSizeSpin);
        inspector_form_layout_->addRow(
            tr("Horizontal Align"),
            makeStringCombo(
                "horizontalAlign",
                {"left", "center", "right"},
                selectedNode->rawObject.value("horizontalAlign").toString("center"),
                tr("Update Horizontal Align Failed")));
        inspector_form_layout_->addRow(
            tr("Vertical Align"),
            makeStringCombo(
                "verticalAlign",
                {"top", "center", "bottom"},
                selectedNode->rawObject.value("verticalAlign").toString("center"),
                tr("Update Vertical Align Failed")));
        inspector_form_layout_->addRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));
    } else if (selectedNode->type == "Sprite" || selectedNode->type == "ImageView") {
        auto *resourceEdit = new QLineEdit(selectedNode->rawObject.value("resource").toString(), inspector_content_);
        connect(resourceEdit, &QLineEdit::editingFinished, this, [this, resourceEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setNodeResource(nodeId, resourceEdit->text()),
                tr("Update Resource Failed"));
        });
        inspector_form_layout_->addRow(tr("Resource"), resourceEdit);
        inspector_form_layout_->addRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));

        if (selectedNode->type == "ImageView") {
            auto *scale9Check = new QCheckBox(inspector_content_);
            scale9Check->setChecked(selectedNode->rawObject.value("scale9Enabled").toBool(false));
            connect(scale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
                handleDocumentResult(
                    context_.commandModule().setNodeBoolField(nodeId, "scale9Enabled", checked),
                    tr("Update Scale9 Failed"));
            });
            inspector_form_layout_->addRow(tr("Scale9 Enabled"), scale9Check);
            inspector_form_layout_->addRow(
                tr("Cap Insets"),
                makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        }
    } else if (selectedNode->type == "Button") {
        auto *normalResourceEdit =
            new QLineEdit(selectedNode->rawObject.value("normalResource").toString(), inspector_content_);
        connect(
            normalResourceEdit,
            &QLineEdit::editingFinished,
            this,
            [this, normalResourceEdit, nodeId = selectedNode->nodeId]() {
                handleDocumentResult(
                    context_.commandModule().setButtonNormalResource(nodeId, normalResourceEdit->text()),
                    tr("Update Normal Resource Failed"));
            });
        inspector_form_layout_->addRow(tr("Normal Resource"), normalResourceEdit);

        auto *pressedResourceEdit =
            new QLineEdit(selectedNode->rawObject.value("pressedResource").toString(), inspector_content_);
        connect(
            pressedResourceEdit,
            &QLineEdit::editingFinished,
            this,
            [this, pressedResourceEdit, nodeId = selectedNode->nodeId]() {
                handleDocumentResult(
                    context_.commandModule().setButtonPressedResource(nodeId, pressedResourceEdit->text()),
                    tr("Update Pressed Resource Failed"));
            });
        inspector_form_layout_->addRow(tr("Pressed Resource"), pressedResourceEdit);

        auto *disabledResourceEdit =
            new QLineEdit(selectedNode->rawObject.value("disabledResource").toString(), inspector_content_);
        connect(
            disabledResourceEdit,
            &QLineEdit::editingFinished,
            this,
            [this, disabledResourceEdit, nodeId = selectedNode->nodeId]() {
                handleDocumentResult(
                    context_.commandModule().setButtonDisabledResource(nodeId, disabledResourceEdit->text()),
                    tr("Update Disabled Resource Failed"));
            });
        inspector_form_layout_->addRow(tr("Disabled Resource"), disabledResourceEdit);

        auto *titleTextEdit = new QLineEdit(selectedNode->rawObject.value("titleText").toString(), inspector_content_);
        connect(titleTextEdit, &QLineEdit::editingFinished, this, [this, titleTextEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setButtonTitleText(nodeId, titleTextEdit->text()),
                tr("Update Title Text Failed"));
        });
        inspector_form_layout_->addRow(tr("Title Text"), titleTextEdit);

        auto *scale9Check = new QCheckBox(inspector_content_);
        scale9Check->setChecked(selectedNode->rawObject.value("scale9Enabled").toBool(false));
        connect(scale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "scale9Enabled", checked),
                tr("Update Scale9 Failed"));
        });
        auto *titleFontNameEdit = new QLineEdit(selectedNode->rawObject.value("titleFontName").toString(), inspector_content_);
        connect(
            titleFontNameEdit,
            &QLineEdit::editingFinished,
            this,
            [this, titleFontNameEdit, nodeId = selectedNode->nodeId]() {
                handleDocumentResult(
                    context_.commandModule().setNodeStringField(nodeId, "titleFontName", titleFontNameEdit->text()),
                    tr("Update Title Font Name Failed"));
            });
        auto *titleFontSizeSpin = new QSpinBox(inspector_content_);
        titleFontSizeSpin->setRange(1, 9999);
        titleFontSizeSpin->setKeyboardTracking(false);
        titleFontSizeSpin->setValue(selectedNode->rawObject.value("titleFontSize").toInt(24));
        connect(titleFontSizeSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "titleFontSize", value),
                tr("Update Title Font Size Failed"));
        });
        inspector_form_layout_->addRow(tr("Scale9 Enabled"), scale9Check);
        inspector_form_layout_->addRow(
            tr("Cap Insets"),
            makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        inspector_form_layout_->addRow(tr("Title Font Name"), titleFontNameEdit);
        inspector_form_layout_->addRow(tr("Title Font Size"), titleFontSizeSpin);
        inspector_form_layout_->addRow(tr("Title Color"), makeColorEditor(selectedNode->rawObject, "titleColor"));
    } else if (selectedNode->type == "Layout") {
        auto *backgroundResourceEdit =
            new QLineEdit(selectedNode->rawObject.value("backgroundResource").toString(), inspector_content_);
        connect(
            backgroundResourceEdit,
            &QLineEdit::editingFinished,
            this,
            [this, backgroundResourceEdit, nodeId = selectedNode->nodeId]() {
                handleDocumentResult(
                    context_.commandModule().setLayoutBackgroundResource(nodeId, backgroundResourceEdit->text()),
                    tr("Update Background Resource Failed"));
            });
        inspector_form_layout_->addRow(tr("Background Resource"), backgroundResourceEdit);

        auto *clippingCheck = new QCheckBox(inspector_content_);
        clippingCheck->setChecked(selectedNode->rawObject.value("clippingEnabled").toBool(false));
        connect(clippingCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "clippingEnabled", checked),
                tr("Update Clipping Failed"));
        });
        auto *backgroundScale9Check = new QCheckBox(inspector_content_);
        backgroundScale9Check->setChecked(selectedNode->rawObject.value("backgroundScale9Enabled").toBool(false));
        connect(backgroundScale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "backgroundScale9Enabled", checked),
                tr("Update Background Scale9 Failed"));
        });
        inspector_form_layout_->addRow(tr("Clipping Enabled"), clippingCheck);
        inspector_form_layout_->addRow(tr("Background Scale9"), backgroundScale9Check);
        inspector_form_layout_->addRow(
            tr("Background Cap Insets"),
            makeInsetsEditor(selectedNode->rawObject, "backgroundCapInsets", tr("Update Background Cap Insets Failed")));
        inspector_form_layout_->addRow(
            tr("Layout Type"),
            makeStringCombo(
                "layoutType",
                {"absolute", "horizontal", "vertical"},
                selectedNode->rawObject.value("layoutType").toString("absolute"),
                tr("Update Layout Type Failed")));
        inspector_form_layout_->addRow(
            tr("Padding"),
            makeInsetsEditor(selectedNode->rawObject, "padding", tr("Update Padding Failed")));
    }

    auto *customDataEditor = new QTextEdit(inspector_content_);
    customDataEditor->setAcceptRichText(false);
    customDataEditor->setMinimumHeight(80);
    customDataEditor->setPlainText(QString::fromUtf8(QJsonDocument(
        selectedNode->rawObject.value("customData").toObject()).toJson(QJsonDocument::Indented)));

    auto *applyCustomDataButton = new QPushButton(tr("Apply Custom Data"), inspector_content_);
    connect(
        applyCustomDataButton,
        &QPushButton::clicked,
        this,
        [this, customDataEditor, nodeId = selectedNode->nodeId]() {
            QJsonParseError parseError;
            const QJsonDocument document =
                QJsonDocument::fromJson(customDataEditor->toPlainText().toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                QMessageBox::warning(
                    this,
                    tr("Update Custom Data Failed"),
                    tr("customData must be a valid JSON object."));
                return;
            }

            handleDocumentResult(
                context_.commandModule().setNodeCustomData(nodeId, document.object()),
                tr("Update Custom Data Failed"));
        });

    auto *customDataContainer = new QWidget(inspector_content_);
    auto *customDataLayout = new QVBoxLayout(customDataContainer);
    customDataLayout->setContentsMargins(0, 0, 0, 0);
    customDataLayout->setSpacing(6);
    customDataLayout->addWidget(customDataEditor);
    customDataLayout->addWidget(applyCustomDataButton);
    inspector_form_layout_->addRow(tr("Custom Data"), customDataContainer);

    inspector_form_layout_->addRow(
        tr("Children"), new QLabel(QString::number(selectedNode->children.size()), inspector_content_));
}

void MainWindow::updateResourcePanel()
{
    if (resource_model_ == nullptr || resource_filter_model_ == nullptr || resource_tree_ == nullptr) {
        return;
    }

    const auto &project = context_.projectModule();
    if (!project.hasOpenProject() || !project.resourceRootAvailable()) {
        resource_tree_->setRootIndex(QModelIndex());
        return;
    }

    const QModelIndex sourceRootIndex = resource_model_->setRootPath(project.resourceRootPath());
    const QModelIndex proxyRootIndex = resource_filter_model_->mapFromSource(sourceRootIndex);
    resource_tree_->setRootIndex(proxyRootIndex);
    for (int column = 1; column < resource_model_->columnCount(); ++column) {
        resource_tree_->hideColumn(column);
    }
    updateResourcePreview();
}

void MainWindow::updateResourcePreview()
{
    if (resource_preview_label_ == nullptr || resource_tree_ == nullptr || resource_filter_model_ == nullptr || resource_model_ == nullptr) {
        return;
    }

    const QModelIndex proxyIndex = resource_tree_->currentIndex();
    if (!proxyIndex.isValid()) {
        resource_preview_label_->setPixmap(QPixmap());
        resource_preview_label_->setText(tr("No resource selected."));
        return;
    }

    const QModelIndex sourceIndex = resource_filter_model_->mapToSource(proxyIndex);
    const QString absolutePath = resource_model_->filePath(sourceIndex);
    if (QFileInfo(absolutePath).isDir()) {
        resource_preview_label_->setPixmap(QPixmap());
        resource_preview_label_->setText(tr("Folder: %1").arg(QFileInfo(absolutePath).fileName()));
        return;
    }

    const QPixmap pixmap(absolutePath);
    if (pixmap.isNull()) {
        resource_preview_label_->setPixmap(QPixmap());
        resource_preview_label_->setText(tr("No preview available\n%1").arg(QFileInfo(absolutePath).fileName()));
        return;
    }

    const QDir resourceRoot(context_.projectModule().resourceRootPath());
    QString relativePath = resourceRoot.relativeFilePath(QFileInfo(absolutePath).absoluteFilePath());
    relativePath = QDir::cleanPath(relativePath);
    relativePath.replace('\\', '/');

    resource_preview_label_->setText(relativePath);
    resource_preview_label_->setPixmap(pixmap.scaled(
        resource_preview_label_->size().boundedTo(QSize(260, 180)),
        Qt::KeepAspectRatio,
        Qt::SmoothTransformation));
    resource_preview_label_->setToolTip(relativePath);
}

void MainWindow::applySelectedResourceToSelectedNode()
{
    if (resource_tree_ == nullptr || resource_filter_model_ == nullptr || resource_model_ == nullptr) {
        return;
    }

    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    const QModelIndex proxyIndex = resource_tree_->currentIndex();
    if (!proxyIndex.isValid()) {
        QMessageBox::warning(this, tr("Apply Resource Failed"), tr("Select an image resource first."));
        return;
    }

    const QModelIndex sourceIndex = resource_filter_model_->mapToSource(proxyIndex);
    const QString absolutePath = resource_model_->filePath(sourceIndex);
    if (!isSupportedImageResourcePath(absolutePath)) {
        QMessageBox::warning(this, tr("Apply Resource Failed"), tr("Selected resource is not a supported image."));
        return;
    }

    const QDir resourceRoot(context_.projectModule().resourceRootPath());
    QString relativePath = resourceRoot.relativeFilePath(QFileInfo(absolutePath).absoluteFilePath());
    if (relativePath.startsWith("../") || relativePath == "..") {
        QMessageBox::warning(this, tr("Apply Resource Failed"), tr("Selected resource is outside resourceRoot."));
        return;
    }

    relativePath = QDir::cleanPath(relativePath);
    relativePath.replace('\\', '/');
    handleDocumentResult(
        context_.commandModule().replaceResource(selectedNode->nodeId, relativePath),
        tr("Apply Resource Failed"));
}

void MainWindow::repairMissingResources()
{
    const auto &project = context_.projectModule();
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr || !project.hasOpenProject() || !project.resourceRootAvailable()) {
        return;
    }

    const QDir resourceRoot(project.resourceRootPath());
    QVector<MissingResourceRef> missingResources;
    collectMissingResourceRefs(*rootNode, resourceRoot, &missingResources);
    if (missingResources.isEmpty()) {
        statusBar()->showMessage(tr("No missing resources to repair."), 3000);
        updateModuleSummary();
        return;
    }

    QHash<QString, QStringList> resourcesByFileName;
    QDirIterator iterator(
        project.resourceRootPath(),
        QStringList{"*.png", "*.jpg", "*.jpeg", "*.bmp", "*.webp"},
        QDir::Files,
        QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString absolutePath = QFileInfo(iterator.next()).absoluteFilePath();
        QString relativePath = resourceRoot.relativeFilePath(absolutePath);
        relativePath = QDir::cleanPath(relativePath);
        relativePath.replace('\\', '/');
        resourcesByFileName[QFileInfo(relativePath).fileName()].push_back(relativePath);
    }

    int repairedCount = 0;
    int skippedCount = 0;
    for (const MissingResourceRef &missing : missingResources) {
        const QString fileName = QFileInfo(missing.resourcePath).fileName();
        const QStringList candidates = resourcesByFileName.value(fileName);
        if (candidates.size() != 1) {
            ++skippedCount;
            continue;
        }

        const DocumentOperationResult result =
            context_.commandModule().setNodeStringField(missing.nodeId, missing.fieldName, candidates.first());
        if (result.success) {
            ++repairedCount;
        } else {
            ++skippedCount;
        }
    }

    statusBar()->showMessage(
        tr("Resource repair complete. Repaired: %1, skipped: %2.").arg(repairedCount).arg(skippedCount),
        5000);
    refreshUiState();
}

void MainWindow::autoSaveDocument()
{
    DocumentModule &documentModule = context_.documentModule();
    if (!documentModule.hasOpenDocument() || !documentModule.isDirty() || documentModule.currentFilePath().isEmpty()) {
        return;
    }

    const DocumentOperationResult result = documentModule.saveDocument();
    if (result.success) {
        statusBar()->showMessage(tr("Auto-saved %1.").arg(documentModule.displayName()), 3000);
    } else {
        statusBar()->showMessage(tr("Auto-save failed: %1").arg(result.message), 8000);
    }

    refreshUiState();
}

void MainWindow::moveHierarchyNode(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex)
{
    if (sourceNodeId.isEmpty()) {
        return;
    }

    handleDocumentResult(
        context_.commandModule().moveNodeToParent(sourceNodeId, targetParentNodeId, targetIndex),
        tr("Move Node Failed"));
}

void MainWindow::alignSelectedNodes(const QString &mode)
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    struct AlignNode
    {
        QString nodeId;
        double x = 0.0;
        double y = 0.0;
        double width = 0.0;
        double height = 0.0;
        double anchorX = 0.5;
        double anchorY = 0.5;
        double left = 0.0;
        double right = 0.0;
        double bottom = 0.0;
        double top = 0.0;
        double centerX = 0.0;
        double centerY = 0.0;
        double parentWidth = 0.0;
        double parentHeight = 0.0;
    };

    const bool parentAlignMode = mode.startsWith("parent");
    QVector<AlignNode> nodes;
    for (const QString &nodeId : context_.documentModule().selection().selectedNodeIds) {
        const NodeModel *node = findNodeById(*rootNode, nodeId);
        if (node == nullptr || node->nodeId == "root") {
            continue;
        }

        const NodeModel *parentNode = parentAlignMode ? findParentNodeById(*rootNode, nodeId) : nullptr;
        if (parentAlignMode && parentNode == nullptr) {
            continue;
        }

        AlignNode alignNode;
        alignNode.nodeId = node->nodeId;
        alignNode.x = node->x;
        alignNode.y = node->y;
        alignNode.width = std::abs(node->width * node->scaleX);
        alignNode.height = std::abs(node->height * node->scaleY);
        if (parentNode != nullptr) {
            alignNode.parentWidth = std::abs(parentNode->width);
            alignNode.parentHeight = std::abs(parentNode->height);
        }
        alignNode.anchorX = node->anchorX;
        alignNode.anchorY = node->anchorY;
        alignNode.left = alignNode.x - alignNode.anchorX * alignNode.width;
        alignNode.right = alignNode.left + alignNode.width;
        alignNode.bottom = alignNode.y - alignNode.anchorY * alignNode.height;
        alignNode.top = alignNode.bottom + alignNode.height;
        alignNode.centerX = (alignNode.left + alignNode.right) * 0.5;
        alignNode.centerY = (alignNode.bottom + alignNode.top) * 0.5;
        nodes.push_back(alignNode);
    }

    if (parentAlignMode && nodes.isEmpty()) {
        statusBar()->showMessage(tr("Select at least one non-root node to align to parent."), 3000);
        return;
    }

    if (!parentAlignMode && nodes.size() < 2) {
        statusBar()->showMessage(tr("Select at least two non-root nodes to align."), 3000);
        return;
    }

    double minLeft = std::numeric_limits<double>::max();
    double maxRight = std::numeric_limits<double>::lowest();
    double minBottom = std::numeric_limits<double>::max();
    double maxTop = std::numeric_limits<double>::lowest();
    for (const AlignNode &node : nodes) {
        minLeft = std::min(minLeft, node.left);
        maxRight = std::max(maxRight, node.right);
        minBottom = std::min(minBottom, node.bottom);
        maxTop = std::max(maxTop, node.top);
    }

    const double targetCenterX = (minLeft + maxRight) * 0.5;
    const double targetCenterY = (minBottom + maxTop) * 0.5;
    QVector<NodePositionChange> changes;

    if (parentAlignMode) {
        for (const AlignNode &node : nodes) {
            NodePositionChange change;
            change.nodeId = node.nodeId;
            change.x = node.x;
            change.y = node.y;

            if (mode == "parentLeft") {
                change.x = node.anchorX * node.width;
            } else if (mode == "parentRight") {
                change.x = node.parentWidth - (1.0 - node.anchorX) * node.width;
            } else if (mode == "parentHorizontalCenter") {
                change.x = node.parentWidth * 0.5 - (0.5 - node.anchorX) * node.width;
            } else if (mode == "parentCenter") {
                change.x = node.parentWidth * 0.5 - (0.5 - node.anchorX) * node.width;
                change.y = node.parentHeight * 0.5 - (0.5 - node.anchorY) * node.height;
            } else if (mode == "parentTop") {
                change.y = node.parentHeight - (1.0 - node.anchorY) * node.height;
            } else if (mode == "parentBottom") {
                change.y = node.anchorY * node.height;
            } else if (mode == "parentVerticalCenter") {
                change.y = node.parentHeight * 0.5 - (0.5 - node.anchorY) * node.height;
            } else {
                return;
            }

            changes.push_back(change);
        }

        handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Align Nodes To Parent Failed"));
        return;
    }

    if (mode == "horizontalDistribute" || mode == "verticalDistribute") {
        if (nodes.size() < 3) {
            statusBar()->showMessage(tr("Select at least three non-root nodes to distribute."), 3000);
            return;
        }

        if (mode == "horizontalDistribute") {
            std::sort(nodes.begin(), nodes.end(), [](const AlignNode &left, const AlignNode &right) {
                return left.left < right.left;
            });

            double totalWidth = 0.0;
            for (const AlignNode &node : nodes) {
                totalWidth += node.width;
            }

            const double gap = (maxRight - minLeft - totalWidth) / (nodes.size() - 1);
            double cursor = minLeft;
            for (const AlignNode &node : nodes) {
                changes.push_back(NodePositionChange{node.nodeId, cursor + node.anchorX * node.width, node.y});
                cursor += node.width + gap;
            }
        } else {
            std::sort(nodes.begin(), nodes.end(), [](const AlignNode &left, const AlignNode &right) {
                return left.bottom < right.bottom;
            });

            double totalHeight = 0.0;
            for (const AlignNode &node : nodes) {
                totalHeight += node.height;
            }

            const double gap = (maxTop - minBottom - totalHeight) / (nodes.size() - 1);
            double cursor = minBottom;
            for (const AlignNode &node : nodes) {
                changes.push_back(NodePositionChange{node.nodeId, node.x, cursor + node.anchorY * node.height});
                cursor += node.height + gap;
            }
        }

        handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Distribute Nodes Failed"));
        return;
    }

    for (const AlignNode &node : nodes) {
        NodePositionChange change;
        change.nodeId = node.nodeId;
        change.x = node.x;
        change.y = node.y;

        if (mode == "left") {
            change.x = minLeft + node.anchorX * node.width;
        } else if (mode == "right") {
            change.x = maxRight - (1.0 - node.anchorX) * node.width;
        } else if (mode == "horizontalCenter") {
            change.x = targetCenterX - (0.5 - node.anchorX) * node.width;
        } else if (mode == "top") {
            change.y = maxTop - (1.0 - node.anchorY) * node.height;
        } else if (mode == "bottom") {
            change.y = minBottom + node.anchorY * node.height;
        } else if (mode == "verticalCenter") {
            change.y = targetCenterY - (0.5 - node.anchorY) * node.height;
        } else {
            return;
        }

        changes.push_back(change);
    }

    handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Align Nodes Failed"));
}

void MainWindow::updateModuleSummary()
{
    const auto &project = context_.projectModule();
    const auto &document = context_.documentModule();

    QStringList lines;
    lines << QString("ProjectModule: %1")
                 .arg(project.hasOpenProject() ? project.projectRootPath() : "no project loaded");
    if (project.hasOpenProject()) {
        lines << QString("project.json: %1").arg(project.projectConfigPath());
        lines << QString("resourceRoot: %1 (%2)")
                     .arg(project.resourceRootPath(),
                          project.resourceRootAvailable() ? "available" : "missing");
        lines << QString("uiRoot: %1").arg(project.uiRootPath());
        lines << QString("exportRoot: %1 (%2)")
                     .arg(project.exportRootPath(),
                          project.exportRootAvailable() ? "available" : "missing");
    }
    lines << QString("DocumentModule: %1")
                 .arg(document.hasOpenDocument()
                          ? (document.currentFilePath().isEmpty() ? "unsaved document" : document.currentFilePath())
                          : "no document opened");
    if (document.hasOpenDocument()) {
        lines << QString("formatVersion: %1").arg(document.formatVersion());
        lines << QString("designResolution: %1 x %2")
                     .arg(document.designWidth())
                     .arg(document.designHeight());
        if (document.selectedNode() != nullptr) {
            lines << QString("selectedNode: %1 [%2]")
                         .arg(document.selectedNode()->name, document.selectedNode()->type);
        }

        if (project.hasOpenProject() && project.resourceRootAvailable() && document.rootNodeModel() != nullptr) {
            QVector<MissingResourceRef> missingResources;
            collectMissingResourceRefs(
                *document.rootNodeModel(),
                QDir(project.resourceRootPath()),
                &missingResources);
            lines << QString("missingResources: %1").arg(missingResources.size());
            const int previewCount = std::min(static_cast<int>(missingResources.size()), 5);
            for (int i = 0; i < previewCount; ++i) {
                const MissingResourceRef &missing = missingResources.at(i);
                lines << QString("  missing: %1.%2 -> %3")
                             .arg(missing.nodeId, missing.fieldName, missing.resourcePath);
            }
        }
    }
    lines << QString("Document dirty state: %1")
                 .arg(document.isDirty() ? "dirty" : "clean");

    module_summary_label_->setText(lines.join('\n'));
}

void MainWindow::updateWindowTitle()
{
    const auto &project = context_.projectModule();
    const auto &document = context_.documentModule();
    QStringList segments;
    segments << "CocosEditor";

    if (project.hasOpenProject()) {
        segments << project.projectName();
    }

    if (document.hasOpenDocument()) {
        QString documentTitle = document.displayName();
        if (document.isDirty()) {
            documentTitle += "*";
        }
        segments << documentTitle;
    }

    setWindowTitle(segments.join(" - "));
}

void MainWindow::onHierarchySelectionChanged()
{
    const QList<QTreeWidgetItem *> selectedItems = hierarchy_tree_->selectedItems();
    if (selectedItems.isEmpty()) {
        context_.documentModule().clearSelection();
        refreshUiState();
        return;
    }

    QStringList selectedNodeIds;
    for (QTreeWidgetItem *item : selectedItems) {
        selectedNodeIds.push_back(item->data(0, Qt::UserRole).toString());
    }

    QTreeWidgetItem *currentItem = hierarchy_tree_->currentItem();
    const QString primaryNodeId =
        currentItem != nullptr ? currentItem->data(0, Qt::UserRole).toString() : selectedNodeIds.back();
    if (context_.documentModule().selectNodes(selectedNodeIds, primaryNodeId)) {
        const NodeModel *selectedNode = context_.documentModule().selectedNode();
        rename_node_button_->setEnabled(true);
        toggle_lock_button_->setEnabled(primaryNodeId != "root");
        toggle_visibility_button_->setEnabled(primaryNodeId != "root");
        if (selectedNode != nullptr) {
            toggle_lock_button_->setText(selectedNode->locked ? tr("Unlock") : tr("Lock"));
            toggle_visibility_button_->setText(selectedNode->visible ? tr("Hide") : tr("Show"));
        }
        delete_node_button_->setEnabled(primaryNodeId != "root");
        delete_action_->setEnabled(primaryNodeId != "root");
        updateInspectorPanel();
        updateModuleSummary();
    }
}

void MainWindow::handleDocumentResult(const DocumentOperationResult &result, const QString &failureTitle)
{
    if (!result.success) {
        QMessageBox::warning(this, failureTitle, result.message);
        refreshUiState();
        return;
    }

    statusBar()->showMessage(result.message, result.warningOnly ? 8000 : 5000);
    refreshUiState();
}

void MainWindow::handleProjectResult(const ProjectOperationResult &result, const QString &failureTitle)
{
    if (!result.success) {
        QMessageBox::warning(this, failureTitle, result.message);
        refreshUiState();
        return;
    }

    context_.documentModule().clear();
    context_.commandModule().clear();
    addRecentProjectPath(context_.projectModule().projectRootPath());
    statusBar()->showMessage(result.message, result.warningOnly ? 8000 : 5000);
    if (result.warningOnly) {
        QMessageBox::warning(this, tr("Project Opened With Warnings"), result.message);
    }
    refreshUiState();
}

void MainWindow::addRecentProjectPath(const QString &projectRootPath)
{
    if (projectRootPath.isEmpty()) {
        return;
    }

    const QString absolutePath = QFileInfo(projectRootPath).absoluteFilePath();
    QSettings settings;
    QStringList recentProjects = settings.value("recentProjects").toStringList();
    recentProjects.removeAll(absolutePath);
    recentProjects.push_front(absolutePath);
    while (recentProjects.size() > 10) {
        recentProjects.removeLast();
    }

    settings.setValue("recentProjects", recentProjects);
    refreshRecentProjectsMenu();
}

void MainWindow::refreshRecentProjectsMenu()
{
    if (recent_projects_menu_ == nullptr) {
        return;
    }

    recent_projects_menu_->clear();

    QSettings settings;
    const QStringList recentProjects = settings.value("recentProjects").toStringList();
    for (const QString &projectRootPath : recentProjects) {
        QAction *action = recent_projects_menu_->addAction(projectRootPath);
        connect(action, &QAction::triggered, this, [this, projectRootPath]() {
            openRecentProject(projectRootPath);
        });
    }

    recent_projects_menu_->setEnabled(!recentProjects.isEmpty());
}

void MainWindow::showPlaceholderMessage(const QString &message)
{
    statusBar()->showMessage(message, 5000);
    updateModuleSummary();
}
