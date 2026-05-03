#include "ui/main_window.h"
#include "ui/main_window_helpers.h"
#include "ui/resource_panel_helpers.h"

#include <QDir>
#include <QFileInfo>
#include <QPixmap>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/document/document_node_factory.h"

QString MainWindow::selectedProjectFilePath() const
{
    if (resource_list_ == nullptr) {
        return QString();
    }

    if (resourceListInAtlasFrameMode()) {
        return atlas_list_source_absolute_path_;
    }

    if (resource_filter_model_ == nullptr || resource_model_ == nullptr) {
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

QSize MainWindow::resolveAtlasFramePixelSizeForResource(const QString &atlasPath, const QString &frameName) const
{
    const QString normalizedAtlasPath = normalizeResourcePath(atlasPath);
    const QString trimmedFrameName = frameName.trimmed();
    if (normalizedAtlasPath.isEmpty() || trimmedFrameName.isEmpty()) {
        return QSize();
    }

    const auto &project = context_.projectModule();
    if (!project.hasOpenProject() || !project.resourceRootAvailable() || canvas_view_ == nullptr) {
        return QSize();
    }

    const QString documentFilePath = context_.documentModule().currentFilePath();
    const QPixmap framePixmap = canvas_view_->debugAtlasFrameForTest(
        project.resourceRootPath(),
        normalizedAtlasPath,
        trimmedFrameName,
        documentFilePath);
    return framePixmap.isNull() ? QSize() : framePixmap.size();
}

DocumentOperationResult MainWindow::applyAtlasFrameToNodeResource(
    const QString &nodeId,
    const QString &resourceFieldName,
    const QString &atlasPath,
    const QString &frameName)
{
    if (!supportsAtlasForResourceField(resourceFieldName)) {
        DocumentOperationResult result;
        result.success = false;
        result.message = QString("Field does not support atlas/frame: %1").arg(resourceFieldName);
        return result;
    }

    QString normalizedAtlasPath = normalizeResourcePath(atlasPath);
    if (!normalizedAtlasPath.isEmpty() && QDir::isAbsolutePath(normalizedAtlasPath)) {
        normalizedAtlasPath = selectedResourceRelativePath(normalizedAtlasPath);
        if (normalizedAtlasPath.isEmpty()) {
            DocumentOperationResult result;
            result.success = false;
            result.message = QStringLiteral("Atlas path must be inside resourceRoot.");
            return result;
        }
    }
    if (!normalizedAtlasPath.isEmpty() && isPathOutsideResourceRoot(normalizedAtlasPath)) {
        DocumentOperationResult result;
        result.success = false;
        result.message = QStringLiteral("Atlas path cannot point outside resourceRoot.");
        return result;
    }
    if (!normalizedAtlasPath.isEmpty() && !isPlistResourcePath(normalizedAtlasPath)) {
        DocumentOperationResult result;
        result.success = false;
        result.message = QStringLiteral("Atlas path must be a .plist file.");
        return result;
    }

    const QString normalizedFrameName = frameName.trimmed();
    const QString atlasFieldName = atlasFieldNameForResourceField(resourceFieldName);
    const QString frameFieldName = frameFieldNameForResourceField(resourceFieldName);
    if (atlasFieldName.isEmpty() || frameFieldName.isEmpty()) {
        DocumentOperationResult result;
        result.success = false;
        result.message = QString("Invalid atlas/frame fields for: %1").arg(resourceFieldName);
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

    QJsonObject replacedNode = node->rawObject;
    if (!normalizedAtlasPath.isEmpty() || !normalizedFrameName.isEmpty()) {
        replacedNode.insert(resourceFieldName, QString());
    }
    replacedNode.insert(atlasFieldName, normalizedAtlasPath);
    replacedNode.insert(frameFieldName, normalizedFrameName);
    return context_.commandModule().replaceNodeObject(nodeId, replacedNode);
}

QString MainWindow::defaultResourceFieldForNode(const QString &nodeId) const
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
    if (node == nullptr) {
        return QString();
    }

    if (node->type == "Sprite" || node->type == "ImageView" || node->type == "LoadingBar") {
        return "resource";
    }
    if (node->type == "Button") {
        return "normalResource";
    }
    if (node->type == "Layout" || node->type == "ScrollView" || node->type == "CheckBox") {
        return "backgroundResource";
    }
    if (node->type == "Slider") {
        return "barResource";
    }
    return QString();
}

DocumentOperationResult MainWindow::applyAtlasFrameToNodeWithDefaultField(
    const QString &nodeId,
    const QString &atlasPath,
    const QString &frameName)
{
    const QString resourceField = defaultResourceFieldForNode(nodeId);
    if (resourceField.isEmpty()) {
        DocumentOperationResult result;
        result.success = false;
        result.message = QString("Node type does not support atlas frame replacement: %1").arg(nodeId);
        return result;
    }
    return applyAtlasFrameToNodeResource(nodeId, resourceField, atlasPath, frameName);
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
        replacedNode.insert("resourceAtlas", "");
        replacedNode.insert("resourceFrame", "");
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
