#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileSystemModel>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QModelIndex>
#include <QPushButton>
#include <QRegularExpression>
#include <QSortFilterProxyModel>
#include <QStatusBar>
#include <QToolButton>
#include <QTimer>
#include <QTreeView>
#include <QUrl>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "ui/resource_panel.h"
#include "ui/resource_panel_helpers.h"

void MainWindow::setupResourceDock()
{
    resource_dock_ = new QDockWidget(tr("Project"), this);
    resource_dock_->setObjectName("ResourcesDock");
    resource_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    resource_panel_ = new ResourcePanel(resource_dock_);

    recent_resource_combo_ = resource_panel_->recentResourceCombo();
    apply_resource_button_ = resource_panel_->applyResourceButton();
    unused_resources_button_ = resource_panel_->unusedResourcesButton();
    locate_resource_button_ = resource_panel_->locateResourceButton();
    lock_resource_button_ = resource_panel_->lockResourceButton();
    repair_resources_button_ = resource_panel_->repairResourcesButton();
    resource_search_edit_ = resource_panel_->searchEdit();
    resource_view_icon_button_ = resource_panel_->iconViewButton();
    resource_view_list_button_ = resource_panel_->listViewButton();
    resource_model_ = resource_panel_->model();
    resource_directory_filter_model_ = resource_panel_->directoryFilterModel();
    resource_filter_model_ = resource_panel_->filterModel();
    resource_directory_tree_ = resource_panel_->directoryTree();
    resource_list_ = resource_panel_->resourceList();
    resource_preview_label_ = resource_panel_->previewLabel();
    resource_preview_info_label_ = resource_panel_->previewInfoLabel();
    resource_atlas_frame_model_ = new AtlasFrameListModel(this);

    connect(resource_panel_->refreshButton(), &QPushButton::clicked, this, &MainWindow::updateResourcePanel);
    connect(resource_search_edit_, &QLineEdit::textChanged, this, &MainWindow::applyResourceSearchFilter);
    connect(apply_resource_button_, &QPushButton::clicked, this, &MainWindow::applySelectedResourceToSelectedNode);
    connect(unused_resources_button_, &QPushButton::clicked, this, &MainWindow::checkUnusedResources);
    connect(locate_resource_button_, &QPushButton::clicked, this, &MainWindow::locateSelectedResourceReferences);
    connect(lock_resource_button_, &QPushButton::clicked, this, &MainWindow::toggleSelectedResourceLock);
    connect(repair_resources_button_, &QPushButton::clicked, this, &MainWindow::repairMissingResources);
    connect(recent_resource_combo_, &QComboBox::textActivated, this, &MainWindow::applyRecentResourceToSelectedNode);
    auto projectPathFromListProxyIndex = [this](const QModelIndex &proxyIndex) -> QString {
        if (resourceListInAtlasFrameMode()) {
            return atlas_list_source_absolute_path_;
        }
        if (!proxyIndex.isValid() || resource_filter_model_ == nullptr || resource_model_ == nullptr) {
            return QString();
        }
        const QModelIndex sourceIndex = resource_filter_model_->mapToSource(proxyIndex);
        if (!sourceIndex.isValid()) {
            return QString();
        }
        return QFileInfo(resource_model_->filePath(sourceIndex)).absoluteFilePath();
    };

    auto projectPathFromDirectoryProxyIndex = [this](const QModelIndex &proxyIndex) -> QString {
        if (!proxyIndex.isValid() || resource_directory_filter_model_ == nullptr || resource_model_ == nullptr) {
            return QString();
        }
        const QModelIndex sourceIndex = resource_directory_filter_model_->mapToSource(proxyIndex);
        if (!sourceIndex.isValid()) {
            return QString();
        }
        return QFileInfo(resource_model_->filePath(sourceIndex)).absoluteFilePath();
    };

    auto blockedProjectPath = [this](const QString &absolutePath) -> bool {
        const auto &project = context_.projectModule();
        return project.hasOpenProject() &&
               isProtectedProjectPath(
                   project.projectRootPath(),
                   project.projectConfigPath(),
                   absolutePath);
    };

    auto hasOpenDocumentUnderPath = [this](const QString &targetPath) -> bool {
        const QString openPath = context_.documentModule().currentFilePath();
        if (openPath.trimmed().isEmpty()) {
            return false;
        }
        const QString absoluteOpenPath = QFileInfo(openPath).absoluteFilePath();
        const QString absoluteTargetPath = QFileInfo(targetPath).absoluteFilePath();
        return absoluteOpenPath == absoluteTargetPath ||
               isPathInsideDirectory(absoluteOpenPath, absoluteTargetPath);
    };

    auto ensureProjectMutationAllowed = [this, blockedProjectPath](const QString &absolutePath) -> bool {
        const auto &project = context_.projectModule();
        return project.hasOpenProject() &&
               !absolutePath.trimmed().isEmpty() &&
               isPathInsideDirectory(absolutePath, project.projectRootPath()) &&
               !blockedProjectPath(absolutePath);
    };

    auto prefabNodeIdFromMimeData = [](const QMimeData *data) -> QString {
        if (data == nullptr || !data->hasFormat(kPrefabExportMimeType)) {
            return QString();
        }
        return QString::fromUtf8(data->data(kPrefabExportMimeType)).trimmed();
    };

    auto resolveDropDirectoryFromSourceIndex = [this](const QModelIndex &sourceIndex) -> QString {
        const auto &project = context_.projectModule();
        if (!project.hasOpenProject()) {
            return QString();
        }

        if (!sourceIndex.isValid() || resource_model_ == nullptr) {
            return QFileInfo(project.projectRootPath()).absoluteFilePath();
        }

        const QString targetPath = QFileInfo(resource_model_->filePath(sourceIndex)).absoluteFilePath();
        if (targetPath.isEmpty()) {
            return QFileInfo(project.projectRootPath()).absoluteFilePath();
        }

        const QFileInfo targetInfo(targetPath);
        if (targetInfo.isDir()) {
            return targetInfo.absoluteFilePath();
        }
        return targetInfo.absolutePath();
    };

    auto handlePrefabDropToDirectory = [this, ensureProjectMutationAllowed](
                                           const QString &nodeId,
                                           const QString &targetDirectoryPath) -> bool {
        if (nodeId.isEmpty()) {
            return false;
        }

        if (!ensureProjectMutationAllowed(targetDirectoryPath)) {
            QMessageBox::warning(this, tr("Save Prefab Failed"), tr("Cannot save prefab to the selected location."));
            return true;
        }

        QString errorMessage;
        const QString createdPath = createPrefabFromNodeIdAtDirectory(nodeId, targetDirectoryPath, &errorMessage);
        if (createdPath.isEmpty()) {
            QMessageBox::warning(
                this,
                tr("Save Prefab Failed"),
                errorMessage.isEmpty() ? tr("Could not save prefab from dragged node.") : errorMessage);
            return true;
        }

        updateResourcePanel();
        statusBar()->showMessage(
            tr("Prefab saved: %1").arg(QFileInfo(createdPath).fileName()),
            4000);
        return true;
    };

    auto revealProjectPath = [this](const QString &absolutePath, bool requestInlineRename) {
        if (resource_model_ == nullptr ||
            resource_filter_model_ == nullptr ||
            resource_directory_filter_model_ == nullptr ||
            resource_directory_tree_ == nullptr ||
            resource_list_ == nullptr ||
            absolutePath.trimmed().isEmpty()) {
            return;
        }

        const QModelIndex sourceIndex = resource_model_->index(absolutePath);
        if (!sourceIndex.isValid()) {
            return;
        }

        QModelIndex parentDirectorySourceIndex = sourceIndex;
        if (!resource_model_->isDir(sourceIndex)) {
            parentDirectorySourceIndex = sourceIndex.parent();
        }

        const QModelIndex parentDirectoryProxyIndex = resource_directory_filter_model_->mapFromSource(parentDirectorySourceIndex);
        if (parentDirectoryProxyIndex.isValid()) {
            resource_directory_tree_->setCurrentIndex(parentDirectoryProxyIndex);
            resource_directory_tree_->expand(parentDirectoryProxyIndex);
            resource_directory_tree_->scrollTo(parentDirectoryProxyIndex, QAbstractItemView::PositionAtCenter);
        }

        const QModelIndex listProxyIndex = resource_filter_model_->mapFromSource(sourceIndex);
        if (listProxyIndex.isValid()) {
            resource_list_->setCurrentIndex(listProxyIndex);
            resource_list_->scrollTo(listProxyIndex, QAbstractItemView::PositionAtCenter);
            updateResourcePreview();
            if (requestInlineRename) {
                resource_list_->edit(listProxyIndex);
            }
        }
    };

    auto *resourceFileSystemModel =
        dynamic_cast<ResourceFileSystemModel *>(resource_model_.data());
    if (resourceFileSystemModel != nullptr) {
        resourceFileSystemModel->setDropMimeDataGuard(
            [this, resourceFileSystemModel, blockedProjectPath, prefabNodeIdFromMimeData, handlePrefabDropToDirectory](
                const QMimeData *data,
                Qt::DropAction action,
                int row,
                const QModelIndex &parent) {
                Q_UNUSED(row);
                if (data == nullptr || action == Qt::IgnoreAction || !context_.projectModule().hasOpenProject()) {
                    return true;
                }

                const auto &project = context_.projectModule();
                QString targetParentPath = project.projectRootPath();
                if (parent.isValid()) {
                    targetParentPath = resourceFileSystemModel->filePath(parent);
                }
                targetParentPath = QFileInfo(targetParentPath).absoluteFilePath();
                if (QFileInfo(targetParentPath).isFile()) {
                    targetParentPath = QFileInfo(targetParentPath).absolutePath();
                }

                if (!prefabNodeIdFromMimeData(data).isEmpty()) {
                    handlePrefabDropToDirectory(prefabNodeIdFromMimeData(data), targetParentPath);
                    return false;
                }

                if (!isPathInsideDirectory(targetParentPath, project.projectRootPath()) ||
                    blockedProjectPath(targetParentPath)) {
                    QMessageBox::warning(this, tr("Move Failed"), tr("Cannot move files to the selected location."));
                    return false;
                }

                const QString openDocumentPath = QFileInfo(context_.documentModule().currentFilePath()).absoluteFilePath();
                const QList<QUrl> urls = data->urls();
                for (const QUrl &url : urls) {
                    if (!url.isLocalFile()) {
                        continue;
                    }
                    const QString sourcePath = QFileInfo(url.toLocalFile()).absoluteFilePath();
                    if (!isPathInsideDirectory(sourcePath, project.projectRootPath())) {
                        continue;
                    }
                    if (blockedProjectPath(sourcePath)) {
                        QMessageBox::warning(this, tr("Move Failed"), tr("Cannot move protected project files."));
                        return false;
                    }
                    if (!openDocumentPath.isEmpty() &&
                        (openDocumentPath == sourcePath || isPathInsideDirectory(openDocumentPath, sourcePath))) {
                        QMessageBox::warning(
                            this,
                            tr("Move Failed"),
                            tr("Close the currently open editor asset before moving this file or folder."));
                        return false;
                    }
                }

                return true;
            });
    }

    connect(resource_directory_tree_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        if (resource_directory_tree_ == nullptr ||
            resource_directory_filter_model_ == nullptr ||
            resource_filter_model_ == nullptr ||
            resource_list_ == nullptr) {
            return;
        }

        if (resourceListInAtlasFrameMode()) {
            leaveAtlasFrameListMode();
            return;
        }

        const QModelIndex directoryProxyIndex = resource_directory_tree_->currentIndex();
        if (!directoryProxyIndex.isValid()) {
            return;
        }

        const QModelIndex sourceDirectoryIndex = resource_directory_filter_model_->mapToSource(directoryProxyIndex);
        const QModelIndex listRootIndex = resource_filter_model_->mapFromSource(sourceDirectoryIndex);
        resource_list_->setRootIndex(listRootIndex);
        resource_list_->clearSelection();
        updateResourcePreview();
    });

    auto *resourceListView = dynamic_cast<ResourceListView *>(resource_list_.data());
    auto *resourceDirectoryTreeView = dynamic_cast<ResourceDirectoryTreeView *>(resource_directory_tree_.data());
    if (resourceListView != nullptr) {
        resourceListView->setResourceRootPath(context_.projectModule().resourceRootPath());
        resourceListView->setPrefabDropHandler(
            [this, handlePrefabDropToDirectory, resolveDropDirectoryFromSourceIndex, prefabNodeIdFromMimeData](
                const QMimeData *data,
                const QModelIndex &targetIndex,
                bool droppedOnViewport) {
                if (resource_filter_model_ == nullptr || resource_list_ == nullptr) {
                    return;
                }
                if (resourceListInAtlasFrameMode()) {
                    return;
                }
                const QString nodeId = prefabNodeIdFromMimeData(data);
                if (nodeId.isEmpty()) {
                    return;
                }

                QModelIndex sourceIndex;
                if (droppedOnViewport) {
                    sourceIndex = resource_filter_model_->mapToSource(resource_list_->rootIndex());
                } else {
                    sourceIndex = resource_filter_model_->mapToSource(targetIndex);
                }
                const QString targetDirectoryPath = resolveDropDirectoryFromSourceIndex(sourceIndex);
                QTimer::singleShot(0, this, [this, handlePrefabDropToDirectory, nodeId, targetDirectoryPath]() {
                    handlePrefabDropToDirectory(nodeId, targetDirectoryPath);
                });
            });
    }
    if (resourceDirectoryTreeView != nullptr) {
        resourceDirectoryTreeView->setPrefabDropHandler(
            [this, handlePrefabDropToDirectory, resolveDropDirectoryFromSourceIndex, prefabNodeIdFromMimeData](
                const QMimeData *data,
                const QModelIndex &targetIndex,
                bool droppedOnViewport) {
                if (resource_directory_filter_model_ == nullptr || resource_directory_tree_ == nullptr) {
                    return;
                }
                if (resourceListInAtlasFrameMode()) {
                    return;
                }
                const QString nodeId = prefabNodeIdFromMimeData(data);
                if (nodeId.isEmpty()) {
                    return;
                }

                QModelIndex sourceIndex;
                if (droppedOnViewport) {
                    sourceIndex = resource_directory_filter_model_->mapToSource(resource_directory_tree_->currentIndex());
                } else {
                    sourceIndex = resource_directory_filter_model_->mapToSource(targetIndex);
                }
                const QString targetDirectoryPath = resolveDropDirectoryFromSourceIndex(sourceIndex);
                QTimer::singleShot(0, this, [this, handlePrefabDropToDirectory, nodeId, targetDirectoryPath]() {
                    handlePrefabDropToDirectory(nodeId, targetDirectoryPath);
                });
            });
    }
    connect(resource_view_icon_button_, &QToolButton::clicked, this, [this]() {
        applyResourceRightViewMode(ResourceRightViewMode::IconGrid, true);
    });
    connect(resource_view_list_button_, &QToolButton::clicked, this, [this]() {
        applyResourceRightViewMode(ResourceRightViewMode::List, true);
    });
    applyResourceRightViewMode(loadResourceRightViewMode(), false);
    rebindResourceListSelectionPreview();
    if (resourceListView != nullptr) {
        connect(resourceListView, &QListView::doubleClicked, this, [this](const QModelIndex &proxyIndex) {
            if (!proxyIndex.isValid()) {
                return;
            }

            if (resourceListInAtlasFrameMode()) {
                auto *atlasModel = dynamic_cast<AtlasFrameListModel *>(resource_atlas_frame_model_.data());
                if (atlasModel != nullptr && atlasModel->isBackIndex(proxyIndex)) {
                    leaveAtlasFrameListMode();
                }
                return;
            }

            if (resource_filter_model_ == nullptr ||
                resource_model_ == nullptr ||
                resource_directory_filter_model_ == nullptr ||
                resource_directory_tree_ == nullptr) {
                return;
            }

            const QModelIndex sourceIndex = resource_filter_model_->mapToSource(proxyIndex);
            if (!sourceIndex.isValid()) {
                return;
            }

            if (resource_model_->isDir(sourceIndex)) {
                const QModelIndex directoryProxyIndex = resource_directory_filter_model_->mapFromSource(sourceIndex);
                if (directoryProxyIndex.isValid()) {
                    resource_directory_tree_->setCurrentIndex(directoryProxyIndex);
                    resource_directory_tree_->expand(directoryProxyIndex);
                    resource_directory_tree_->scrollTo(directoryProxyIndex, QAbstractItemView::PositionAtCenter);
                }
                return;
            }

            const QString absolutePath = resource_model_->filePath(sourceIndex);
            if (absolutePath.isEmpty()) {
                return;
            }
            if (isPlistResourcePath(selectedResourceRelativePath(absolutePath))) {
                enterAtlasFrameListMode(absolutePath);
                return;
            }

            if (isSceneUiFilePath(absolutePath) || isPrefabFilePath(absolutePath)) {
                openEditorAsset(
                    absolutePath,
                    isPrefabFilePath(absolutePath) ? tr("Open Prefab Failed") : tr("Open Scene/UI Failed"));
                return;
            }

            if (!QDesktopServices::openUrl(QUrl::fromLocalFile(absolutePath))) {
                statusBar()->showMessage(tr("Could not open resource file."), 4000);
            }
        });
        connect(
            resourceListView,
            &QListView::customContextMenuRequested,
            this,
            [this,
             resourceListView,
             projectPathFromListProxyIndex,
             ensureProjectMutationAllowed,
             hasOpenDocumentUnderPath,
             revealProjectPath](const QPoint &position) {
        const QModelIndex index = resourceListView->indexAt(position);
        if (index.isValid()) {
            resourceListView->setCurrentIndex(index);
            updateResourcePreview();
        }

        if (resourceListInAtlasFrameMode()) {
            QMenu menu(this);
            QAction *backAction = menu.addAction(tr("Back To Filesystem"));
            QAction *applyAction = menu.addAction(tr("Apply Selected Frame"));
            applyAction->setEnabled(context_.documentModule().selectedNode() != nullptr);
            QAction *selectedAction = menu.exec(resourceListView->viewport()->mapToGlobal(position));
            if (selectedAction == backAction) {
                leaveAtlasFrameListMode();
            } else if (selectedAction == applyAction) {
                applySelectedResourceToSelectedNode();
            }
            return;
        }

        const auto &project = context_.projectModule();
        if (!project.hasOpenProject()) {
            return;
        }

        const QString selectedPath = projectPathFromListProxyIndex(index);
        const QString createDirectoryPath = [&]() -> QString {
            if (!selectedPath.isEmpty()) {
                return QFileInfo(selectedPath).isDir() ? selectedPath : QFileInfo(selectedPath).absolutePath();
            }

            if (resource_filter_model_ == nullptr || resource_model_ == nullptr || resource_list_ == nullptr) {
                return project.projectRootPath();
            }

            const QModelIndex rootProxyIndex = resource_list_->rootIndex();
            const QModelIndex rootSourceIndex = resource_filter_model_->mapToSource(rootProxyIndex);
            if (rootSourceIndex.isValid()) {
                return QFileInfo(resource_model_->filePath(rootSourceIndex)).absoluteFilePath();
            }
            return project.projectRootPath();
        }();

        const bool canCreateHere = ensureProjectMutationAllowed(createDirectoryPath);
        const bool canMutateSelected = !selectedPath.isEmpty() && ensureProjectMutationAllowed(selectedPath);

        QMenu menu(this);
        QAction *createUiAction = menu.addAction(tr("Create Scene/UI"));
        QAction *newFolderAction = menu.addAction(tr("New Folder"));
        createUiAction->setEnabled(canCreateHere);
        newFolderAction->setEnabled(canCreateHere);
        menu.addSeparator();

        menu.addAction(apply_resource_action_);
        menu.addAction(apply_recent_resource_action_);
        menu.addSeparator();
        QAction *renameFileAction = menu.addAction(tr("Rename"));
        QAction *deleteFileAction = menu.addAction(tr("Delete"));
        renameFileAction->setEnabled(canMutateSelected);
        deleteFileAction->setEnabled(canMutateSelected);
        menu.addSeparator();
        menu.addAction(locate_resource_action_);
        menu.addAction(toggle_resource_lock_action_);
        menu.addSeparator();
        menu.addAction(check_unused_resources_action_);
        menu.addAction(repair_resources_action_);
        QAction *selectedAction = menu.exec(resourceListView->viewport()->mapToGlobal(position));
        if (selectedAction == nullptr) {
            return;
        }

        if (selectedAction == createUiAction) {
            if (!canCreateHere) {
                return;
            }

            const QString createdFilePath = createDefaultUiDocumentFile(createDirectoryPath);
            if (createdFilePath.isEmpty()) {
                QMessageBox::warning(this, tr("Create Scene/UI Failed"), tr("Could not create Scene/UI document at the target directory."));
                return;
            }

            revealProjectPath(createdFilePath, true);
            statusBar()->showMessage(tr("Created Scene/UI: %1").arg(QFileInfo(createdFilePath).fileName()), 4000);
            return;
        }

        if (selectedAction == newFolderAction) {
            if (!canCreateHere) {
                return;
            }

            QDir directory(createDirectoryPath);
            QString createdDirectoryPath;
            for (int suffix = 0; suffix < 10000; ++suffix) {
                const QString name = suffix == 0 ? QStringLiteral("NewFolder") : QString("NewFolder_%1").arg(suffix);
                const QString candidatePath = directory.filePath(name);
                if (!QFileInfo::exists(candidatePath)) {
                    if (directory.mkdir(name)) {
                        createdDirectoryPath = QFileInfo(candidatePath).absoluteFilePath();
                    }
                    break;
                }
            }

            if (createdDirectoryPath.isEmpty()) {
                QMessageBox::warning(this, tr("Create Folder Failed"), tr("Could not create folder at the target directory."));
                return;
            }

            revealProjectPath(createdDirectoryPath, true);
            statusBar()->showMessage(tr("Created folder: %1").arg(QFileInfo(createdDirectoryPath).fileName()), 4000);
            return;
        }

        if (selectedAction == renameFileAction) {
            if (!canMutateSelected || !index.isValid()) {
                return;
            }
            if (hasOpenDocumentUnderPath(selectedPath)) {
                QMessageBox::warning(
                    this,
                    tr("Rename Failed"),
                    tr("Close the currently open editor asset before renaming this file or folder."));
                return;
            }
            resourceListView->edit(index);
            return;
        }

        if (selectedAction == deleteFileAction) {
            if (!canMutateSelected) {
                return;
            }
            if (hasOpenDocumentUnderPath(selectedPath)) {
                QMessageBox::warning(
                    this,
                    tr("Delete Failed"),
                    tr("Close the currently open editor asset before deleting this file or folder."));
                return;
            }

            const QFileInfo info(selectedPath);
            const QString confirmText = info.isDir()
                                            ? tr("Delete folder and all contents?\n%1").arg(selectedPath)
                                            : tr("Delete file?\n%1").arg(selectedPath);
            if (QMessageBox::question(this, tr("Delete"), confirmText, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
                return;
            }

            const bool removed = info.isDir()
                                     ? QDir(selectedPath).removeRecursively()
                                     : QFile::remove(selectedPath);
            if (!removed) {
                QMessageBox::warning(this, tr("Delete Failed"), tr("Could not delete the selected path."));
                return;
            }

            updateResourcePanel();
            statusBar()->showMessage(tr("Deleted: %1").arg(info.fileName()), 4000);
            return;
        }
            });
    }
    connect(
        resource_directory_tree_,
        &QTreeView::customContextMenuRequested,
        this,
        [this,
         projectPathFromDirectoryProxyIndex,
         ensureProjectMutationAllowed,
         hasOpenDocumentUnderPath,
         revealProjectPath](const QPoint &position) {
        if (resource_directory_tree_ == nullptr || resource_model_ == nullptr || resource_directory_filter_model_ == nullptr) {
            return;
        }

        const QModelIndex index = resource_directory_tree_->indexAt(position);
        if (index.isValid()) {
            resource_directory_tree_->setCurrentIndex(index);
        }

        const auto &project = context_.projectModule();
        if (!project.hasOpenProject()) {
            return;
        }

        const QString selectedPath = projectPathFromDirectoryProxyIndex(index);
        QString createDirectoryPath = selectedPath;
        if (createDirectoryPath.isEmpty()) {
            createDirectoryPath = projectPathFromDirectoryProxyIndex(resource_directory_tree_->currentIndex());
        }
        if (createDirectoryPath.isEmpty()) {
            createDirectoryPath = project.projectRootPath();
        }

        const bool canCreateHere = ensureProjectMutationAllowed(createDirectoryPath);
        const bool canMutateSelected = !selectedPath.isEmpty() && ensureProjectMutationAllowed(selectedPath);

        QMenu menu(this);
        QAction *createUiAction = menu.addAction(tr("Create Scene/UI"));
        QAction *newFolderAction = menu.addAction(tr("New Folder"));
        createUiAction->setEnabled(canCreateHere);
        newFolderAction->setEnabled(canCreateHere);
        menu.addSeparator();
        QAction *renamePathAction = menu.addAction(tr("Rename"));
        QAction *deletePathAction = menu.addAction(tr("Delete"));
        renamePathAction->setEnabled(canMutateSelected);
        deletePathAction->setEnabled(canMutateSelected);
        QAction *selectedAction = menu.exec(resource_directory_tree_->viewport()->mapToGlobal(position));
        if (selectedAction == nullptr) {
            return;
        }

        if (selectedAction == createUiAction) {
            if (!canCreateHere) {
                return;
            }

            const QString createdFilePath = createDefaultUiDocumentFile(createDirectoryPath);
            if (createdFilePath.isEmpty()) {
                QMessageBox::warning(this, tr("Create Scene/UI Failed"), tr("Could not create Scene/UI document at the target directory."));
                return;
            }

            revealProjectPath(createdFilePath, true);
            statusBar()->showMessage(tr("Created Scene/UI: %1").arg(QFileInfo(createdFilePath).fileName()), 4000);
            return;
        }

        if (selectedAction == newFolderAction) {
            if (!canCreateHere) {
                return;
            }

            QDir directory(createDirectoryPath);
            QString createdDirectoryPath;
            for (int suffix = 0; suffix < 10000; ++suffix) {
                const QString name = suffix == 0 ? QStringLiteral("NewFolder") : QString("NewFolder_%1").arg(suffix);
                const QString candidatePath = directory.filePath(name);
                if (!QFileInfo::exists(candidatePath)) {
                    if (directory.mkdir(name)) {
                        createdDirectoryPath = QFileInfo(candidatePath).absoluteFilePath();
                    }
                    break;
                }
            }

            if (createdDirectoryPath.isEmpty()) {
                QMessageBox::warning(this, tr("Create Folder Failed"), tr("Could not create folder at the target directory."));
                return;
            }

            revealProjectPath(createdDirectoryPath, true);
            statusBar()->showMessage(tr("Created folder: %1").arg(QFileInfo(createdDirectoryPath).fileName()), 4000);
            return;
        }

        if (selectedAction == renamePathAction) {
            if (!canMutateSelected || !index.isValid()) {
                return;
            }
            if (hasOpenDocumentUnderPath(selectedPath)) {
                QMessageBox::warning(
                    this,
                    tr("Rename Failed"),
                    tr("Close the currently open editor asset before renaming this file or folder."));
                return;
            }
            resource_directory_tree_->edit(index);
            return;
        }

        if (selectedAction == deletePathAction) {
            if (!canMutateSelected) {
                return;
            }
            if (hasOpenDocumentUnderPath(selectedPath)) {
                QMessageBox::warning(
                    this,
                    tr("Delete Failed"),
                    tr("Close the currently open editor asset before deleting this file or folder."));
                return;
            }

            const QFileInfo info(selectedPath);
            const QString confirmText = info.isDir()
                                            ? tr("Delete folder and all contents?\n%1").arg(selectedPath)
                                            : tr("Delete file?\n%1").arg(selectedPath);
            if (QMessageBox::question(this, tr("Delete"), confirmText, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
                return;
            }

            const bool removed = info.isDir()
                                     ? QDir(selectedPath).removeRecursively()
                                     : QFile::remove(selectedPath);
            if (!removed) {
                QMessageBox::warning(this, tr("Delete Failed"), tr("Could not delete the selected path."));
                return;
            }

            updateResourcePanel();
            statusBar()->showMessage(tr("Deleted: %1").arg(info.fileName()), 4000);
            return;
        }
    });

    resource_dock_->setWidget(resource_panel_);
    addDockWidget(Qt::LeftDockWidgetArea, resource_dock_);
    window_menu_->addAction(resource_dock_->toggleViewAction());
}
