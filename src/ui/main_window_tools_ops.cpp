#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QStatusBar>
#include <QUrl>

#include <algorithm>

#include "app/application_context.h"
#include "modules/document/node_model.h"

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
