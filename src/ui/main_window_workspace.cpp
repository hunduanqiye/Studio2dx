#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QDockWidget>
#include <QDir>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>

#include "app/application_context.h"
#include "modules/document/document_module.h"

void MainWindow::setupAutoSave()
{
    auto_save_timer_ = new QTimer(this);
    QSettings settings;
    auto_save_timer_->setInterval(settings.value("preferences/autoSaveSeconds", 30).toInt() * 1000);
    connect(auto_save_timer_, &QTimer::timeout, this, &MainWindow::autoSaveDocument);
    if (settings.value("preferences/autoSaveEnabled", false).toBool()) {
        auto_save_timer_->start();
    }
}

void MainWindow::initializeFutureWorkspaceHooks()
{
    setDockNestingEnabled(true);
    setDockOptions(
        QMainWindow::AnimatedDocks |
        QMainWindow::AllowNestedDocks |
        QMainWindow::AllowTabbedDocks |
        QMainWindow::GroupedDragging);
}

void MainWindow::restoreWorkspaceLayout()
{
    QSettings settings;
    const int savedSchemaVersion = settings.value("workspace/layoutSchemaVersion", 0).toInt();
    if (savedSchemaVersion != kWorkspaceLayoutSchemaVersion) {
        applyDefaultWorkspaceLayout(false);
        settings.setValue("workspace/layoutSchemaVersion", kWorkspaceLayoutSchemaVersion);
        return;
    }

    const QByteArray geometry = settings.value("workspace/windowGeometry").toByteArray();
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }

    const QByteArray state = settings.value("workspace/windowState").toByteArray();
    if (!state.isEmpty()) {
        if (!restoreState(state, kWorkspaceStateVersion)) {
            settings.remove("workspace/windowGeometry");
            settings.remove("workspace/windowState");
            applyDefaultWorkspaceLayout(false);
        }
    } else {
        applyDefaultWorkspaceLayout(false);
    }
}

void MainWindow::saveWorkspaceLayout() const
{
    QSettings settings;
    settings.setValue("workspace/windowGeometry", saveGeometry());
    settings.setValue("workspace/windowState", saveState(kWorkspaceStateVersion));
    settings.setValue("workspace/layoutSchemaVersion", kWorkspaceLayoutSchemaVersion);
}

void MainWindow::applyDefaultWorkspaceLayout(bool showMessage)
{
    for (QDockWidget *dock : {hierarchy_dock_, resource_dock_, inspector_dock_, output_dock_, history_dock_, animation_dock_, component_dock_}) {
        if (dock == nullptr) {
            continue;
        }
        dock->setFloating(false);
        removeDockWidget(dock);
    }

    addDockWidget(Qt::LeftDockWidgetArea, hierarchy_dock_);
    addDockWidget(Qt::RightDockWidgetArea, inspector_dock_);
    addDockWidget(Qt::RightDockWidgetArea, component_dock_);
    tabifyDockWidget(inspector_dock_, component_dock_);
    inspector_dock_->raise();
    addDockWidget(Qt::BottomDockWidgetArea, resource_dock_);
    addDockWidget(Qt::BottomDockWidgetArea, output_dock_);
    addDockWidget(Qt::BottomDockWidgetArea, history_dock_);
    addDockWidget(Qt::BottomDockWidgetArea, animation_dock_);
    tabifyDockWidget(resource_dock_, output_dock_);
    tabifyDockWidget(resource_dock_, history_dock_);
    tabifyDockWidget(resource_dock_, animation_dock_);
    resource_dock_->raise();

    resizeDocks(QList<QDockWidget *>{hierarchy_dock_, inspector_dock_}, QList<int>{260, 320}, Qt::Horizontal);
    resizeDocks(QList<QDockWidget *>{hierarchy_dock_, resource_dock_}, QList<int>{560, 240}, Qt::Vertical);

    for (QDockWidget *dock : {hierarchy_dock_, resource_dock_, inspector_dock_, output_dock_, history_dock_, animation_dock_, component_dock_}) {
        dock->show();
    }

    if (showMessage) {
        statusBar()->showMessage(tr("Workspace layout reset."), 3000);
    }
}

void MainWindow::resetWorkspaceLayout()
{
    QSettings settings;
    settings.remove("workspace/windowGeometry");
    settings.remove("workspace/windowState");
    settings.remove("workspace/layoutSchemaVersion");

    applyDefaultWorkspaceLayout(true);
}

void MainWindow::autoSaveDocument()
{
    DocumentModule &documentModule = context_.documentModule();
    if (!documentModule.hasOpenDocument() || !documentModule.isDirty()) {
        return;
    }

    if (context_.projectModule().hasOpenProject()) {
        const QString autosaveDirectoryPath =
            QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/autosave");
        QDir().mkpath(autosaveDirectoryPath);
        const QString backupName = QString("%1.autosave").arg(documentModule.displayName());
        documentModule.exportDocument(QDir(autosaveDirectoryPath).filePath(backupName));
    }

    if (documentModule.currentFilePath().isEmpty()) {
        statusBar()->showMessage(tr("Auto-saved backup for %1.").arg(documentModule.displayName()), 3000);
        refreshUiState();
        return;
    }

    const DocumentOperationResult result = documentModule.saveDocument();
    if (result.success) {
        statusBar()->showMessage(tr("Auto-saved %1.").arg(documentModule.displayName()), 3000);
    } else {
        statusBar()->showMessage(tr("Auto-save failed: %1").arg(result.message), 8000);
    }

    refreshUiState();
}
