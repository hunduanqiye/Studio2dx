#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMessageBox>
#include <QSet>
#include <QComboBox>
#include <QStatusBar>

#include "app/application_context.h"

void MainWindow::checkUnusedResources()
{
    const auto &project = context_.projectModule();
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr || !project.hasOpenProject() || !project.resourceRootAvailable()) {
        return;
    }

    QSet<QString> referencedResources;
    collectReferencedResourcePaths(*rootNode, &referencedResources);
    appendAtlasTexturePathsForReferencedResources(project.resourceRootPath(), &referencedResources);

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
