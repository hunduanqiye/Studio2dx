#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAction>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QActionGroup>
#include <QApplication>
#include <QDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QColor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDrag>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QFrame>
#include <QBrush>
#include <QCheckBox>
#include <QHeaderView>
#include <QChildEvent>
#include <QClipboard>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QSettings>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QSizePolicy>
#include <QSpinBox>
#include <QScrollBar>
#include <QStatusBar>
#include <QStyle>
#include <QStringList>
#include <QSplitter>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_state.h"
#include "modules/document/document_storage.h"
#include "modules/document/node_model.h"
#include "modules/document/document_operation_result.h"
#include "modules/project/project_config.h"
#include "modules/project/project_operation_result.h"
#include "ui/animation_panel.h"
#include "ui/component_panel.h"
#include "ui/history_panel.h"
#include "ui/hierarchy_panel.h"
#include "ui/inspector_panel.h"
#include "ui/output_panel.h"
#include "ui/resource_panel.h"

namespace
{
bool safeModeEnabled();
QScrollArea *wrapWithScrollArea(
    QWidget *content,
    QWidget *parent,
    Qt::ScrollBarPolicy horizontalPolicy = Qt::ScrollBarAlwaysOff);
}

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

void MainWindow::setupWindow()
{
    resize(1280, 800);
    setMinimumSize(960, 640);
    updateWindowTitle();
}

void MainWindow::setupMenus()
{
    auto describeAction = [](QAction *action, const QString &description) {
        action->setStatusTip(description);
        action->setToolTip(description);
    };

    file_menu_ = menuBar()->addMenu(tr("&File"));
    edit_menu_ = menuBar()->addMenu(tr("&Edit"));
    node_menu_ = menuBar()->addMenu(tr("&Node"));
    arrange_menu_ = menuBar()->addMenu(tr("&Arrange"));
    view_menu_ = menuBar()->addMenu(tr("&View"));
    resources_menu_ = menuBar()->addMenu(tr("&Resources"));
    tools_menu_ = menuBar()->addMenu(tr("&Tools"));
    window_menu_ = menuBar()->addMenu(tr("&Window"));
    help_menu_ = menuBar()->addMenu(tr("&Help"));

    new_project_action_ = file_menu_->addAction(tr("New Project"), this, &MainWindow::createProject);
    open_project_action_ = file_menu_->addAction(tr("Open Project"), this, &MainWindow::openProject);
    recent_projects_menu_ = file_menu_->addMenu(tr("Recent Projects"));
    favorite_projects_menu_ = file_menu_->addMenu(tr("Favorite Projects"));
    toggle_favorite_project_action_ = file_menu_->addAction(tr("Add Project to Favorites"));
    project_settings_action_ = file_menu_->addAction(tr("Project Settings"), this, &MainWindow::editProjectSettings);
    file_menu_->addSeparator();
    new_ui_action_ = file_menu_->addAction(tr("New UI"), this, &MainWindow::createDocument);
    new_ui_action_->setShortcut(QKeySequence::New);
    open_ui_action_ = file_menu_->addAction(tr("Open UI"), this, &MainWindow::openDocument);
    open_ui_action_->setShortcut(QKeySequence::Open);
    save_action_ = file_menu_->addAction(tr("Save"), this, &MainWindow::saveDocument);
    save_action_->setShortcut(QKeySequence::Save);
    save_as_action_ = file_menu_->addAction(tr("Save As"), this, &MainWindow::saveDocumentAs);
    save_as_action_->setShortcut(QKeySequence::SaveAs);
    close_ui_action_ = file_menu_->addAction(tr("Close UI"), this, &MainWindow::closeDocument);
    recover_autosave_action_ = file_menu_->addAction(tr("Recover Autosave"), this, &MainWindow::recoverAutoSavedDocument);
    file_menu_->addSeparator();
    export_action_ = file_menu_->addAction(tr("Export All UI Bundles"), this, &MainWindow::exportDocument);
    change_diff_action_ = file_menu_->addAction(tr("Compare Document Changes"), this, &MainWindow::showDocumentChangeDiff);
    file_menu_->addSeparator();
    file_menu_->addAction(tr("Exit"), this, &QWidget::close);

    undo_action_ = edit_menu_->addAction(tr("Undo"), [this]() {
        handleDocumentResult(context_.commandModule().undo(), tr("Undo Failed"));
    });
    undo_action_->setShortcut(QKeySequence::Undo);
    redo_action_ = edit_menu_->addAction(tr("Redo"), [this]() {
        handleDocumentResult(context_.commandModule().redo(), tr("Redo Failed"));
    });
    redo_action_->setShortcut(QKeySequence::Redo);
    repeat_action_ = edit_menu_->addAction(tr("Repeat Last Step"), [this]() {
        handleDocumentResult(context_.commandModule().repeatLast(), tr("Repeat Last Step Failed"));
    });
    repeat_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    edit_menu_->addSeparator();
    cut_action_ = edit_menu_->addAction(tr("Cut"), this, &MainWindow::cutSelectedNode);
    cut_action_->setShortcut(QKeySequence::Cut);
    copy_action_ = edit_menu_->addAction(tr("Copy"), this, &MainWindow::copySelectedNode);
    copy_action_->setShortcut(QKeySequence::Copy);
    paste_action_ = edit_menu_->addAction(tr("Paste"), this, &MainWindow::pasteNode);
    paste_action_->setShortcut(QKeySequence::Paste);
    select_all_action_ = edit_menu_->addAction(tr("Select All"), this, &MainWindow::selectAllNodes);
    select_all_action_->setShortcut(QKeySequence::SelectAll);
    edit_menu_->addSeparator();
    batch_rename_action_ = edit_menu_->addAction(tr("Batch Rename"), this, &MainWindow::batchRenameSelectedNodes);
    find_replace_names_action_ = edit_menu_->addAction(tr("Find/Replace Node Names"), this, &MainWindow::findReplaceNodeNames);
    favorite_properties_action_ = edit_menu_->addAction(tr("Favorite Properties"), this, &MainWindow::configureFavoriteProperties);
    preferences_action_ = edit_menu_->addAction(tr("Preferences"), this, &MainWindow::editEditorPreferences);

    add_node_action_ = node_menu_->addAction(tr("Add Child Node"), this, &MainWindow::addChildNode);
    rename_node_action_ = node_menu_->addAction(tr("Rename"), this, &MainWindow::renameSelectedNode);
    toggle_lock_action_ = node_menu_->addAction(tr("Lock"), this, &MainWindow::toggleSelectedNodeLock);
    toggle_visibility_action_ = node_menu_->addAction(tr("Hide"), this, &MainWindow::toggleSelectedNodeVisibility);
    delete_action_ = node_menu_->addAction(tr("Delete"), this, &MainWindow::deleteSelectedNode);
    delete_action_->setShortcut(QKeySequence::Delete);
    node_menu_->addSeparator();
    group_action_ = node_menu_->addAction(tr("Group"), this, &MainWindow::groupSelectedNodes);
    group_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));
    ungroup_action_ = node_menu_->addAction(tr("Ungroup"), this, &MainWindow::ungroupSelectedNode);
    ungroup_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));
    reset_defaults_action_ = node_menu_->addAction(tr("Reset Selected to Defaults"), this, &MainWindow::resetSelectedNodeToDefaults);
    node_menu_->addSeparator();
    script_binding_action_ = node_menu_->addAction(tr("Script Binding Placeholder"), this, &MainWindow::editScriptBindingPlaceholder);
    runtime_data_action_ = node_menu_->addAction(tr("Runtime Data Injection"), this, &MainWindow::editRuntimeDataInjection);

    center_node_action_ = arrange_menu_->addAction(tr("Center In Parent"), [this]() {
        alignSelectedNodes("parentCenter");
    });
    arrange_menu_->addSeparator();
    align_menu_ = arrange_menu_->addMenu(tr("Align"));
    align_left_action_ = align_menu_->addAction(tr("Left"), [this]() {
        alignSelectedNodes("left");
    });
    align_right_action_ = align_menu_->addAction(tr("Right"), [this]() {
        alignSelectedNodes("right");
    });
    align_top_action_ = align_menu_->addAction(tr("Top"), [this]() {
        alignSelectedNodes("top");
    });
    align_bottom_action_ = align_menu_->addAction(tr("Bottom"), [this]() {
        alignSelectedNodes("bottom");
    });
    align_horizontal_center_action_ = align_menu_->addAction(tr("Horizontal Center"), [this]() {
        alignSelectedNodes("horizontalCenter");
    });
    align_vertical_center_action_ = align_menu_->addAction(tr("Vertical Center"), [this]() {
        alignSelectedNodes("verticalCenter");
    });
    align_menu_->addSeparator();
    distribute_horizontal_action_ = align_menu_->addAction(tr("Distribute Horizontally"), [this]() {
        alignSelectedNodes("horizontalDistribute");
    });
    distribute_vertical_action_ = align_menu_->addAction(tr("Distribute Vertically"), [this]() {
        alignSelectedNodes("verticalDistribute");
    });
    align_menu_->addSeparator();
    parent_align_left_action_ = align_menu_->addAction(tr("Parent Left"), [this]() {
        alignSelectedNodes("parentLeft");
    });
    parent_align_right_action_ = align_menu_->addAction(tr("Parent Right"), [this]() {
        alignSelectedNodes("parentRight");
    });
    parent_align_top_action_ = align_menu_->addAction(tr("Parent Top"), [this]() {
        alignSelectedNodes("parentTop");
    });
    parent_align_bottom_action_ = align_menu_->addAction(tr("Parent Bottom"), [this]() {
        alignSelectedNodes("parentBottom");
    });
    parent_align_horizontal_center_action_ = align_menu_->addAction(tr("Parent Horizontal Center"), [this]() {
        alignSelectedNodes("parentHorizontalCenter");
    });
    parent_align_vertical_center_action_ = align_menu_->addAction(tr("Parent Vertical Center"), [this]() {
        alignSelectedNodes("parentVerticalCenter");
    });

    design_resolution_action_ = view_menu_->addAction(tr("Design Resolution"), this, &MainWindow::setDesignResolution);
    switch_orientation_action_ = view_menu_->addAction(tr("Switch Orientation"), this, &MainWindow::switchOrientation);
    view_menu_->addSeparator();
    static_preview_action_ = view_menu_->addAction(tr("Static Preview"), this, &MainWindow::showStaticPreview);
    quick_preview_action_ = view_menu_->addAction(tr("Quick Run Preview"), this, &MainWindow::showRuntimePreview);
    quick_preview_action_->setShortcut(QKeySequence(Qt::Key_F5));
    runtime_preview_resolution_menu_ = view_menu_->addMenu(tr("Runtime Preview Resolution"));
    runtime_preview_resolution_group_ = new QActionGroup(this);
    runtime_preview_resolution_group_->setExclusive(true);
    runtime_preview_resolution_document_action_ =
        runtime_preview_resolution_menu_->addAction(tr("Use Document Design Size"));
    runtime_preview_resolution_document_action_->setCheckable(true);
    runtime_preview_resolution_group_->addAction(runtime_preview_resolution_document_action_);
    connect(
        runtime_preview_resolution_document_action_,
        &QAction::triggered,
        this,
        &MainWindow::selectRuntimePreviewResolutionDocumentDesign);
    runtime_preview_resolution_menu_->addSeparator();

    auto addRuntimePreviewPresetAction = [this](const QString &presetId, int width, int height) {
        QAction *action = runtime_preview_resolution_menu_->addAction(tr("%1 x %2").arg(width).arg(height));
        action->setCheckable(true);
        action->setProperty("runtimePreviewPreset", true);
        action->setProperty("runtimePreviewPresetId", presetId);
        action->setProperty("runtimePreviewWidth", width);
        action->setProperty("runtimePreviewHeight", height);
        runtime_preview_resolution_group_->addAction(action);
        connect(action, &QAction::triggered, this, [this, width, height, presetId]() {
            selectRuntimePreviewResolutionPreset(QSize(width, height), presetId);
        });
    };

    addRuntimePreviewPresetAction(QStringLiteral("1280x720"), 1280, 720);
    addRuntimePreviewPresetAction(QStringLiteral("1920x1080"), 1920, 1080);
    addRuntimePreviewPresetAction(QStringLiteral("750x1334"), 750, 1334);
    addRuntimePreviewPresetAction(QStringLiteral("1080x1920"), 1080, 1920);
    addRuntimePreviewPresetAction(QStringLiteral("1536x2048"), 1536, 2048);
    addRuntimePreviewPresetAction(QStringLiteral("2048x1536"), 2048, 1536);
    runtime_preview_resolution_menu_->addSeparator();
    runtime_preview_resolution_custom_action_ = runtime_preview_resolution_menu_->addAction(tr("Custom..."));
    runtime_preview_resolution_custom_action_->setCheckable(true);
    runtime_preview_resolution_group_->addAction(runtime_preview_resolution_custom_action_);
    connect(
        runtime_preview_resolution_custom_action_,
        &QAction::triggered,
        this,
        &MainWindow::selectRuntimePreviewResolutionCustom);
    loadRuntimePreviewResolutionSettings();
    refreshRuntimePreviewResolutionActions();
    view_menu_->addSeparator();
    rulers_action_ = view_menu_->addAction(tr("Rulers"), [this](bool checked) {
        canvas_view_->setRulersVisible(checked);
    });
    rulers_action_->setCheckable(true);
    reference_lines_action_ = view_menu_->addAction(tr("Reference Lines"), [this](bool checked) {
        canvas_view_->setReferenceLinesVisible(checked);
    });
    reference_lines_action_->setCheckable(true);
    parent_links_action_ = view_menu_->addAction(tr("Parent Links"), [this](bool checked) {
        canvas_view_->setParentLinksVisible(checked);
    });
    parent_links_action_->setCheckable(true);
    node_labels_action_ = view_menu_->addAction(tr("Node Labels"), [this](bool checked) {
        canvas_view_->setNodeLabelsVisible(checked);
    });
    node_labels_action_->setCheckable(true);
    safe_area_preview_action_ = view_menu_->addAction(tr("Safe Area Preview"), [this](bool checked) {
        canvas_view_->setSafeAreaPreviewEnabled(checked);
    });
    safe_area_preview_action_->setCheckable(true);
    view_menu_->addSeparator();

    auto *fitModeGroup = new QActionGroup(this);
    fitModeGroup->setExclusive(true);
    fit_free_action_ = view_menu_->addAction(tr("Free Zoom"), [this]() {
        canvas_view_->setFitMode(CanvasView::FitMode::Free);
    });
    fit_window_action_ = view_menu_->addAction(tr("Fit Window"), [this]() {
        canvas_view_->setFitMode(CanvasView::FitMode::FitWindow);
    });
    fit_width_action_ = view_menu_->addAction(tr("Fit Width"), [this]() {
        canvas_view_->setFitMode(CanvasView::FitMode::FitWidth);
    });
    fit_height_action_ = view_menu_->addAction(tr("Fit Height"), [this]() {
        canvas_view_->setFitMode(CanvasView::FitMode::FitHeight);
    });
    for (QAction *action : {fit_free_action_, fit_window_action_, fit_width_action_, fit_height_action_}) {
        action->setCheckable(true);
        fitModeGroup->addAction(action);
    }
    fit_free_action_->setChecked(true);

    apply_resource_action_ = resources_menu_->addAction(tr("Apply Selected Resource"), this, &MainWindow::applySelectedResourceToSelectedNode);
    apply_recent_resource_action_ = resources_menu_->addAction(tr("Apply Current Recent Resource"), this, &MainWindow::applyCurrentRecentResourceToSelectedNode);
    resources_menu_->addSeparator();
    locate_resource_action_ = resources_menu_->addAction(tr("Locate References"), this, &MainWindow::locateSelectedResourceReferences);
    check_unused_resources_action_ = resources_menu_->addAction(tr("Check Unused Resources"), this, &MainWindow::checkUnusedResources);
    repair_resources_action_ = resources_menu_->addAction(tr("Repair Missing Resources"), this, &MainWindow::repairMissingResources);
    toggle_resource_lock_action_ = resources_menu_->addAction(tr("Toggle Resource Lock"), this, &MainWindow::toggleSelectedResourceLock);

    release_check_action_ = tools_menu_->addAction(tr("Release Check"), this, &MainWindow::runReleaseCheck);
    resource_spec_check_action_ = tools_menu_->addAction(tr("Resource Spec Check"), this, &MainWindow::runResourceSpecCheck);
    build_script_action_ = tools_menu_->addAction(tr("Build Script Entry"), this, &MainWindow::openBuildScriptEntry);
    package_action_ = tools_menu_->addAction(tr("Package Entry"), this, &MainWindow::createPackageEntry);
    tools_menu_->addSeparator();
    team_shared_template_action_ = tools_menu_->addAction(tr("Export Team Shared Template"), this, &MainWindow::exportTeamSharedTemplate);
    tools_menu_->addSeparator();

    QMenu *placeholderMenu = tools_menu_->addMenu(tr("Experimental / Placeholder"));
    import_csb_action_ = placeholderMenu->addAction(tr("Import CSB"), this, &MainWindow::importCsbFile);
    migrate_cocostudio_action_ = placeholderMenu->addAction(tr("Migrate Cocostudio Project"), this, &MainWindow::migrateCocostudioProject);
    convert_legacy_data_action_ = placeholderMenu->addAction(tr("Convert Legacy Data"), this, &MainWindow::convertLegacyData);
    placeholderMenu->addSeparator();
    register_custom_control_action_ = placeholderMenu->addAction(tr("Register Custom Control"), this, &MainWindow::registerCustomControlType);
    manage_plugins_action_ = placeholderMenu->addAction(tr("Manage Plugins"), this, &MainWindow::managePlugins);
    create_custom_exporter_action_ = placeholderMenu->addAction(tr("Create Custom Exporter"), this, &MainWindow::createCustomExporter);
    add_custom_panel_action_ = placeholderMenu->addAction(tr("Add Custom Panel"), this, &MainWindow::addCustomPanelExtension);

    reset_workspace_action_ = window_menu_->addAction(tr("Reset Workspace"), this, &MainWindow::resetWorkspaceLayout);
    window_menu_->addSeparator();

    help_menu_->addAction(tr("About"), [this]() {
        showPlaceholderMessage("CocosEditor skeleton is running. Core editor features come next.");
    });

    connect(toggle_favorite_project_action_, &QAction::triggered, this, &MainWindow::toggleCurrentProjectFavorite);
    refreshRecentProjectsMenu();
    refreshFavoriteProjectsMenu();

    describeAction(new_project_action_, tr("Create a new CocosEditor project."));
    describeAction(open_project_action_, tr("Open an existing CocosEditor project."));
    describeAction(new_ui_action_, tr("Create a new UI document in the open project."));
    describeAction(open_ui_action_, tr("Open a UI document from the open project."));
    describeAction(save_action_, tr("Save the current UI document."));
    describeAction(export_action_, tr("Export all UI JSON files under uiRoot plus referenced resources as a cocos2d-x bundle."));
    describeAction(add_node_action_, tr("Add a child node under the selected node, or under the root when nothing is selected."));
    describeAction(rename_node_action_, tr("Rename the selected node."));
    describeAction(toggle_lock_action_, tr("Toggle whether the selected node can be hit or moved on the canvas."));
    describeAction(toggle_visibility_action_, tr("Toggle the selected node visibility."));
    describeAction(delete_action_, tr("Delete the selected non-root node."));
    describeAction(
        quick_preview_action_,
        tr("Run the current UI document in the cocos2d-x runtime preview executable using the selected runtime preview resolution."));
    describeAction(apply_resource_action_, tr("Apply the selected resource to the selected node."));
    describeAction(apply_recent_resource_action_, tr("Apply the currently selected recent resource to the selected node."));
    describeAction(locate_resource_action_, tr("Select nodes that reference the current resource."));
    describeAction(check_unused_resources_action_, tr("Scan the resource root for assets not referenced by the current document."));
    describeAction(repair_resources_action_, tr("Try to repair missing resource references by matching filenames under the resource root."));
    describeAction(toggle_resource_lock_action_, tr("Create or remove a .lock marker beside the selected resource."));
    describeAction(team_shared_template_action_, tr("Export the selected node as a team shared template."));
    describeAction(import_csb_action_, tr("Experimental placeholder for CSB import."));
    describeAction(migrate_cocostudio_action_, tr("Experimental placeholder for Cocostudio migration."));
    describeAction(convert_legacy_data_action_, tr("Experimental placeholder for legacy data conversion."));
    describeAction(register_custom_control_action_, tr("Experimental placeholder for custom control registration."));
    describeAction(manage_plugins_action_, tr("Experimental placeholder for plugin manifest management."));
    describeAction(create_custom_exporter_action_, tr("Experimental placeholder for custom exporter configuration."));
    describeAction(add_custom_panel_action_, tr("Experimental placeholder for custom panel extension."));
    describeAction(reset_workspace_action_, tr("Restore the default editor panel layout."));
}

bool MainWindow::isPathInsideDirectory(const QString &filePath, const QString &directoryPath) const
{
    const QString absoluteFilePath = QFileInfo(filePath).absoluteFilePath();
    const QDir directory(directoryPath);
    const QString relativePath = directory.relativeFilePath(absoluteFilePath);
    return !relativePath.startsWith("../") && relativePath != "..";
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    stopRuntimePreviewProcess();
    saveWorkspaceLayout();
    QMainWindow::closeEvent(event);
}


