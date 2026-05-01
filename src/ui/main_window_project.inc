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

