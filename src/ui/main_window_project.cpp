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

