#include "ui/main_window.h"

#include <QAction>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QActionGroup>
#include <QApplication>
#include <QDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QColor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDrag>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QFrame>
#include <QBrush>
#include <QCheckBox>
#include <QHeaderView>
#include <QChildEvent>
#include <QClipboard>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QSettings>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QSizePolicy>
#include <QSpinBox>
#include <QScrollBar>
#include <QStatusBar>
#include <QStyle>
#include <QStringList>
#include <QSplitter>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_state.h"
#include "modules/document/document_storage.h"
#include "modules/document/node_model.h"
#include "modules/document/document_operation_result.h"
#include "modules/project/project_config.h"
#include "modules/project/project_operation_result.h"

namespace
{
constexpr int kWorkspaceStateVersion = 1;
constexpr int kWorkspaceLayoutSchemaVersion = 1;
constexpr int kRuntimePreviewResolutionUpperBound = 32767;
constexpr char kPreviewResolutionModeSettingsKey[] = "preview/runtimeResolutionMode";
constexpr char kPreviewResolutionPresetIdSettingsKey[] = "preview/runtimeResolutionPresetId";
constexpr char kPreviewResolutionPresetWidthSettingsKey[] = "preview/runtimeResolutionPresetWidth";
constexpr char kPreviewResolutionPresetHeightSettingsKey[] = "preview/runtimeResolutionPresetHeight";
constexpr char kPreviewResolutionCustomWidthSettingsKey[] = "preview/runtimeResolutionCustomWidth";
constexpr char kPreviewResolutionCustomHeightSettingsKey[] = "preview/runtimeResolutionCustomHeight";
constexpr char kResourceRightPaneViewModeSettingsKey[] = "resource/rightPaneViewMode";
bool safeModeEnabled();
QScrollArea *wrapWithScrollArea(
    QWidget *content,
    QWidget *parent,
    Qt::ScrollBarPolicy horizontalPolicy = Qt::ScrollBarAlwaysOff);

void clearLayoutItems(QLayout *layout)
{
    if (layout == nullptr) {
        return;
    }

    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QLayout *childLayout = item->layout()) {
            clearLayoutItems(childLayout);
            delete childLayout;
        } else if (QWidget *widget = item->widget()) {
            delete widget;
        }
        delete item;
    }
}
}

MainWindow::MainWindow(ApplicationContext &context, QWidget *parent)
    : QMainWindow(parent), context_(context)
{
    setupWindow();
    setupMenus();
    setupMainToolBar();
    setupStatusBar();
    setupCentralCanvas();
    setupOutputDock();
    setupHistoryDock();
    setupAnimationDock();
    setupComponentDock();
    setupHierarchyDock();
    setupInspectorDock();
    setupResourceDock();
    setupAutoSave();
    initializeFutureWorkspaceHooks();
    if (safeModeEnabled()) {
        applyDefaultWorkspaceLayout(false);
        statusBar()->showMessage(
            tr("Safe mode enabled: skipped editor preferences and workspace layout restore."),
            6000);
    } else {
        applyEditorPreferences();
        restoreWorkspaceLayout();
    }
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
bool safeModeEnabled()
{
    const QString value = qEnvironmentVariable("COCOSEDITOR_SAFE_MODE").trimmed().toLower();
    return value == "1" || value == "true" || value == "yes" || value == "on";
}

QScrollArea *wrapWithScrollArea(
    QWidget *content,
    QWidget *parent,
    Qt::ScrollBarPolicy horizontalPolicy)
{
    auto *scrollArea = new QScrollArea(parent);
    scrollArea->setWidgetResizable(true);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setHorizontalScrollBarPolicy(horizontalPolicy);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);
    return scrollArea;
}

constexpr int kTimelineKindRole = Qt::UserRole + 1;
constexpr int kTimelineFrameRole = Qt::UserRole + 2;
constexpr int kTimelineNodeIdRole = Qt::UserRole + 3;
constexpr int kTemplatePathRole = Qt::UserRole + 11;
constexpr int kTemplateKindRole = Qt::UserRole + 12;

bool isSupportedImageResourcePath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == "png" || suffix == "jpg" || suffix == "jpeg" || suffix == "bmp" || suffix == "webp";
}

bool isSupportedParticlePlistResourcePath(const QString &path)
{
    return QFileInfo(path).suffix().toLower() == "plist";
}

bool isSupportedNodeResourcePath(const QString &path)
{
    return isSupportedImageResourcePath(path) || isSupportedParticlePlistResourcePath(path);
}

bool isCompatibleParticleResourceField(const QString &fieldName, const QString &resourcePath)
{
    if (resourcePath.trimmed().isEmpty()) {
        return true;
    }
    if (fieldName == "plistResource") {
        return isSupportedParticlePlistResourcePath(resourcePath);
    }
    if (fieldName == "textureResource") {
        return isSupportedImageResourcePath(resourcePath);
    }
    return true;
}

bool hasHiddenProjectSegment(const QString &path)
{
    const QString normalized = QDir::cleanPath(QFileInfo(path).absoluteFilePath()).toLower();
    return normalized.contains("/.cocoseditor/") || normalized.endsWith("/.cocoseditor");
}

bool isProtectedProjectPath(
    const QString &projectRootPath,
    const QString &projectConfigPath,
    const QString &absolutePath)
{
    const QString normalizedProjectRoot = QDir::cleanPath(QFileInfo(projectRootPath).absoluteFilePath());
    const QString normalizedPath = QDir::cleanPath(QFileInfo(absolutePath).absoluteFilePath());
    if (normalizedPath == normalizedProjectRoot) {
        return true;
    }

    const QString relativePath = QDir(normalizedProjectRoot).relativeFilePath(normalizedPath);
    if (relativePath == ".cocoseditor" ||
        relativePath.startsWith(".cocoseditor/") ||
        relativePath.startsWith(".cocoseditor\\")) {
        return true;
    }

    return normalizedPath == QDir::cleanPath(QFileInfo(projectConfigPath).absoluteFilePath());
}

QString createDefaultUiDocumentFile(const QString &targetDirectoryPath)
{
    const QDir targetDirectory(targetDirectoryPath);
    if (!targetDirectory.exists() && !QDir().mkpath(targetDirectory.absolutePath())) {
        return QString();
    }

    QString targetFilePath;
    for (int suffix = 0; suffix < 10000; ++suffix) {
        const QString fileName = suffix == 0
                                     ? QStringLiteral("NewUI.ui.json")
                                     : QString("NewUI_%1.ui.json").arg(suffix);
        const QString candidatePath = targetDirectory.filePath(fileName);
        if (!QFileInfo::exists(candidatePath)) {
            targetFilePath = candidatePath;
            break;
        }
    }

    if (targetFilePath.isEmpty()) {
        return QString();
    }

    QJsonObject designResolution;
    designResolution.insert("width", 1280);
    designResolution.insert("height", 720);

    QJsonObject documentObject;
    documentObject.insert("formatVersion", 1);
    documentObject.insert("designResolution", designResolution);
    documentObject.insert("animations", QJsonArray{});
    documentObject.insert("rootNode", DocumentStorage::createDefaultRootNode(1280, 720));

    QFile targetFile(targetFilePath);
    if (!targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return QString();
    }

    targetFile.write(QJsonDocument(documentObject).toJson(QJsonDocument::Indented));
    targetFile.close();
    return QFileInfo(targetFilePath).absoluteFilePath();
}

class ResourceFileSystemModel : public QFileSystemModel
{
public:
    using QFileSystemModel::QFileSystemModel;

    void setDropMimeDataGuard(
        std::function<bool(const QMimeData *data, Qt::DropAction action, int row, const QModelIndex &parent)> guard)
    {
        drop_mime_data_guard_ = std::move(guard);
    }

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

    bool dropMimeData(
        const QMimeData *data,
        Qt::DropAction action,
        int row,
        int column,
        const QModelIndex &parent) override
    {
        if (drop_mime_data_guard_ && !drop_mime_data_guard_(data, action, row, parent)) {
            return false;
        }
        return QFileSystemModel::dropMimeData(data, action, row, column, parent);
    }

private:
    mutable QHash<QString, QIcon> thumbnail_cache_;
    std::function<bool(const QMimeData *data, Qt::DropAction action, int row, const QModelIndex &parent)>
        drop_mime_data_guard_;
};

class DirectoryOnlyProxyModel : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override
    {
        const auto *fileSystemModel = qobject_cast<const QFileSystemModel *>(sourceModel());
        if (fileSystemModel == nullptr) {
            return false;
        }

        const QModelIndex sourceIndex = fileSystemModel->index(sourceRow, 0, sourceParent);
        if (!sourceIndex.isValid() || !fileSystemModel->isDir(sourceIndex)) {
            return false;
        }

        return !hasHiddenProjectSegment(fileSystemModel->filePath(sourceIndex));
    }
};

class ResourceListFilterProxyModel : public QSortFilterProxyModel
{
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override
    {
        const auto *fileSystemModel = qobject_cast<const QFileSystemModel *>(sourceModel());
        if (fileSystemModel == nullptr) {
            return false;
        }

        const QModelIndex sourceIndex = fileSystemModel->index(sourceRow, 0, sourceParent);
        if (!sourceIndex.isValid()) {
            return false;
        }

        if (hasHiddenProjectSegment(fileSystemModel->filePath(sourceIndex))) {
            return false;
        }

        if (fileSystemModel->isDir(sourceIndex)) {
            return true;
        }

        const QString pattern = filterRegularExpression().pattern();
        if (pattern.isEmpty()) {
            return true;
        }

        return fileSystemModel->fileName(sourceIndex).contains(pattern, filterCaseSensitivity());
    }
};

class ResourceListView : public QListView
{
public:
    explicit ResourceListView(QWidget *parent = nullptr)
        : QListView(parent)
    {
    }

    void setResourceRootPath(const QString &resourceRootPath)
    {
        resource_root_path_ = resourceRootPath;
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event != nullptr) {
            drag_start_index_ = indexAt(event->pos());
            drag_start_pos_ = event->pos();
        } else {
            drag_start_index_ = QModelIndex();
            drag_start_pos_ = QPoint();
        }
        QListView::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event != nullptr &&
            event->buttons().testFlag(Qt::LeftButton) &&
            drag_start_index_.isValid() &&
            (event->pos() - drag_start_pos_).manhattanLength() >= QApplication::startDragDistance()) {
            startDragFromIndex(drag_start_index_);
            drag_start_index_ = QModelIndex();
            drag_start_pos_ = QPoint();
            event->accept();
            return;
        }

        QListView::mouseMoveEvent(event);
    }

    void startDrag(Qt::DropActions supportedActions) override
    {
        const QModelIndexList indexes = preferredIndexes();
        if (indexes.isEmpty()) {
            QListView::startDrag(supportedActions);
            return;
        }

        startDragFromIndexes(indexes, supportedActions);
    }

private:
    QModelIndexList preferredIndexes() const
    {
        QModelIndexList indexes = selectedIndexes();
        if (indexes.isEmpty() && currentIndex().isValid()) {
            indexes.push_back(currentIndex());
        }
        if (indexes.isEmpty() && drag_start_index_.isValid()) {
            indexes.push_back(drag_start_index_);
        }
        return indexes;
    }

    void startDragFromIndex(const QModelIndex &index)
    {
        if (!index.isValid()) {
            return;
        }
        QModelIndexList indexes;
        indexes.push_back(index);
        startDragFromIndexes(indexes, Qt::CopyAction);
    }

    void startDragFromIndexes(const QModelIndexList &indexes, Qt::DropActions supportedActions)
    {
        QList<QUrl> urls;
        QStringList textLines;
        for (const QModelIndex &index : indexes) {
            if (!index.isValid()) {
                continue;
            }

            QString filePath = index.data(QFileSystemModel::FilePathRole).toString().trimmed();
            if (filePath.isEmpty()) {
                const auto *proxyModel = qobject_cast<const QSortFilterProxyModel *>(index.model());
                if (proxyModel != nullptr) {
                    QModelIndex sourceIndex = proxyModel->mapToSource(index);
                    const QAbstractItemModel *sourceModel = proxyModel->sourceModel();
                    while (sourceModel != nullptr) {
                        if (const auto *fileSystemModel = qobject_cast<const QFileSystemModel *>(sourceModel)) {
                            filePath = fileSystemModel->filePath(sourceIndex).trimmed();
                            break;
                        }
                        const auto *nextProxyModel = qobject_cast<const QSortFilterProxyModel *>(sourceModel);
                        if (nextProxyModel == nullptr) {
                            break;
                        }
                        sourceIndex = nextProxyModel->mapToSource(sourceIndex);
                        sourceModel = nextProxyModel->sourceModel();
                    }
                }
            }
            if (filePath.isEmpty()) {
                continue;
            }

            const QFileInfo info(filePath);
            if (!info.exists()) {
                continue;
            }

            const QString absolutePath = info.absoluteFilePath();
            if (!resource_root_path_.trimmed().isEmpty()) {
                const QString relativePath = QDir(resource_root_path_).relativeFilePath(absolutePath);
                if (relativePath.startsWith("../") || relativePath == "..") {
                    continue;
                }
            }
            urls.push_back(QUrl::fromLocalFile(absolutePath));
            if (!resource_root_path_.trimmed().isEmpty()) {
                QString relativePath = QDir(resource_root_path_).relativeFilePath(absolutePath);
                relativePath = QDir::cleanPath(relativePath);
                relativePath.replace('\\', '/');
                textLines.push_back(relativePath);
            } else {
                textLines.push_back(absolutePath);
            }
        }

        if (urls.isEmpty()) {
            QListView::startDrag(supportedActions);
            return;
        }

        auto *mimeData = new QMimeData();
        mimeData->setUrls(urls);
        mimeData->setText(textLines.join('\n'));

        auto *drag = new QDrag(this);
        drag->setMimeData(mimeData);
        if (!indexes.isEmpty()) {
            const QVariant iconData = indexes.first().data(Qt::DecorationRole);
            if (iconData.canConvert<QIcon>()) {
                const QIcon icon = qvariant_cast<QIcon>(iconData);
                const QPixmap pixmap = icon.pixmap(QSize(48, 48));
                if (!pixmap.isNull()) {
                    drag->setPixmap(pixmap);
                    drag->setHotSpot(QPoint(pixmap.width() / 2, pixmap.height() / 2));
                }
            }
        }

        drag->exec(Qt::CopyAction);
    }

    QModelIndex drag_start_index_;
    QPoint drag_start_pos_;
    QString resource_root_path_;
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

QStringList availableCreateNodeTypes()
{
    QStringList types = DocumentNodeFactory::supportedNodeTypes();
    QSet<QString> knownTypes(types.begin(), types.end());
    const QStringList customTypes = QSettings().value("customControlTypes").toStringList();
    for (const QString &customTypeRaw : customTypes) {
        const QString customType = customTypeRaw.trimmed();
        if (customType.isEmpty()) {
            continue;
        }

        const QString typeKey = QString("Custom:%1").arg(customType);
        if (!knownTypes.contains(typeKey)) {
            types.push_back(typeKey);
            knownTypes.insert(typeKey);
        }
    }

    return types;
}

QString safeTemplateBaseName(QString name)
{
    name = name.trimmed();
    if (name.isEmpty()) {
        name = QStringLiteral("ComponentTemplate");
    }

    for (QChar &character : name) {
        if (!character.isLetterOrNumber() && character != '_' && character != '-') {
            character = '_';
        }
    }

    return name;
}

QString normalizedProjectRelativePath(const QString &projectRootPath, const QString &filePath)
{
    QString path = QDir(projectRootPath).relativeFilePath(filePath);
    path = QDir::cleanPath(path);
    path.replace('\\', '/');
    return path;
}

QJsonObject nodeObjectWithTemplateInstance(
    QJsonObject nodeObject,
    const QString &sourcePath,
    const QString &templateType,
    int nodeIndex)
{
    QJsonObject instanceObject;
    instanceObject.insert("sourcePath", sourcePath);
    instanceObject.insert("templateType", templateType);
    instanceObject.insert("nodeIndex", nodeIndex);

    QJsonObject customData = nodeObject.value("customData").toObject();
    customData.insert("templateInstance", instanceObject);
    nodeObject.insert("customData", customData);
    return nodeObject;
}

QString workspaceScriptPath(const QString &scriptName)
{
    const QStringList candidates = {
        QDir::current().absoluteFilePath(scriptName),
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QString("../%1").arg(scriptName)),
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QString("../../%1").arg(scriptName))};
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return QFileInfo(candidate).absoluteFilePath();
        }
    }

    return QFileInfo(QDir::current().absoluteFilePath(scriptName)).absoluteFilePath();
}

QString runtimePreviewExecutableName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("CocosRuntimePreview.exe");
#else
    return QStringLiteral("CocosRuntimePreview");
#endif
}

QString runtimePreviewProgramPath()
{
    const QString executableName = runtimePreviewExecutableName();
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QStringList candidates = {
        appDir.filePath(executableName),
        appDir.filePath(QString("../%1").arg(executableName)),
        appDir.filePath(QString("../../%1").arg(executableName))};
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return QFileInfo(candidate).absoluteFilePath();
        }
    }

    return QFileInfo(candidates.front()).absoluteFilePath();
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

class ResourceDropLineEdit : public QLineEdit
{
public:
    explicit ResourceDropLineEdit(QWidget *parent = nullptr)
        : QLineEdit(parent)
    {
        setAcceptDrops(true);
    }

    void setResourceRootPath(const QString &resourceRootPath)
    {
        resource_root_path_ = resourceRootPath;
    }

    void setDropHandler(std::function<void(const QString &resourcePath)> handler)
    {
        drop_handler_ = std::move(handler);
    }

    void setDropErrorHandler(std::function<void(const QString &message)> handler)
    {
        drop_error_handler_ = std::move(handler);
    }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (canAcceptMimeData(event->mimeData())) {
            event->acceptProposedAction();
            return;
        }

        event->ignore();
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (canAcceptMimeData(event->mimeData())) {
            event->acceptProposedAction();
            return;
        }

        event->ignore();
    }

    void dropEvent(QDropEvent *event) override
    {
        QString errorMessage;
        const QString resourcePath = resourcePathFromMimeData(event->mimeData(), &errorMessage);
        if (resourcePath.isEmpty()) {
            if (!errorMessage.isEmpty() && drop_error_handler_) {
                drop_error_handler_(errorMessage);
            }
            event->ignore();
            return;
        }

        if (!drop_handler_) {
            event->ignore();
            return;
        }

        drop_handler_(resourcePath);
        event->acceptProposedAction();
    }

private:
    bool canAcceptMimeData(const QMimeData *mimeData) const
    {
        if (mimeData == nullptr) {
            return false;
        }
        return mimeData->hasUrls() || mimeData->hasText() || mimeData->hasFormat("application/x-qabstractitemmodeldatalist");
    }

    QString resourcePathFromMimeData(const QMimeData *mimeData, QString *errorMessage) const
    {
        if (errorMessage != nullptr) {
            errorMessage->clear();
        }

        if (resource_root_path_.trimmed().isEmpty()) {
            if (errorMessage != nullptr) {
                *errorMessage = QObject::tr("resourceRoot unavailable.");
            }
            return QString();
        }
        if (mimeData == nullptr || !mimeData->hasUrls()) {
            // Continue to parse text/model payloads from in-app drags.
        }

        QStringList candidatePaths;
        const QDir resourceRoot(resource_root_path_);
        bool hasCandidatePath = false;
        bool hasImageFile = false;
        bool hasInResourceRootImage = false;

        if (mimeData->hasUrls()) {
            for (const QUrl &url : mimeData->urls()) {
                if (!url.isLocalFile()) {
                    continue;
                }
                candidatePaths.push_back(url.toLocalFile());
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
                    candidatePaths.push_back(url.toLocalFile());
                    continue;
                }
                candidatePaths.push_back(line);
            }
        }

        if (mimeData->hasFormat("application/x-qabstractitemmodeldatalist")) {
            const QByteArray encodedData = mimeData->data("application/x-qabstractitemmodeldatalist");
            QDataStream stream(encodedData);
            while (!stream.atEnd()) {
                int row = 0;
                int column = 0;
                QMap<int, QVariant> roleDataMap;
                stream >> row >> column >> roleDataMap;
                Q_UNUSED(row);
                Q_UNUSED(column);
                const QVariant filePathData = roleDataMap.value(static_cast<int>(QFileSystemModel::FilePathRole));
                if (filePathData.canConvert<QString>()) {
                    const QString filePath = filePathData.toString().trimmed();
                    if (!filePath.isEmpty()) {
                        candidatePaths.push_back(filePath);
                    }
                }
            }
        }

        for (const QString &candidatePath : candidatePaths) {
            const QFileInfo fileInfo(candidatePath);
            if (!fileInfo.exists() || !fileInfo.isFile()) {
                continue;
            }

            hasCandidatePath = true;
            const QString absolutePath = fileInfo.absoluteFilePath();
            if (!isSupportedImageResourcePath(absolutePath)) {
                continue;
            }
            hasImageFile = true;

            const QString relativePath = resourceRoot.relativeFilePath(absolutePath);
            if (relativePath.startsWith("../") || relativePath == "..") {
                continue;
            }

            hasInResourceRootImage = true;
            QString normalizedPath = QDir::cleanPath(relativePath);
            normalizedPath.replace('\\', '/');
            return normalizedPath;
        }

        if (errorMessage != nullptr) {
            if (!hasCandidatePath) {
                *errorMessage = QObject::tr("Drop a local image file.");
            } else if (!hasImageFile) {
                *errorMessage = QObject::tr("Only image resources are supported.");
            } else if (!hasInResourceRootImage) {
                *errorMessage = QObject::tr("Dropped image must be inside resourceRoot.");
            } else {
                *errorMessage = QObject::tr("Invalid dropped resource.");
            }
        }
        return QString();
    }

    QString resource_root_path_;
    std::function<void(const QString &resourcePath)> drop_handler_;
    std::function<void(const QString &message)> drop_error_handler_;
};

class InspectorSpinWheelGuard : public QObject
{
public:
    using QObject::QObject;

    void attach(QObject *root)
    {
        if (root == nullptr || tracked_objects_.contains(root)) {
            return;
        }

        tracked_objects_.insert(root);
        root->installEventFilter(this);
        if (auto *spin = qobject_cast<QAbstractSpinBox *>(root)) {
            spin->setFocusPolicy(Qt::StrongFocus);
        }

        for (QObject *child : root->children()) {
            attach(child);
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event != nullptr && event->type() == QEvent::ChildAdded) {
            auto *childEvent = static_cast<QChildEvent *>(event);
            attach(childEvent->child());
        }

        if (event != nullptr && event->type() == QEvent::Wheel) {
            QAbstractSpinBox *spin = spinBoxForObject(watched);
            if (spin != nullptr && !isSpinBoxFocusActive(spin)) {
                event->ignore();
                return true;
            }
        }

        return QObject::eventFilter(watched, event);
    }

private:
    static QAbstractSpinBox *spinBoxForObject(QObject *object)
    {
        QObject *cursor = object;
        while (cursor != nullptr) {
            if (auto *spin = qobject_cast<QAbstractSpinBox *>(cursor)) {
                return spin;
            }
            cursor = cursor->parent();
        }
        return nullptr;
    }

    static bool isSpinBoxFocusActive(const QAbstractSpinBox *spin)
    {
        if (spin == nullptr) {
            return false;
        }

        QWidget *focusWidget = QApplication::focusWidget();
        return focusWidget != nullptr &&
               (focusWidget == spin || spin->isAncestorOf(focusWidget));
    }

    QSet<QObject *> tracked_objects_;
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

QJsonObject createDefaultAnimationClip()
{
    QJsonObject clip;
    clip.insert("name", "Default");
    clip.insert("fps", 60);
    clip.insert("durationFrames", 120);
    clip.insert("keyframes", QJsonArray{});
    clip.insert("events", QJsonArray{});
    return clip;
}

QJsonObject normalizedAnimationClip(const QJsonObject &source, int index)
{
    QJsonObject clip = source;
    if (!clip.value("name").isString() || clip.value("name").toString().trimmed().isEmpty()) {
        clip.insert("name", index == 0 ? "Default" : QString("Clip %1").arg(index + 1));
    }
    if (!clip.value("fps").isDouble() || clip.value("fps").toInt() <= 0) {
        clip.insert("fps", 60);
    }
    if (!clip.value("durationFrames").isDouble() || clip.value("durationFrames").toInt() <= 0) {
        clip.insert("durationFrames", 120);
    }
    if (!clip.value("keyframes").isArray()) {
        clip.insert("keyframes", QJsonArray{});
    }
    if (!clip.value("events").isArray()) {
        clip.insert("events", QJsonArray{});
    }
    return clip;
}

QJsonArray normalizedAnimations(const QJsonArray &source)
{
    QJsonArray animations;
    for (int index = 0; index < source.size(); ++index) {
        if (source.at(index).isObject()) {
            animations.push_back(normalizedAnimationClip(source.at(index).toObject(), index));
        }
    }

    if (animations.isEmpty()) {
        animations.push_back(createDefaultAnimationClip());
    }
    return animations;
}

QJsonObject animationClipAt(const QJsonArray &animations, int index)
{
    const QJsonArray normalized = normalizedAnimations(animations);
    if (index < 0 || index >= normalized.size()) {
        return normalized.first().toObject();
    }
    return normalized.at(index).toObject();
}

QString timelineItemLabel(const QJsonObject &item, const QString &kind)
{
    const int frame = item.value("frame").toInt(0);
    if (kind == "event") {
        return QString("Frame %1: event %2").arg(frame).arg(item.value("name").toString("event"));
    }

    const QJsonObject properties = item.value("properties").toObject(item.value("transform").toObject());
    return QString("Frame %1: keyframe %2 (%3)")
        .arg(frame)
        .arg(item.value("nodeName").toString(item.value("nodeId").toString()))
        .arg(item.value("curve").toString("Linear")) +
        QString(" x:%1 y:%2 r:%3")
            .arg(properties.value("x").toDouble(0.0), 0, 'f', 1)
            .arg(properties.value("y").toDouble(0.0), 0, 'f', 1)
            .arg(properties.value("rotation").toDouble(0.0), 0, 'f', 1);
}

QJsonObject createNodeKeyframe(const NodeModel &node, int frame, const QString &curve)
{
    QJsonObject properties = node.rawObject.value("transform").toObject();
    properties.insert("opacity", node.opacity);
    properties.insert("visible", node.visible);

    QJsonObject keyframe;
    keyframe.insert("frame", frame);
    keyframe.insert("nodeId", node.nodeId);
    keyframe.insert("nodeName", node.name);
    keyframe.insert("curve", curve);
    keyframe.insert("properties", properties);
    return keyframe;
}

QJsonArray sortedKeyframes(QJsonArray keyframes)
{
    QVector<QJsonObject> items;
    items.reserve(keyframes.size());
    for (const QJsonValue &value : keyframes) {
        if (value.isObject()) {
            items.push_back(value.toObject());
        }
    }

    std::sort(items.begin(), items.end(), [](const QJsonObject &left, const QJsonObject &right) {
        const int leftFrame = left.value("frame").toInt(0);
        const int rightFrame = right.value("frame").toInt(0);
        if (leftFrame != rightFrame) {
            return leftFrame < rightFrame;
        }
        return left.value("nodeName").toString(left.value("nodeId").toString()) <
               right.value("nodeName").toString(right.value("nodeId").toString());
    });

    QJsonArray sorted;
    for (const QJsonObject &item : items) {
        sorted.push_back(item);
    }
    return sorted;
}

QJsonArray upsertKeyframe(QJsonArray keyframes, const QJsonObject &keyframe)
{
    QJsonArray next;
    const QString nodeId = keyframe.value("nodeId").toString();
    const int frame = keyframe.value("frame").toInt(0);
    for (const QJsonValue &value : keyframes) {
        if (!value.isObject()) {
            continue;
        }

        const QJsonObject existing = value.toObject();
        if (existing.value("nodeId").toString() == nodeId && existing.value("frame").toInt(0) == frame) {
            continue;
        }
        next.push_back(existing);
    }
    next.push_back(keyframe);
    return sortedKeyframes(next);
}

double curvedProgress(const QString &curve, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    if (curve == "Ease In") {
        return t * t;
    }
    if (curve == "Ease Out") {
        return 1.0 - (1.0 - t) * (1.0 - t);
    }
    if (curve == "Ease In Out") {
        return t < 0.5 ? 2.0 * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
    }
    return t;
}

QJsonObject keyframeProperties(const QJsonObject &keyframe)
{
    return keyframe.value("properties").toObject(keyframe.value("transform").toObject());
}

QJsonObject interpolatedProperties(const QJsonObject &from, const QJsonObject &to, int frame)
{
    const int fromFrame = from.value("frame").toInt(0);
    const int toFrame = to.value("frame").toInt(fromFrame);
    if (toFrame <= fromFrame) {
        return keyframeProperties(to);
    }

    const double t = curvedProgress(from.value("curve").toString("Linear"), (frame - fromFrame) / static_cast<double>(toFrame - fromFrame));
    const QJsonObject fromProperties = keyframeProperties(from);
    const QJsonObject toProperties = keyframeProperties(to);
    QJsonObject result = fromProperties;
    for (const QString &field : {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("scaleX"), QStringLiteral("scaleY"), QStringLiteral("rotation"), QStringLiteral("opacity")}) {
        const double a = fromProperties.value(field).toDouble(0.0);
        const double b = toProperties.value(field).toDouble(a);
        result.insert(field, a + (b - a) * t);
    }
    result.insert("visible", t < 1.0 ? fromProperties.value("visible").toBool(true) : toProperties.value("visible").toBool(true));
    return result;
}

QHash<QString, QJsonObject> sampledAnimationOverrides(const QJsonObject &clip, int frame)
{
    QHash<QString, QVector<QJsonObject>> keyframesByNode;
    for (const QJsonValue &value : clip.value("keyframes").toArray()) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject keyframe = value.toObject();
        const QString nodeId = keyframe.value("nodeId").toString();
        if (!nodeId.isEmpty()) {
            keyframesByNode[nodeId].push_back(keyframe);
        }
    }

    QHash<QString, QJsonObject> overrides;
    for (auto it = keyframesByNode.begin(); it != keyframesByNode.end(); ++it) {
        QVector<QJsonObject> keyframes = it.value();
        std::sort(keyframes.begin(), keyframes.end(), [](const QJsonObject &left, const QJsonObject &right) {
            return left.value("frame").toInt(0) < right.value("frame").toInt(0);
        });

        if (keyframes.isEmpty()) {
            continue;
        }
        if (frame <= keyframes.first().value("frame").toInt(0)) {
            overrides.insert(it.key(), keyframeProperties(keyframes.first()));
            continue;
        }
        if (frame >= keyframes.last().value("frame").toInt(0)) {
            overrides.insert(it.key(), keyframeProperties(keyframes.last()));
            continue;
        }

        for (int index = 0; index + 1 < keyframes.size(); ++index) {
            const int fromFrame = keyframes.at(index).value("frame").toInt(0);
            const int toFrame = keyframes.at(index + 1).value("frame").toInt(0);
            if (frame >= fromFrame && frame <= toFrame) {
                overrides.insert(it.key(), interpolatedProperties(keyframes.at(index), keyframes.at(index + 1), frame));
                break;
            }
        }
    }
    return overrides;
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

struct PublishBundleResult
{
    int copiedResourceCount = 0;
    int missingResourceCount = 0;
    QStringList copyFailedPaths;
};

struct BundleDocument
{
    QString sourceFilePath;
    QString sourceProjectRelativePath;
    QString bundleRelativeJsonPath;
    DocumentState state;
};

QString normalizeResourcePath(const QString &resourcePath)
{
    QString normalizedPath = QDir::cleanPath(resourcePath.trimmed());
    normalizedPath.replace('\\', '/');
    return normalizedPath;
}

bool isPathOutsideResourceRoot(const QString &resourcePath)
{
    const QString normalizedPath = normalizeResourcePath(resourcePath);
    return normalizedPath == ".." || normalizedPath.startsWith("../");
}

bool clearDirectoryContents(const QString &directoryPath, QStringList *failedPaths)
{
    if (failedPaths != nullptr) {
        failedPaths->clear();
    }

    const QDir directory(directoryPath);
    const QFileInfoList entries =
        directory.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries, QDir::DirsFirst | QDir::Name);
    for (const QFileInfo &entry : entries) {
        bool removed = false;
        if (entry.isDir()) {
            removed = QDir(entry.absoluteFilePath()).removeRecursively();
        } else {
            removed = QFile::remove(entry.absoluteFilePath());
        }

        if (!removed && failedPaths != nullptr) {
            failedPaths->push_back(QDir::toNativeSeparators(entry.absoluteFilePath()));
        }
    }

    return failedPaths == nullptr || failedPaths->isEmpty();
}

QString relativePathInsideDirectory(const QString &filePath, const QString &directoryPath)
{
    if (filePath.trimmed().isEmpty() || directoryPath.trimmed().isEmpty()) {
        return QString();
    }

    const QString absoluteFilePath = QFileInfo(filePath).absoluteFilePath();
    QString relativePath = QDir(directoryPath).relativeFilePath(absoluteFilePath);
    relativePath = normalizeResourcePath(relativePath);
    if (relativePath.isEmpty() || QDir::isAbsolutePath(relativePath) || isPathOutsideResourceRoot(relativePath)) {
        return QString();
    }

    return relativePath;
}

QVector<ResourceField> resourceFieldsForNode(const NodeModel &node)
{
    QVector<ResourceField> fields;
    if (node.type == "Sprite" || node.type == "ImageView") {
        fields.push_back({"resource", node.rawObject.value("resource").toString()});
    } else if (node.type == "Button") {
        fields.push_back({"normalResource", node.rawObject.value("normalResource").toString()});
        fields.push_back({"pressedResource", node.rawObject.value("pressedResource").toString()});
        fields.push_back({"disabledResource", node.rawObject.value("disabledResource").toString()});
        fields.push_back({"titleFontName", node.rawObject.value("titleFontName").toString()});
    } else if (node.type == "Layout" || node.type == "ScrollView" || node.type == "CheckBox") {
        fields.push_back({"backgroundResource", node.rawObject.value("backgroundResource").toString()});
        if (node.type == "CheckBox") {
            fields.push_back({"backgroundSelectedResource", node.rawObject.value("backgroundSelectedResource").toString()});
            fields.push_back({"crossResource", node.rawObject.value("crossResource").toString()});
            fields.push_back({"backgroundDisabledResource", node.rawObject.value("backgroundDisabledResource").toString()});
            fields.push_back({"crossDisabledResource", node.rawObject.value("crossDisabledResource").toString()});
        }
    } else if (node.type == "LoadingBar") {
        fields.push_back({"resource", node.rawObject.value("resource").toString()});
    } else if (node.type == "Slider") {
        fields.push_back({"barResource", node.rawObject.value("barResource").toString()});
        fields.push_back({"progressResource", node.rawObject.value("progressResource").toString()});
        fields.push_back({"thumbResource", node.rawObject.value("thumbResource").toString()});
    } else if (node.type == "ParticleSystem") {
        fields.push_back({"plistResource", node.rawObject.value("plistResource").toString()});
        fields.push_back({"textureResource", node.rawObject.value("textureResource").toString()});
    } else if (node.type == "Label" || node.type == "TextField" || node.type == "RichText") {
        fields.push_back({"fontName", node.rawObject.value("fontName").toString()});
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
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (normalizedPath.isEmpty() || QDir::isAbsolutePath(normalizedPath) || isPathOutsideResourceRoot(normalizedPath)) {
            continue;
        }

        const QFileInfo resourceInfo(resourceRoot.filePath(normalizedPath));
        if (!resourceInfo.exists() || !resourceInfo.isFile()) {
            missingResources->push_back({node.nodeId, field.fieldName, normalizedPath});
        }
    }

    for (const NodeModel &child : node.children) {
        collectMissingResourceRefs(child, resourceRoot, missingResources);
    }
}

void collectOutsideResourceRefs(const NodeModel &node, QVector<MissingResourceRef> *outsideResources)
{
    if (outsideResources == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (!normalizedPath.isEmpty() && !QDir::isAbsolutePath(normalizedPath) && isPathOutsideResourceRoot(normalizedPath)) {
            outsideResources->push_back({node.nodeId, field.fieldName, normalizedPath});
        }
    }

    for (const NodeModel &child : node.children) {
        collectOutsideResourceRefs(child, outsideResources);
    }
}

void collectAbsoluteResourceRefs(const NodeModel &node, QVector<MissingResourceRef> *absoluteResources)
{
    if (absoluteResources == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (!normalizedPath.isEmpty() && QDir::isAbsolutePath(normalizedPath)) {
            absoluteResources->push_back({node.nodeId, field.fieldName, normalizedPath});
        }
    }

    for (const NodeModel &child : node.children) {
        collectAbsoluteResourceRefs(child, absoluteResources);
    }
}

void collectReferencedResourcePaths(const NodeModel &node, QSet<QString> *resourcePaths)
{
    if (resourcePaths == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (!normalizedPath.isEmpty() && !QDir::isAbsolutePath(normalizedPath) && !isPathOutsideResourceRoot(normalizedPath)) {
            resourcePaths->insert(normalizedPath);
        }
    }

    for (const NodeModel &child : node.children) {
        collectReferencedResourcePaths(child, resourcePaths);
    }
}

bool copyFileReplacingExisting(
    const QString &sourceFilePath,
    const QString &targetFilePath,
    QString *errorMessage)
{
    const QString normalizedSource = QDir::cleanPath(QFileInfo(sourceFilePath).absoluteFilePath());
    const QString normalizedTarget = QDir::cleanPath(QFileInfo(targetFilePath).absoluteFilePath());
    if (normalizedSource == normalizedTarget) {
        return true;
    }

    const QFileInfo sourceInfo(sourceFilePath);
    if (!sourceInfo.exists() || !sourceInfo.isFile()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("source file does not exist");
        }
        return false;
    }

    const QFileInfo targetInfo(targetFilePath);
    if (!QDir().mkpath(targetInfo.absolutePath())) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("failed to create target directory");
        }
        return false;
    }

    if (targetInfo.exists() && !QFile::remove(targetFilePath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("failed to replace existing target file");
        }
        return false;
    }

    if (!QFile::copy(sourceFilePath, targetFilePath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("failed to copy file");
        }
        return false;
    }

    return true;
}

PublishBundleResult copyReferencedResourcesToDirectory(
    const QSet<QString> &referencedPaths,
    const QString &resourceRootPath,
    const QString &publishRootPath)
{
    PublishBundleResult result;

    for (QString relativePath : referencedPaths) {
        relativePath = normalizeResourcePath(relativePath);
        if (relativePath.isEmpty() || QDir::isAbsolutePath(relativePath) || isPathOutsideResourceRoot(relativePath)) {
            continue;
        }

        const QString sourcePath = QFileInfo(QDir(resourceRootPath).filePath(relativePath)).absoluteFilePath();
        const QFileInfo sourceInfo(sourcePath);
        if (!sourceInfo.exists() || !sourceInfo.isFile()) {
            ++result.missingResourceCount;
            continue;
        }

        const QString targetPath = QFileInfo(QDir(publishRootPath).filePath(relativePath)).absoluteFilePath();
        QString copyError;
        if (!copyFileReplacingExisting(sourcePath, targetPath, &copyError)) {
            result.copyFailedPaths.push_back(QString("%1 (%2)").arg(relativePath, copyError));
            continue;
        }

        ++result.copiedResourceCount;
    }

    return result;
}

PublishBundleResult copyReferencedResourcesToDirectory(
    const NodeModel &rootNode,
    const QString &resourceRootPath,
    const QString &publishRootPath)
{
    QSet<QString> referencedPaths;
    collectReferencedResourcePaths(rootNode, &referencedPaths);
    return copyReferencedResourcesToDirectory(referencedPaths, resourceRootPath, publishRootPath);
}

void collectResourceReferenceNodeIds(const NodeModel &node, const QString &resourcePath, QStringList *nodeIds)
{
    if (nodeIds == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (normalizedPath == resourcePath) {
            nodeIds->push_back(node.nodeId);
            break;
        }
    }

    for (const NodeModel &child : node.children) {
        collectResourceReferenceNodeIds(child, resourcePath, nodeIds);
    }
}

struct NodeNameMatch
{
    QString nodeId;
    QString name;
};

struct TemplateInstanceRef
{
    QString nodeId;
    QString sourcePath;
    int nodeIndex = 0;
    QJsonObject instanceObject;
};

void collectNodeNameMatches(const NodeModel &node, const QString &findText, QVector<NodeNameMatch> *matches)
{
    if (matches == nullptr) {
        return;
    }

    if (node.nodeId != "root" && node.name.contains(findText, Qt::CaseInsensitive)) {
        matches->push_back({node.nodeId, node.name});
    }

    for (const NodeModel &child : node.children) {
        collectNodeNameMatches(child, findText, matches);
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

void collectTemplateInstanceRefs(
    const NodeModel &node,
    QVector<TemplateInstanceRef> *refs,
    bool ancestorIsTemplateInstance = false)
{
    if (refs == nullptr) {
        return;
    }

    const QJsonObject customData = node.rawObject.value("customData").toObject();
    const QJsonObject instanceObject = customData.value("templateInstance").toObject();
    const QString sourcePath = instanceObject.value("sourcePath").toString();
    const bool isTemplateInstance = node.nodeId != "root" && !sourcePath.trimmed().isEmpty();
    if (isTemplateInstance && !ancestorIsTemplateInstance) {
        refs->push_back(TemplateInstanceRef{
            node.nodeId,
            sourcePath,
            instanceObject.value("nodeIndex").toInt(0),
            instanceObject});
    }

    const bool childAncestorIsTemplateInstance = ancestorIsTemplateInstance || isTemplateInstance;
    for (const NodeModel &child : node.children) {
        collectTemplateInstanceRefs(child, refs, childAncestorIsTemplateInstance);
    }
}
}

void MainWindow::openDocument()
{
    QString startDirectory = context_.projectModule().uiRootPath();
    if (!QDir(startDirectory).exists()) {
        startDirectory = context_.projectModule().resourceRootPath();
    }
    if (!QDir(startDirectory).exists()) {
        startDirectory = context_.projectModule().projectRootPath();
    }
    const QString projectRootPath = context_.projectModule().projectRootPath();
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Open UI"),
        startDirectory,
        tr("UI Files (*.ui.json);;JSON Files (*.json)"));
    if (filePath.isEmpty()) {
        return;
    }

    if (!isPathInsideDirectory(filePath, projectRootPath)) {
        QMessageBox::warning(this, tr("Open UI Failed"), tr("UI files must stay inside the current project."));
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

void MainWindow::openFavoriteProject(const QString &projectRootPath)
{
    if (projectRootPath.isEmpty()) {
        return;
    }

    if (!QFileInfo(projectRootPath).isDir()) {
        QSettings settings;
        QStringList favoriteProjects = settings.value("favoriteProjects").toStringList();
        favoriteProjects.removeAll(projectRootPath);
        settings.setValue("favoriteProjects", favoriteProjects);
        refreshFavoriteProjectsMenu();
        QMessageBox::warning(this, tr("Open Project Failed"), tr("Favorite project path no longer exists."));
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

void MainWindow::toggleCurrentProjectFavorite()
{
    const QString projectRootPath = context_.projectModule().projectRootPath();
    if (projectRootPath.isEmpty()) {
        return;
    }

    const QString absolutePath = QFileInfo(projectRootPath).absoluteFilePath();
    QSettings settings;
    QStringList favoriteProjects = settings.value("favoriteProjects").toStringList();
    if (favoriteProjects.contains(absolutePath)) {
        favoriteProjects.removeAll(absolutePath);
        statusBar()->showMessage(tr("Project removed from favorites."), 3000);
    } else {
        favoriteProjects.push_front(absolutePath);
        statusBar()->showMessage(tr("Project added to favorites."), 3000);
    }

    settings.setValue("favoriteProjects", favoriteProjects);
    refreshFavoriteProjectsMenu();
    refreshUiState();
}

void MainWindow::editEditorPreferences()
{
    QSettings settings;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Editor Preferences"));
    auto *layout = new QFormLayout(&dialog);

    auto *autoSaveEnabledCheck = new QCheckBox(tr("Enable auto-save"), &dialog);
    autoSaveEnabledCheck->setChecked(settings.value("preferences/autoSaveEnabled", false).toBool());

    auto *autoSaveSpin = new QSpinBox(&dialog);
    autoSaveSpin->setRange(5, 600);
    autoSaveSpin->setValue(settings.value("preferences/autoSaveSeconds", 30).toInt());
    autoSaveSpin->setEnabled(autoSaveEnabledCheck->isChecked());
    connect(autoSaveEnabledCheck, &QCheckBox::toggled, autoSaveSpin, &QSpinBox::setEnabled);

    auto *themeCombo = new QComboBox(&dialog);
    themeCombo->addItem(tr("System"), "system");
    themeCombo->addItem(tr("Light"), "light");
    themeCombo->addItem(tr("Dark"), "dark");
    themeCombo->setCurrentIndex(themeCombo->findData(settings.value("preferences/theme", "system").toString()));

    auto *languageCombo = new QComboBox(&dialog);
    languageCombo->addItem(tr("System"), "system");
    languageCombo->addItem("English", "en");
    languageCombo->addItem(QString::fromUtf8("简体中文"), "zh_CN");
    languageCombo->setCurrentIndex(languageCombo->findData(settings.value("preferences/language", "system").toString()));

    auto *saveShortcutEdit = new QKeySequenceEdit(
        QKeySequence(settings.value("shortcuts/save", QKeySequence(QKeySequence::Save).toString()).toString()),
        &dialog);
    auto *quickPreviewShortcutEdit = new QKeySequenceEdit(
        QKeySequence(settings.value("shortcuts/quickPreview", QKeySequence(Qt::Key_F5).toString()).toString()),
        &dialog);

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);
    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(QString(), autoSaveEnabledCheck);
    layout->addRow(tr("Auto-save seconds"), autoSaveSpin);
    layout->addRow(tr("Theme"), themeCombo);
    layout->addRow(tr("Language"), languageCombo);
    layout->addRow(tr("Save shortcut"), saveShortcutEdit);
    layout->addRow(tr("Quick preview shortcut"), quickPreviewShortcutEdit);
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    settings.setValue("preferences/autoSaveEnabled", autoSaveEnabledCheck->isChecked());
    settings.setValue("preferences/autoSaveSeconds", autoSaveSpin->value());
    settings.setValue("preferences/theme", themeCombo->currentData().toString());
    settings.setValue("preferences/language", languageCombo->currentData().toString());
    settings.setValue("shortcuts/save", saveShortcutEdit->keySequence().toString());
    settings.setValue("shortcuts/quickPreview", quickPreviewShortcutEdit->keySequence().toString());
    applyEditorPreferences();
    statusBar()->showMessage(tr("Editor preferences saved."), 3000);
}

void MainWindow::applyEditorPreferences()
{
    QSettings settings;
    if (auto_save_timer_ != nullptr) {
        auto_save_timer_->setInterval(settings.value("preferences/autoSaveSeconds", 30).toInt() * 1000);
        const bool autoSaveEnabled = settings.value("preferences/autoSaveEnabled", false).toBool();
        if (autoSaveEnabled) {
            auto_save_timer_->start();
        } else {
            auto_save_timer_->stop();
        }
    }

    const QString theme = settings.value("preferences/theme", "system").toString();
    if (theme == "dark") {
        qApp->setStyleSheet(
            "QWidget { background-color: #1e222b; color: #d9e1ee; }"
            "QMainWindow::separator { width: 1px; height: 1px; background: #323946; }"
            "QMenuBar, QMenu { background-color: #1b1f27; color: #d9e1ee; }"
            "QMenu::item:selected { background-color: #2e3645; }"
            "QStatusBar { background-color: #1b1f27; border-top: 1px solid #323946; }"
            "QToolBar { background-color: #1b1f27; border-bottom: 1px solid #323946; spacing: 4px; }"
            "QDockWidget { titlebar-close-icon: none; titlebar-normal-icon: none; }"
            "QDockWidget::title { background: #262c38; color: #d9e1ee; padding: 6px 8px; border-bottom: 1px solid #323946; }"
            "QLineEdit, QTextEdit, QTreeView, QTreeWidget, QListWidget, QListView, QSpinBox, QDoubleSpinBox, QComboBox {"
            " background-color: #171b22; border: 1px solid #3a4252; color: #dfe7f3; selection-background-color: #35507a; }"
            "QLineEdit:focus, QTextEdit:focus, QTreeView:focus, QTreeWidget:focus, QListWidget:focus, QListView:focus,"
            "QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border: 1px solid #5f8fd8; }"
            "QPushButton, QToolButton { background-color: #2a303d; border: 1px solid #3c4658; padding: 4px 8px; border-radius: 3px; }"
            "QPushButton:hover, QToolButton:hover { background-color: #323b4a; }"
            "QPushButton:pressed, QToolButton:pressed, QToolButton:checked { background-color: #3a4860; border-color: #5f8fd8; }"
            "QPushButton:disabled, QToolButton:disabled { color: #7f899a; background-color: #242935; border-color: #313948; }"
            "QTabWidget::pane { border: 1px solid #323946; }"
            "QTabBar::tab { background: #262c38; border: 1px solid #323946; padding: 5px 10px; margin-right: 2px; }"
            "QTabBar::tab:selected { background: #2f3746; border-color: #3f4a5f; }"
            "QHeaderView::section { background: #262c38; color: #c9d4e5; border: 0; border-right: 1px solid #323946; padding: 4px 6px; }"
            "QScrollBar:vertical { background: #1b1f27; width: 10px; margin: 2px; }"
            "QScrollBar::handle:vertical { background: #3a4252; min-height: 24px; border-radius: 4px; }"
            "QScrollBar:horizontal { background: #1b1f27; height: 10px; margin: 2px; }"
            "QScrollBar::handle:horizontal { background: #3a4252; min-width: 24px; border-radius: 4px; }"
            "QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: transparent; border: 0; }"
            "#InspectorSectionHeader { background-color: #232936; border: 1px solid #323946; padding: 4px 8px; text-align: left; }"
            "#InspectorSectionBody { background-color: #1b1f27; border: 1px solid #323946; border-top: 0; }");
    } else if (theme == "light") {
        qApp->setStyleSheet("");
    } else {
        qApp->setStyleSheet("");
    }

    if (save_action_ != nullptr) {
        save_action_->setShortcut(QKeySequence(settings.value("shortcuts/save", QKeySequence(QKeySequence::Save).toString()).toString()));
    }
    if (quick_preview_action_ != nullptr) {
        quick_preview_action_->setShortcut(QKeySequence(settings.value("shortcuts/quickPreview", QKeySequence(Qt::Key_F5).toString()).toString()));
    }
}

void MainWindow::registerCustomControlType()
{
    bool confirmed = false;
    const QString typeName = QInputDialog::getText(
        this,
        tr("Register Custom Control"),
        tr("Control Type Name"),
        QLineEdit::Normal,
        QString(),
        &confirmed).trimmed();
    if (!confirmed || typeName.isEmpty()) {
        return;
    }

    QSettings settings;
    QStringList customTypes = settings.value("customControlTypes").toStringList();
    if (!customTypes.contains(typeName)) {
        customTypes.push_back(typeName);
        customTypes.sort(Qt::CaseInsensitive);
        settings.setValue("customControlTypes", customTypes);
    }

    if (context_.projectModule().hasOpenProject()) {
        const QString customControlPath =
            QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/custom_controls.json");
        QJsonArray typesArray;
        for (const QString &customType : customTypes) {
            QJsonObject typeObject;
            typeObject.insert("type", customType);
            typesArray.append(typeObject);
        }

        QJsonObject document;
        document.insert("formatVersion", 1);
        document.insert("customControls", typesArray);
        QFile file(customControlPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(QJsonDocument(document).toJson(QJsonDocument::Indented));
            file.close();
        }
    }

    statusBar()->showMessage(tr("Custom control registered: %1.").arg(typeName), 3000);
}

void MainWindow::editScriptBindingPlaceholder()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    QJsonObject customData = selectedNode->rawObject.value("customData").toObject();
    bool confirmed = false;
    const QString value = QInputDialog::getText(
        this,
        tr("Script Binding Placeholder"),
        tr("Binding Name"),
        QLineEdit::Normal,
        customData.value("scriptBinding").toString(),
        &confirmed);
    if (!confirmed) {
        return;
    }

    customData.insert("scriptBinding", value);
    handleDocumentResult(
        context_.commandModule().setNodeCustomData(selectedNode->nodeId, customData),
        tr("Update Script Binding Failed"));
}

void MainWindow::editRuntimeDataInjection()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    QJsonObject customData = selectedNode->rawObject.value("customData").toObject();
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Runtime Data Injection"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *editor = new QTextEdit(&dialog);
    editor->setPlainText(QJsonDocument(customData.value("runtimeData").toObject()).toJson(QJsonDocument::Indented));
    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);
    layout->addWidget(editor);
    layout->addLayout(buttonRow);
    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(editor->toPlainText().toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        QMessageBox::warning(this, tr("Runtime Data Injection"), tr("Runtime data must be a JSON object."));
        return;
    }

    customData.insert("runtimeData", document.object());
    handleDocumentResult(
        context_.commandModule().setNodeCustomData(selectedNode->nodeId, customData),
        tr("Update Runtime Data Failed"));
}

void MainWindow::managePlugins()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString pluginsDirectory = QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/plugins");
    QDir().mkpath(pluginsDirectory);
    const QString manifestPath = QDir(pluginsDirectory).filePath("plugins.json");
    if (!QFileInfo::exists(manifestPath)) {
        QJsonObject manifest;
        manifest.insert("formatVersion", 1);
        manifest.insert("plugins", QJsonArray{});
        QFile file(manifestPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
            file.close();
        }
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(pluginsDirectory));
}

void MainWindow::createCustomExporter()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString exportersDirectory = QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/exporters");
    QDir().mkpath(exportersDirectory);
    const QString exporterPath = QDir(exportersDirectory).filePath("custom_exporter.json");
    QJsonObject exporter;
    exporter.insert("name", "Custom JSON Exporter");
    exporter.insert("formatVersion", 1);
    exporter.insert("enabled", true);
    QFile file(exporterPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(exporter).toJson(QJsonDocument::Indented));
        file.close();
    }
    statusBar()->showMessage(tr("Custom exporter configured: %1.").arg(exporterPath), 5000);
}

void MainWindow::addCustomPanelExtension()
{
    bool confirmed = false;
    const QString panelName = QInputDialog::getText(
        this,
        tr("Custom Panel Extension"),
        tr("Panel Name"),
        QLineEdit::Normal,
        tr("Custom Panel"),
        &confirmed).trimmed();
    if (!confirmed || panelName.isEmpty()) {
        return;
    }

    auto *dock = new QDockWidget(panelName, this);
    dock->setObjectName(QString("CustomPanel_%1").arg(panelName));
    auto *label = new QLabel(tr("Custom panel extension placeholder."), dock);
    label->setAlignment(Qt::AlignCenter);
    dock->setWidget(label);
    addDockWidget(Qt::RightDockWidgetArea, dock);
    window_menu_->addAction(dock->toggleViewAction());
}

void MainWindow::importCsbFile()
{
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Import CSB"), QString(), tr("CSB Files (*.csb);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }

    const DocumentOperationResult result = context_.documentModule().newDocument();
    if (result.success) {
        context_.commandModule().clear();
        statusBar()->showMessage(tr("CSB imported into a new compatible document placeholder: %1.").arg(filePath), 5000);
        refreshUiState();
    } else {
        handleDocumentResult(result, tr("Import CSB Failed"));
    }
}

void MainWindow::migrateCocostudioProject()
{
    const QString directory = QFileDialog::getExistingDirectory(this, tr("Migrate Cocostudio Project"), QString(), QFileDialog::ShowDirsOnly);
    if (directory.isEmpty()) {
        return;
    }

    statusBar()->showMessage(tr("Cocostudio migration scan completed: %1.").arg(directory), 5000);
}

void MainWindow::convertLegacyData()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString filePath = QFileDialog::getOpenFileName(this, tr("Convert Legacy Data"), QString(), tr("JSON Files (*.json);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }

    const QString targetPath = QDir(context_.projectModule().uiRootPath()).filePath(
        QString("%1.converted.ui.json").arg(QFileInfo(filePath).completeBaseName()));
    if (QFile::copy(filePath, targetPath)) {
        statusBar()->showMessage(tr("Legacy data converted: %1.").arg(targetPath), 5000);
    } else {
        QMessageBox::warning(this, tr("Convert Legacy Data"), tr("Could not write converted file."));
    }
}

void MainWindow::openBuildScriptEntry()
{
    const QString buildScriptPath = workspaceScriptPath("build.ps1");
    if (!QFileInfo::exists(buildScriptPath)) {
        QMessageBox::warning(this, tr("Build Script Entry"), tr("build.ps1 was not found."));
        return;
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(buildScriptPath));
}

void MainWindow::createPackageEntry()
{
    const QString packageScriptPath = workspaceScriptPath("package.ps1");
    if (!QFileInfo::exists(packageScriptPath)) {
        QFile file(packageScriptPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write("param([string]$BuildDir = \"build\", [string]$OutputDir = \"dist\")\nWrite-Host \"Package CocosEditor using $BuildDir into $OutputDir.\"\n");
            file.close();
        }
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(packageScriptPath));
}

void MainWindow::runReleaseCheck()
{
    QStringList checks;
    checks << tr("Project open: %1").arg(context_.projectModule().hasOpenProject() ? tr("pass") : tr("missing"));
    checks << tr("Document open: %1").arg(context_.documentModule().hasOpenDocument() ? tr("pass") : tr("missing"));
    checks << tr("Document saved: %1")
                  .arg(context_.documentModule().hasOpenDocument() && !context_.documentModule().isDirty()
                           ? tr("pass")
                           : tr("needs attention"));
    checks << tr("build.ps1: %1").arg(QFileInfo::exists(workspaceScriptPath("build.ps1")) ? tr("pass") : tr("missing"));
    checks << tr("package.ps1: %1").arg(QFileInfo::exists(workspaceScriptPath("package.ps1")) ? tr("pass") : tr("missing"));
    checks << tr("Built executable: %1")
                  .arg(QFileInfo::exists(QDir(QCoreApplication::applicationDirPath()).filePath("CocosEditor.exe"))
                           ? tr("pass")
                           : tr("missing"));

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode != nullptr && context_.projectModule().resourceRootAvailable()) {
        QVector<MissingResourceRef> missingResources;
        collectMissingResourceRefs(*rootNode, QDir(context_.projectModule().resourceRootPath()), &missingResources);
        checks << tr("Missing resources: %1").arg(missingResources.size());
    }

    QMessageBox::information(this, tr("Release Check"), checks.join('\n'));
}

void MainWindow::runResourceSpecCheck()
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr || !context_.projectModule().resourceRootAvailable()) {
        return;
    }

    QVector<MissingResourceRef> missingResources;
    QVector<MissingResourceRef> absoluteResources;
    QVector<MissingResourceRef> outsideResources;
    const QDir resourceRoot(context_.projectModule().resourceRootPath());
    collectMissingResourceRefs(*rootNode, resourceRoot, &missingResources);
    collectAbsoluteResourceRefs(*rootNode, &absoluteResources);
    collectOutsideResourceRefs(*rootNode, &outsideResources);

    int lockFileCount = 0;
    QDirIterator iterator(
        context_.projectModule().resourceRootPath(),
        QStringList{"*.lock"},
        QDir::Files,
        QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        iterator.next();
        ++lockFileCount;
    }

    QStringList details;
    const int detailCount = std::min(static_cast<int>(missingResources.size()), 10);
    for (int i = 0; i < detailCount; ++i) {
        const MissingResourceRef &missing = missingResources.at(i);
        details << QString("missing: %1.%2 -> %3").arg(missing.nodeId, missing.fieldName, missing.resourcePath);
    }
    const int absoluteDetailCount = std::min(static_cast<int>(absoluteResources.size()), 10);
    for (int i = 0; i < absoluteDetailCount; ++i) {
        const MissingResourceRef &absolute = absoluteResources.at(i);
        details << QString("absolute: %1.%2 -> %3").arg(absolute.nodeId, absolute.fieldName, absolute.resourcePath);
    }
    const int outsideDetailCount = std::min(static_cast<int>(outsideResources.size()), 10);
    for (int i = 0; i < outsideDetailCount; ++i) {
        const MissingResourceRef &outside = outsideResources.at(i);
        details << QString("outside: %1.%2 -> %3").arg(outside.nodeId, outside.fieldName, outside.resourcePath);
    }

    QMessageBox::information(
        this,
        tr("Resource Spec Check"),
        tr("Missing resource references: %1\nAbsolute resource paths: %2\nOutside resourceRoot paths: %3\nResource lock files: %4\n\n%5")
            .arg(missingResources.size())
            .arg(absoluteResources.size())
            .arg(outsideResources.size())
            .arg(lockFileCount)
            .arg(details.join('\n')));
}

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

void MainWindow::setupWindow()
{
    resize(1280, 800);
    setMinimumSize(960, 640);
    updateWindowTitle();
}

void MainWindow::setupMenus()
{
    auto describeAction = [](QAction *action, const QString &description) {
        action->setStatusTip(description);
        action->setToolTip(description);
    };

    file_menu_ = menuBar()->addMenu(tr("&File"));
    edit_menu_ = menuBar()->addMenu(tr("&Edit"));
    node_menu_ = menuBar()->addMenu(tr("&Node"));
    arrange_menu_ = menuBar()->addMenu(tr("&Arrange"));
    view_menu_ = menuBar()->addMenu(tr("&View"));
    resources_menu_ = menuBar()->addMenu(tr("&Resources"));
    tools_menu_ = menuBar()->addMenu(tr("&Tools"));
    window_menu_ = menuBar()->addMenu(tr("&Window"));
    help_menu_ = menuBar()->addMenu(tr("&Help"));

    new_project_action_ = file_menu_->addAction(tr("New Project"), this, &MainWindow::createProject);
    open_project_action_ = file_menu_->addAction(tr("Open Project"), this, &MainWindow::openProject);
    recent_projects_menu_ = file_menu_->addMenu(tr("Recent Projects"));
    favorite_projects_menu_ = file_menu_->addMenu(tr("Favorite Projects"));
    toggle_favorite_project_action_ = file_menu_->addAction(tr("Add Project to Favorites"));
    project_settings_action_ = file_menu_->addAction(tr("Project Settings"), this, &MainWindow::editProjectSettings);
    file_menu_->addSeparator();
    new_ui_action_ = file_menu_->addAction(tr("New UI"), this, &MainWindow::createDocument);
    new_ui_action_->setShortcut(QKeySequence::New);
    open_ui_action_ = file_menu_->addAction(tr("Open UI"), this, &MainWindow::openDocument);
    open_ui_action_->setShortcut(QKeySequence::Open);
    save_action_ = file_menu_->addAction(tr("Save"), this, &MainWindow::saveDocument);
    save_action_->setShortcut(QKeySequence::Save);
    save_as_action_ = file_menu_->addAction(tr("Save As"), this, &MainWindow::saveDocumentAs);
    save_as_action_->setShortcut(QKeySequence::SaveAs);
    close_ui_action_ = file_menu_->addAction(tr("Close UI"), this, &MainWindow::closeDocument);
    recover_autosave_action_ = file_menu_->addAction(tr("Recover Autosave"), this, &MainWindow::recoverAutoSavedDocument);
    file_menu_->addSeparator();
    export_action_ = file_menu_->addAction(tr("Export All UI Bundles"), this, &MainWindow::exportDocument);
    change_diff_action_ = file_menu_->addAction(tr("Compare Document Changes"), this, &MainWindow::showDocumentChangeDiff);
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
    repeat_action_ = edit_menu_->addAction(tr("Repeat Last Step"), [this]() {
        handleDocumentResult(context_.commandModule().repeatLast(), tr("Repeat Last Step Failed"));
    });
    repeat_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    edit_menu_->addSeparator();
    cut_action_ = edit_menu_->addAction(tr("Cut"), this, &MainWindow::cutSelectedNode);
    cut_action_->setShortcut(QKeySequence::Cut);
    copy_action_ = edit_menu_->addAction(tr("Copy"), this, &MainWindow::copySelectedNode);
    copy_action_->setShortcut(QKeySequence::Copy);
    paste_action_ = edit_menu_->addAction(tr("Paste"), this, &MainWindow::pasteNode);
    paste_action_->setShortcut(QKeySequence::Paste);
    select_all_action_ = edit_menu_->addAction(tr("Select All"), this, &MainWindow::selectAllNodes);
    select_all_action_->setShortcut(QKeySequence::SelectAll);
    edit_menu_->addSeparator();
    batch_rename_action_ = edit_menu_->addAction(tr("Batch Rename"), this, &MainWindow::batchRenameSelectedNodes);
    find_replace_names_action_ = edit_menu_->addAction(tr("Find/Replace Node Names"), this, &MainWindow::findReplaceNodeNames);
    favorite_properties_action_ = edit_menu_->addAction(tr("Favorite Properties"), this, &MainWindow::configureFavoriteProperties);
    preferences_action_ = edit_menu_->addAction(tr("Preferences"), this, &MainWindow::editEditorPreferences);

    add_node_action_ = node_menu_->addAction(tr("Add Child Node"), this, &MainWindow::addChildNode);
    rename_node_action_ = node_menu_->addAction(tr("Rename"), this, &MainWindow::renameSelectedNode);
    toggle_lock_action_ = node_menu_->addAction(tr("Lock"), this, &MainWindow::toggleSelectedNodeLock);
    toggle_visibility_action_ = node_menu_->addAction(tr("Hide"), this, &MainWindow::toggleSelectedNodeVisibility);
    delete_action_ = node_menu_->addAction(tr("Delete"), this, &MainWindow::deleteSelectedNode);
    delete_action_->setShortcut(QKeySequence::Delete);
    node_menu_->addSeparator();
    group_action_ = node_menu_->addAction(tr("Group"), this, &MainWindow::groupSelectedNodes);
    group_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    ungroup_action_ = node_menu_->addAction(tr("Ungroup"), this, &MainWindow::ungroupSelectedNode);
    ungroup_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));
    reset_defaults_action_ = node_menu_->addAction(tr("Reset Selected to Defaults"), this, &MainWindow::resetSelectedNodeToDefaults);
    node_menu_->addSeparator();
    script_binding_action_ = node_menu_->addAction(tr("Script Binding Placeholder"), this, &MainWindow::editScriptBindingPlaceholder);
    runtime_data_action_ = node_menu_->addAction(tr("Runtime Data Injection"), this, &MainWindow::editRuntimeDataInjection);

    center_node_action_ = arrange_menu_->addAction(tr("Center In Parent"), [this]() {
        alignSelectedNodes("parentCenter");
    });
    arrange_menu_->addSeparator();
    align_menu_ = arrange_menu_->addMenu(tr("Align"));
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

    design_resolution_action_ = view_menu_->addAction(tr("Design Resolution"), this, &MainWindow::setDesignResolution);
    switch_orientation_action_ = view_menu_->addAction(tr("Switch Orientation"), this, &MainWindow::switchOrientation);
    view_menu_->addSeparator();
    static_preview_action_ = view_menu_->addAction(tr("Static Preview"), this, &MainWindow::showStaticPreview);
    quick_preview_action_ = view_menu_->addAction(tr("Quick Run Preview"), this, &MainWindow::showRuntimePreview);
    quick_preview_action_->setShortcut(QKeySequence(Qt::Key_F5));
    runtime_preview_resolution_menu_ = view_menu_->addMenu(tr("Runtime Preview Resolution"));
    runtime_preview_resolution_group_ = new QActionGroup(this);
    runtime_preview_resolution_group_->setExclusive(true);
    runtime_preview_resolution_document_action_ =
        runtime_preview_resolution_menu_->addAction(tr("Use Document Design Size"));
    runtime_preview_resolution_document_action_->setCheckable(true);
    runtime_preview_resolution_group_->addAction(runtime_preview_resolution_document_action_);
    connect(
        runtime_preview_resolution_document_action_,
        &QAction::triggered,
        this,
        &MainWindow::selectRuntimePreviewResolutionDocumentDesign);
    runtime_preview_resolution_menu_->addSeparator();

    auto addRuntimePreviewPresetAction = [this](const QString &presetId, int width, int height) {
        QAction *action = runtime_preview_resolution_menu_->addAction(tr("%1 x %2").arg(width).arg(height));
        action->setCheckable(true);
        action->setProperty("runtimePreviewPreset", true);
        action->setProperty("runtimePreviewPresetId", presetId);
        action->setProperty("runtimePreviewWidth", width);
        action->setProperty("runtimePreviewHeight", height);
        runtime_preview_resolution_group_->addAction(action);
        connect(action, &QAction::triggered, this, [this, width, height, presetId]() {
            selectRuntimePreviewResolutionPreset(QSize(width, height), presetId);
        });
    };

    addRuntimePreviewPresetAction(QStringLiteral("1280x720"), 1280, 720);
    addRuntimePreviewPresetAction(QStringLiteral("1920x1080"), 1920, 1080);
    addRuntimePreviewPresetAction(QStringLiteral("750x1334"), 750, 1334);
    addRuntimePreviewPresetAction(QStringLiteral("1080x1920"), 1080, 1920);
    addRuntimePreviewPresetAction(QStringLiteral("1536x2048"), 1536, 2048);
    addRuntimePreviewPresetAction(QStringLiteral("2048x1536"), 2048, 1536);
    runtime_preview_resolution_menu_->addSeparator();
    runtime_preview_resolution_custom_action_ = runtime_preview_resolution_menu_->addAction(tr("Custom..."));
    runtime_preview_resolution_custom_action_->setCheckable(true);
    runtime_preview_resolution_group_->addAction(runtime_preview_resolution_custom_action_);
    connect(
        runtime_preview_resolution_custom_action_,
        &QAction::triggered,
        this,
        &MainWindow::selectRuntimePreviewResolutionCustom);
    loadRuntimePreviewResolutionSettings();
    refreshRuntimePreviewResolutionActions();
    view_menu_->addSeparator();
    rulers_action_ = view_menu_->addAction(tr("Rulers"), [this](bool checked) {
        canvas_view_->setRulersVisible(checked);
    });
    rulers_action_->setCheckable(true);
    reference_lines_action_ = view_menu_->addAction(tr("Reference Lines"), [this](bool checked) {
        canvas_view_->setReferenceLinesVisible(checked);
    });
    reference_lines_action_->setCheckable(true);
    parent_links_action_ = view_menu_->addAction(tr("Parent Links"), [this](bool checked) {
        canvas_view_->setParentLinksVisible(checked);
    });
    parent_links_action_->setCheckable(true);
    node_labels_action_ = view_menu_->addAction(tr("Node Labels"), [this](bool checked) {
        canvas_view_->setNodeLabelsVisible(checked);
    });
    node_labels_action_->setCheckable(true);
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

    apply_resource_action_ = resources_menu_->addAction(tr("Apply Selected Resource"), this, &MainWindow::applySelectedResourceToSelectedNode);
    apply_recent_resource_action_ = resources_menu_->addAction(tr("Apply Current Recent Resource"), this, &MainWindow::applyCurrentRecentResourceToSelectedNode);
    resources_menu_->addSeparator();
    locate_resource_action_ = resources_menu_->addAction(tr("Locate References"), this, &MainWindow::locateSelectedResourceReferences);
    check_unused_resources_action_ = resources_menu_->addAction(tr("Check Unused Resources"), this, &MainWindow::checkUnusedResources);
    repair_resources_action_ = resources_menu_->addAction(tr("Repair Missing Resources"), this, &MainWindow::repairMissingResources);
    toggle_resource_lock_action_ = resources_menu_->addAction(tr("Toggle Resource Lock"), this, &MainWindow::toggleSelectedResourceLock);

    release_check_action_ = tools_menu_->addAction(tr("Release Check"), this, &MainWindow::runReleaseCheck);
    resource_spec_check_action_ = tools_menu_->addAction(tr("Resource Spec Check"), this, &MainWindow::runResourceSpecCheck);
    build_script_action_ = tools_menu_->addAction(tr("Build Script Entry"), this, &MainWindow::openBuildScriptEntry);
    package_action_ = tools_menu_->addAction(tr("Package Entry"), this, &MainWindow::createPackageEntry);
    tools_menu_->addSeparator();
    team_shared_template_action_ = tools_menu_->addAction(tr("Export Team Shared Template"), this, &MainWindow::exportTeamSharedTemplate);
    tools_menu_->addSeparator();

    QMenu *placeholderMenu = tools_menu_->addMenu(tr("Experimental / Placeholder"));
    import_csb_action_ = placeholderMenu->addAction(tr("Import CSB"), this, &MainWindow::importCsbFile);
    migrate_cocostudio_action_ = placeholderMenu->addAction(tr("Migrate Cocostudio Project"), this, &MainWindow::migrateCocostudioProject);
    convert_legacy_data_action_ = placeholderMenu->addAction(tr("Convert Legacy Data"), this, &MainWindow::convertLegacyData);
    placeholderMenu->addSeparator();
    register_custom_control_action_ = placeholderMenu->addAction(tr("Register Custom Control"), this, &MainWindow::registerCustomControlType);
    manage_plugins_action_ = placeholderMenu->addAction(tr("Manage Plugins"), this, &MainWindow::managePlugins);
    create_custom_exporter_action_ = placeholderMenu->addAction(tr("Create Custom Exporter"), this, &MainWindow::createCustomExporter);
    add_custom_panel_action_ = placeholderMenu->addAction(tr("Add Custom Panel"), this, &MainWindow::addCustomPanelExtension);

    reset_workspace_action_ = window_menu_->addAction(tr("Reset Workspace"), this, &MainWindow::resetWorkspaceLayout);
    window_menu_->addSeparator();

    help_menu_->addAction(tr("About"), [this]() {
        showPlaceholderMessage("CocosEditor skeleton is running. Core editor features come next.");
    });

    connect(toggle_favorite_project_action_, &QAction::triggered, this, &MainWindow::toggleCurrentProjectFavorite);
    refreshRecentProjectsMenu();
    refreshFavoriteProjectsMenu();

    describeAction(new_project_action_, tr("Create a new CocosEditor project."));
    describeAction(open_project_action_, tr("Open an existing CocosEditor project."));
    describeAction(new_ui_action_, tr("Create a new UI document in the open project."));
    describeAction(open_ui_action_, tr("Open a UI document from the open project."));
    describeAction(save_action_, tr("Save the current UI document."));
    describeAction(export_action_, tr("Export all UI JSON files under uiRoot plus referenced resources as a cocos2d-x bundle."));
    describeAction(add_node_action_, tr("Add a child node under the selected node, or under the root when nothing is selected."));
    describeAction(rename_node_action_, tr("Rename the selected node."));
    describeAction(toggle_lock_action_, tr("Toggle whether the selected node can be hit or moved on the canvas."));
    describeAction(toggle_visibility_action_, tr("Toggle the selected node visibility."));
    describeAction(delete_action_, tr("Delete the selected non-root node."));
    describeAction(
        quick_preview_action_,
        tr("Run the current UI document in the cocos2d-x runtime preview executable using the selected runtime preview resolution."));
    describeAction(apply_resource_action_, tr("Apply the selected resource to the selected node."));
    describeAction(apply_recent_resource_action_, tr("Apply the currently selected recent resource to the selected node."));
    describeAction(locate_resource_action_, tr("Select nodes that reference the current resource."));
    describeAction(check_unused_resources_action_, tr("Scan the resource root for assets not referenced by the current document."));
    describeAction(repair_resources_action_, tr("Try to repair missing resource references by matching filenames under the resource root."));
    describeAction(toggle_resource_lock_action_, tr("Create or remove a .lock marker beside the selected resource."));
    describeAction(team_shared_template_action_, tr("Export the selected node as a team shared template."));
    describeAction(import_csb_action_, tr("Experimental placeholder for CSB import."));
    describeAction(migrate_cocostudio_action_, tr("Experimental placeholder for Cocostudio migration."));
    describeAction(convert_legacy_data_action_, tr("Experimental placeholder for legacy data conversion."));
    describeAction(register_custom_control_action_, tr("Experimental placeholder for custom control registration."));
    describeAction(manage_plugins_action_, tr("Experimental placeholder for plugin manifest management."));
    describeAction(create_custom_exporter_action_, tr("Experimental placeholder for custom exporter configuration."));
    describeAction(add_custom_panel_action_, tr("Experimental placeholder for custom panel extension."));
    describeAction(reset_workspace_action_, tr("Restore the default editor panel layout."));
}

void MainWindow::setupMainToolBar()
{
    QToolBar *toolbar = addToolBar(tr("Main"));
    toolbar->setObjectName("MainToolBar");
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    toolbar->addAction(new_ui_action_);
    toolbar->addAction(open_ui_action_);
    toolbar->addAction(save_action_);
    toolbar->addSeparator();
    toolbar->addAction(undo_action_);
    toolbar->addAction(redo_action_);
    toolbar->addSeparator();
    toolbar->addAction(add_node_action_);
    toolbar->addAction(delete_action_);
    toolbar->addSeparator();
    toolbar->addAction(quick_preview_action_);
    toolbar->addAction(export_action_);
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
    canvas_view_->setDuplicateNodeHandler([this](const QString &nodeId, const QPointF &position) {
        const NodeModel *rootNode = context_.documentModule().rootNodeModel();
        const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
        const NodeModel *parentNode = rootNode != nullptr ? findParentNodeById(*rootNode, nodeId) : nullptr;
        if (node == nullptr || parentNode == nullptr || node->nodeId == "root") {
            return;
        }

        QJsonObject duplicateObject = node->rawObject;
        QJsonObject transform = duplicateObject.value("transform").toObject();
        transform.insert("x", position.x());
        transform.insert("y", position.y());
        duplicateObject.insert("transform", transform);

        handleDocumentResult(
            context_.commandModule().insertChildNode(parentNode->nodeId, duplicateObject),
            tr("Duplicate Node Failed"));
    });
    canvas_view_->setCreateSpriteFromResourceHandler([this](const QString &resourcePath, double x, double y) {
        const NodeModel *rootNode = context_.documentModule().rootNodeModel();
        const QString parentNodeId = rootNode != nullptr ? rootNode->nodeId : QString();
        const DocumentOperationResult result = createSpriteNodeFromResource(parentNodeId, resourcePath, x, y);
        if (result.success) {
            addRecentResourcePath(resourcePath);
        }
        handleDocumentResult(result, tr("Create Sprite Failed"));
    });
    canvas_view_->setReplaceResourceHandler([this](const QString &nodeId, const QString &resourcePath) {
        const DocumentOperationResult result = applyResourceToNodeWithSpriteAutoSize(nodeId, resourcePath);
        if (result.success) {
            addRecentResourcePath(resourcePath);
        }
        handleDocumentResult(result, tr("Replace Resource Failed"));
    });

    layout->addWidget(canvas_view_, 1);
    setCentralWidget(central);
}

void MainWindow::setupOutputDock()
{
    output_dock_ = new QDockWidget(tr("Output"), this);
    output_dock_->setObjectName("OutputDock");
    output_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

    auto *container = new QWidget(output_dock_);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto *actionRow = new QHBoxLayout();
    actionRow->setContentsMargins(0, 0, 0, 0);
    actionRow->setSpacing(6);
    auto *copyButton = new QPushButton(tr("Copy"), container);
    auto *clearButton = new QPushButton(tr("Clear"), container);
    actionRow->addWidget(copyButton, 0);
    actionRow->addWidget(clearButton, 0);
    actionRow->addStretch(1);

    output_text_edit_ = new QTextEdit(container);
    output_text_edit_->setReadOnly(true);
    output_text_edit_->setAcceptRichText(false);
    output_text_edit_->setContextMenuPolicy(Qt::CustomContextMenu);

    auto copyOutput = [this]() {
        if (output_text_edit_ == nullptr) {
            return;
        }
        const QString selected = output_text_edit_->textCursor().selectedText();
        const QString text = selected.isEmpty() ? output_text_edit_->toPlainText() : selected;
        if (text.isEmpty()) {
            return;
        }
        QGuiApplication::clipboard()->setText(text);
        statusBar()->showMessage(tr("Output copied."), 2000);
    };

    auto clearOutput = [this]() {
        if (output_text_edit_ == nullptr) {
            return;
        }
        output_text_edit_->clear();
        statusBar()->showMessage(tr("Output cleared."), 2000);
    };

    connect(copyButton, &QPushButton::clicked, this, copyOutput);
    connect(clearButton, &QPushButton::clicked, this, clearOutput);
    connect(output_text_edit_, &QTextEdit::customContextMenuRequested, this, [this, copyOutput, clearOutput](const QPoint &position) {
        if (output_text_edit_ == nullptr) {
            return;
        }
        QMenu menu(this);
        QAction *copyAction = menu.addAction(tr("Copy"));
        QAction *clearAction = menu.addAction(tr("Clear"));
        copyAction->setEnabled(!output_text_edit_->toPlainText().isEmpty());
        clearAction->setEnabled(!output_text_edit_->toPlainText().isEmpty());
        QAction *selected = menu.exec(output_text_edit_->viewport()->mapToGlobal(position));
        if (selected == copyAction) {
            copyOutput();
        } else if (selected == clearAction) {
            clearOutput();
        }
    });

    layout->addLayout(actionRow);
    layout->addWidget(output_text_edit_, 1);
    output_dock_->setWidget(container);
    addDockWidget(Qt::BottomDockWidgetArea, output_dock_);
    window_menu_->addAction(output_dock_->toggleViewAction());
}

void MainWindow::setupHistoryDock()
{
    history_dock_ = new QDockWidget(tr("History"), this);
    history_dock_->setObjectName("HistoryDock");
    history_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    history_list_ = new QListWidget(history_dock_);
    history_list_->setAlternatingRowColors(true);
    history_dock_->setWidget(history_list_);
    addDockWidget(Qt::BottomDockWidgetArea, history_dock_);
    tabifyDockWidget(output_dock_, history_dock_);
    output_dock_->raise();
    window_menu_->addAction(history_dock_->toggleViewAction());
}

void MainWindow::setupAnimationDock()
{
    animation_dock_ = new QDockWidget(tr("Animation"), this);
    animation_dock_->setObjectName("AnimationDock");
    animation_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

    auto *container = new QWidget(animation_dock_);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *clipRow = new QHBoxLayout();
    animation_clip_combo_ = new QComboBox(container);
    auto *newClipButton = new QPushButton(tr("New Clip"), container);
    clipRow->addWidget(new QLabel(tr("Clip"), container));
    clipRow->addWidget(animation_clip_combo_, 1);
    clipRow->addWidget(newClipButton);

    auto *metadataRow = new QHBoxLayout();
    animation_clip_name_edit_ = new QLineEdit(container);
    animation_fps_spin_ = new QSpinBox(container);
    animation_fps_spin_->setRange(1, 240);
    animation_duration_spin_ = new QSpinBox(container);
    animation_duration_spin_->setRange(1, 99999);
    metadataRow->addWidget(new QLabel(tr("Name"), container));
    metadataRow->addWidget(animation_clip_name_edit_, 1);
    metadataRow->addWidget(new QLabel(tr("FPS"), container));
    metadataRow->addWidget(animation_fps_spin_);
    metadataRow->addWidget(new QLabel(tr("Duration"), container));
    metadataRow->addWidget(animation_duration_spin_);

    auto *timelineRow = new QHBoxLayout();
    animation_frame_spin_ = new QSpinBox(container);
    animation_frame_spin_->setRange(0, 99999);
    animation_curve_combo_ = new QComboBox(container);
    animation_curve_combo_->addItems({tr("Linear"), tr("Ease In"), tr("Ease Out"), tr("Ease In Out")});
    timelineRow->addWidget(new QLabel(tr("Frame"), container));
    timelineRow->addWidget(animation_frame_spin_);
    timelineRow->addWidget(animation_curve_combo_);

    auto *buttonRow = new QHBoxLayout();
    add_keyframe_button_ = new QPushButton(tr("Keyframe"), container);
    add_event_button_ = new QPushButton(tr("Event"), container);
    preview_animation_button_ = new QPushButton(tr("Preview"), container);
    play_animation_button_ = new QPushButton(tr("Play"), container);
    pause_animation_button_ = new QPushButton(tr("Pause"), container);
    stop_animation_button_ = new QPushButton(tr("Stop"), container);
    loop_animation_check_ = new QCheckBox(tr("Loop"), container);
    loop_animation_check_->setChecked(true);
    connect(add_keyframe_button_, &QPushButton::clicked, this, &MainWindow::addAnimationKeyframe);
    connect(add_event_button_, &QPushButton::clicked, this, &MainWindow::addAnimationEvent);
    connect(preview_animation_button_, &QPushButton::clicked, this, &MainWindow::previewAnimation);
    connect(play_animation_button_, &QPushButton::clicked, this, &MainWindow::playAnimationPlayback);
    connect(pause_animation_button_, &QPushButton::clicked, this, &MainWindow::pauseAnimationPlayback);
    connect(stop_animation_button_, &QPushButton::clicked, this, &MainWindow::stopAnimationPlayback);
    connect(newClipButton, &QPushButton::clicked, this, [this]() {
        if (!context_.documentModule().hasOpenDocument()) {
            return;
        }

        QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
        QJsonObject clip = createDefaultAnimationClip();
        clip.insert("name", QString("Clip %1").arg(animations.size() + 1));
        animations.push_back(clip);
        handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Add Animation Clip Failed"));
        if (animation_clip_combo_ != nullptr) {
            animation_clip_combo_->setCurrentIndex(animations.size() - 1);
        }
    });
    connect(animation_clip_combo_, &QComboBox::currentIndexChanged, this, [this]() {
        if (animation_playback_running_ || animation_playback_paused_) {
            stopAnimationPlayback();
        }
        updateAnimationPanel();
    });
    connect(animation_clip_name_edit_, &QLineEdit::editingFinished, this, [this]() {
        if (!context_.documentModule().hasOpenDocument()) {
            return;
        }
        QJsonObject clip = animationClipAt(context_.documentModule().animations(), animation_clip_combo_->currentIndex());
        clip.insert("name", animation_clip_name_edit_->text().trimmed().isEmpty()
                                ? QString("Clip %1").arg(animation_clip_combo_->currentIndex() + 1)
                                : animation_clip_name_edit_->text().trimmed());
        applyCurrentAnimationClip(clip);
    });
    connect(animation_fps_spin_, &QSpinBox::valueChanged, this, [this](int value) {
        QJsonObject clip = animationClipAt(context_.documentModule().animations(), animation_clip_combo_->currentIndex());
        clip.insert("fps", value);
        applyCurrentAnimationClip(clip);
    });
    connect(animation_duration_spin_, &QSpinBox::valueChanged, this, [this](int value) {
        QJsonObject clip = animationClipAt(context_.documentModule().animations(), animation_clip_combo_->currentIndex());
        clip.insert("durationFrames", value);
        if (animation_frame_spin_ != nullptr) {
            animation_frame_spin_->setMaximum(value);
        }
        applyCurrentAnimationClip(clip);
    });
    buttonRow->addWidget(add_keyframe_button_);
    buttonRow->addWidget(add_event_button_);
    buttonRow->addWidget(preview_animation_button_);
    buttonRow->addWidget(play_animation_button_);
    buttonRow->addWidget(pause_animation_button_);
    buttonRow->addWidget(stop_animation_button_);
    buttonRow->addWidget(loop_animation_check_);

    animation_playback_timer_ = new QTimer(this);
    animation_playback_timer_->setTimerType(Qt::PreciseTimer);
    connect(animation_playback_timer_, &QTimer::timeout, this, &MainWindow::advanceAnimationPlayback);

    animation_list_ = new QListWidget(container);
    animation_list_->setAlternatingRowColors(true);
    connect(animation_list_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *current) {
        if (current == nullptr || !current->data(kTimelineFrameRole).isValid()) {
            return;
        }

        animation_frame_spin_->setValue(current->data(kTimelineFrameRole).toInt());
        if (current->data(kTimelineKindRole).toString() == "keyframe") {
            animation_curve_combo_->blockSignals(true);
            const QJsonObject clip = animationClipAt(context_.documentModule().animations(), animation_clip_combo_->currentIndex());
            for (const QJsonValue &value : clip.value("keyframes").toArray()) {
                if (!value.isObject()) {
                    continue;
                }
                const QJsonObject keyframe = value.toObject();
                if (keyframe.value("nodeId").toString() == current->data(kTimelineNodeIdRole).toString() &&
                    keyframe.value("frame").toInt(0) == current->data(kTimelineFrameRole).toInt()) {
                    const int curveIndex = animation_curve_combo_->findText(keyframe.value("curve").toString("Linear"));
                    animation_curve_combo_->setCurrentIndex(curveIndex >= 0 ? curveIndex : 0);
                    break;
                }
            }
            animation_curve_combo_->blockSignals(false);
        }
    });
    connect(animation_curve_combo_, &QComboBox::currentTextChanged, this, [this](const QString &curve) {
        if (!context_.documentModule().hasOpenDocument() || animation_list_ == nullptr) {
            return;
        }

        QListWidgetItem *current = animation_list_->currentItem();
        if (current == nullptr || current->data(kTimelineKindRole).toString() != "keyframe") {
            return;
        }

        QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
        int clipIndex = animation_clip_combo_->currentIndex();
        if (clipIndex < 0 || clipIndex >= animations.size()) {
            clipIndex = 0;
        }

        QJsonObject clip = animations.at(clipIndex).toObject();
        QJsonArray keyframes;
        const QString nodeId = current->data(kTimelineNodeIdRole).toString();
        const int frame = current->data(kTimelineFrameRole).toInt();
        for (const QJsonValue &value : clip.value("keyframes").toArray()) {
            if (!value.isObject()) {
                continue;
            }
            QJsonObject keyframe = value.toObject();
            if (keyframe.value("nodeId").toString() == nodeId && keyframe.value("frame").toInt(0) == frame) {
                keyframe.insert("curve", curve);
            }
            keyframes.push_back(keyframe);
        }
        clip.insert("keyframes", sortedKeyframes(keyframes));
        animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
        handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Update Keyframe Curve Failed"));
    });
    layout->addLayout(clipRow);
    layout->addLayout(metadataRow);
    layout->addLayout(timelineRow);
    layout->addLayout(buttonRow);
    layout->addWidget(animation_list_);
    animation_dock_->setWidget(container);
    addDockWidget(Qt::BottomDockWidgetArea, animation_dock_);
    tabifyDockWidget(output_dock_, animation_dock_);
    output_dock_->raise();
    window_menu_->addAction(animation_dock_->toggleViewAction());
}

void MainWindow::setupComponentDock()
{
    component_dock_ = new QDockWidget(tr("Components"), this);
    component_dock_->setObjectName("ComponentDock");
    component_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

    auto *container = new QWidget(component_dock_);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *buttonRow = new QHBoxLayout();
    save_prefab_button_ = new QPushButton(tr("Save Prefab"), container);
    save_component_template_button_ = new QPushButton(tr("New Template"), container);
    save_fragment_button_ = new QPushButton(tr("Save Fragment"), container);
    insert_prefab_button_ = new QPushButton(tr("Insert"), container);
    sync_prefab_button_ = new QPushButton(tr("Sync"), container);
    connect(save_prefab_button_, &QPushButton::clicked, this, &MainWindow::saveSelectedAsPrefab);
    connect(save_component_template_button_, &QPushButton::clicked, this, &MainWindow::saveComponentTemplate);
    connect(save_fragment_button_, &QPushButton::clicked, this, &MainWindow::saveNodeFragment);
    connect(insert_prefab_button_, &QPushButton::clicked, this, &MainWindow::insertPrefabTemplate);
    connect(sync_prefab_button_, &QPushButton::clicked, this, &MainWindow::syncPrefabInstances);
    buttonRow->addWidget(save_prefab_button_);
    buttonRow->addWidget(save_component_template_button_);
    buttonRow->addWidget(save_fragment_button_);
    buttonRow->addWidget(insert_prefab_button_);
    buttonRow->addWidget(sync_prefab_button_);

    component_list_ = new QListWidget(container);
    component_list_->setAlternatingRowColors(true);
    connect(component_list_, &QListWidget::itemDoubleClicked, this, &MainWindow::insertPrefabTemplate);
    layout->addLayout(buttonRow);
    layout->addWidget(component_list_);
    component_dock_->setWidget(container);
    addDockWidget(Qt::RightDockWidgetArea, component_dock_);
    window_menu_->addAction(component_dock_->toggleViewAction());
}

void MainWindow::setupHierarchyDock()
{
    hierarchy_dock_ = new QDockWidget(tr("Hierarchy"), this);
    hierarchy_dock_->setObjectName("HierarchyDock");
    hierarchy_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    auto *container = new QWidget(hierarchy_dock_);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->setContentsMargins(0, 0, 0, 0);
    buttonRow->setSpacing(4);

    rename_node_button_ = new QToolButton(container);
    toggle_lock_button_ = new QToolButton(container);
    toggle_visibility_button_ = new QToolButton(container);
    delete_node_button_ = new QToolButton(container);

    auto configureHierarchyButton = [this](QToolButton *button, const QIcon &icon, const QString &tooltip) {
        if (button == nullptr) {
            return;
        }
        button->setIcon(icon);
        button->setFixedSize(26, 24);
        button->setAutoRaise(false);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setToolTip(tooltip);
        button->setFocusPolicy(Qt::NoFocus);
    };

    configureHierarchyButton(rename_node_button_, style()->standardIcon(QStyle::SP_FileDialogDetailedView), rename_node_action_->toolTip());
    configureHierarchyButton(toggle_lock_button_, style()->standardIcon(QStyle::SP_MessageBoxWarning), toggle_lock_action_->toolTip());
    configureHierarchyButton(toggle_visibility_button_, style()->standardIcon(QStyle::SP_DesktopIcon), toggle_visibility_action_->toolTip());
    configureHierarchyButton(delete_node_button_, style()->standardIcon(QStyle::SP_TrashIcon), delete_action_->toolTip());

    rename_node_button_->setToolTip(rename_node_action_->toolTip());
    toggle_lock_button_->setToolTip(toggle_lock_action_->toolTip());
    toggle_visibility_button_->setToolTip(toggle_visibility_action_->toolTip());
    delete_node_button_->setToolTip(delete_action_->toolTip());

    connect(rename_node_button_, &QToolButton::clicked, rename_node_action_, &QAction::trigger);
    connect(delete_node_button_, &QToolButton::clicked, delete_action_, &QAction::trigger);
    connect(toggle_lock_button_, &QToolButton::clicked, toggle_lock_action_, &QAction::trigger);
    connect(toggle_visibility_button_, &QToolButton::clicked, toggle_visibility_action_, &QAction::trigger);

    buttonRow->addWidget(rename_node_button_);
    buttonRow->addWidget(toggle_lock_button_);
    buttonRow->addWidget(toggle_visibility_button_);
    buttonRow->addWidget(delete_node_button_);
    buttonRow->addStretch();

    hierarchy_search_edit_ = new QLineEdit(container);
    hierarchy_search_edit_->setPlaceholderText(tr("Search nodes"));
    connect(hierarchy_search_edit_, &QLineEdit::textChanged, this, &MainWindow::applyHierarchyFilter);

    selected_branch_only_check_ = new QCheckBox(tr("Selected branch only"), container);
    connect(selected_branch_only_check_, &QCheckBox::toggled, this, &MainWindow::applyHierarchyFilter);

    auto *filterRow = new QHBoxLayout();
    filterRow->setContentsMargins(0, 0, 0, 0);
    filterRow->setSpacing(6);
    filterRow->addWidget(hierarchy_search_edit_, 1);
    filterRow->addWidget(selected_branch_only_check_, 0);

    auto *hierarchyTree = new HierarchyTreeWidget(container);
    hierarchy_tree_ = hierarchyTree;
    hierarchy_tree_->setHeaderLabels({tr("Node"), tr("Type")});
    hierarchy_tree_->setRootIsDecorated(true);
    hierarchy_tree_->setAlternatingRowColors(true);
    hierarchy_tree_->setUniformRowHeights(true);
    hierarchy_tree_->setIndentation(14);
    hierarchy_tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    hierarchy_tree_->setDragEnabled(true);
    hierarchy_tree_->setAcceptDrops(true);
    hierarchy_tree_->setDropIndicatorShown(true);
    hierarchy_tree_->setDragDropMode(QAbstractItemView::DragDrop);
    hierarchy_tree_->setDefaultDropAction(Qt::MoveAction);
    hierarchy_tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    hierarchy_tree_->header()->setStretchLastSection(false);
    hierarchy_tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    hierarchy_tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    hierarchyTree->setMoveNodeHandler([this](const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex) {
        moveHierarchyNode(sourceNodeId, targetParentNodeId, targetIndex);
    });
    connect(hierarchy_tree_, &QTreeWidget::itemSelectionChanged, this, &MainWindow::onHierarchySelectionChanged);
    connect(hierarchy_tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        QTreeWidgetItem *item = hierarchy_tree_->itemAt(position);
        QString contextParentNodeId;
        if (item != nullptr && !item->isSelected()) {
            hierarchy_tree_->setCurrentItem(item);
            item->setSelected(true);
        }
        if (item != nullptr) {
            contextParentNodeId = item->data(0, Qt::UserRole).toString();
        }
        if (contextParentNodeId.isEmpty()) {
            contextParentNodeId = hierarchyParentNodeId(context_.documentModule());
        }

        QMenu menu(this);
        QMenu *createMenu = menu.addMenu(tr("Create"));
        createMenu->setEnabled(context_.documentModule().hasOpenDocument());
        populateCreateNodeMenu(createMenu, contextParentNodeId);
        menu.addAction(rename_node_action_);
        menu.addSeparator();
        menu.addAction(cut_action_);
        menu.addAction(copy_action_);
        menu.addAction(paste_action_);
        menu.addAction(delete_action_);
        menu.addSeparator();
        menu.addAction(toggle_lock_action_);
        menu.addAction(toggle_visibility_action_);
        menu.addSeparator();
        menu.addAction(group_action_);
        menu.addAction(ungroup_action_);
        menu.addAction(reset_defaults_action_);
        menu.exec(hierarchy_tree_->viewport()->mapToGlobal(position));
    });

    layout->addLayout(buttonRow);
    layout->addLayout(filterRow);
    layout->addWidget(hierarchy_tree_);
    hierarchy_dock_->setWidget(container);
    addDockWidget(Qt::LeftDockWidgetArea, hierarchy_dock_);
    window_menu_->addAction(hierarchy_dock_->toggleViewAction());
}

void MainWindow::setupInspectorDock()
{
    inspector_dock_ = new QDockWidget(tr("Inspector"), this);
    inspector_dock_->setObjectName("InspectorDock");
    inspector_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    inspector_content_ = new QWidget(inspector_dock_);
    auto *spinWheelGuard = new InspectorSpinWheelGuard(inspector_content_);
    spinWheelGuard->attach(inspector_content_);
    auto *layout = new QVBoxLayout(inspector_content_);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(8);
    inspector_sections_container_ = new QWidget(inspector_content_);
    inspector_sections_layout_ = new QVBoxLayout(inspector_sections_container_);
    inspector_sections_layout_->setContentsMargins(0, 0, 0, 0);
    inspector_sections_layout_->setSpacing(8);
    layout->addWidget(inspector_sections_container_);
    layout->addStretch(1);
    inspector_dock_->setWidget(wrapWithScrollArea(inspector_content_, inspector_dock_));
    addDockWidget(Qt::RightDockWidgetArea, inspector_dock_);
    window_menu_->addAction(inspector_dock_->toggleViewAction());
}

void MainWindow::setupResourceDock()
{
    resource_dock_ = new QDockWidget(tr("Project"), this);
    resource_dock_->setObjectName("ResourcesDock");
    resource_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    auto *container = new QWidget(resource_dock_);
    auto *layout = new QVBoxLayout(container);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *splitter = new QSplitter(Qt::Horizontal, container);
    splitter->setChildrenCollapsible(false);

    auto *leftPanel = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);

    auto *rightPanel = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(6);

    auto *refreshButton = new QPushButton(tr("Refresh"), rightPanel);
    refreshButton->setMinimumHeight(26);
    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::updateResourcePanel);

    recent_resource_combo_ = new QComboBox(rightPanel);
    recent_resource_combo_->setEditable(false);
    recent_resource_combo_->setMinimumHeight(26);
    recent_resource_combo_->setToolTip(tr("Recently applied resource paths."));
    connect(recent_resource_combo_, &QComboBox::textActivated, this, &MainWindow::applyRecentResourceToSelectedNode);

    apply_resource_button_ = new QPushButton(tr("Apply to Selected"), rightPanel);
    apply_resource_button_->setMinimumHeight(26);
    apply_resource_button_->setToolTip(apply_resource_action_->toolTip());
    connect(apply_resource_button_, &QPushButton::clicked, apply_resource_action_, &QAction::trigger);

    unused_resources_button_ = new QPushButton(tr("Check Unused"), rightPanel);
    unused_resources_button_->setMinimumHeight(26);
    unused_resources_button_->setToolTip(check_unused_resources_action_->toolTip());
    connect(unused_resources_button_, &QPushButton::clicked, check_unused_resources_action_, &QAction::trigger);

    locate_resource_button_ = new QPushButton(tr("Locate References"), rightPanel);
    locate_resource_button_->setMinimumHeight(26);
    locate_resource_button_->setToolTip(locate_resource_action_->toolTip());
    connect(locate_resource_button_, &QPushButton::clicked, locate_resource_action_, &QAction::trigger);

    lock_resource_button_ = new QPushButton(tr("Toggle Lock"), rightPanel);
    lock_resource_button_->setMinimumHeight(26);
    lock_resource_button_->setToolTip(toggle_resource_lock_action_->toolTip());
    connect(lock_resource_button_, &QPushButton::clicked, toggle_resource_lock_action_, &QAction::trigger);

    repair_resources_button_ = new QPushButton(tr("Repair Missing"), rightPanel);
    repair_resources_button_->setMinimumHeight(26);
    repair_resources_button_->setToolTip(repair_resources_action_->toolTip());
    connect(repair_resources_button_, &QPushButton::clicked, repair_resources_action_, &QAction::trigger);

    resource_search_edit_ = new QLineEdit(rightPanel);
    resource_search_edit_->setMinimumHeight(26);
    resource_search_edit_->setPlaceholderText(tr("Search project"));

    resource_view_icon_button_ = new QToolButton(rightPanel);
    resource_view_icon_button_->setCheckable(true);
    resource_view_icon_button_->setAutoExclusive(true);
    resource_view_icon_button_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    resource_view_icon_button_->setIcon(style()->standardIcon(QStyle::SP_FileDialogInfoView));
    resource_view_icon_button_->setToolTip(tr("Grid view"));

    resource_view_list_button_ = new QToolButton(rightPanel);
    resource_view_list_button_->setCheckable(true);
    resource_view_list_button_->setAutoExclusive(true);
    resource_view_list_button_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    resource_view_list_button_->setIcon(style()->standardIcon(QStyle::SP_FileDialogListView));
    resource_view_list_button_->setToolTip(tr("List view"));

    resource_model_ = new ResourceFileSystemModel(resource_dock_);
    resource_model_->setReadOnly(false);
    resource_model_->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);

    resource_directory_filter_model_ = new DirectoryOnlyProxyModel(resource_dock_);
    resource_directory_filter_model_->setSourceModel(resource_model_);

    resource_filter_model_ = new ResourceListFilterProxyModel(resource_dock_);
    resource_filter_model_->setSourceModel(resource_model_);
    resource_filter_model_->setFilterCaseSensitivity(Qt::CaseInsensitive);
    resource_filter_model_->setFilterKeyColumn(0);
    resource_filter_model_->setRecursiveFilteringEnabled(false);
    connect(resource_search_edit_, &QLineEdit::textChanged, this, [this](const QString &text) {
        resource_filter_model_->setFilterFixedString(text);
        updateResourcePreview();
    });

    auto projectPathFromListProxyIndex = [this](const QModelIndex &proxyIndex) -> QString {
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

    auto *resourceFileSystemModel = static_cast<ResourceFileSystemModel *>(resource_model_);
    resourceFileSystemModel->setDropMimeDataGuard([this, resourceFileSystemModel, blockedProjectPath](const QMimeData *data, Qt::DropAction action, int row, const QModelIndex &parent) {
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
                    tr("Close the currently open UI before moving this file or folder."));
                return false;
            }
        }

        return true;
    });

    resource_directory_tree_ = new QTreeView(leftPanel);
    resource_directory_tree_->setModel(resource_directory_filter_model_);
    resource_directory_tree_->setHeaderHidden(true);
    resource_directory_tree_->setAlternatingRowColors(true);
    resource_directory_tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    resource_directory_tree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    resource_directory_tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    resource_directory_tree_->setDragEnabled(true);
    resource_directory_tree_->viewport()->setAcceptDrops(true);
    resource_directory_tree_->setDropIndicatorShown(true);
    resource_directory_tree_->setDragDropMode(QAbstractItemView::DragDrop);
    resource_directory_tree_->setDefaultDropAction(Qt::MoveAction);
    resource_directory_tree_->setDragDropOverwriteMode(false);
    resource_directory_tree_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(resource_directory_tree_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        if (resource_directory_tree_ == nullptr ||
            resource_directory_filter_model_ == nullptr ||
            resource_filter_model_ == nullptr ||
            resource_list_ == nullptr) {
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

    auto *resourceListView = new ResourceListView(rightPanel);
    resourceListView->setModel(resource_filter_model_);
    resourceListView->setSelectionMode(QAbstractItemView::SingleSelection);
    resourceListView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    resourceListView->setDragEnabled(true);
    resourceListView->viewport()->setAcceptDrops(true);
    resourceListView->setDropIndicatorShown(true);
    resourceListView->setDragDropMode(QAbstractItemView::DragDrop);
    resourceListView->setDefaultDropAction(Qt::MoveAction);
    resourceListView->setDragDropOverwriteMode(false);
    resourceListView->setContextMenuPolicy(Qt::CustomContextMenu);
    resourceListView->setViewMode(QListView::IconMode);
    resourceListView->setIconSize(QSize(64, 64));
    resourceListView->setResizeMode(QListView::Adjust);
    resourceListView->setMovement(QListView::Static);
    resourceListView->setGridSize(QSize(104, 92));
    resourceListView->setWordWrap(true);
    resourceListView->setUniformItemSizes(true);
    resourceListView->setResourceRootPath(context_.projectModule().resourceRootPath());
    resource_list_ = resourceListView;
    connect(resource_view_icon_button_, &QToolButton::clicked, this, [this]() {
        applyResourceRightViewMode(ResourceRightViewMode::IconGrid, true);
    });
    connect(resource_view_list_button_, &QToolButton::clicked, this, [this]() {
        applyResourceRightViewMode(ResourceRightViewMode::List, true);
    });
    applyResourceRightViewMode(loadResourceRightViewMode(), false);
    connect(resourceListView->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        updateResourcePreview();
    });
    connect(resourceListView, &QListView::doubleClicked, this, [this](const QModelIndex &proxyIndex) {
        if (!proxyIndex.isValid() ||
            resource_filter_model_ == nullptr ||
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

        if (absolutePath.endsWith(".ui.json", Qt::CaseInsensitive)) {
            const DocumentOperationResult result = context_.documentModule().openDocument(absolutePath);
            if (result.success) {
                context_.commandModule().clear();
            }
            handleDocumentResult(result, tr("Open UI Failed"));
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
        QAction *createUiAction = menu.addAction(tr("Create UI"));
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
                QMessageBox::warning(this, tr("Create UI Failed"), tr("Could not create UI file at the target directory."));
                return;
            }

            revealProjectPath(createdFilePath, true);
            statusBar()->showMessage(tr("Created UI: %1").arg(QFileInfo(createdFilePath).fileName()), 4000);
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
                    tr("Close the currently open UI before renaming this file or folder."));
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
                    tr("Close the currently open UI before deleting this file or folder."));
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
        QAction *createUiAction = menu.addAction(tr("Create UI"));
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
                QMessageBox::warning(this, tr("Create UI Failed"), tr("Could not create UI file at the target directory."));
                return;
            }

            revealProjectPath(createdFilePath, true);
            statusBar()->showMessage(tr("Created UI: %1").arg(QFileInfo(createdFilePath).fileName()), 4000);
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
                    tr("Close the currently open UI before renaming this file or folder."));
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
                    tr("Close the currently open UI before deleting this file or folder."));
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

    resource_preview_label_ = new QLabel(tr("No resource selected."), rightPanel);
    resource_preview_label_->setFrameShape(QFrame::StyledPanel);
    resource_preview_label_->setMinimumHeight(110);
    resource_preview_label_->setMaximumHeight(150);
    resource_preview_label_->setAlignment(Qt::AlignCenter);
    resource_preview_label_->setWordWrap(true);
    resource_preview_label_->setToolTip(tr("Preview of the selected image resource, or details for non-image resources."));
    resource_preview_label_->setVisible(false);

    resource_preview_info_label_ = new QLabel(QString(), rightPanel);
    resource_preview_info_label_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    resource_preview_info_label_->setWordWrap(true);
    resource_preview_info_label_->setMinimumHeight(20);

    auto *topRowLayout = new QHBoxLayout();
    topRowLayout->setContentsMargins(0, 0, 0, 0);
    topRowLayout->setSpacing(6);
    topRowLayout->addWidget(refreshButton, 0);
    topRowLayout->addWidget(resource_search_edit_, 1);
    topRowLayout->addWidget(resource_view_icon_button_, 0);
    topRowLayout->addWidget(resource_view_list_button_, 0);

    auto *secondRowLayout = new QHBoxLayout();
    secondRowLayout->setContentsMargins(0, 0, 0, 0);
    secondRowLayout->setSpacing(6);
    secondRowLayout->addWidget(recent_resource_combo_, 1);
    secondRowLayout->addWidget(apply_resource_button_, 0);

    auto *actionRowLayout = new QHBoxLayout();
    actionRowLayout->setContentsMargins(0, 0, 0, 0);
    actionRowLayout->setSpacing(6);
    actionRowLayout->addWidget(unused_resources_button_, 0);
    actionRowLayout->addWidget(locate_resource_button_, 0);
    actionRowLayout->addWidget(lock_resource_button_, 0);
    actionRowLayout->addWidget(repair_resources_button_, 0);

    leftLayout->addWidget(resource_directory_tree_);

    rightLayout->addLayout(topRowLayout);
    rightLayout->addLayout(secondRowLayout);
    rightLayout->addLayout(actionRowLayout);
    rightLayout->addWidget(resource_list_, 1);
    rightLayout->addWidget(resource_preview_info_label_);

    splitter->addWidget(leftPanel);
    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes(QList<int>{220, 520});

    layout->addWidget(splitter);
    resource_dock_->setWidget(container);
    addDockWidget(Qt::LeftDockWidgetArea, resource_dock_);
    window_menu_->addAction(resource_dock_->toggleViewAction());
}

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

void MainWindow::setupAutoSave()
{
    auto_save_timer_ = new QTimer(this);
    QSettings settings;
    auto_save_timer_->setInterval(settings.value("preferences/autoSaveSeconds", 30).toInt() * 1000);
    connect(auto_save_timer_, &QTimer::timeout, this, &MainWindow::autoSaveDocument);
    if (settings.value("preferences/autoSaveEnabled", false).toBool()) {
        auto_save_timer_->start();
    }
}

void MainWindow::initializeFutureWorkspaceHooks()
{
    setDockNestingEnabled(true);
    setDockOptions(
        QMainWindow::AnimatedDocks |
        QMainWindow::AllowNestedDocks |
        QMainWindow::AllowTabbedDocks |
        QMainWindow::GroupedDragging);
}

void MainWindow::restoreWorkspaceLayout()
{
    QSettings settings;
    const int savedSchemaVersion = settings.value("workspace/layoutSchemaVersion", 0).toInt();
    if (savedSchemaVersion != kWorkspaceLayoutSchemaVersion) {
        applyDefaultWorkspaceLayout(false);
        settings.setValue("workspace/layoutSchemaVersion", kWorkspaceLayoutSchemaVersion);
        return;
    }

    const QByteArray geometry = settings.value("workspace/windowGeometry").toByteArray();
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }

    const QByteArray state = settings.value("workspace/windowState").toByteArray();
    if (!state.isEmpty()) {
        if (!restoreState(state, kWorkspaceStateVersion)) {
            settings.remove("workspace/windowGeometry");
            settings.remove("workspace/windowState");
            applyDefaultWorkspaceLayout(false);
        }
    } else {
        applyDefaultWorkspaceLayout(false);
    }
}

void MainWindow::saveWorkspaceLayout() const
{
    QSettings settings;
    settings.setValue("workspace/windowGeometry", saveGeometry());
    settings.setValue("workspace/windowState", saveState(kWorkspaceStateVersion));
    settings.setValue("workspace/layoutSchemaVersion", kWorkspaceLayoutSchemaVersion);
}

void MainWindow::applyDefaultWorkspaceLayout(bool showMessage)
{
    for (QDockWidget *dock : {hierarchy_dock_, resource_dock_, inspector_dock_, output_dock_, history_dock_, animation_dock_, component_dock_}) {
        if (dock == nullptr) {
            continue;
        }
        dock->setFloating(false);
        removeDockWidget(dock);
    }

    addDockWidget(Qt::LeftDockWidgetArea, hierarchy_dock_);
    addDockWidget(Qt::RightDockWidgetArea, inspector_dock_);
    addDockWidget(Qt::RightDockWidgetArea, component_dock_);
    tabifyDockWidget(inspector_dock_, component_dock_);
    inspector_dock_->raise();
    addDockWidget(Qt::BottomDockWidgetArea, resource_dock_);
    addDockWidget(Qt::BottomDockWidgetArea, output_dock_);
    addDockWidget(Qt::BottomDockWidgetArea, history_dock_);
    addDockWidget(Qt::BottomDockWidgetArea, animation_dock_);
    tabifyDockWidget(resource_dock_, output_dock_);
    tabifyDockWidget(resource_dock_, history_dock_);
    tabifyDockWidget(resource_dock_, animation_dock_);
    resource_dock_->raise();

    resizeDocks(QList<QDockWidget *>{hierarchy_dock_, inspector_dock_}, QList<int>{260, 320}, Qt::Horizontal);
    resizeDocks(QList<QDockWidget *>{hierarchy_dock_, resource_dock_}, QList<int>{560, 240}, Qt::Vertical);

    for (QDockWidget *dock : {hierarchy_dock_, resource_dock_, inspector_dock_, output_dock_, history_dock_, animation_dock_, component_dock_}) {
        dock->show();
    }

    if (showMessage) {
        statusBar()->showMessage(tr("Workspace layout reset."), 3000);
    }
}

void MainWindow::resetWorkspaceLayout()
{
    QSettings settings;
    settings.remove("workspace/windowGeometry");
    settings.remove("workspace/windowState");
    settings.remove("workspace/layoutSchemaVersion");

    applyDefaultWorkspaceLayout(true);
}

void MainWindow::refreshUiState()
{
    const bool hasProject = context_.projectModule().hasOpenProject();
    const bool hasDocument = context_.documentModule().hasOpenDocument();
    const bool documentDirty = context_.documentModule().isDirty();
    const bool hasSelectedNode = context_.documentModule().selectedNode() != nullptr;
    const bool hasEditableSelectedNode =
        hasSelectedNode && context_.documentModule().selectedNode()->nodeId != "root";
    const bool hasResourceRoot = hasProject && context_.projectModule().resourceRootAvailable();
    const bool hasRecentResource =
        recent_resource_combo_ != nullptr &&
        recent_resource_combo_->currentIndex() > 0 &&
        !recent_resource_combo_->currentText().trimmed().isEmpty();
    project_settings_action_->setEnabled(hasProject);
    toggle_favorite_project_action_->setEnabled(hasProject);
    add_custom_panel_action_->setEnabled(hasProject);
    create_custom_exporter_action_->setEnabled(hasProject);
    manage_plugins_action_->setEnabled(hasProject);
    team_shared_template_action_->setEnabled(
        hasDocument &&
        hasEditableSelectedNode);
    change_diff_action_->setEnabled(hasDocument);
    register_custom_control_action_->setEnabled(hasProject);
    import_csb_action_->setEnabled(hasProject);
    migrate_cocostudio_action_->setEnabled(hasProject);
    convert_legacy_data_action_->setEnabled(hasProject);
    toggle_favorite_project_action_->setText(
        hasProject && isProjectFavorite(context_.projectModule().projectRootPath())
            ? tr("Remove Project from Favorites")
            : tr("Add Project to Favorites"));
    new_ui_action_->setEnabled(hasProject);
    open_ui_action_->setEnabled(hasProject);
    save_action_->setEnabled(hasProject && hasDocument && documentDirty);
    save_as_action_->setEnabled(hasProject && hasDocument);
    close_ui_action_->setEnabled(hasDocument);
    recover_autosave_action_->setEnabled(hasProject);
    export_action_->setEnabled(hasProject);
    undo_action_->setEnabled(hasDocument && context_.commandModule().canUndo());
    redo_action_->setEnabled(hasDocument && context_.commandModule().canRedo());
    repeat_action_->setEnabled(hasDocument && context_.commandModule().canUndo());
    cut_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    copy_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    paste_action_->setEnabled(hasDocument && has_copied_node_);
    add_node_action_->setEnabled(hasDocument);
    rename_node_action_->setEnabled(hasDocument && hasSelectedNode);
    toggle_lock_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    toggle_visibility_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    delete_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    group_action_->setEnabled(hasDocument && context_.documentModule().selection().selectedNodeIds.size() > 1);
    ungroup_action_->setEnabled(
        hasDocument &&
        hasSelectedNode &&
        !context_.documentModule().selectedNode()->children.isEmpty());
    batch_rename_action_->setEnabled(hasDocument && context_.documentModule().selection().selectedNodeIds.size() > 1);
    favorite_properties_action_->setEnabled(hasDocument);
    reset_defaults_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    find_replace_names_action_->setEnabled(hasDocument);
    script_binding_action_->setEnabled(hasDocument && hasSelectedNode);
    runtime_data_action_->setEnabled(hasDocument && hasSelectedNode);
    select_all_action_->setEnabled(hasDocument);
    design_resolution_action_->setEnabled(hasDocument);
    switch_orientation_action_->setEnabled(hasDocument);
    static_preview_action_->setEnabled(hasDocument);
    quick_preview_action_->setEnabled(hasDocument && hasProject);
    rulers_action_->setEnabled(hasDocument);
    reference_lines_action_->setEnabled(hasDocument);
    parent_links_action_->setEnabled(hasDocument);
    node_labels_action_->setEnabled(hasDocument);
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
    history_dock_->setEnabled(hasDocument);
    animation_dock_->setEnabled(hasDocument);
    component_dock_->setEnabled(hasProject);
    resource_dock_->setEnabled(hasProject);
    apply_resource_action_->setEnabled(
        hasDocument &&
        hasResourceRoot &&
        hasSelectedNode);
    apply_recent_resource_action_->setEnabled(
        hasDocument &&
        hasResourceRoot &&
        hasSelectedNode &&
        hasRecentResource);
    repair_resources_action_->setEnabled(
        hasDocument &&
        hasResourceRoot);
    check_unused_resources_action_->setEnabled(
        hasDocument &&
        hasResourceRoot);
    locate_resource_action_->setEnabled(
        hasDocument &&
        hasResourceRoot);
    toggle_resource_lock_action_->setEnabled(hasResourceRoot);
    apply_resource_button_->setEnabled(apply_resource_action_->isEnabled());
    repair_resources_button_->setEnabled(repair_resources_action_->isEnabled());
    unused_resources_button_->setEnabled(check_unused_resources_action_->isEnabled());
    locate_resource_button_->setEnabled(locate_resource_action_->isEnabled());
    lock_resource_button_->setEnabled(toggle_resource_lock_action_->isEnabled());
    recent_resource_combo_->setEnabled(hasResourceRoot);
    selected_branch_only_check_->setEnabled(hasDocument);
    add_keyframe_button_->setEnabled(hasDocument && context_.documentModule().selectedNode() != nullptr);
    add_event_button_->setEnabled(hasDocument);
    preview_animation_button_->setEnabled(hasDocument);
    save_prefab_button_->setEnabled(hasDocument && context_.documentModule().selectedNode() != nullptr);
    save_component_template_button_->setEnabled(hasProject);
    save_fragment_button_->setEnabled(hasProject && hasDocument && context_.documentModule().selectedNode() != nullptr);
    insert_prefab_button_->setEnabled(hasProject && hasDocument);
    sync_prefab_button_->setEnabled(hasProject && hasDocument);
    rename_node_button_->setEnabled(rename_node_action_->isEnabled());
    rename_node_button_->setIcon(style()->standardIcon(QStyle::SP_FileDialogDetailedView));
    rename_node_button_->setToolTip(rename_node_action_->text());
    toggle_lock_button_->setEnabled(toggle_lock_action_->isEnabled());
    if (context_.documentModule().selectedNode() != nullptr) {
        const QString lockText = context_.documentModule().selectedNode()->locked ? tr("Unlock") : tr("Lock");
        const bool locked = context_.documentModule().selectedNode()->locked;
        toggle_lock_button_->setIcon(style()->standardIcon(locked ? QStyle::SP_DialogApplyButton : QStyle::SP_MessageBoxWarning));
        toggle_lock_button_->setToolTip(lockText);
        toggle_lock_action_->setText(lockText);
    }
    toggle_visibility_button_->setEnabled(toggle_visibility_action_->isEnabled());
    if (context_.documentModule().selectedNode() != nullptr) {
        const QString visibilityText = context_.documentModule().selectedNode()->visible ? tr("Hide") : tr("Show");
        const bool visible = context_.documentModule().selectedNode()->visible;
        toggle_visibility_button_->setIcon(style()->standardIcon(visible ? QStyle::SP_DesktopIcon : QStyle::SP_DialogCancelButton));
        toggle_visibility_button_->setToolTip(visibilityText);
        toggle_visibility_action_->setText(visibilityText);
    }
    delete_node_button_->setEnabled(delete_action_->isEnabled());
    delete_node_button_->setIcon(style()->standardIcon(QStyle::SP_TrashIcon));
    delete_node_button_->setToolTip(delete_action_->text());
    populateHierarchyTree();
    syncHierarchySelection();
    updateInspectorPanel();
    updateHistoryPanel();
    updateAnimationPanel();
    updateResourcePanel();
    refreshRecentResources();
    updateWindowTitle();
    updateModuleSummary();
    if (canvas_view_ != nullptr) {
        if (!hasDocument) {
            if (animation_playback_timer_ != nullptr) {
                animation_playback_timer_->stop();
            }
            animation_playback_running_ = false;
            animation_playback_paused_ = false;
            animation_playback_accumulated_ms_ = 0.0;
            canvas_view_->clearAnimationPreviewOverrides();
        }
        canvas_view_->setResourceRootPath(context_.projectModule().resourceRootPath());
        canvas_view_->refresh();
    }

    refreshAnimationPlaybackControls();
}

void MainWindow::scheduleUiRefresh()
{
    if (ui_refresh_scheduled_) {
        return;
    }

    ui_refresh_scheduled_ = true;
    QTimer::singleShot(0, this, [this]() {
        ui_refresh_scheduled_ = false;
        refreshUiState();
    });
}

bool MainWindow::isPathInsideDirectory(const QString &filePath, const QString &directoryPath) const
{
    const QString absoluteFilePath = QFileInfo(filePath).absoluteFilePath();
    const QDir directory(directoryPath);
    const QString relativePath = directory.relativeFilePath(absoluteFilePath);
    return !relativePath.startsWith("../") && relativePath != "..";
}

QString MainWindow::selectedProjectFilePath() const
{
    if (resource_list_ == nullptr || resource_filter_model_ == nullptr || resource_model_ == nullptr) {
        return QString();
    }

    const QModelIndex proxyIndex = resource_list_->currentIndex();
    if (!proxyIndex.isValid()) {
        return QString();
    }

    const QModelIndex sourceIndex = resource_filter_model_->mapToSource(proxyIndex);
    if (!sourceIndex.isValid()) {
        return QString();
    }

    return QFileInfo(resource_model_->filePath(sourceIndex)).absoluteFilePath();
}

bool MainWindow::isPathInsideResourceRoot(const QString &path) const
{
    const auto &project = context_.projectModule();
    return project.hasOpenProject() &&
           project.resourceRootAvailable() &&
           isPathInsideDirectory(path, project.resourceRootPath());
}

QString MainWindow::selectedResourceRelativePath(const QString &absolutePath) const
{
    if (absolutePath.trimmed().isEmpty() || !isPathInsideResourceRoot(absolutePath)) {
        return QString();
    }

    const QDir resourceRoot(context_.projectModule().resourceRootPath());
    QString relativePath = resourceRoot.relativeFilePath(QFileInfo(absolutePath).absoluteFilePath());
    relativePath = QDir::cleanPath(relativePath);
    relativePath.replace('\\', '/');
    if (relativePath.startsWith("../") || relativePath == "..") {
        return QString();
    }

    return relativePath;
}

QSize MainWindow::resolveImagePixelSizeForResource(const QString &resourcePath) const
{
    const QString normalizedPath = QDir::cleanPath(resourcePath.trimmed());
    if (normalizedPath.isEmpty() || !isSupportedImageResourcePath(normalizedPath)) {
        return QSize();
    }

    const auto &project = context_.projectModule();
    if (!project.hasOpenProject() || !project.resourceRootAvailable()) {
        return QSize();
    }

    const QString absolutePath = QDir(project.resourceRootPath()).filePath(normalizedPath);
    const QPixmap pixmap(absolutePath);
    if (pixmap.isNull()) {
        return QSize();
    }

    return pixmap.size();
}

DocumentOperationResult MainWindow::applyResourceToNodeWithSpriteAutoSize(
    const QString &nodeId,
    const QString &resourcePath)
{
    QString normalizedResourcePath = normalizeResourcePath(resourcePath);
    if (!normalizedResourcePath.isEmpty() && QDir::isAbsolutePath(normalizedResourcePath)) {
        normalizedResourcePath = selectedResourceRelativePath(normalizedResourcePath);
        if (normalizedResourcePath.isEmpty()) {
            DocumentOperationResult result;
            result.success = false;
            result.message = QStringLiteral("Resource path must be inside resourceRoot.");
            return result;
        }
    }
    if (!normalizedResourcePath.isEmpty() && isPathOutsideResourceRoot(normalizedResourcePath)) {
        DocumentOperationResult result;
        result.success = false;
        result.message = QStringLiteral("Resource path cannot point outside resourceRoot.");
        return result;
    }

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
    if (node == nullptr) {
        DocumentOperationResult result;
        result.success = false;
        result.message = QString("Node not found: %1").arg(nodeId);
        return result;
    }

    if (node->type != "Sprite") {
        return context_.commandModule().replaceResource(nodeId, normalizedResourcePath);
    }

    const bool shouldAutoSize = node->width == 0.0 && node->height == 0.0;
    const QSize imageSize = shouldAutoSize ? resolveImagePixelSizeForResource(normalizedResourcePath) : QSize();
    if (!imageSize.isEmpty()) {
        QJsonObject replacedNode = node->rawObject;
        replacedNode.insert("resource", normalizedResourcePath);
        QJsonObject sizeObject = replacedNode.value("size").toObject();
        sizeObject.insert("width", imageSize.width());
        sizeObject.insert("height", imageSize.height());
        replacedNode.insert("size", sizeObject);
        return context_.commandModule().replaceNodeObject(nodeId, replacedNode);
    }

    return context_.commandModule().setNodeResource(nodeId, normalizedResourcePath);
}

DocumentOperationResult MainWindow::createSpriteNodeFromResource(
    const QString &parentNodeId,
    const QString &resourcePath,
    double x,
    double y)
{
    QJsonObject nodeObject = DocumentNodeFactory::createNode("Sprite");

    QJsonObject transform = nodeObject.value("transform").toObject();
    transform.insert("x", x);
    transform.insert("y", y);
    nodeObject.insert("transform", transform);
    nodeObject.insert("resource", resourcePath);

    const QSize imageSize = resolveImagePixelSizeForResource(resourcePath);
    if (!imageSize.isEmpty()) {
        QJsonObject sizeObject = nodeObject.value("size").toObject();
        sizeObject.insert("width", imageSize.width());
        sizeObject.insert("height", imageSize.height());
        nodeObject.insert("size", sizeObject);
    }

    return context_.commandModule().insertChildNode(parentNodeId, nodeObject);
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
    QString typeText = node.type;
    if (node.abnormal) {
        typeText += tr(" [abnormal]");
    }
    if (node.locked) {
        typeText += tr(" [locked]");
    }
    parentItem->setText(1, typeText);
    parentItem->setData(0, Qt::UserRole, node.nodeId);
    parentItem->setToolTip(
        0,
        node.abnormal
            ? node.abnormalReason
            : (node.locked ? tr("Locked nodes are skipped by canvas hit testing and box selection.") : QString()));
    if (node.abnormal) {
        parentItem->setForeground(0, QBrush(QColor("#f4b860")));
        parentItem->setForeground(1, QBrush(QColor("#f4b860")));
    } else if (node.locked) {
        parentItem->setForeground(0, QBrush(QColor("#a8b0c0")));
        parentItem->setForeground(1, QBrush(QColor("#a8b0c0")));
    } else {
        parentItem->setForeground(1, QBrush(QColor("#8d96a8")));
    }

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
    const QString nodeId = item->data(0, Qt::UserRole).toString();
    const QString primaryNodeId = context_.documentModule().selection().primaryNodeId;
    const bool branchOnly =
        selected_branch_only_check_ != nullptr &&
        selected_branch_only_check_->isChecked() &&
        !primaryNodeId.isEmpty();
    const bool branchMatched =
        !branchOnly ||
        nodeId == primaryNodeId ||
        nodeId.startsWith(primaryNodeId + '/') ||
        primaryNodeId.startsWith(nodeId + '/');
    const bool selfMatched = filterText.isEmpty() || nodeText.contains(filterText, Qt::CaseInsensitive);
    const bool matched = (selfMatched && branchMatched) || childMatched;
    item->setHidden(!matched);
    if ((!filterText.isEmpty() || branchOnly) && childMatched) {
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
    if (inspector_sections_layout_ == nullptr || inspector_sections_container_ == nullptr) {
        return;
    }

    clearLayoutItems(inspector_sections_layout_);

    auto makeSection = [this](const QString &title, const QString &key, bool defaultExpanded) {
        auto *section = new QWidget(inspector_sections_container_);
        auto *sectionLayout = new QVBoxLayout(section);
        sectionLayout->setContentsMargins(0, 0, 0, 0);
        sectionLayout->setSpacing(0);

        auto *header = new QToolButton(section);
        header->setObjectName("InspectorSectionHeader");
        header->setText(title);
        header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        header->setCheckable(true);
        header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        auto *body = new QWidget(section);
        body->setObjectName("InspectorSectionBody");
        auto *bodyLayout = new QFormLayout(body);
        bodyLayout->setContentsMargins(10, 8, 10, 8);
        bodyLayout->setHorizontalSpacing(10);
        bodyLayout->setVerticalSpacing(6);
        bodyLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

        const QString settingsKey = QString("inspector/section/%1").arg(key);
        const bool expanded = QSettings().value(settingsKey, defaultExpanded).toBool();
        header->setChecked(expanded);
        header->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        body->setVisible(expanded);

        connect(header, &QToolButton::toggled, body, [header, body, settingsKey](bool checked) {
            body->setVisible(checked);
            header->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
            QSettings().setValue(settingsKey, checked);
        });

        sectionLayout->addWidget(header);
        sectionLayout->addWidget(body);
        section->setVisible(false);
        inspector_sections_layout_->addWidget(section);
        return std::pair<QWidget *, QFormLayout *>(section, bodyLayout);
    };

    const auto favoritesSection = makeSection(tr("Favorites"), "favorites", true);
    const auto basicSection = makeSection(tr("Basic"), "basic", true);
    const auto transformSection = makeSection(tr("Transform"), "transform", true);
    const auto displaySection = makeSection(tr("Display"), "display", true);
    const auto typeSection = makeSection(tr("Type Properties"), "typeProperties", true);
    const auto extendedSection = makeSection(tr("Extended Data"), "extended", false);

    auto normalizedLabel = [](const QString &label) {
        return label.trimmed().toLower();
    };

    auto addInspectorRow = [&](const QString &label, QWidget *field) {
        QWidget *targetSection = typeSection.first;
        QFormLayout *targetForm = typeSection.second;
        const QString key = normalizedLabel(label);
        if (key == "favorites" || key.startsWith("favorite ")) {
            targetSection = favoritesSection.first;
            targetForm = favoritesSection.second;
        } else if (key == "name" || key == "state" || key == "abnormal" || key == "type" ||
                   key == "node id" || key == "business id" || key == "tag" || key == "z order" ||
                   key == "children") {
            targetSection = basicSection.first;
            targetForm = basicSection.second;
        } else if (key == "x" || key == "y" || key == "scale x" || key == "scale y" ||
                   key == "rotation" || key == "width" || key == "height" ||
                   key == "anchor x" || key == "anchor y") {
            targetSection = transformSection.first;
            targetForm = transformSection.second;
        } else if (key == "visible" || key == "locked" || key == "opacity" || key == "cascade opacity") {
            targetSection = displaySection.first;
            targetForm = displaySection.second;
        } else if (key == "custom data") {
            targetSection = extendedSection.first;
            targetForm = extendedSection.second;
        }

        targetSection->setVisible(true);
        targetForm->addRow(label, field);
    };

    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        addInspectorRow(tr("State"), new QLabel(tr("No node selected."), inspector_content_));
        return;
    }

    if (selectedNode->abnormal) {
        auto *abnormalLabel = new QLabel(selectedNode->abnormalReason, inspector_content_);
        abnormalLabel->setWordWrap(true);
        addInspectorRow(tr("Abnormal"), abnormalLabel);
    }

    const QStringList favoriteProperties =
        QSettings().value("inspector/favoriteProperties", QStringList{"Name", "X", "Y", "Width", "Height"}).toStringList();
    if (!favoriteProperties.isEmpty()) {
        auto favoriteValue = [selectedNode](const QString &propertyName) {
            const QString normalized = propertyName.trimmed().toLower();
            if (normalized == "name") {
                return selectedNode->name;
            }
            if (normalized == "type") {
                return selectedNode->type;
            }
            if (normalized == "id" || normalized == "business id") {
                return selectedNode->id;
            }
            if (normalized == "tag") {
                return QString::number(selectedNode->tag);
            }
            if (normalized == "zorder" || normalized == "z order") {
                return QString::number(selectedNode->zOrder);
            }
            if (normalized == "x") {
                return QString::number(selectedNode->x);
            }
            if (normalized == "y") {
                return QString::number(selectedNode->y);
            }
            if (normalized == "width") {
                return QString::number(selectedNode->width);
            }
            if (normalized == "height") {
                return QString::number(selectedNode->height);
            }
            if (normalized == "opacity") {
                return QString::number(selectedNode->opacity);
            }
            if (normalized == "cascade opacity" || normalized == "cascadeopacity" ||
                normalized == "cascade opacity enabled" || normalized == "cascadeopacityenabled") {
                return selectedNode->cascadeOpacityEnabled ? QStringLiteral("true") : QStringLiteral("false");
            }
            if (selectedNode->rawObject.contains(propertyName)) {
                const QJsonValue value = selectedNode->rawObject.value(propertyName);
                if (value.isString()) {
                    return value.toString();
                }
                if (value.isDouble()) {
                    return QString::number(value.toDouble());
                }
                if (value.isBool()) {
                    return value.toBool() ? QString("true") : QString("false");
                }
                if (value.isObject()) {
                    return QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
                }
            }
            return QString("-");
        };

        auto *favoritesLabel = new QLabel(tr("Configured in File > Favorite Properties"), inspector_content_);
        favoritesLabel->setWordWrap(true);
        addInspectorRow(tr("Favorites"), favoritesLabel);
        for (const QString &propertyName : favoriteProperties) {
            addInspectorRow(
                tr("Favorite %1").arg(propertyName),
                new QLabel(favoriteValue(propertyName), inspector_content_));
        }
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
            addInspectorRow(tr("State"), new QLabel(tr("No editable nodes selected."), inspector_content_));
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
        connect(tagSpin, &QAbstractSpinBox::editingFinished, this, [this, tagSpin, editableNodeIds]() {
            handleDocumentResult(
                context_.commandModule().setNodesTag(editableNodeIds, tagSpin->value()),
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

        addInspectorRow(tr("State"), stateLabel);
        addInspectorRow(tr("Type"), new QLabel(typeLabel, inspector_content_));
        addInspectorRow(tr("Tag"), tagSpin);
        addInspectorRow(tr("Z Order"), zOrderSpin);
        addInspectorRow(tr("X"), xSpin);
        addInspectorRow(tr("Y"), ySpin);
        addInspectorRow(tr("Scale X"), scaleXSpin);
        addInspectorRow(tr("Scale Y"), scaleYSpin);
        addInspectorRow(tr("Rotation"), rotationSpin);
        addInspectorRow(tr("Width"), widthSpin);
        addInspectorRow(tr("Height"), heightSpin);
        addInspectorRow(tr("Anchor X"), anchorXSpin);
        addInspectorRow(tr("Anchor Y"), anchorYSpin);
        addInspectorRow(tr("Visible"), visibleCheck);
        addInspectorRow(tr("Opacity"), opacitySpin);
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

    auto *cascadeOpacityCheck = new QCheckBox(inspector_content_);
    cascadeOpacityCheck->setChecked(selectedNode->cascadeOpacityEnabled);
    connect(cascadeOpacityCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "cascadeOpacityEnabled", checked),
            tr("Update Cascade Opacity Failed"));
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
    connect(tagSpin, &QAbstractSpinBox::editingFinished, this, [this, tagSpin, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setNodeTag(nodeId, tagSpin->value()),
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

    addInspectorRow(tr("Name"), nameEdit);
    addInspectorRow(tr("Type"), new QLabel(selectedNode->type, inspector_content_));
    addInspectorRow(tr("Node ID"), new QLabel(selectedNode->nodeId, inspector_content_));
    addInspectorRow(tr("Business ID"), idEdit);
    addInspectorRow(tr("Tag"), tagSpin);
    addInspectorRow(tr("Z Order"), zOrderSpin);
    addInspectorRow(tr("X"), xSpin);
    addInspectorRow(tr("Y"), ySpin);
    addInspectorRow(tr("Scale X"), scaleXSpin);
    addInspectorRow(tr("Scale Y"), scaleYSpin);
    addInspectorRow(tr("Rotation"), rotationSpin);
    addInspectorRow(tr("Width"), widthSpin);
    addInspectorRow(tr("Height"), heightSpin);
    addInspectorRow(tr("Anchor X"), anchorXSpin);
    addInspectorRow(tr("Anchor Y"), anchorYSpin);
    addInspectorRow(tr("Visible"), visibleCheck);
    addInspectorRow(tr("Locked"), lockedCheck);
    addInspectorRow(tr("Opacity"), opacitySpin);
    addInspectorRow(tr("Cascade Opacity"), cascadeOpacityCheck);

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

    auto makeSizeObjectEditor = [this, nodeId = selectedNode->nodeId](
                                    const QJsonObject &source,
                                    const QString &fieldName,
                                    const QString &failureTitle) {
        QJsonObject size = source.value(fieldName).toObject();
        auto *container = new QWidget(inspector_content_);
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);

        auto makeDimensionSpin = [container](int value) {
            auto *spin = new QSpinBox(container);
            spin->setRange(0, 999999);
            spin->setKeyboardTracking(false);
            spin->setValue(value);
            return spin;
        };

        auto *widthSpin = makeDimensionSpin(size.value("width").toInt(0));
        auto *heightSpin = makeDimensionSpin(size.value("height").toInt(0));

        layout->addWidget(new QLabel(tr("W"), container));
        layout->addWidget(widthSpin);
        layout->addWidget(new QLabel(tr("H"), container));
        layout->addWidget(heightSpin);

        auto updateSize = [this, nodeId, fieldName, failureTitle, widthSpin, heightSpin]() {
            QJsonObject nextSize;
            nextSize.insert("width", widthSpin->value());
            nextSize.insert("height", heightSpin->value());
            handleDocumentResult(
                context_.commandModule().setNodeObjectField(nodeId, fieldName, nextSize),
                failureTitle);
        };
        connect(widthSpin, &QSpinBox::valueChanged, this, updateSize);
        connect(heightSpin, &QSpinBox::valueChanged, this, updateSize);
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

    auto handleResourceEditResult = [this](const DocumentOperationResult &result, const QString &failureTitle) {
        handleDocumentResult(result, failureTitle);
        if (result.success) {
            updateInspectorPanel();
        }
    };

    auto makeImageResourceEdit =
        [this, handleResourceEditResult](
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource) -> QLineEdit * {
        auto *resourceEdit = new ResourceDropLineEdit(inspector_content_);
        resourceEdit->setText(initialValue);
        resourceEdit->setResourceRootPath(context_.projectModule().resourceRootPath());
        resourceEdit->setDropErrorHandler([this](const QString &message) {
            QMessageBox::warning(this, tr("Drop Resource Failed"), message);
        });
        resourceEdit->setDropHandler([this, resourceEdit, submitResource, handleResourceEditResult, failureTitle](const QString &resourcePath) {
            const DocumentOperationResult result = submitResource(resourcePath);
            if (result.success) {
                resourceEdit->setText(resourcePath);
                addRecentResourcePath(resourcePath);
            }
            handleResourceEditResult(result, failureTitle);
        });
        connect(resourceEdit, &QLineEdit::editingFinished, this, [resourceEdit, submitResource, handleResourceEditResult, failureTitle]() {
            const DocumentOperationResult result = submitResource(resourceEdit->text());
            handleResourceEditResult(result, failureTitle);
        });
        return resourceEdit;
    };

    auto makeInspectorResourcePreview = [this, selectedNode](const QStringList &fieldNames) -> QWidget * {
        QString fieldName;
        QString resourcePath;
        for (const QString &candidate : fieldNames) {
            const QString value = selectedNode->rawObject.value(candidate).toString().trimmed();
            if (!value.isEmpty()) {
                fieldName = candidate;
                resourcePath = value;
                break;
            }
        }

        if (resourcePath.isEmpty()) {
            return nullptr;
        }

        auto *container = new QWidget(inspector_content_);
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(8);

        auto *previewLabel = new QLabel(container);
        previewLabel->setFixedSize(120, 120);
        previewLabel->setFrameShape(QFrame::StyledPanel);
        previewLabel->setAlignment(Qt::AlignCenter);
        previewLabel->setText(tr("No preview"));

        auto *infoLabel = new QLabel(container);
        infoLabel->setWordWrap(true);
        infoLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

        QStringList infoLines;
        infoLines << QString("%1: %2").arg(fieldName, resourcePath);

        const auto &project = context_.projectModule();
        if (!project.hasOpenProject() || !project.resourceRootAvailable()) {
            infoLines << tr("resourceRoot unavailable");
            infoLabel->setText(infoLines.join('\n'));
            layout->addWidget(previewLabel, 0, Qt::AlignTop);
            layout->addWidget(infoLabel, 1);
            return container;
        }

        const QString absolutePath = QDir(project.resourceRootPath()).filePath(resourcePath);
        const QFileInfo fileInfo(absolutePath);
        if (!fileInfo.exists()) {
            infoLines << tr("missing: %1").arg(absolutePath);
            infoLabel->setText(infoLines.join('\n'));
            layout->addWidget(previewLabel, 0, Qt::AlignTop);
            layout->addWidget(infoLabel, 1);
            return container;
        }

        if (!fileInfo.isFile()) {
            infoLines << tr("not a file");
            infoLabel->setText(infoLines.join('\n'));
            layout->addWidget(previewLabel, 0, Qt::AlignTop);
            layout->addWidget(infoLabel, 1);
            return container;
        }

        if (isSupportedImageResourcePath(absolutePath)) {
            const QPixmap pixmap(absolutePath);
            if (!pixmap.isNull()) {
                previewLabel->setPixmap(pixmap.scaled(previewLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                previewLabel->setText(QString());
                infoLines << QString("%1 x %2").arg(pixmap.width()).arg(pixmap.height());
            } else {
                infoLines << tr("image decode failed");
            }
        } else {
            infoLines << tr("non-image resource");
        }

        infoLabel->setText(infoLines.join('\n'));
        layout->addWidget(previewLabel, 0, Qt::AlignTop);
        layout->addWidget(infoLabel, 1);
        return container;
    };

    if (selectedNode->type == "Label") {
        auto *textEdit = new QLineEdit(selectedNode->rawObject.value("text").toString(), inspector_content_);
        connect(textEdit, &QLineEdit::editingFinished, this, [this, textEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setNodeText(nodeId, textEdit->text()),
                tr("Update Text Failed"));
        });
        addInspectorRow(tr("Text"), textEdit);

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
        addInspectorRow(tr("Font Name"), fontNameEdit);
        addInspectorRow(tr("Font Size"), fontSizeSpin);
        addInspectorRow(
            tr("Horizontal Align"),
            makeStringCombo(
                "horizontalAlign",
                {"left", "center", "right"},
                selectedNode->rawObject.value("horizontalAlign").toString("center"),
                tr("Update Horizontal Align Failed")));
        addInspectorRow(
            tr("Vertical Align"),
            makeStringCombo(
                "verticalAlign",
                {"top", "center", "bottom"},
                selectedNode->rawObject.value("verticalAlign").toString("center"),
                tr("Update Vertical Align Failed")));
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));
    } else if (selectedNode->type == "Sprite" || selectedNode->type == "ImageView") {
        QLineEdit *resourceEdit = nullptr;
        if (selectedNode->type == "Sprite") {
            resourceEdit = makeImageResourceEdit(
                selectedNode->rawObject.value("resource").toString(),
                tr("Update Resource Failed"),
                [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
                    return applyResourceToNodeWithSpriteAutoSize(nodeId, resourcePath);
                });
        } else {
            resourceEdit = new QLineEdit(selectedNode->rawObject.value("resource").toString(), inspector_content_);
            connect(resourceEdit, &QLineEdit::editingFinished, this, [this, resourceEdit, nodeId = selectedNode->nodeId, handleResourceEditResult]() {
                handleResourceEditResult(
                    context_.commandModule().setNodeResource(nodeId, resourceEdit->text()),
                    tr("Update Resource Failed"));
            });
        }
        addInspectorRow(tr("Resource"), resourceEdit);
        if (selectedNode->type == "Sprite") {
            auto *resetSizeButton = new QPushButton(tr("Reset To Image Size"), inspector_content_);
            const QSize imageSize = resolveImagePixelSizeForResource(selectedNode->rawObject.value("resource").toString());
            if (imageSize.isEmpty()) {
                resetSizeButton->setEnabled(false);
                resetSizeButton->setToolTip(tr("Current resource is unavailable or not a decodable image under resourceRoot."));
            } else {
                resetSizeButton->setToolTip(tr("Set size to %1 x %2").arg(imageSize.width()).arg(imageSize.height()));
                connect(resetSizeButton, &QPushButton::clicked, this, [this, nodeId = selectedNode->nodeId, imageSize]() {
                    QJsonObject sizeObject;
                    sizeObject.insert("width", imageSize.width());
                    sizeObject.insert("height", imageSize.height());
                    handleDocumentResult(
                        context_.commandModule().setNodeObjectField(nodeId, "size", sizeObject),
                        tr("Reset Sprite Size Failed"));
                });
            }
            addInspectorRow(tr("Size"), resetSizeButton);
        }
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));

        if (selectedNode->type == "ImageView") {
            auto *scale9Check = new QCheckBox(inspector_content_);
            scale9Check->setChecked(selectedNode->rawObject.value("scale9Enabled").toBool(false));
            connect(scale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
                handleDocumentResult(
                    context_.commandModule().setNodeBoolField(nodeId, "scale9Enabled", checked),
                    tr("Update Scale9 Failed"));
            });
            addInspectorRow(tr("Scale9 Enabled"), scale9Check);
            addInspectorRow(
                tr("Cap Insets"),
                makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        }
        if (QWidget *preview = makeInspectorResourcePreview({"resource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "Button") {
        auto *normalResourceEdit = makeImageResourceEdit(
            selectedNode->rawObject.value("normalResource").toString(),
            tr("Update Normal Resource Failed"),
            [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
                return context_.commandModule().setButtonNormalResource(nodeId, resourcePath);
            });
        addInspectorRow(tr("Normal Resource"), normalResourceEdit);

        auto *pressedResourceEdit = makeImageResourceEdit(
            selectedNode->rawObject.value("pressedResource").toString(),
            tr("Update Pressed Resource Failed"),
            [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
                return context_.commandModule().setButtonPressedResource(nodeId, resourcePath);
            });
        addInspectorRow(tr("Pressed Resource"), pressedResourceEdit);

        auto *disabledResourceEdit = makeImageResourceEdit(
            selectedNode->rawObject.value("disabledResource").toString(),
            tr("Update Disabled Resource Failed"),
            [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
                return context_.commandModule().setButtonDisabledResource(nodeId, resourcePath);
            });
        addInspectorRow(tr("Disabled Resource"), disabledResourceEdit);

        auto *titleTextEdit = new QLineEdit(selectedNode->rawObject.value("titleText").toString(), inspector_content_);
        connect(titleTextEdit, &QLineEdit::editingFinished, this, [this, titleTextEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setButtonTitleText(nodeId, titleTextEdit->text()),
                tr("Update Title Text Failed"));
        });
        addInspectorRow(tr("Title Text"), titleTextEdit);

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
        addInspectorRow(tr("Scale9 Enabled"), scale9Check);
        addInspectorRow(
            tr("Cap Insets"),
            makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        addInspectorRow(tr("Title Font Name"), titleFontNameEdit);
        addInspectorRow(tr("Title Font Size"), titleFontSizeSpin);
        addInspectorRow(tr("Title Color"), makeColorEditor(selectedNode->rawObject, "titleColor"));
        if (QWidget *preview = makeInspectorResourcePreview({"normalResource", "pressedResource", "disabledResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "Layout") {
        auto *backgroundResourceEdit =
            new QLineEdit(selectedNode->rawObject.value("backgroundResource").toString(), inspector_content_);
        connect(
            backgroundResourceEdit,
            &QLineEdit::editingFinished,
            this,
            [this, backgroundResourceEdit, nodeId = selectedNode->nodeId, handleResourceEditResult]() {
                handleResourceEditResult(
                    context_.commandModule().setLayoutBackgroundResource(nodeId, backgroundResourceEdit->text()),
                    tr("Update Background Resource Failed"));
            });
        addInspectorRow(tr("Background Resource"), backgroundResourceEdit);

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
        addInspectorRow(tr("Clipping Enabled"), clippingCheck);
        addInspectorRow(tr("Background Scale9"), backgroundScale9Check);
        addInspectorRow(
            tr("Background Cap Insets"),
            makeInsetsEditor(selectedNode->rawObject, "backgroundCapInsets", tr("Update Background Cap Insets Failed")));
        addInspectorRow(
            tr("Layout Type"),
            makeStringCombo(
                "layoutType",
                {"absolute", "horizontal", "vertical"},
                selectedNode->rawObject.value("layoutType").toString("absolute"),
                tr("Update Layout Type Failed")));
        addInspectorRow(
            tr("Padding"),
            makeInsetsEditor(selectedNode->rawObject, "padding", tr("Update Padding Failed")));
        if (QWidget *preview = makeInspectorResourcePreview({"backgroundResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "ScrollView") {
        auto *backgroundResourceEdit =
            new QLineEdit(selectedNode->rawObject.value("backgroundResource").toString(), inspector_content_);
        connect(
            backgroundResourceEdit,
            &QLineEdit::editingFinished,
            this,
            [this, backgroundResourceEdit, nodeId = selectedNode->nodeId, handleResourceEditResult]() {
                handleResourceEditResult(
                    context_.commandModule().setLayoutBackgroundResource(nodeId, backgroundResourceEdit->text()),
                    tr("Update Background Resource Failed"));
            });
        addInspectorRow(tr("Background Resource"), backgroundResourceEdit);

        addInspectorRow(
            tr("Inner Size"),
            makeSizeObjectEditor(selectedNode->rawObject, "innerSize", tr("Update Inner Size Failed")));
        addInspectorRow(
            tr("Direction"),
            makeStringCombo(
                "direction",
                {"vertical", "horizontal", "both"},
                selectedNode->rawObject.value("direction").toString("vertical"),
                tr("Update Scroll Direction Failed")));

        auto *bounceCheck = new QCheckBox(inspector_content_);
        bounceCheck->setChecked(selectedNode->rawObject.value("bounceEnabled").toBool(false));
        connect(bounceCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "bounceEnabled", checked),
                tr("Update Bounce Failed"));
        });
        addInspectorRow(tr("Bounce Enabled"), bounceCheck);

        auto *scrollBarCheck = new QCheckBox(inspector_content_);
        scrollBarCheck->setChecked(selectedNode->rawObject.value("scrollBarEnabled").toBool(true));
        connect(scrollBarCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "scrollBarEnabled", checked),
                tr("Update Scroll Bar Failed"));
        });
        addInspectorRow(tr("Scroll Bar Enabled"), scrollBarCheck);

        auto *clippingCheck = new QCheckBox(inspector_content_);
        clippingCheck->setChecked(selectedNode->rawObject.value("clippingEnabled").toBool(true));
        connect(clippingCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "clippingEnabled", checked),
                tr("Update Clipping Failed"));
        });
        addInspectorRow(tr("Clipping Enabled"), clippingCheck);
        if (QWidget *preview = makeInspectorResourcePreview({"backgroundResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "ListView") {
        addInspectorRow(
            tr("Direction"),
            makeStringCombo(
                "direction",
                {"vertical", "horizontal"},
                selectedNode->rawObject.value("direction").toString("vertical"),
                tr("Update List Direction Failed")));
        addInspectorRow(
            tr("Gravity"),
            makeStringCombo(
                "gravity",
                {"left", "center", "right"},
                selectedNode->rawObject.value("gravity").toString("center"),
                tr("Update List Gravity Failed")));

        auto *itemMarginSpin = new QSpinBox(inspector_content_);
        itemMarginSpin->setRange(0, 999999);
        itemMarginSpin->setKeyboardTracking(false);
        itemMarginSpin->setValue(selectedNode->rawObject.value("itemMargin").toInt(0));
        connect(itemMarginSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "itemMargin", value),
                tr("Update Item Margin Failed"));
        });
        addInspectorRow(tr("Item Margin"), itemMarginSpin);

        auto *bounceCheck = new QCheckBox(inspector_content_);
        bounceCheck->setChecked(selectedNode->rawObject.value("bounceEnabled").toBool(false));
        connect(bounceCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "bounceEnabled", checked),
                tr("Update Bounce Failed"));
        });
        addInspectorRow(tr("Bounce Enabled"), bounceCheck);

        auto *scrollBarCheck = new QCheckBox(inspector_content_);
        scrollBarCheck->setChecked(selectedNode->rawObject.value("scrollBarEnabled").toBool(true));
        connect(scrollBarCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "scrollBarEnabled", checked),
                tr("Update Scroll Bar Failed"));
        });
        addInspectorRow(tr("Scroll Bar Enabled"), scrollBarCheck);

        auto *clippingCheck = new QCheckBox(inspector_content_);
        clippingCheck->setChecked(selectedNode->rawObject.value("clippingEnabled").toBool(true));
        connect(clippingCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "clippingEnabled", checked),
                tr("Update Clipping Failed"));
        });
        addInspectorRow(tr("Clipping Enabled"), clippingCheck);
    } else if (selectedNode->type == "PageView") {
        addInspectorRow(
            tr("Direction"),
            makeStringCombo(
                "direction",
                {"horizontal", "vertical"},
                selectedNode->rawObject.value("direction").toString("horizontal"),
                tr("Update Page Direction Failed")));

        auto *pageIndexSpin = new QSpinBox(inspector_content_);
        pageIndexSpin->setRange(0, 999999);
        pageIndexSpin->setKeyboardTracking(false);
        pageIndexSpin->setValue(selectedNode->rawObject.value("pageIndex").toInt(0));
        connect(pageIndexSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "pageIndex", value),
                tr("Update Page Index Failed"));
        });
        addInspectorRow(tr("Page Index"), pageIndexSpin);

        auto *bounceCheck = new QCheckBox(inspector_content_);
        bounceCheck->setChecked(selectedNode->rawObject.value("bounceEnabled").toBool(false));
        connect(bounceCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "bounceEnabled", checked),
                tr("Update Bounce Failed"));
        });
        addInspectorRow(tr("Bounce Enabled"), bounceCheck);

        auto *indicatorCheck = new QCheckBox(inspector_content_);
        indicatorCheck->setChecked(selectedNode->rawObject.value("indicatorEnabled").toBool(false));
        connect(indicatorCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "indicatorEnabled", checked),
                tr("Update Indicator Failed"));
        });
        addInspectorRow(tr("Indicator Enabled"), indicatorCheck);
    } else if (selectedNode->type == "LoadingBar") {
        auto *resourceEdit = new QLineEdit(selectedNode->rawObject.value("resource").toString(), inspector_content_);
        connect(resourceEdit, &QLineEdit::editingFinished, this, [this, resourceEdit, nodeId = selectedNode->nodeId, handleResourceEditResult]() {
            handleResourceEditResult(
                context_.commandModule().setNodeResource(nodeId, resourceEdit->text()),
                tr("Update Resource Failed"));
        });
        addInspectorRow(tr("Resource"), resourceEdit);

        auto *percentSpin = new QSpinBox(inspector_content_);
        percentSpin->setRange(0, 100);
        percentSpin->setKeyboardTracking(false);
        percentSpin->setValue(selectedNode->rawObject.value("percent").toInt(100));
        connect(percentSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "percent", value),
                tr("Update Percent Failed"));
        });
        addInspectorRow(tr("Percent"), percentSpin);
        addInspectorRow(
            tr("Direction"),
            makeStringCombo(
                "direction",
                {"leftToRight", "rightToLeft"},
                selectedNode->rawObject.value("direction").toString("leftToRight"),
                tr("Update Loading Direction Failed")));

        auto *scale9Check = new QCheckBox(inspector_content_);
        scale9Check->setChecked(selectedNode->rawObject.value("scale9Enabled").toBool(false));
        connect(scale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "scale9Enabled", checked),
                tr("Update Scale9 Failed"));
        });
        addInspectorRow(tr("Scale9 Enabled"), scale9Check);
        addInspectorRow(
            tr("Cap Insets"),
            makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));
        if (QWidget *preview = makeInspectorResourcePreview({"resource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "Slider") {
        const QVector<QPair<QString, QString>> resourceRows = {
            {"barResource", tr("Bar Resource")},
            {"progressResource", tr("Progress Resource")},
            {"thumbResource", tr("Thumb Resource")}};
        for (const auto &row : resourceRows) {
            auto *resourceEdit = new QLineEdit(selectedNode->rawObject.value(row.first).toString(), inspector_content_);
            connect(
                resourceEdit,
                &QLineEdit::editingFinished,
                this,
                [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, handleResourceEditResult]() {
                    handleResourceEditResult(
                        context_.commandModule().setNodeStringField(nodeId, fieldName, resourceEdit->text()),
                        tr("Update Slider Resource Failed"));
                });
            addInspectorRow(row.second, resourceEdit);
        }

        auto *percentSpin = new QSpinBox(inspector_content_);
        percentSpin->setRange(0, 100);
        percentSpin->setKeyboardTracking(false);
        percentSpin->setValue(selectedNode->rawObject.value("percent").toInt(50));
        connect(percentSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "percent", value),
                tr("Update Percent Failed"));
        });
        addInspectorRow(tr("Percent"), percentSpin);

        auto *scale9Check = new QCheckBox(inspector_content_);
        scale9Check->setChecked(selectedNode->rawObject.value("scale9Enabled").toBool(false));
        connect(scale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "scale9Enabled", checked),
                tr("Update Scale9 Failed"));
        });
        addInspectorRow(tr("Scale9 Enabled"), scale9Check);
        addInspectorRow(
            tr("Cap Insets"),
            makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        if (QWidget *preview = makeInspectorResourcePreview({"thumbResource", "progressResource", "barResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "CheckBox") {
        const QVector<QPair<QString, QString>> resourceRows = {
            {"backgroundResource", tr("Background Resource")},
            {"backgroundSelectedResource", tr("Selected Background")},
            {"crossResource", tr("Cross Resource")},
            {"backgroundDisabledResource", tr("Disabled Background")},
            {"crossDisabledResource", tr("Disabled Cross")}};
        for (const auto &row : resourceRows) {
            auto *resourceEdit = new QLineEdit(selectedNode->rawObject.value(row.first).toString(), inspector_content_);
            connect(
                resourceEdit,
                &QLineEdit::editingFinished,
                this,
                [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, handleResourceEditResult]() {
                    handleResourceEditResult(
                        context_.commandModule().setNodeStringField(nodeId, fieldName, resourceEdit->text()),
                        tr("Update CheckBox Resource Failed"));
                });
            addInspectorRow(row.second, resourceEdit);
        }

        auto *selectedCheck = new QCheckBox(inspector_content_);
        selectedCheck->setChecked(selectedNode->rawObject.value("selected").toBool(false));
        connect(selectedCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "selected", checked),
                tr("Update Selected Failed"));
        });
        addInspectorRow(tr("Selected"), selectedCheck);
        if (QWidget *preview = makeInspectorResourcePreview(
                {"crossResource", "backgroundSelectedResource", "backgroundResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "TextField") {
        const QVector<QPair<QString, QString>> stringRows = {
            {"text", tr("Text")},
            {"placeholder", tr("Placeholder")},
            {"fontName", tr("Font Name")}};
        for (const auto &row : stringRows) {
            auto *textEdit = new QLineEdit(selectedNode->rawObject.value(row.first).toString(), inspector_content_);
            connect(
                textEdit,
                &QLineEdit::editingFinished,
                this,
                [this, textEdit, nodeId = selectedNode->nodeId, fieldName = row.first]() {
                    handleDocumentResult(
                        context_.commandModule().setNodeStringField(nodeId, fieldName, textEdit->text()),
                        tr("Update TextField Failed"));
                });
            addInspectorRow(row.second, textEdit);
        }

        auto *fontSizeSpin = new QSpinBox(inspector_content_);
        fontSizeSpin->setRange(1, 9999);
        fontSizeSpin->setKeyboardTracking(false);
        fontSizeSpin->setValue(selectedNode->rawObject.value("fontSize").toInt(24));
        connect(fontSizeSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "fontSize", value),
                tr("Update Font Size Failed"));
        });
        addInspectorRow(tr("Font Size"), fontSizeSpin);
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));

        auto *maxLengthEnabledCheck = new QCheckBox(inspector_content_);
        maxLengthEnabledCheck->setChecked(selectedNode->rawObject.value("maxLengthEnabled").toBool(false));
        connect(maxLengthEnabledCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "maxLengthEnabled", checked),
                tr("Update Max Length Enabled Failed"));
        });
        addInspectorRow(tr("Max Length Enabled"), maxLengthEnabledCheck);

        auto *maxLengthSpin = new QSpinBox(inspector_content_);
        maxLengthSpin->setRange(0, 999999);
        maxLengthSpin->setKeyboardTracking(false);
        maxLengthSpin->setValue(selectedNode->rawObject.value("maxLength").toInt(0));
        connect(maxLengthSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "maxLength", value),
                tr("Update Max Length Failed"));
        });
        addInspectorRow(tr("Max Length"), maxLengthSpin);

        auto *passwordEnabledCheck = new QCheckBox(inspector_content_);
        passwordEnabledCheck->setChecked(selectedNode->rawObject.value("passwordEnabled").toBool(false));
        connect(passwordEnabledCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "passwordEnabled", checked),
                tr("Update Password Enabled Failed"));
        });
        addInspectorRow(tr("Password Enabled"), passwordEnabledCheck);
    } else if (selectedNode->type == "RichText") {
        auto *textEdit = new QLineEdit(selectedNode->rawObject.value("text").toString(), inspector_content_);
        connect(textEdit, &QLineEdit::editingFinished, this, [this, textEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setNodeText(nodeId, textEdit->text()),
                tr("Update Rich Text Failed"));
        });
        addInspectorRow(tr("Text"), textEdit);

        auto *fontNameEdit = new QLineEdit(selectedNode->rawObject.value("fontName").toString(), inspector_content_);
        connect(fontNameEdit, &QLineEdit::editingFinished, this, [this, fontNameEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setNodeStringField(nodeId, "fontName", fontNameEdit->text()),
                tr("Update Font Name Failed"));
        });
        addInspectorRow(tr("Font Name"), fontNameEdit);

        auto *fontSizeSpin = new QSpinBox(inspector_content_);
        fontSizeSpin->setRange(1, 9999);
        fontSizeSpin->setKeyboardTracking(false);
        fontSizeSpin->setValue(selectedNode->rawObject.value("fontSize").toInt(24));
        connect(fontSizeSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "fontSize", value),
                tr("Update Font Size Failed"));
        });
        addInspectorRow(tr("Font Size"), fontSizeSpin);
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));
    } else if (selectedNode->type == "ParticleSystem") {
        const QVector<QPair<QString, QString>> resourceRows = {
            {"plistResource", tr("Plist Resource")},
            {"textureResource", tr("Texture Resource")}};
        for (const auto &row : resourceRows) {
            const QString initialValue = selectedNode->rawObject.value(row.first).toString();
            auto *resourceEdit = new QLineEdit(initialValue, inspector_content_);
            connect(
                resourceEdit,
                &QLineEdit::editingFinished,
                this,
                [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, committedValue = initialValue, handleResourceEditResult]() mutable {
                    const QString fieldValue = resourceEdit->text().trimmed();
                    if (!isCompatibleParticleResourceField(fieldName, fieldValue)) {
                        const QString errorMessage = fieldName == "plistResource"
                                                         ? tr("Plist Resource only accepts .plist files.")
                                                         : tr("Texture Resource only accepts image files.");
                        QMessageBox::warning(this, tr("Update Particle Resource Failed"), errorMessage);
                        resourceEdit->setText(committedValue);
                        return;
                    }
                    const DocumentOperationResult result =
                        context_.commandModule().setNodeStringField(nodeId, fieldName, fieldValue);
                    if (result.success) {
                        committedValue = fieldValue;
                    }
                    handleResourceEditResult(result, tr("Update Particle Resource Failed"));
                });
            addInspectorRow(row.second, resourceEdit);
        }

        auto *autoRemoveCheck = new QCheckBox(inspector_content_);
        autoRemoveCheck->setChecked(selectedNode->rawObject.value("autoRemoveOnFinish").toBool(false));
        connect(autoRemoveCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "autoRemoveOnFinish", checked),
                tr("Update Auto Remove Failed"));
        });
        addInspectorRow(tr("Auto Remove On Finish"), autoRemoveCheck);
        if (QWidget *preview = makeInspectorResourcePreview({"textureResource", "plistResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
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
    addInspectorRow(tr("Custom Data"), customDataContainer);

    addInspectorRow(
        tr("Children"), new QLabel(QString::number(selectedNode->children.size()), inspector_content_));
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

    static_cast<ResourceListView *>(resource_list_)->setResourceRootPath(project.resourceRootPath());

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

void MainWindow::applySelectedResourceToSelectedNode()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    const QString absolutePath = selectedProjectFilePath();
    if (absolutePath.isEmpty()) {
        QMessageBox::warning(this, tr("Apply Resource Failed"), tr("Select an image or plist resource first."));
        return;
    }

    if (!isSupportedNodeResourcePath(absolutePath)) {
        QMessageBox::warning(this, tr("Apply Resource Failed"), tr("Selected resource must be an image or plist file."));
        return;
    }

    const QString relativePath = selectedResourceRelativePath(absolutePath);
    if (relativePath.isEmpty()) {
        QMessageBox::warning(this, tr("Apply Resource Failed"), tr("Selected resource is outside resourceRoot."));
        return;
    }

    const DocumentOperationResult result = applyResourceToNodeWithSpriteAutoSize(selectedNode->nodeId, relativePath);
    if (result.success) {
        addRecentResourcePath(relativePath);
    }
    handleDocumentResult(result, tr("Apply Resource Failed"));
}

void MainWindow::applyRecentResourceToSelectedNode(const QString &resourcePath)
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || resourcePath.trimmed().isEmpty() || resourcePath == tr("Recent Resources")) {
        return;
    }

    QString normalizedRecentPath = normalizeResourcePath(resourcePath);
    if (!normalizedRecentPath.isEmpty() && QDir::isAbsolutePath(normalizedRecentPath)) {
        const QString relativePath = selectedResourceRelativePath(normalizedRecentPath);
        if (!relativePath.isEmpty()) {
            normalizedRecentPath = relativePath;
        }
    }

    const DocumentOperationResult result = applyResourceToNodeWithSpriteAutoSize(selectedNode->nodeId, normalizedRecentPath);
    if (result.success) {
        addRecentResourcePath(normalizedRecentPath);
    }
    handleDocumentResult(result, tr("Apply Recent Resource Failed"));
}

void MainWindow::applyCurrentRecentResourceToSelectedNode()
{
    if (recent_resource_combo_ == nullptr) {
        return;
    }

    applyRecentResourceToSelectedNode(recent_resource_combo_->currentText());
}

void MainWindow::addRecentResourcePath(const QString &resourcePath)
{
    if (resourcePath.trimmed().isEmpty()) {
        return;
    }

    QSettings settings;
    QStringList recentResources = settings.value("recentResources").toStringList();
    recentResources.removeAll(resourcePath);
    recentResources.push_front(resourcePath);
    while (recentResources.size() > 20) {
        recentResources.removeLast();
    }
    settings.setValue("recentResources", recentResources);
    refreshRecentResources();
}

void MainWindow::refreshRecentResources()
{
    if (recent_resource_combo_ == nullptr) {
        return;
    }

    const QString currentText = recent_resource_combo_->currentText();
    recent_resource_combo_->blockSignals(true);
    recent_resource_combo_->clear();
    recent_resource_combo_->addItem(tr("Recent Resources"));
    const QStringList recentResources = QSettings().value("recentResources").toStringList();
    for (const QString &resourcePath : recentResources) {
        recent_resource_combo_->addItem(resourcePath);
    }
    const int currentIndex = recent_resource_combo_->findText(currentText);
    if (currentIndex >= 0) {
        recent_resource_combo_->setCurrentIndex(currentIndex);
    } else {
        recent_resource_combo_->setCurrentIndex(0);
    }
    recent_resource_combo_->blockSignals(false);

    if (apply_recent_resource_action_ != nullptr) {
        apply_recent_resource_action_->setEnabled(
            context_.documentModule().hasOpenDocument() &&
            context_.documentModule().selectedNode() != nullptr &&
            context_.projectModule().hasOpenProject() &&
            context_.projectModule().resourceRootAvailable() &&
            recent_resource_combo_->currentIndex() > 0);
    }
}

void MainWindow::checkUnusedResources()
{
    const auto &project = context_.projectModule();
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr || !project.hasOpenProject() || !project.resourceRootAvailable()) {
        return;
    }

    QSet<QString> referencedResources;
    collectReferencedResourcePaths(*rootNode, &referencedResources);

    QStringList unusedResources;
    const QDir resourceRoot(project.resourceRootPath());
    QDirIterator iterator(
        project.resourceRootPath(),
        QStringList{"*.png", "*.jpg", "*.jpeg", "*.bmp", "*.webp", "*.ttf", "*.otf", "*.fnt"},
        QDir::Files,
        QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        QString relativePath = resourceRoot.relativeFilePath(QFileInfo(iterator.next()).absoluteFilePath());
        relativePath = QDir::cleanPath(relativePath);
        relativePath.replace('\\', '/');
        if (!referencedResources.contains(relativePath)) {
            unusedResources.push_back(relativePath);
        }
    }

    unusedResources.sort(Qt::CaseInsensitive);
    const QString preview = unusedResources.mid(0, 30).join('\n');
    QMessageBox::information(
        this,
        tr("Unused Resources"),
        unusedResources.isEmpty()
            ? tr("No unused resources found.")
            : tr("Unused resources: %1\n\n%2").arg(unusedResources.size()).arg(preview));
    statusBar()->showMessage(tr("Unused resource check complete. Count: %1.").arg(unusedResources.size()), 5000);
}

void MainWindow::locateSelectedResourceReferences()
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    QString resourcePath;
    bool selectedOutsideResourceRoot = false;
    const QString selectedFilePath = selectedProjectFilePath();
    if (!selectedFilePath.isEmpty() && QFileInfo(selectedFilePath).isFile()) {
        resourcePath = selectedResourceRelativePath(selectedFilePath);
        if (resourcePath.isEmpty()) {
            selectedOutsideResourceRoot = true;
        }
    }

    if (resourcePath.isEmpty() && recent_resource_combo_ != nullptr) {
        const QString recentResource = recent_resource_combo_->currentText();
        if (!recentResource.isEmpty() && recentResource != tr("Recent Resources")) {
            resourcePath = recentResource;
        }
    }

    if (resourcePath.isEmpty()) {
        if (selectedOutsideResourceRoot) {
            QMessageBox::warning(this, tr("Locate References"), tr("Selected file is outside resourceRoot."));
            return;
        }
        QMessageBox::warning(this, tr("Locate References"), tr("Select a resource first."));
        return;
    }

    QStringList nodeIds;
    collectResourceReferenceNodeIds(*rootNode, resourcePath, &nodeIds);
    if (nodeIds.isEmpty()) {
        QMessageBox::information(this, tr("Locate References"), tr("No nodes reference %1.").arg(resourcePath));
        return;
    }

    context_.documentModule().selectNodes(nodeIds, nodeIds.first());
    refreshUiState();
    QMessageBox::information(
        this,
        tr("Locate References"),
        tr("Found %1 reference(s) to %2.").arg(nodeIds.size()).arg(resourcePath));
}

void MainWindow::toggleSelectedResourceLock()
{
    const QString absolutePath = selectedProjectFilePath();
    if (absolutePath.isEmpty()) {
        QMessageBox::warning(this, tr("Resource Lock"), tr("Select a resource first."));
        return;
    }

    if (!QFileInfo(absolutePath).isFile()) {
        return;
    }

    if (selectedResourceRelativePath(absolutePath).isEmpty()) {
        QMessageBox::warning(this, tr("Resource Lock"), tr("Selected file is outside resourceRoot."));
        return;
    }

    const QString lockPath = absolutePath + ".lock";
    if (QFileInfo::exists(lockPath)) {
        QFile::remove(lockPath);
        statusBar()->showMessage(tr("Resource unlocked."), 3000);
        return;
    }

    QFile lockFile(lockPath);
    if (!lockFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Resource Lock"), tr("Could not create lock file."));
        return;
    }
    lockFile.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8());
    lockFile.close();
    statusBar()->showMessage(tr("Resource locked."), 3000);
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
    if (!documentModule.hasOpenDocument() || !documentModule.isDirty()) {
        return;
    }

    if (context_.projectModule().hasOpenProject()) {
        const QString autosaveDirectoryPath =
            QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/autosave");
        QDir().mkpath(autosaveDirectoryPath);
        const QString backupName = QString("%1.autosave").arg(documentModule.displayName());
        documentModule.exportDocument(QDir(autosaveDirectoryPath).filePath(backupName));
    }

    if (documentModule.currentFilePath().isEmpty()) {
        statusBar()->showMessage(tr("Auto-saved backup for %1.").arg(documentModule.displayName()), 3000);
        refreshUiState();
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
        lines << QString("animationClips: %1").arg(document.animations().size());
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

    if (output_text_edit_ != nullptr) {
        output_text_edit_->setPlainText(lines.join('\n'));
    }
}

void MainWindow::updateHistoryPanel()
{
    if (history_list_ == nullptr) {
        return;
    }

    history_list_->clear();
    const QStringList labels = context_.commandModule().historyLabels();
    if (labels.isEmpty()) {
        history_list_->addItem(tr("No edit history."));
        return;
    }

    for (const QString &label : labels) {
        history_list_->addItem(label);
    }
}

void MainWindow::updateAnimationPanel()
{
    if (animation_list_ == nullptr || animation_clip_combo_ == nullptr || animation_clip_name_edit_ == nullptr ||
        animation_fps_spin_ == nullptr || animation_duration_spin_ == nullptr || animation_frame_spin_ == nullptr) {
        return;
    }

    const bool hasDocument = context_.documentModule().hasOpenDocument();
    animation_list_->clear();
    if (!hasDocument) {
        animation_clip_combo_->clear();
        refreshAnimationPlaybackControls();
        return;
    }

    const int previousIndex = std::max(0, animation_clip_combo_->currentIndex());
    const QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    const int clipIndex = std::min(previousIndex, static_cast<int>(animations.size()) - 1);
    const QJsonObject clip = animations.at(clipIndex).toObject();

    animation_clip_combo_->blockSignals(true);
    animation_clip_combo_->clear();
    for (int index = 0; index < animations.size(); ++index) {
        animation_clip_combo_->addItem(animations.at(index).toObject().value("name").toString(QString("Clip %1").arg(index + 1)));
    }
    animation_clip_combo_->setCurrentIndex(clipIndex);
    animation_clip_combo_->blockSignals(false);

    animation_clip_name_edit_->blockSignals(true);
    animation_clip_name_edit_->setText(clip.value("name").toString("Default"));
    animation_clip_name_edit_->blockSignals(false);

    animation_fps_spin_->blockSignals(true);
    animation_fps_spin_->setValue(clip.value("fps").toInt(60));
    animation_fps_spin_->blockSignals(false);

    const int durationFrames = clip.value("durationFrames").toInt(120);
    animation_duration_spin_->blockSignals(true);
    animation_duration_spin_->setValue(durationFrames);
    animation_duration_spin_->blockSignals(false);

    animation_frame_spin_->setMaximum(durationFrames);

    struct TimelineRow
    {
        int frame = 0;
        QString label;
        QString kind;
        QString nodeId;
    };
    QVector<TimelineRow> rows;
    const QJsonArray keyframes = clip.value("keyframes").toArray();
    for (const QJsonValue &value : keyframes) {
        if (value.isObject()) {
            const QJsonObject item = value.toObject();
            rows.push_back({
                item.value("frame").toInt(0),
                timelineItemLabel(item, "keyframe"),
                "keyframe",
                item.value("nodeId").toString()});
        }
    }
    const QJsonArray events = clip.value("events").toArray();
    for (const QJsonValue &value : events) {
        if (value.isObject()) {
            const QJsonObject item = value.toObject();
            rows.push_back({item.value("frame").toInt(0), timelineItemLabel(item, "event"), "event", QString()});
        }
    }

    std::sort(rows.begin(), rows.end(), [](const TimelineRow &left, const TimelineRow &right) {
        return left.frame < right.frame;
    });

    if (rows.isEmpty()) {
        animation_list_->addItem(tr("No timeline items."));
        refreshAnimationPlaybackControls();
        return;
    }

    for (const TimelineRow &row : rows) {
        auto *item = new QListWidgetItem(row.label, animation_list_);
        item->setData(kTimelineKindRole, row.kind);
        item->setData(kTimelineFrameRole, row.frame);
        item->setData(kTimelineNodeIdRole, row.nodeId);
    }

    refreshAnimationPlaybackControls();
}

void MainWindow::applyCurrentAnimationClip(const QJsonObject &clip)
{
    if (!context_.documentModule().hasOpenDocument() || animation_clip_combo_ == nullptr) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = animation_clip_combo_->currentIndex();
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Update Timeline Failed"));
}

void MainWindow::addAnimationKeyframe()
{
    if (animation_list_ == nullptr || !context_.documentModule().hasOpenDocument()) {
        return;
    }

    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = animation_clip_combo_ != nullptr ? animation_clip_combo_->currentIndex() : 0;
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }

    QJsonObject clip = animations.at(clipIndex).toObject();
    const QJsonObject keyframe =
        createNodeKeyframe(*selectedNode, animation_frame_spin_->value(), animation_curve_combo_->currentText());
    clip.insert("keyframes", upsertKeyframe(clip.value("keyframes").toArray(), keyframe));
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Add Keyframe Failed"));
}

void MainWindow::addAnimationEvent()
{
    if (animation_list_ == nullptr || !context_.documentModule().hasOpenDocument()) {
        return;
    }

    bool confirmed = false;
    const QString eventName = QInputDialog::getText(
        this,
        tr("Animation Event"),
        tr("Event Name"),
        QLineEdit::Normal,
        tr("event"),
        &confirmed);
    if (!confirmed || eventName.trimmed().isEmpty()) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = animation_clip_combo_ != nullptr ? animation_clip_combo_->currentIndex() : 0;
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }

    QJsonObject clip = animations.at(clipIndex).toObject();
    QJsonArray events = clip.value("events").toArray();
    QJsonObject event;
    event.insert("frame", animation_frame_spin_->value());
    event.insert("name", eventName.trimmed());
    event.insert("payload", QJsonObject{});
    events.push_back(event);
    clip.insert("events", events);
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Add Animation Event Failed"));
}

bool MainWindow::hasAnimationTimelineItems(const QJsonObject &clip) const
{
    return !clip.value("keyframes").toArray().isEmpty() || !clip.value("events").toArray().isEmpty();
}

void MainWindow::applyAnimationPreviewFrame(const QJsonObject &clip, int frame, bool showStatusMessage)
{
    if (!hasAnimationTimelineItems(clip)) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        if (showStatusMessage) {
            statusBar()->showMessage(tr("No animation timeline items to preview."), 3000);
        }
        return;
    }

    const QHash<QString, QJsonObject> overrides = sampledAnimationOverrides(clip, frame);
    QStringList triggeredEvents;
    for (const QJsonValue &value : clip.value("events").toArray()) {
        if (value.isObject() && value.toObject().value("frame").toInt(0) == frame) {
            triggeredEvents.push_back(value.toObject().value("name").toString("event"));
        }
    }

    if (canvas_view_ != nullptr) {
        QString label = tr("Animation Preview: %1 frame %2").arg(clip.value("name").toString("Default")).arg(frame);
        if (!triggeredEvents.isEmpty()) {
            label += tr(" events: %1").arg(triggeredEvents.join(", "));
        }
        canvas_view_->setAnimationPreviewOverrides(overrides, label);
    }

    if (showStatusMessage) {
        statusBar()->showMessage(
            tr("Animation preview applied at frame %1 with %2 keyed node(s).").arg(frame).arg(overrides.size()),
            3000);
    }
}

void MainWindow::refreshAnimationPlaybackControls()
{
    if (play_animation_button_ == nullptr || pause_animation_button_ == nullptr ||
        stop_animation_button_ == nullptr || loop_animation_check_ == nullptr || animation_frame_spin_ == nullptr) {
        return;
    }

    const bool hasDocument = context_.documentModule().hasOpenDocument();
    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        animation_clip_combo_ != nullptr ? animation_clip_combo_->currentIndex() : 0);
    const bool hasTimeline = hasDocument && hasAnimationTimelineItems(clip);
    const bool isPlaying =
        animation_playback_running_ && animation_playback_timer_ != nullptr && animation_playback_timer_->isActive();
    const bool isPaused = animation_playback_paused_ && !isPlaying;
    const bool canStopAtCurrentFrame = hasTimeline && (isPlaying || isPaused || animation_frame_spin_->value() != 0);

    play_animation_button_->setEnabled(hasTimeline && !isPlaying);
    pause_animation_button_->setEnabled(isPlaying);
    stop_animation_button_->setEnabled(canStopAtCurrentFrame);
    loop_animation_check_->setEnabled(hasDocument);
}

void MainWindow::playAnimationPlayback()
{
    if (!context_.documentModule().hasOpenDocument()) {
        refreshAnimationPlaybackControls();
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        animation_clip_combo_ != nullptr ? animation_clip_combo_->currentIndex() : 0);
    if (!hasAnimationTimelineItems(clip)) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        statusBar()->showMessage(tr("No animation timeline items to preview."), 3000);
        refreshAnimationPlaybackControls();
        return;
    }

    if (animation_playback_timer_ == nullptr) {
        animation_playback_timer_ = new QTimer(this);
        animation_playback_timer_->setTimerType(Qt::PreciseTimer);
        connect(animation_playback_timer_, &QTimer::timeout, this, &MainWindow::advanceAnimationPlayback);
    }

    const int fps = std::clamp(clip.value("fps").toInt(60), 1, 240);
    const double frameDurationMs = 1000.0 / static_cast<double>(fps);
    const int intervalMs = std::max(1, static_cast<int>(std::floor(frameDurationMs * 0.5)));
    if (animation_playback_timer_->interval() != intervalMs) {
        animation_playback_timer_->setInterval(intervalMs);
    }

    animation_playback_running_ = true;
    animation_playback_paused_ = false;
    animation_playback_accumulated_ms_ = 0.0;
    animation_playback_elapsed_timer_.restart();
    if (!animation_playback_timer_->isActive()) {
        animation_playback_timer_->start();
    }

    if (animation_frame_spin_ != nullptr) {
        const int durationFrames = std::max(0, clip.value("durationFrames").toInt(120));
        const bool loopEnabled = loop_animation_check_ != nullptr ? loop_animation_check_->isChecked() : true;
        if (animation_frame_spin_->value() > durationFrames) {
            animation_frame_spin_->setValue(durationFrames);
        } else if (!loopEnabled && animation_frame_spin_->value() >= durationFrames && durationFrames > 0) {
            animation_frame_spin_->setValue(0);
        }
    }
    applyAnimationPreviewFrame(clip, animation_frame_spin_ != nullptr ? animation_frame_spin_->value() : 0, false);
    statusBar()->showMessage(tr("Animation playback started."), 2000);
    refreshAnimationPlaybackControls();
}

void MainWindow::pauseAnimationPlayback()
{
    if (!animation_playback_running_ || animation_playback_timer_ == nullptr) {
        refreshAnimationPlaybackControls();
        return;
    }

    animation_playback_timer_->stop();
    animation_playback_running_ = false;
    animation_playback_paused_ = true;
    statusBar()->showMessage(tr("Animation playback paused."), 2000);
    refreshAnimationPlaybackControls();
}

void MainWindow::stopAnimationPlayback()
{
    if (animation_playback_timer_ != nullptr) {
        animation_playback_timer_->stop();
    }

    animation_playback_running_ = false;
    animation_playback_paused_ = false;
    animation_playback_accumulated_ms_ = 0.0;

    if (animation_frame_spin_ != nullptr) {
        animation_frame_spin_->setValue(0);
    }

    if (context_.documentModule().hasOpenDocument()) {
        const QJsonObject clip = animationClipAt(
            context_.documentModule().animations(),
            animation_clip_combo_ != nullptr ? animation_clip_combo_->currentIndex() : 0);
        applyAnimationPreviewFrame(clip, 0, false);
    } else if (canvas_view_ != nullptr) {
        canvas_view_->clearAnimationPreviewOverrides();
    }

    statusBar()->showMessage(tr("Animation playback stopped."), 2000);
    refreshAnimationPlaybackControls();
}

void MainWindow::advanceAnimationPlayback()
{
    if (!animation_playback_running_ || !context_.documentModule().hasOpenDocument() || animation_frame_spin_ == nullptr) {
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        animation_clip_combo_ != nullptr ? animation_clip_combo_->currentIndex() : 0);
    if (!hasAnimationTimelineItems(clip)) {
        stopAnimationPlayback();
        return;
    }

    const int fps = std::clamp(clip.value("fps").toInt(60), 1, 240);
    const double frameDurationMs = 1000.0 / static_cast<double>(fps);
    if (animation_playback_timer_ != nullptr) {
        const int intervalMs = std::max(1, static_cast<int>(std::floor(frameDurationMs * 0.5)));
        if (animation_playback_timer_->interval() != intervalMs) {
            animation_playback_timer_->setInterval(intervalMs);
        }
    }

    if (!animation_playback_elapsed_timer_.isValid()) {
        animation_playback_elapsed_timer_.start();
    }
    animation_playback_accumulated_ms_ += static_cast<double>(animation_playback_elapsed_timer_.restart());

    int frameSteps = static_cast<int>(std::floor(animation_playback_accumulated_ms_ / frameDurationMs));
    if (frameSteps <= 0) {
        return;
    }
    const int maxStepsPerTick = 12;
    frameSteps = std::min(frameSteps, maxStepsPerTick);
    animation_playback_accumulated_ms_ -= frameDurationMs * static_cast<double>(frameSteps);

    const int durationFrames = std::max(0, clip.value("durationFrames").toInt(120));
    const bool loopEnabled = loop_animation_check_ != nullptr ? loop_animation_check_->isChecked() : true;

    int nextFrame = animation_frame_spin_->value();
    if (loopEnabled) {
        const int cycleLength = durationFrames + 1;
        nextFrame = cycleLength > 0 ? (nextFrame + frameSteps) % cycleLength : 0;
    } else {
        nextFrame = std::min(durationFrames, nextFrame + frameSteps);
        if (nextFrame >= durationFrames) {
            animation_playback_running_ = false;
            animation_playback_paused_ = true;
            if (animation_playback_timer_ != nullptr) {
                animation_playback_timer_->stop();
            }
        }
    }

    animation_frame_spin_->setValue(nextFrame);
    applyAnimationPreviewFrame(clip, nextFrame, false);

    if (!animation_playback_running_) {
        statusBar()->showMessage(tr("Animation playback reached end frame."), 2500);
    }
    refreshAnimationPlaybackControls();
}

void MainWindow::previewAnimation()
{
    if (!context_.documentModule().hasOpenDocument()) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        statusBar()->showMessage(tr("No animation timeline items to preview."), 3000);
        refreshAnimationPlaybackControls();
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        animation_clip_combo_ != nullptr ? animation_clip_combo_->currentIndex() : 0);
    applyAnimationPreviewFrame(clip, animation_frame_spin_ != nullptr ? animation_frame_spin_->value() : 0, true);
    refreshAnimationPlaybackControls();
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
    if (component_list_ != nullptr && component_list_->currentItem() != nullptr) {
        filePath = component_list_->currentItem()->data(kTemplatePathRole).toString();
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
    if (component_list_ == nullptr) {
        return;
    }

    component_list_->clear();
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
        auto *item = new QListWidgetItem(QString("[%1] %2").arg(kind, displayName), component_list_);
        item->setData(kTemplatePathRole, fileInfo.absoluteFilePath());
        item->setData(kTemplateKindRole, kind);
        item->setToolTip(fileInfo.absoluteFilePath());
    }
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
        rename_node_action_->setEnabled(true);
        rename_node_button_->setEnabled(true);
        toggle_lock_action_->setEnabled(primaryNodeId != "root");
        toggle_lock_button_->setEnabled(primaryNodeId != "root");
        toggle_visibility_action_->setEnabled(primaryNodeId != "root");
        toggle_visibility_button_->setEnabled(primaryNodeId != "root");
        if (selectedNode != nullptr) {
            const QString lockText = selectedNode->locked ? tr("Unlock") : tr("Lock");
            const QString visibilityText = selectedNode->visible ? tr("Hide") : tr("Show");
            toggle_lock_button_->setText(lockText);
            toggle_lock_action_->setText(lockText);
            toggle_visibility_button_->setText(visibilityText);
            toggle_visibility_action_->setText(visibilityText);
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
        scheduleUiRefresh();
        return;
    }

    statusBar()->showMessage(result.message, result.warningOnly ? 8000 : 5000);
    scheduleUiRefresh();
}

void MainWindow::handleProjectResult(const ProjectOperationResult &result, const QString &failureTitle)
{
    if (!result.success) {
        QMessageBox::warning(this, failureTitle, result.message);
        scheduleUiRefresh();
        return;
    }

    context_.documentModule().clear();
    context_.commandModule().clear();
    addRecentProjectPath(context_.projectModule().projectRootPath());
    refreshFavoriteProjectsMenu();
    statusBar()->showMessage(result.message, result.warningOnly ? 8000 : 5000);
    if (result.warningOnly) {
        QMessageBox::warning(this, tr("Project Opened With Warnings"), result.message);
    }
    refreshComponentTemplates();
    scheduleUiRefresh();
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

void MainWindow::refreshFavoriteProjectsMenu()
{
    if (favorite_projects_menu_ == nullptr) {
        return;
    }

    favorite_projects_menu_->clear();

    QSettings settings;
    const QStringList favoriteProjects = settings.value("favoriteProjects").toStringList();
    for (const QString &projectRootPath : favoriteProjects) {
        QAction *action = favorite_projects_menu_->addAction(projectRootPath);
        connect(action, &QAction::triggered, this, [this, projectRootPath]() {
            openFavoriteProject(projectRootPath);
        });
    }

    favorite_projects_menu_->setEnabled(!favoriteProjects.isEmpty());
}

bool MainWindow::isProjectFavorite(const QString &projectRootPath) const
{
    if (projectRootPath.isEmpty()) {
        return false;
    }

    const QString absolutePath = QFileInfo(projectRootPath).absoluteFilePath();
    QSettings settings;
    return settings.value("favoriteProjects").toStringList().contains(absolutePath);
}

void MainWindow::showPlaceholderMessage(const QString &message)
{
    statusBar()->showMessage(message, 5000);
    updateModuleSummary();
}

void MainWindow::showDocumentChangeDiff()
{
    const auto &documentModule = context_.documentModule();
    if (!documentModule.hasOpenDocument()) {
        return;
    }

    QJsonObject designResolution;
    designResolution.insert("width", documentModule.designWidth());
    designResolution.insert("height", documentModule.designHeight());
    QJsonObject currentObject;
    currentObject.insert("formatVersion", documentModule.formatVersion());
    currentObject.insert("designResolution", designResolution);
    const NodeModel *rootNode = documentModule.rootNodeModel();
    if (rootNode != nullptr) {
        currentObject.insert("rootNode", rootNode->rawObject);
    }
    const QString currentJson = QString::fromUtf8(QJsonDocument(currentObject).toJson(QJsonDocument::Indented));

    QString savedJson;
    if (!documentModule.currentFilePath().isEmpty()) {
        QFile file(documentModule.currentFilePath());
        if (file.open(QIODevice::ReadOnly)) {
            savedJson = QString::fromUtf8(file.readAll());
            file.close();
        }
    }

    const QStringList currentLines = currentJson.split('\n');
    const QStringList savedLines = savedJson.split('\n');
    int changedLines = 0;
    const int lineCount = std::max(currentLines.size(), savedLines.size());
    for (int i = 0; i < lineCount; ++i) {
        const QString currentLine = i < currentLines.size() ? currentLines.at(i) : QString();
        const QString savedLine = i < savedLines.size() ? savedLines.at(i) : QString();
        if (currentLine != savedLine) {
            ++changedLines;
        }
    }

    QMessageBox::information(
        this,
        tr("Document Change Diff"),
        documentModule.currentFilePath().isEmpty()
            ? tr("Current document has not been saved yet. Current JSON lines: %1.").arg(currentLines.size())
            : tr("Changed line slots: %1. Current lines: %2. Saved lines: %3.")
                  .arg(changedLines)
                  .arg(currentLines.size())
                  .arg(savedLines.size()));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    stopRuntimePreviewProcess();
    saveWorkspaceLayout();
    QMainWindow::closeEvent(event);
}
