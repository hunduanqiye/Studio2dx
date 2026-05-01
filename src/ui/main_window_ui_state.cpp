#include "ui/main_window.h"

#include <QComboBox>
#include <QDockWidget>
#include <QCheckBox>
#include <QMenu>
#include <QPushButton>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "ui/animation_panel.h"
#include "ui/component_panel.h"
#include "ui/hierarchy_panel.h"

void MainWindow::refreshUiState()
{
    const bool hasProject = context_.projectModule().hasOpenProject();
    const bool hasDocument = context_.documentModule().hasOpenDocument();
    const bool documentDirty = context_.documentModule().isDirty();
    const bool hasSelectedNode = context_.documentModule().selectedNode() != nullptr;
    const bool hasEditableSelectedNode =
        hasSelectedNode && context_.documentModule().selectedNode()->nodeId != "root";
    const bool hasResourceRoot = hasProject && context_.projectModule().resourceRootAvailable();
    const bool hasRecentResource =
        recent_resource_combo_ != nullptr &&
        recent_resource_combo_->currentIndex() > 0 &&
        !recent_resource_combo_->currentText().trimmed().isEmpty();
    project_settings_action_->setEnabled(hasProject);
    toggle_favorite_project_action_->setEnabled(hasProject);
    add_custom_panel_action_->setEnabled(hasProject);
    create_custom_exporter_action_->setEnabled(hasProject);
    manage_plugins_action_->setEnabled(hasProject);
    team_shared_template_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    change_diff_action_->setEnabled(hasDocument);
    register_custom_control_action_->setEnabled(hasProject);
    import_csb_action_->setEnabled(hasProject);
    migrate_cocostudio_action_->setEnabled(hasProject);
    convert_legacy_data_action_->setEnabled(hasProject);
    toggle_favorite_project_action_->setText(
        hasProject && isProjectFavorite(context_.projectModule().projectRootPath())
            ? tr("Remove Project from Favorites")
            : tr("Add Project to Favorites"));
    new_ui_action_->setEnabled(hasProject);
    open_ui_action_->setEnabled(hasProject);
    save_action_->setEnabled(hasProject && hasDocument && documentDirty);
    save_as_action_->setEnabled(hasProject && hasDocument);
    close_ui_action_->setEnabled(hasDocument);
    recover_autosave_action_->setEnabled(hasProject);
    export_action_->setEnabled(hasProject);
    undo_action_->setEnabled(hasDocument && context_.commandModule().canUndo());
    redo_action_->setEnabled(hasDocument && context_.commandModule().canRedo());
    repeat_action_->setEnabled(hasDocument && context_.commandModule().canUndo());
    cut_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    copy_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    paste_action_->setEnabled(hasDocument && has_copied_node_);
    add_node_action_->setEnabled(hasDocument);
    rename_node_action_->setEnabled(hasDocument && hasSelectedNode);
    toggle_lock_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    toggle_visibility_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    delete_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    group_action_->setEnabled(hasDocument && context_.documentModule().selection().selectedNodeIds.size() > 1);
    ungroup_action_->setEnabled(hasDocument && hasSelectedNode && !context_.documentModule().selectedNode()->children.isEmpty());
    batch_rename_action_->setEnabled(hasDocument && context_.documentModule().selection().selectedNodeIds.size() > 1);
    favorite_properties_action_->setEnabled(hasDocument);
    reset_defaults_action_->setEnabled(hasDocument && hasEditableSelectedNode);
    find_replace_names_action_->setEnabled(hasDocument);
    script_binding_action_->setEnabled(hasDocument && hasSelectedNode);
    runtime_data_action_->setEnabled(hasDocument && hasSelectedNode);
    select_all_action_->setEnabled(hasDocument);
    design_resolution_action_->setEnabled(hasDocument);
    switch_orientation_action_->setEnabled(hasDocument);
    static_preview_action_->setEnabled(hasDocument);
    quick_preview_action_->setEnabled(hasDocument && hasProject);
    rulers_action_->setEnabled(hasDocument);
    reference_lines_action_->setEnabled(hasDocument);
    parent_links_action_->setEnabled(hasDocument);
    node_labels_action_->setEnabled(hasDocument);
    safe_area_preview_action_->setEnabled(hasDocument);
    fit_free_action_->setEnabled(hasDocument);
    fit_window_action_->setEnabled(hasDocument);
    fit_width_action_->setEnabled(hasDocument);
    fit_height_action_->setEnabled(hasDocument);
    const bool canAlign = hasDocument && context_.documentModule().selection().selectedNodeIds.size() > 1;
    const bool canDistribute = hasDocument && context_.documentModule().selection().selectedNodeIds.size() > 2;
    const bool canParentAlign =
        hasDocument &&
        context_.documentModule().selectedNode() != nullptr &&
        context_.documentModule().selectedNode()->nodeId != "root";
    align_menu_->setEnabled(canAlign || canParentAlign);
    align_left_action_->setEnabled(canAlign);
    align_right_action_->setEnabled(canAlign);
    align_top_action_->setEnabled(canAlign);
    align_bottom_action_->setEnabled(canAlign);
    align_horizontal_center_action_->setEnabled(canAlign);
    align_vertical_center_action_->setEnabled(canAlign);
    distribute_horizontal_action_->setEnabled(canDistribute);
    distribute_vertical_action_->setEnabled(canDistribute);
    parent_align_left_action_->setEnabled(canParentAlign);
    parent_align_right_action_->setEnabled(canParentAlign);
    parent_align_top_action_->setEnabled(canParentAlign);
    parent_align_bottom_action_->setEnabled(canParentAlign);
    parent_align_horizontal_center_action_->setEnabled(canParentAlign);
    parent_align_vertical_center_action_->setEnabled(canParentAlign);
    center_node_action_->setEnabled(canParentAlign);
    hierarchy_dock_->setEnabled(hasDocument);
    inspector_dock_->setEnabled(hasDocument);
    history_dock_->setEnabled(hasDocument);
    animation_dock_->setEnabled(hasDocument);
    component_dock_->setEnabled(hasProject);
    resource_dock_->setEnabled(hasProject);
    apply_resource_action_->setEnabled(hasDocument && hasResourceRoot && hasSelectedNode);
    apply_recent_resource_action_->setEnabled(hasDocument && hasResourceRoot && hasSelectedNode && hasRecentResource);
    repair_resources_action_->setEnabled(hasDocument && hasResourceRoot);
    check_unused_resources_action_->setEnabled(hasDocument && hasResourceRoot);
    locate_resource_action_->setEnabled(hasDocument && hasResourceRoot);
    toggle_resource_lock_action_->setEnabled(hasResourceRoot);
    apply_resource_button_->setEnabled(apply_resource_action_->isEnabled());
    repair_resources_button_->setEnabled(repair_resources_action_->isEnabled());
    unused_resources_button_->setEnabled(check_unused_resources_action_->isEnabled());
    locate_resource_button_->setEnabled(locate_resource_action_->isEnabled());
    lock_resource_button_->setEnabled(toggle_resource_lock_action_->isEnabled());
    recent_resource_combo_->setEnabled(hasResourceRoot);
    hierarchy_panel_->selectedBranchOnlyCheck()->setEnabled(hasDocument);
    if (animation_panel_ != nullptr) {
        animation_panel_->addKeyframeButton()->setEnabled(hasDocument && context_.documentModule().selectedNode() != nullptr);
        animation_panel_->addEventButton()->setEnabled(hasDocument);
        animation_panel_->previewButton()->setEnabled(hasDocument);
    }
    if (component_panel_ != nullptr) {
        component_panel_->savePrefabButton()->setEnabled(hasDocument && context_.documentModule().selectedNode() != nullptr);
        component_panel_->saveTemplateButton()->setEnabled(hasProject);
        component_panel_->saveFragmentButton()->setEnabled(hasProject && hasDocument && context_.documentModule().selectedNode() != nullptr);
        component_panel_->insertButton()->setEnabled(hasProject && hasDocument);
        component_panel_->syncButton()->setEnabled(hasProject && hasDocument);
    }
    hierarchy_panel_->renameButton()->setEnabled(rename_node_action_->isEnabled());
    hierarchy_panel_->renameButton()->setIcon(style()->standardIcon(QStyle::SP_FileDialogDetailedView));
    hierarchy_panel_->renameButton()->setToolTip(rename_node_action_->text());
    hierarchy_panel_->toggleLockButton()->setEnabled(toggle_lock_action_->isEnabled());
    if (context_.documentModule().selectedNode() != nullptr) {
        const QString lockText = context_.documentModule().selectedNode()->locked ? tr("Unlock") : tr("Lock");
        const bool locked = context_.documentModule().selectedNode()->locked;
        hierarchy_panel_->toggleLockButton()->setIcon(style()->standardIcon(locked ? QStyle::SP_DialogApplyButton : QStyle::SP_MessageBoxWarning));
        hierarchy_panel_->toggleLockButton()->setToolTip(lockText);
        toggle_lock_action_->setText(lockText);
    }
    hierarchy_panel_->toggleVisibilityButton()->setEnabled(toggle_visibility_action_->isEnabled());
    if (context_.documentModule().selectedNode() != nullptr) {
        const QString visibilityText = context_.documentModule().selectedNode()->visible ? tr("Hide") : tr("Show");
        const bool visible = context_.documentModule().selectedNode()->visible;
        hierarchy_panel_->toggleVisibilityButton()->setIcon(style()->standardIcon(visible ? QStyle::SP_DesktopIcon : QStyle::SP_DialogCancelButton));
        hierarchy_panel_->toggleVisibilityButton()->setToolTip(visibilityText);
        toggle_visibility_action_->setText(visibilityText);
    }
    hierarchy_panel_->deleteButton()->setEnabled(delete_action_->isEnabled());
    hierarchy_panel_->deleteButton()->setIcon(style()->standardIcon(QStyle::SP_TrashIcon));
    hierarchy_panel_->deleteButton()->setToolTip(delete_action_->text());
    populateHierarchyTree();
    syncHierarchySelection();
    updateInspectorPanel();
    updateHistoryPanel();
    updateAnimationPanel();
    updateResourcePanel();
    refreshRecentResources();
    updateWindowTitle();
    updateModuleSummary();
    if (canvas_view_ != nullptr) {
        if (!hasDocument) {
            if (animation_playback_timer_ != nullptr) {
                animation_playback_timer_->stop();
            }
            animation_playback_running_ = false;
            animation_playback_paused_ = false;
            animation_playback_accumulated_ms_ = 0.0;
            canvas_view_->clearAnimationPreviewOverrides();
        }
        canvas_view_->setResourceRootPath(context_.projectModule().resourceRootPath());
        canvas_view_->refresh();
    }
    refreshAnimationPlaybackControls();
}

void MainWindow::scheduleUiRefresh()
{
    if (ui_refresh_scheduled_) {
        return;
    }

    ui_refresh_scheduled_ = true;
    QTimer::singleShot(0, this, [this]() {
        ui_refresh_scheduled_ = false;
        refreshUiState();
    });
}
