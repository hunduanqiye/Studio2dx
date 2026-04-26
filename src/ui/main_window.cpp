#include "ui/main_window.h"

#include <QAction>
#include <QFileDialog>
#include <QFrame>
#include <QFont>
#include <QLabel>
#include <QMessageBox>
#include <QMenu>
#include <QMenuBar>
#include <QStatusBar>
#include <QStringList>
#include <QVBoxLayout>
#include <QWidget>

#include "app/application_context.h"
#include "modules/project/project_operation_result.h"

MainWindow::MainWindow(ApplicationContext &context, QWidget *parent)
    : QMainWindow(parent), context_(context)
{
    setupWindow();
    setupMenus();
    setupStatusBar();
    setupCentralPlaceholder();
    initializeFutureWorkspaceHooks();
    refreshUiState();
    updateModuleSummary();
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

void MainWindow::openProject()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Open Project Root"), QString(), QFileDialog::ShowDirsOnly);
    if (directory.isEmpty()) {
        return;
    }

    handleProjectResult(context_.projectModule().openProject(directory), tr("Open Project Failed"));
}

void MainWindow::setupWindow()
{
    resize(1280, 800);
    setMinimumSize(960, 640);
    updateWindowTitle();
}

void MainWindow::setupMenus()
{
    file_menu_ = menuBar()->addMenu(tr("&File"));
    edit_menu_ = menuBar()->addMenu(tr("&Edit"));
    view_menu_ = menuBar()->addMenu(tr("&View"));
    help_menu_ = menuBar()->addMenu(tr("&Help"));

    new_project_action_ = file_menu_->addAction(tr("New Project"));
    open_project_action_ = file_menu_->addAction(tr("Open Project"));
    file_menu_->addSeparator();
    new_ui_action_ = file_menu_->addAction(tr("New UI"));
    open_ui_action_ = file_menu_->addAction(tr("Open UI"));
    save_action_ = file_menu_->addAction(tr("Save"));
    file_menu_->addSeparator();
    file_menu_->addAction(tr("Exit"), this, &QWidget::close);

    edit_menu_->addAction(tr("Undo"), [this]() {
        showPlaceholderMessage("Undo is not wired to CommandModule yet.");
    });
    edit_menu_->addAction(tr("Redo"), [this]() {
        showPlaceholderMessage("Redo is not wired to CommandModule yet.");
    });

    view_menu_->addAction(tr("Reset Workspace"), [this]() {
        showPlaceholderMessage("Workspace docking hooks are reserved for a later step.");
    });

    help_menu_->addAction(tr("About"), [this]() {
        showPlaceholderMessage("CocosEditor skeleton is running. Core editor features come next.");
    });

    connect(new_project_action_, &QAction::triggered, this, &MainWindow::createProject);
    connect(open_project_action_, &QAction::triggered, this, &MainWindow::openProject);
    connect(new_ui_action_, &QAction::triggered, this, [this]() {
        showPlaceholderMessage("New UI is reserved for DocumentModule implementation.");
    });
    connect(open_ui_action_, &QAction::triggered, this, [this]() {
        showPlaceholderMessage("Open UI is reserved for DocumentModule implementation.");
    });
    connect(save_action_, &QAction::triggered, this, [this]() {
        showPlaceholderMessage("Save is reserved for DocumentModule persistence.");
    });
}

void MainWindow::setupStatusBar()
{
    statusBar()->showMessage("Ready. ProjectModule and DocumentModule are attached.", 3000);
}

void MainWindow::setupCentralPlaceholder()
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    auto *frame = new QFrame(central);
    frame->setFrameShape(QFrame::StyledPanel);
    frame->setObjectName("canvasPlaceholderFrame");

    auto *frame_layout = new QVBoxLayout(frame);
    frame_layout->setContentsMargins(32, 32, 32, 32);
    frame_layout->setSpacing(12);

    auto *title_label = new QLabel("Qt6/CMake editor shell is running.", frame);
    QFont title_font = title_label->font();
    title_font.setPointSize(18);
    title_font.setBold(true);
    title_label->setFont(title_font);

    canvas_placeholder_label_ = new QLabel(
        "CanvasModule placeholder.\n"
        "This central area is reserved for future document rendering and interaction.",
        frame);
    canvas_placeholder_label_->setWordWrap(true);

    module_summary_label_ = new QLabel(frame);
    module_summary_label_->setWordWrap(true);

    frame_layout->addWidget(title_label);
    frame_layout->addWidget(canvas_placeholder_label_);
    frame_layout->addWidget(module_summary_label_);
    frame_layout->addStretch();

    layout->addWidget(frame);
    setCentralWidget(central);
}

void MainWindow::initializeFutureWorkspaceHooks()
{
    setDockNestingEnabled(true);
}

void MainWindow::refreshUiState()
{
    const bool hasProject = context_.projectModule().hasOpenProject();
    new_ui_action_->setEnabled(hasProject);
    open_ui_action_->setEnabled(hasProject);
    save_action_->setEnabled(false);
    updateWindowTitle();
    updateModuleSummary();
}

void MainWindow::updateModuleSummary()
{
    const auto &project = context_.projectModule();
    const auto &document = context_.documentModule();

    QStringList lines;
    lines << QString("ProjectModule: %1")
                 .arg(project.hasOpenProject() ? project.projectRootPath() : "no project loaded");
    if (project.hasOpenProject()) {
        lines << QString("project.json: %1").arg(project.projectConfigPath());
        lines << QString("resourceRoot: %1 (%2)")
                     .arg(project.resourceRootPath(),
                          project.resourceRootAvailable() ? "available" : "missing");
        lines << QString("uiRoot: %1").arg(project.uiRootPath());
        lines << QString("exportRoot: %1 (%2)")
                     .arg(project.exportRootPath(),
                          project.exportRootAvailable() ? "available" : "missing");
    }
    lines << QString("DocumentModule: %1")
                 .arg(document.hasOpenDocument() ? document.currentFilePath() : "no document opened");
    lines << QString("Document dirty state: %1")
                 .arg(document.isDirty() ? "dirty" : "clean");

    module_summary_label_->setText(lines.join('\n'));
}

void MainWindow::updateWindowTitle()
{
    const auto &project = context_.projectModule();
    if (project.hasOpenProject()) {
        setWindowTitle(QString("CocosEditor - %1").arg(project.projectName()));
        return;
    }

    setWindowTitle("CocosEditor");
}

void MainWindow::handleProjectResult(const ProjectOperationResult &result, const QString &failureTitle)
{
    if (!result.success) {
        QMessageBox::warning(this, failureTitle, result.message);
        refreshUiState();
        return;
    }

    statusBar()->showMessage(result.message, result.warningOnly ? 8000 : 5000);
    if (result.warningOnly) {
        QMessageBox::warning(this, tr("Project Opened With Warnings"), result.message);
    }
    refreshUiState();
}

void MainWindow::showPlaceholderMessage(const QString &message)
{
    statusBar()->showMessage(message, 5000);
    updateModuleSummary();
}
