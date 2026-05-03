#include "ui/main_window.h"
#include "ui/main_window_helpers.h"
#include "ui/resource_panel_helpers.h"

#include <QAbstractItemView>
#include <QAbstractListModel>
#include <QFileInfo>
#include <QLabel>
#include <QListView>
#include <QItemSelectionModel>
#include <QModelIndex>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSettings>
#include <QToolButton>
#include <QVariant>
#include <QVector>
#include <QXmlStreamReader>

#include "app/application_context.h"

namespace
{
double plistNumber(const QVariant &value, double fallback = 0.0)
{
    if (value.canConvert<double>()) {
        return value.toDouble();
    }
    bool ok = false;
    const double parsed = value.toString().toDouble(&ok);
    return ok ? parsed : fallback;
}

bool plistBool(const QVariant &value, bool fallback = false)
{
    if (value.typeId() == QMetaType::Bool) {
        return value.toBool();
    }
    if (value.canConvert<double>()) {
        return std::abs(value.toDouble()) > 1e-6;
    }
    const QString normalized = value.toString().trimmed().toLower();
    if (normalized == "true" || normalized == "1" || normalized == "yes" || normalized == "on") {
        return true;
    }
    if (normalized == "false" || normalized == "0" || normalized == "no" || normalized == "off") {
        return false;
    }
    return fallback;
}

QRect rectFromVariant(const QVariant &value)
{
    if (value.typeId() == QMetaType::QVariantMap) {
        const QVariantMap map = value.toMap();
        if (map.contains("x") && map.contains("y") && map.contains("width") && map.contains("height")) {
            return QRect(
                static_cast<int>(std::round(plistNumber(map.value("x")))),
                static_cast<int>(std::round(plistNumber(map.value("y")))),
                static_cast<int>(std::round(plistNumber(map.value("width")))),
                static_cast<int>(std::round(plistNumber(map.value("height")))));
        }
    }

    if (value.typeId() == QMetaType::QVariantList) {
        const QVariantList list = value.toList();
        if (list.size() >= 4) {
            return QRect(
                static_cast<int>(std::round(plistNumber(list.at(0)))),
                static_cast<int>(std::round(plistNumber(list.at(1)))),
                static_cast<int>(std::round(plistNumber(list.at(2)))),
                static_cast<int>(std::round(plistNumber(list.at(3)))));
        }
    }

    const QString text = value.toString().trimmed();
    if (text.isEmpty()) {
        return QRect();
    }

    QRegularExpression numberPattern(R"((-?\d+(?:\.\d+)?))");
    QRegularExpressionMatchIterator iterator = numberPattern.globalMatch(text);
    QVector<double> numbers;
    while (iterator.hasNext()) {
        const QRegularExpressionMatch match = iterator.next();
        numbers.push_back(match.captured(1).toDouble());
    }
    if (numbers.size() < 4) {
        return QRect();
    }

    return QRect(
        static_cast<int>(std::round(numbers.at(0))),
        static_cast<int>(std::round(numbers.at(1))),
        static_cast<int>(std::round(numbers.at(2))),
        static_cast<int>(std::round(numbers.at(3))));
}

QVariant parsePlistValue(QXmlStreamReader *xml);

QVariantMap parsePlistDict(QXmlStreamReader *xml)
{
    QVariantMap result;
    QString currentKey;
    while (!xml->atEnd()) {
        xml->readNext();
        if (xml->isEndElement() && xml->name() == "dict") {
            break;
        }
        if (!xml->isStartElement()) {
            continue;
        }

        if (xml->name() == "key") {
            currentKey = xml->readElementText().trimmed();
            continue;
        }

        if (currentKey.isEmpty()) {
            xml->skipCurrentElement();
            continue;
        }

        result.insert(currentKey, parsePlistValue(xml));
        currentKey.clear();
    }
    return result;
}

QVariantList parsePlistArray(QXmlStreamReader *xml)
{
    QVariantList result;
    while (!xml->atEnd()) {
        xml->readNext();
        if (xml->isEndElement() && xml->name() == "array") {
            break;
        }
        if (!xml->isStartElement()) {
            continue;
        }
        result.push_back(parsePlistValue(xml));
    }
    return result;
}

QVariant parsePlistValue(QXmlStreamReader *xml)
{
    const QString tag = xml->name().toString();
    if (tag == "dict") {
        return parsePlistDict(xml);
    }
    if (tag == "array") {
        return parsePlistArray(xml);
    }
    if (tag == "string" || tag == "key") {
        return xml->readElementText();
    }
    if (tag == "integer" || tag == "real") {
        bool ok = false;
        const double number = xml->readElementText().toDouble(&ok);
        return ok ? QVariant(number) : QVariant(0.0);
    }
    if (tag == "true") {
        xml->skipCurrentElement();
        return true;
    }
    if (tag == "false") {
        xml->skipCurrentElement();
        return false;
    }
    xml->skipCurrentElement();
    return QVariant();
}

QVariantMap parsePlistRootObject(const QString &plistAbsolutePath, QString *errorMessage)
{
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }

    QFile file(plistAbsolutePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMessage != nullptr) {
            *errorMessage = QObject::tr("Could not open plist file.");
        }
        return {};
    }

    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) {
            continue;
        }
        if (xml.name() == "dict") {
            const QVariantMap root = parsePlistDict(&xml);
            if (xml.hasError() && errorMessage != nullptr) {
                *errorMessage = xml.errorString();
            }
            return root;
        }
    }

    if (errorMessage != nullptr) {
        *errorMessage = xml.hasError() ? xml.errorString() : QObject::tr("Invalid plist structure.");
    }
    return {};
}

QVector<AtlasFrameListItem> buildAtlasFrameItems(
    const QString &resourceRootPath,
    const QString &atlasAbsolutePath,
    const QString &atlasResourcePath,
    const QString &filterText)
{
    QVector<AtlasFrameListItem> items;
    AtlasFrameListItem backEntry;
    backEntry.isBackEntry = true;
    backEntry.displayName = "..";
    backEntry.tooltip = QObject::tr("Back to filesystem list");
    items.push_back(backEntry);

    QString parseError;
    const QVariantMap root = parsePlistRootObject(atlasAbsolutePath, &parseError);
    const QVariantMap frames = root.value("frames").toMap();
    if (frames.isEmpty()) {
        AtlasFrameListItem messageEntry;
        messageEntry.isMessageEntry = true;
        messageEntry.displayName = parseError.isEmpty()
                                       ? QObject::tr("No frame entries found in this plist.")
                                       : QObject::tr("Failed to parse plist frames: %1").arg(parseError);
        messageEntry.tooltip = messageEntry.displayName;
        items.push_back(messageEntry);
        return items;
    }

    const QString textureResourcePath = atlasTextureResourcePath(resourceRootPath, atlasResourcePath);
    QPixmap texturePixmap;
    if (!textureResourcePath.isEmpty()) {
        texturePixmap.load(QDir(resourceRootPath).filePath(textureResourcePath));
    }

    const QString trimmedFilter = filterText.trimmed();
    for (auto it = frames.begin(); it != frames.end(); ++it) {
        const QString frameName = it.key().trimmed();
        if (frameName.isEmpty()) {
            continue;
        }
        if (!trimmedFilter.isEmpty() && !frameName.contains(trimmedFilter, Qt::CaseInsensitive)) {
            continue;
        }

        const QVariantMap frameInfo = it.value().toMap();
        QRect frameRect = rectFromVariant(frameInfo.value("frame"));
        if (frameRect.isEmpty()) {
            frameRect = rectFromVariant(frameInfo.value("textureRect"));
        }
        if (frameRect.isEmpty()) {
            frameRect = rectFromVariant(frameInfo.value("sourceColorRect"));
        }
        if (frameRect.isEmpty() &&
            frameInfo.contains("x") &&
            frameInfo.contains("y") &&
            frameInfo.contains("width") &&
            frameInfo.contains("height")) {
            frameRect = QRect(
                static_cast<int>(std::round(plistNumber(frameInfo.value("x")))),
                static_cast<int>(std::round(plistNumber(frameInfo.value("y")))),
                static_cast<int>(std::round(plistNumber(frameInfo.value("width")))),
                static_cast<int>(std::round(plistNumber(frameInfo.value("height")))));
        }

        const bool rotated = plistBool(frameInfo.value("rotated"), plistBool(frameInfo.value("textureRotated"), false));

        AtlasFrameListItem item;
        item.displayName = frameName;
        item.atlasResourcePath = atlasResourcePath;
        item.frameName = frameName;
        item.tooltip = QObject::tr("%1\natlas: %2%3")
                           .arg(
                               frameName,
                               atlasResourcePath,
                               rotated ? QObject::tr("\nrotated") : QString());

        if (!texturePixmap.isNull() && !frameRect.isEmpty()) {
            QRect sourceRect = frameRect.normalized().intersected(texturePixmap.rect());
            if (!sourceRect.isEmpty()) {
                QPixmap framePixmap = texturePixmap.copy(sourceRect);
                if (rotated) {
                    QTransform rotation;
                    rotation.rotate(90.0);
                    framePixmap = framePixmap.transformed(rotation);
                }
                if (!framePixmap.isNull()) {
                    item.icon = QIcon(framePixmap.scaled(QSize(64, 64), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                }
            }
        }

        items.push_back(item);
    }

    if (items.size() == 1) {
        AtlasFrameListItem messageEntry;
        messageEntry.isMessageEntry = true;
        messageEntry.displayName = trimmedFilter.isEmpty()
                                       ? QObject::tr("No visible frames in this plist.")
                                       : QObject::tr("No frames matched current search.");
        messageEntry.tooltip = messageEntry.displayName;
        items.push_back(messageEntry);
    }

    std::sort(items.begin() + 1, items.end(), [](const AtlasFrameListItem &left, const AtlasFrameListItem &right) {
        if (left.isMessageEntry != right.isMessageEntry) {
            return !left.isMessageEntry && right.isMessageEntry;
        }
        return left.displayName.compare(right.displayName, Qt::CaseInsensitive) < 0;
    });
    return items;
}
} // namespace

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

void MainWindow::applyResourceSearchFilter(const QString &text)
{
    resource_search_text_ = text;
    if (resourceListInAtlasFrameMode()) {
        if (!atlas_list_source_absolute_path_.trimmed().isEmpty()) {
            enterAtlasFrameListMode(atlas_list_source_absolute_path_);
        }
        return;
    }

    if (resource_filter_model_ == nullptr) {
        return;
    }

    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        resource_filter_model_->setFilterRegularExpression(QRegularExpression());
        return;
    }

    resource_filter_model_->setFilterRegularExpression(
        QRegularExpression(QRegularExpression::escape(trimmed), QRegularExpression::CaseInsensitiveOption));
}

void MainWindow::rebindResourceListSelectionPreview()
{
    if (resource_list_ == nullptr) {
        return;
    }

    QItemSelectionModel *const selectionModel = resource_list_->selectionModel();
    if (selectionModel == nullptr) {
        return;
    }

    disconnect(
        selectionModel,
        &QItemSelectionModel::selectionChanged,
        this,
        &MainWindow::updateResourcePreview);
    connect(
        selectionModel,
        &QItemSelectionModel::selectionChanged,
        this,
        &MainWindow::updateResourcePreview);
}

void MainWindow::enterAtlasFrameListMode(const QString &atlasAbsolutePath)
{
    if (resource_list_ == nullptr || resource_filter_model_ == nullptr || !QFileInfo::exists(atlasAbsolutePath)) {
        return;
    }

    const auto &project = context_.projectModule();
    if (!project.hasOpenProject() || !project.resourceRootAvailable()) {
        return;
    }

    const QString atlasResourcePath = selectedResourceRelativePath(atlasAbsolutePath);
    if (atlasResourcePath.isEmpty() || !isPlistResourcePath(atlasResourcePath)) {
        return;
    }

    if (resource_atlas_frame_model_ == nullptr) {
        resource_atlas_frame_model_ = new AtlasFrameListModel(this);
    }
    auto *atlasModel = dynamic_cast<AtlasFrameListModel *>(resource_atlas_frame_model_.data());
    if (atlasModel == nullptr) {
        return;
    }

    atlasModel->setItems(buildAtlasFrameItems(
        project.resourceRootPath(),
        atlasAbsolutePath,
        atlasResourcePath,
        resource_search_text_));

    resource_list_content_mode_ = ResourceListContentMode::AtlasFrames;
    atlas_list_source_absolute_path_ = QFileInfo(atlasAbsolutePath).absoluteFilePath();
    atlas_list_source_relative_path_ = atlasResourcePath;
    atlas_list_source_directory_absolute_path_ = QFileInfo(atlasAbsolutePath).absolutePath();

    resource_list_->setModel(atlasModel);
    resource_list_->setRootIndex(QModelIndex());
    resource_list_->clearSelection();
    rebindResourceListSelectionPreview();

    for (int row = 0; row < atlasModel->rowCount(); ++row) {
        const QModelIndex index = atlasModel->index(row, 0);
        if (atlasModel->isFrameIndex(index)) {
            resource_list_->setCurrentIndex(index);
            break;
        }
    }

    updateResourcePreview();
}

void MainWindow::leaveAtlasFrameListMode()
{
    if (!resourceListInAtlasFrameMode()) {
        return;
    }

    resource_list_content_mode_ = ResourceListContentMode::Filesystem;
    if (resource_list_ != nullptr && resource_filter_model_ != nullptr) {
        resource_list_->setModel(resource_filter_model_);
        QModelIndex listRootIndex;
        if (resource_directory_tree_ != nullptr &&
            resource_directory_filter_model_ != nullptr &&
            resource_model_ != nullptr &&
            resource_directory_tree_->currentIndex().isValid()) {
            const QModelIndex sourceDirectoryIndex =
                resource_directory_filter_model_->mapToSource(resource_directory_tree_->currentIndex());
            if (sourceDirectoryIndex.isValid()) {
                listRootIndex = resource_filter_model_->mapFromSource(sourceDirectoryIndex);
            }
        }
        resource_list_->setRootIndex(listRootIndex);
        resource_list_->clearSelection();
        rebindResourceListSelectionPreview();
    }

    atlas_list_source_absolute_path_.clear();
    atlas_list_source_relative_path_.clear();
    atlas_list_source_directory_absolute_path_.clear();
    applyResourceSearchFilter(resource_search_text_);
    updateResourcePreview();
}

bool MainWindow::resourceListInAtlasFrameMode() const
{
    return resource_list_content_mode_ == ResourceListContentMode::AtlasFrames;
}

bool MainWindow::selectedAtlasFrame(QString *atlasPath, QString *frameName) const
{
    if (!resourceListInAtlasFrameMode() || resource_list_ == nullptr) {
        return false;
    }

    const QModelIndex index = resource_list_->currentIndex();
    if (!index.isValid()) {
        return false;
    }

    const QString selectedAtlasPath = index.data(AtlasFrameListModel::AtlasPathRole).toString().trimmed();
    const QString selectedFrameName = index.data(AtlasFrameListModel::FrameNameRole).toString().trimmed();
    if (selectedAtlasPath.isEmpty() || selectedFrameName.isEmpty()) {
        return false;
    }

    if (atlasPath != nullptr) {
        *atlasPath = selectedAtlasPath;
    }
    if (frameName != nullptr) {
        *frameName = selectedFrameName;
    }
    return true;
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
        if (resourceListInAtlasFrameMode()) {
            leaveAtlasFrameListMode();
        }
        resource_directory_tree_->setRootIndex(QModelIndex());
        resource_list_->setRootIndex(QModelIndex());
        resource_list_->clearSelection();
        updateResourcePreview();
        return;
    }

    if (resourceListInAtlasFrameMode()) {
        const QString atlasAbsolutePath = atlas_list_source_absolute_path_.trimmed();
        if (!atlasAbsolutePath.isEmpty() &&
            QFileInfo::exists(atlasAbsolutePath) &&
            isPathInsideDirectory(atlasAbsolutePath, project.projectRootPath())) {
            enterAtlasFrameListMode(atlasAbsolutePath);
            return;
        }
        leaveAtlasFrameListMode();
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
        resource_list_ == nullptr) {
        return;
    }

    if (resourceListInAtlasFrameMode()) {
        const QModelIndex index = resource_list_->currentIndex();
        if (!index.isValid()) {
            resource_preview_label_->setPixmap(QPixmap());
            resource_preview_label_->setText(tr("No frame selected."));
            resource_preview_info_label_->setText(QString());
            return;
        }

        const QString atlasPath = index.data(AtlasFrameListModel::AtlasPathRole).toString().trimmed();
        const QString frameName = index.data(AtlasFrameListModel::FrameNameRole).toString().trimmed();
        const QVariant rowKindValue = index.data(AtlasFrameListModel::RowKindRole);
        const int rowKind = rowKindValue.isValid()
                                ? rowKindValue.toInt()
                                : static_cast<int>(AtlasFrameListModel::RowKind::Frame);
        if (rowKind == static_cast<int>(AtlasFrameListModel::RowKind::Back)) {
            resource_preview_label_->setPixmap(QPixmap());
            resource_preview_label_->setText(tr("Back to file list"));
            resource_preview_info_label_->setText(tr("Double click to return."));
            return;
        }
        if (rowKind == static_cast<int>(AtlasFrameListModel::RowKind::Message)) {
            resource_preview_label_->setPixmap(QPixmap());
            resource_preview_label_->setText(index.data(Qt::DisplayRole).toString());
            resource_preview_info_label_->setText(QString());
            return;
        }

        const QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        if (!icon.isNull()) {
            resource_preview_label_->setPixmap(icon.pixmap(resource_preview_label_->size().boundedTo(QSize(260, 180))));
            resource_preview_label_->setText(QString());
        } else {
            resource_preview_label_->setPixmap(QPixmap());
            resource_preview_label_->setText(tr("No preview available\n%1").arg(frameName));
        }
        resource_preview_info_label_->setText(tr("atlas: %1\nframe: %2").arg(atlasPath, frameName));
        resource_preview_label_->setToolTip(tr("%1#%2").arg(atlasPath, frameName));
        return;
    }

    if (resource_filter_model_ == nullptr || resource_model_ == nullptr) {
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
