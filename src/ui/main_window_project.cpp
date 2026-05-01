#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMenu>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSet>
#include <QSpinBox>
#include <QStatusBar>
#include <QStringList>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/command/command_module.h"
#include "modules/document/document_module.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/document_state.h"
#include "modules/document/document_storage.h"
#include "modules/document/node_model.h"
#include "modules/project/project_config.h"
#include "modules/project/project_module.h"
#include "modules/project/project_operation_result.h"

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


