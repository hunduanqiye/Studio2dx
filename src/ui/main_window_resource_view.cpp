#include "ui/main_window.h"
#include "ui/main_window_helpers.h"
#include "ui/resource_panel_helpers.h"

#include <QAbstractItemView>
#include <QFileInfo>
#include <QLabel>
#include <QListView>
#include <QModelIndex>
#include <QPixmap>
#include <QScrollBar>
#include <QSettings>
#include <QToolButton>

#include "app/application_context.h"

void MainWindow::applyResourceRightViewMode(ResourceRightViewMode mode, bool persist)
{
    resource_right_view_mode_ = mode;
    if (resource_list_ == nullptr) {
        if (persist) {
            saveResourceRightViewMode(mode);
        }
        return;
    }

    const QModelIndex currentRoot = resource_list_->rootIndex();
    const QModelIndex currentIndex = resource_list_->currentIndex();
    const int verticalValue = resource_list_->verticalScrollBar() != nullptr
                                  ? resource_list_->verticalScrollBar()->value()
                                  : 0;
    const int horizontalValue = resource_list_->horizontalScrollBar() != nullptr
                                    ? resource_list_->horizontalScrollBar()->value()
                                    : 0;

    if (mode == ResourceRightViewMode::IconGrid) {
        resource_list_->setViewMode(QListView::IconMode);
        resource_list_->setIconSize(QSize(64, 64));
        resource_list_->setResizeMode(QListView::Adjust);
        resource_list_->setMovement(QListView::Static);
        resource_list_->setGridSize(QSize(104, 92));
        resource_list_->setWordWrap(true);
        resource_list_->setFlow(QListView::LeftToRight);
        resource_list_->setWrapping(true);
        resource_list_->setSpacing(0);
        resource_list_->setUniformItemSizes(true);
    } else {
        resource_list_->setViewMode(QListView::ListMode);
        resource_list_->setIconSize(QSize(20, 20));
        resource_list_->setResizeMode(QListView::Adjust);
        resource_list_->setMovement(QListView::Static);
        resource_list_->setGridSize(QSize());
        resource_list_->setWordWrap(false);
        resource_list_->setFlow(QListView::TopToBottom);
        resource_list_->setWrapping(false);
        resource_list_->setSpacing(2);
        resource_list_->setUniformItemSizes(true);
    }

    resource_list_->setRootIndex(currentRoot);
    if (currentIndex.isValid()) {
        resource_list_->setCurrentIndex(currentIndex);
        resource_list_->scrollTo(currentIndex, QAbstractItemView::PositionAtCenter);
    }

    if (resource_list_->verticalScrollBar() != nullptr) {
        resource_list_->verticalScrollBar()->setValue(verticalValue);
    }
    if (resource_list_->horizontalScrollBar() != nullptr) {
        resource_list_->horizontalScrollBar()->setValue(horizontalValue);
    }

    if (resource_view_icon_button_ != nullptr && resource_view_list_button_ != nullptr) {
        const bool iconMode = mode == ResourceRightViewMode::IconGrid;
        const bool iconSignalsBlocked = resource_view_icon_button_->blockSignals(true);
        const bool listSignalsBlocked = resource_view_list_button_->blockSignals(true);
        resource_view_icon_button_->setChecked(iconMode);
        resource_view_list_button_->setChecked(!iconMode);
        resource_view_icon_button_->blockSignals(iconSignalsBlocked);
        resource_view_list_button_->blockSignals(listSignalsBlocked);
    }

    if (persist) {
        saveResourceRightViewMode(mode);
    }
}

MainWindow::ResourceRightViewMode MainWindow::loadResourceRightViewMode() const
{
    const QString modeValue = QSettings().value(kResourceRightPaneViewModeSettingsKey, QStringLiteral("icon")).toString();
    if (modeValue.compare("list", Qt::CaseInsensitive) == 0) {
        return ResourceRightViewMode::List;
    }
    return ResourceRightViewMode::IconGrid;
}

void MainWindow::saveResourceRightViewMode(ResourceRightViewMode mode) const
{
    QSettings().setValue(
        kResourceRightPaneViewModeSettingsKey,
        mode == ResourceRightViewMode::List ? QStringLiteral("list") : QStringLiteral("icon"));
}

void MainWindow::updateResourcePanel()
{
    if (resource_model_ == nullptr ||
        resource_directory_filter_model_ == nullptr ||
        resource_filter_model_ == nullptr ||
        resource_directory_tree_ == nullptr ||
        resource_list_ == nullptr) {
        return;
    }

    const auto &project = context_.projectModule();
    if (!project.hasOpenProject()) {
        resource_directory_tree_->setRootIndex(QModelIndex());
        resource_list_->setRootIndex(QModelIndex());
        resource_list_->clearSelection();
        updateResourcePreview();
        return;
    }

    QString previousDirectoryPath;
    if (resource_directory_tree_->currentIndex().isValid()) {
        const QModelIndex previousDirectorySourceIndex =
            resource_directory_filter_model_->mapToSource(resource_directory_tree_->currentIndex());
        if (previousDirectorySourceIndex.isValid()) {
            previousDirectoryPath =
                QFileInfo(resource_model_->filePath(previousDirectorySourceIndex)).absoluteFilePath();
        }
    }

    QString previousSelectedPath;
    if (resource_list_->currentIndex().isValid()) {
        const QModelIndex previousSelectedSourceIndex =
            resource_filter_model_->mapToSource(resource_list_->currentIndex());
        if (previousSelectedSourceIndex.isValid()) {
            previousSelectedPath =
                QFileInfo(resource_model_->filePath(previousSelectedSourceIndex)).absoluteFilePath();
        }
    }

    if (auto *resourceListView = dynamic_cast<ResourceListView *>(resource_list_.data())) {
        resourceListView->setResourceRootPath(project.resourceRootPath());
    }

    const QModelIndex sourceRootIndex = resource_model_->setRootPath(project.projectRootPath());
    const QModelIndex directoryRootIndex = resource_directory_filter_model_->mapFromSource(sourceRootIndex);

    resource_directory_tree_->setRootIndex(directoryRootIndex);
    for (int column = 1; column < resource_model_->columnCount(); ++column) {
        resource_directory_tree_->hideColumn(column);
    }

    const QFileInfo previousDirectoryInfo(previousDirectoryPath);
    if (previousDirectoryPath.isEmpty() ||
        !previousDirectoryInfo.exists() ||
        !previousDirectoryInfo.isDir() ||
        !isPathInsideDirectory(previousDirectoryPath, project.projectRootPath()) ||
        hasHiddenProjectSegment(previousDirectoryPath)) {
        previousDirectoryPath = project.projectRootPath();
    }

    QModelIndex targetDirectorySourceIndex = resource_model_->index(previousDirectoryPath);
    if (!targetDirectorySourceIndex.isValid() || !resource_model_->isDir(targetDirectorySourceIndex)) {
        targetDirectorySourceIndex = sourceRootIndex;
    }

    QModelIndex targetDirectoryProxyIndex = resource_directory_filter_model_->mapFromSource(targetDirectorySourceIndex);
    if (!targetDirectoryProxyIndex.isValid()) {
        targetDirectoryProxyIndex = directoryRootIndex;
        targetDirectorySourceIndex = resource_directory_filter_model_->mapToSource(targetDirectoryProxyIndex);
    }

    if (targetDirectoryProxyIndex.isValid()) {
        resource_directory_tree_->setCurrentIndex(targetDirectoryProxyIndex);
        resource_directory_tree_->expand(targetDirectoryProxyIndex);
    }

    const QModelIndex targetListRootIndex = resource_filter_model_->mapFromSource(targetDirectorySourceIndex);
    resource_list_->setRootIndex(targetListRootIndex);

    bool restoredSelection = false;
    if (!previousSelectedPath.isEmpty() &&
        !hasHiddenProjectSegment(previousSelectedPath) &&
        isPathInsideDirectory(previousSelectedPath, project.projectRootPath()) &&
        isPathInsideDirectory(previousSelectedPath, resource_model_->filePath(targetDirectorySourceIndex))) {
        const QModelIndex previousSelectedSourceIndex = resource_model_->index(previousSelectedPath);
        if (previousSelectedSourceIndex.isValid()) {
            const QModelIndex previousSelectedProxyIndex =
                resource_filter_model_->mapFromSource(previousSelectedSourceIndex);
            if (previousSelectedProxyIndex.isValid()) {
                resource_list_->setCurrentIndex(previousSelectedProxyIndex);
                restoredSelection = true;
            }
        }
    }

    if (!restoredSelection) {
        resource_list_->clearSelection();
    }

    updateResourcePreview();
}

void MainWindow::updateResourcePreview()
{
    if (resource_preview_label_ == nullptr ||
        resource_preview_info_label_ == nullptr ||
        resource_list_ == nullptr ||
        resource_filter_model_ == nullptr ||
        resource_model_ == nullptr) {
        return;
    }

    const QModelIndex proxyIndex = resource_list_->currentIndex();
    if (!proxyIndex.isValid()) {
        resource_preview_label_->setPixmap(QPixmap());
        resource_preview_label_->setText(tr("No resource selected."));
        resource_preview_info_label_->setText(QString());
        return;
    }

    const QModelIndex sourceIndex = resource_filter_model_->mapToSource(proxyIndex);
    const QString absolutePath = resource_model_->filePath(sourceIndex);
    const QString projectRelativePath = context_.projectModule().hasOpenProject()
                                            ? normalizedProjectRelativePath(context_.projectModule().projectRootPath(), absolutePath)
                                            : QFileInfo(absolutePath).fileName();
    const QString resourceRelativePath = selectedResourceRelativePath(absolutePath);

    if (QFileInfo(absolutePath).isDir()) {
        resource_preview_label_->setPixmap(QPixmap());
        resource_preview_label_->setText(tr("Folder: %1").arg(QFileInfo(absolutePath).fileName()));
        resource_preview_info_label_->setText(projectRelativePath);
        return;
    }

    const QPixmap pixmap(absolutePath);
    if (pixmap.isNull()) {
        resource_preview_label_->setPixmap(QPixmap());
        resource_preview_label_->setText(tr("No preview available\n%1").arg(QFileInfo(absolutePath).fileName()));
        resource_preview_info_label_->setText(projectRelativePath);
        return;
    }

    const QString displayPath = resourceRelativePath.isEmpty() ? projectRelativePath : resourceRelativePath;
    resource_preview_label_->setText(displayPath);
    resource_preview_label_->setPixmap(pixmap.scaled(
        resource_preview_label_->size().boundedTo(QSize(260, 180)),
        Qt::KeepAspectRatio,
        Qt::SmoothTransformation));
    const QString pathDescription = resourceRelativePath.isEmpty()
                                        ? projectRelativePath
                                        : tr("%1 (resource: %2)").arg(projectRelativePath, resourceRelativePath);
    resource_preview_info_label_->setText(
        tr("%1  |  %2 x %3")
            .arg(pathDescription)
            .arg(pixmap.width())
            .arg(pixmap.height()));
    resource_preview_label_->setToolTip(pathDescription);
}
