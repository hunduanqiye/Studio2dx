#include "ui/main_window.h"
#include "ui/main_window_helpers.h"
#include "ui/resource_panel_helpers.h"

#include <QDir>
#include <QMessageBox>

#include "app/application_context.h"

void MainWindow::applySelectedResourceToSelectedNode()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    QString atlasPath;
    QString frameName;
    if (selectedAtlasFrame(&atlasPath, &frameName)) {
        const DocumentOperationResult atlasResult =
            applyAtlasFrameToNodeWithDefaultField(selectedNode->nodeId, atlasPath, frameName);
        if (atlasResult.success) {
            addRecentResourcePath(atlasPath);
        }
        handleDocumentResult(atlasResult, tr("Apply Atlas Frame Failed"));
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
