#pragma once

#include <QAbstractListModel>
#include <QAbstractItemView>
#include <QApplication>
#include <QByteArray>
#include <QDataStream>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHash>
#include <QIcon>
#include <QLineEdit>
#include <QListView>
#include <QMap>
#include <QMimeData>
#include <QModelIndex>
#include <QMouseEvent>
#include <QObject>
#include <QPixmap>
#include <QRegularExpression>
#include <QSize>
#include <QSortFilterProxyModel>
#include <QString>
#include <QStringList>
#include <QTreeView>
#include <QUrl>
#include <QVariant>
#include <QVector>
#include <QWidget>

#include <functional>
#include <utility>

#include "ui/dnd_constants.h"
#include "ui/atlas_frame_dnd.h"

namespace resource_panel_helpers
{
inline bool isSupportedImageResourcePath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == "png" || suffix == "jpg" || suffix == "jpeg" || suffix == "bmp" || suffix == "webp";
}

inline bool isSupportedParticlePlistResourcePath(const QString &path)
{
    return QFileInfo(path).suffix().toLower() == "plist";
}

inline bool isSupportedNodeResourcePath(const QString &path)
{
    return isSupportedImageResourcePath(path) || isSupportedParticlePlistResourcePath(path);
}

inline bool isCompatibleParticleResourceField(const QString &fieldName, const QString &resourcePath)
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

inline bool hasHiddenProjectSegment(const QString &path)
{
    const QString normalized = QDir::cleanPath(QFileInfo(path).absoluteFilePath()).toLower();
    return normalized.contains("/.cocoseditor/") || normalized.endsWith("/.cocoseditor");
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

        const QRegularExpression expression = filterRegularExpression();
        if (!expression.isValid() || expression.pattern().isEmpty()) {
            return true;
        }

        return expression.match(fileSystemModel->fileName(sourceIndex)).hasMatch();
    }
};

struct AtlasFrameListItem
{
    bool isBackEntry = false;
    bool isMessageEntry = false;
    QString displayName;
    QString atlasResourcePath;
    QString frameName;
    QString tooltip;
    QIcon icon;
};

class AtlasFrameListModel : public QAbstractListModel
{
public:
    enum AtlasRoles
    {
        RowKindRole = Qt::UserRole + 501,
        AtlasPathRole,
        FrameNameRole
    };

    enum class RowKind
    {
        Back,
        Frame,
        Message
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override
    {
        if (parent.isValid()) {
            return 0;
        }
        return items_.size();
    }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= items_.size()) {
            return QVariant();
        }

        const AtlasFrameListItem &item = items_.at(index.row());
        if (role == Qt::DisplayRole) {
            return item.displayName;
        }
        if (role == Qt::DecorationRole) {
            return item.icon;
        }
        if (role == Qt::ToolTipRole) {
            return item.tooltip.isEmpty() ? item.displayName : item.tooltip;
        }
        if (role == RowKindRole) {
            if (item.isBackEntry) {
                return static_cast<int>(RowKind::Back);
            }
            if (item.isMessageEntry) {
                return static_cast<int>(RowKind::Message);
            }
            return static_cast<int>(RowKind::Frame);
        }
        if (role == AtlasPathRole) {
            return item.atlasResourcePath;
        }
        if (role == FrameNameRole) {
            return item.frameName;
        }
        return QVariant();
    }

    Qt::ItemFlags flags(const QModelIndex &index) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= items_.size()) {
            return Qt::NoItemFlags;
        }

        const AtlasFrameListItem &item = items_.at(index.row());
        Qt::ItemFlags flags = Qt::ItemIsSelectable | Qt::ItemIsEnabled;
        if (!item.isBackEntry && !item.isMessageEntry) {
            flags |= Qt::ItemIsDragEnabled;
        }
        return flags;
    }

    QStringList mimeTypes() const override
    {
        return {QString::fromUtf8(kAtlasFrameMimeType)};
    }

    QMimeData *mimeData(const QModelIndexList &indexes) const override
    {
        if (indexes.isEmpty()) {
            return nullptr;
        }

        const QModelIndex index = indexes.first();
        if (!isFrameIndex(index)) {
            return nullptr;
        }

        AtlasFrameMimePayload payload;
        payload.atlasPath = index.data(AtlasPathRole).toString();
        payload.frameName = index.data(FrameNameRole).toString();
        if (payload.atlasPath.trimmed().isEmpty() || payload.frameName.trimmed().isEmpty()) {
            return nullptr;
        }

        auto *mimeData = new QMimeData();
        mimeData->setData(kAtlasFrameMimeType, encodeAtlasFrameMimeData(payload));
        mimeData->setText(QString("%1#%2").arg(payload.atlasPath, payload.frameName));
        return mimeData;
    }

    Qt::DropActions supportedDragActions() const override
    {
        return Qt::CopyAction;
    }

    void setItems(QVector<AtlasFrameListItem> items)
    {
        beginResetModel();
        items_ = std::move(items);
        endResetModel();
    }

    bool isBackIndex(const QModelIndex &index) const
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= items_.size()) {
            return false;
        }
        return items_.at(index.row()).isBackEntry;
    }

    bool isFrameIndex(const QModelIndex &index) const
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= items_.size()) {
            return false;
        }
        const AtlasFrameListItem &item = items_.at(index.row());
        return !item.isBackEntry && !item.isMessageEntry;
    }

private:
    QVector<AtlasFrameListItem> items_;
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

    void setPrefabDropHandler(
        std::function<void(const QMimeData *mimeData, const QModelIndex &targetIndex, bool droppedOnViewport)> handler)
    {
        prefab_drop_handler_ = std::move(handler);
    }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (prefab_drop_handler_ && event != nullptr && event->mimeData() != nullptr &&
            event->mimeData()->hasFormat(kPrefabExportMimeType)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QListView::dragEnterEvent(event);
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (prefab_drop_handler_ && event != nullptr && event->mimeData() != nullptr &&
            event->mimeData()->hasFormat(kPrefabExportMimeType)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QListView::dragMoveEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        if (prefab_drop_handler_ && event != nullptr && event->mimeData() != nullptr &&
            event->mimeData()->hasFormat(kPrefabExportMimeType)) {
            const QModelIndex targetIndex = indexAt(event->position().toPoint());
            prefab_drop_handler_(event->mimeData(), targetIndex, !targetIndex.isValid());
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QListView::dropEvent(event);
    }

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
        if (!indexes.isEmpty()) {
            const QModelIndex firstIndex = indexes.first();
            const QString atlasPath = firstIndex.data(AtlasFrameListModel::AtlasPathRole).toString().trimmed();
            const QString frameName = firstIndex.data(AtlasFrameListModel::FrameNameRole).toString().trimmed();
            if (!atlasPath.isEmpty() && !frameName.isEmpty()) {
                AtlasFrameMimePayload payload;
                payload.atlasPath = atlasPath;
                payload.frameName = frameName;
                auto *mimeData = new QMimeData();
                mimeData->setData(kAtlasFrameMimeType, encodeAtlasFrameMimeData(payload));
                mimeData->setText(QString("%1#%2").arg(payload.atlasPath, payload.frameName));

                auto *drag = new QDrag(this);
                drag->setMimeData(mimeData);
                const QVariant iconData = firstIndex.data(Qt::DecorationRole);
                if (iconData.canConvert<QIcon>()) {
                    const QIcon icon = qvariant_cast<QIcon>(iconData);
                    const QPixmap pixmap = icon.pixmap(QSize(48, 48));
                    if (!pixmap.isNull()) {
                        drag->setPixmap(pixmap);
                        drag->setHotSpot(QPoint(pixmap.width() / 2, pixmap.height() / 2));
                    }
                }
                drag->exec(Qt::CopyAction);
                return;
            }
        }

        QList<QUrl> urls;
        QStringList textLines;
        QStringList prefabAbsolutePaths;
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
            if (absolutePath.endsWith(".prefab.json", Qt::CaseInsensitive)) {
                prefabAbsolutePaths.push_back(absolutePath);
            }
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
        if (!prefabAbsolutePaths.isEmpty()) {
            mimeData->setData(kPrefabImportMimeType, prefabAbsolutePaths.join('\n').toUtf8());
        }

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
    std::function<void(const QMimeData *mimeData, const QModelIndex &targetIndex, bool droppedOnViewport)>
        prefab_drop_handler_;
};

class ResourceDirectoryTreeView : public QTreeView
{
public:
    explicit ResourceDirectoryTreeView(QWidget *parent = nullptr)
        : QTreeView(parent)
    {
    }

    void setPrefabDropHandler(
        std::function<void(const QMimeData *mimeData, const QModelIndex &targetIndex, bool droppedOnViewport)> handler)
    {
        prefab_drop_handler_ = std::move(handler);
    }

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (prefab_drop_handler_ && event != nullptr && event->mimeData() != nullptr &&
            event->mimeData()->hasFormat(kPrefabExportMimeType)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QTreeView::dragEnterEvent(event);
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (prefab_drop_handler_ && event != nullptr && event->mimeData() != nullptr &&
            event->mimeData()->hasFormat(kPrefabExportMimeType)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QTreeView::dragMoveEvent(event);
    }

    void dropEvent(QDropEvent *event) override
    {
        if (prefab_drop_handler_ && event != nullptr && event->mimeData() != nullptr &&
            event->mimeData()->hasFormat(kPrefabExportMimeType)) {
            const QModelIndex targetIndex = indexAt(event->position().toPoint());
            prefab_drop_handler_(event->mimeData(), targetIndex, !targetIndex.isValid());
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QTreeView::dropEvent(event);
    }

private:
    std::function<void(const QMimeData *mimeData, const QModelIndex &targetIndex, bool droppedOnViewport)>
        prefab_drop_handler_;
};

class ResourceDropLineEdit : public QLineEdit
{
public:
    explicit ResourceDropLineEdit(
        QWidget *parent = nullptr,
        std::function<bool(const QString &resourcePath)> resourceValidator = {},
        QString supportedResourceDescription = QString(),
        std::function<void(const QString &resourcePath)> dropHandler = {},
        std::function<void(const QString &message)> dropErrorHandler = {})
        : QLineEdit(parent)
        , resource_validator_(std::move(resourceValidator))
        , supported_resource_description_(std::move(supportedResourceDescription))
        , drop_handler_(std::move(dropHandler))
        , drop_error_handler_(std::move(dropErrorHandler))
    {
        if (supported_resource_description_.trimmed().isEmpty()) {
            supported_resource_description_ = QObject::tr("image resource");
        }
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

    void setAtlasFrameDropHandler(std::function<void(const QString &atlasPath, const QString &frameName)> handler)
    {
        atlas_frame_drop_handler_ = std::move(handler);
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
        if (event != nullptr &&
            event->mimeData() != nullptr &&
            event->mimeData()->hasFormat(kAtlasFrameMimeType) &&
            atlas_frame_drop_handler_) {
            AtlasFrameMimePayload payload;
            if (decodeAtlasFrameMimeData(event->mimeData()->data(kAtlasFrameMimeType), &payload)) {
                atlas_frame_drop_handler_(payload.atlasPath, payload.frameName);
                event->acceptProposedAction();
                return;
            }
        }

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
        return mimeData->hasUrls() ||
               mimeData->hasText() ||
               mimeData->hasFormat("application/x-qabstractitemmodeldatalist") ||
               (atlas_frame_drop_handler_ && mimeData->hasFormat(kAtlasFrameMimeType));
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
        bool hasAcceptedFile = false;
        bool hasInResourceRootAcceptedFile = false;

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
            if (!isResourcePathAccepted(absolutePath)) {
                continue;
            }
            hasAcceptedFile = true;

            const QString relativePath = resourceRoot.relativeFilePath(absolutePath);
            if (relativePath.startsWith("../") || relativePath == "..") {
                continue;
            }

            hasInResourceRootAcceptedFile = true;
            QString normalizedPath = QDir::cleanPath(relativePath);
            normalizedPath.replace('\\', '/');
            return normalizedPath;
        }

        if (errorMessage != nullptr) {
            if (!hasCandidatePath) {
                *errorMessage = QObject::tr("Drop a local resource file.");
            } else if (!hasAcceptedFile) {
                *errorMessage = QObject::tr("Only %1 files are supported.").arg(supported_resource_description_);
            } else if (!hasInResourceRootAcceptedFile) {
                *errorMessage = QObject::tr("Dropped resource must be inside resourceRoot.");
            } else {
                *errorMessage = QObject::tr("Invalid dropped resource.");
            }
        }
        return QString();
    }

    QString resource_root_path_;
    std::function<bool(const QString &resourcePath)> resource_validator_;
    QString supported_resource_description_;
    std::function<void(const QString &resourcePath)> drop_handler_;
    std::function<void(const QString &message)> drop_error_handler_;
    std::function<void(const QString &atlasPath, const QString &frameName)> atlas_frame_drop_handler_;

    bool isResourcePathAccepted(const QString &resourcePath) const
    {
        if (resource_validator_) {
            return resource_validator_(resourcePath);
        }

        return isSupportedImageResourcePath(resourcePath);
    }
};
} // namespace resource_panel_helpers

using resource_panel_helpers::DirectoryOnlyProxyModel;
using resource_panel_helpers::AtlasFrameListItem;
using resource_panel_helpers::AtlasFrameListModel;
using resource_panel_helpers::ResourceDirectoryTreeView;
using resource_panel_helpers::ResourceDropLineEdit;
using resource_panel_helpers::ResourceFileSystemModel;
using resource_panel_helpers::ResourceListFilterProxyModel;
using resource_panel_helpers::ResourceListView;
using resource_panel_helpers::hasHiddenProjectSegment;
using resource_panel_helpers::isCompatibleParticleResourceField;
using resource_panel_helpers::isSupportedImageResourcePath;
using resource_panel_helpers::isSupportedNodeResourcePath;
using resource_panel_helpers::isSupportedParticlePlistResourcePath;
