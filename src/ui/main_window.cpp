#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QStatusBar>

MainWindow::MainWindow(ApplicationContext &context, QWidget *parent)
    : QMainWindow(parent), context_(context)
{
    setupWindow();
    setupMenus();
    setupMainToolBar();
    setupStatusBar();
    setupCentralCanvas();
    setupOutputDock();
    setupHistoryDock();
    setupAnimationDock();
    setupComponentDock();
    setupHierarchyDock();
    setupInspectorDock();
    setupResourceDock();
    setupAutoSave();
    initializeFutureWorkspaceHooks();
    if (safeModeEnabled()) {
        applyDefaultWorkspaceLayout(false);
        statusBar()->showMessage(
            tr("Safe mode enabled: skipped editor preferences and workspace layout restore."),
            6000);
    } else {
        applyEditorPreferences();
        restoreWorkspaceLayout();
    }
    refreshUiState();
    updateModuleSummary();
}
