#include "ui/main_window.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"

bool MainWindow::isSceneUiFilePath(const QString &filePath) const
{
    return filePath.endsWith(".scene.json", Qt::CaseInsensitive) ||
           filePath.endsWith(".ui.json", Qt::CaseInsensitive);
}

bool MainWindow::isPrefabFilePath(const QString &filePath) const
{
    return filePath.endsWith(".prefab.json", Qt::CaseInsensitive) ||
           filePath.endsWith(".component.json", Qt::CaseInsensitive) ||
           filePath.endsWith(".fragment.json", Qt::CaseInsensitive);
}

bool MainWindow::openEditorAsset(const QString &filePath, const QString &failureTitle)
{
    if (filePath.trimmed().isEmpty()) {
        return false;
    }

    const DocumentOperationResult result = context_.documentModule().openDocument(filePath);
    if (result.success) {
        context_.commandModule().clear();
    }
    handleDocumentResult(result, failureTitle);
    return result.success;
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
    handleDocumentResult(result, tr("New Scene/UI Failed"));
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
        tr("Open Scene/UI"),
        startDirectory,
        tr("Editor Asset Files (*.scene.json *.ui.json *.prefab.json *.component.json *.fragment.json);;JSON Files (*.json)"));
    if (filePath.isEmpty()) {
        return;
    }

    if (!isPathInsideDirectory(filePath, projectRootPath)) {
        QMessageBox::warning(this, tr("Open Asset Failed"), tr("Editor assets must stay inside the current project."));
        return;
    }

    const QString failureTitle = isPrefabFilePath(filePath) ? tr("Open Prefab Failed") : tr("Open Scene/UI Failed");
    openEditorAsset(filePath, failureTitle);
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
