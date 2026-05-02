#include "ui/main_window.h"
#include "ui/main_window_helpers.h"
#include "ui/animation_editor_controller.h"
#include "ui/runtime_preview_controller.h"

#include <QStatusBar>

MainWindow::MainWindow(ApplicationContext &context, QWidget *parent)
    : QMainWindow(parent),
      context_(context),
      animation_controller_(new AnimationEditorController(context, this)),
      runtime_preview_controller_(new RuntimePreviewController(context, this))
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
