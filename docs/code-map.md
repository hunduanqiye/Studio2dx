# Code Map

Use this file first to locate implementation context. Read the relevant headers before opening large `.cpp` files.

## Application Shell

- `src/main.cpp`: application entry point.
- `src/app/application_context.*`: shared application wiring and module ownership.
- `src/ui/main_window.*`: main Qt window, menus, dock coordination, and editor-level UI coordination.
- `src/ui/animation_panel.*`: animation dock widget surface (clip metadata, timeline controls, playback widgets).
- `src/ui/component_panel.*`: component/prefab dock widget surface.
- `src/ui/history_panel.*`: undo/redo history dock widget surface.
- `src/ui/hierarchy_panel.*`: hierarchy tree widget and selection signal surface.
- `src/ui/inspector_panel.*`: inspector scroll/container widget surface.
- `src/ui/output_panel.*`: output dock widget surface and output text controls.
- `src/ui/resource_panel.*`: resource browser widget surface, preview area, and user-facing resource controls.
- `src/ui/editor_widget_helpers.h`: small reusable Qt widget helpers for editor UI construction.
- `src/ui/resource_panel_helpers.h`: resource panel path, icon, preview, and metadata helpers.
- `src/ui/dnd_constants.h`: shared drag-and-drop MIME keys/constants.
- `src/ui/atlas_frame_dnd.h`: atlas frame drag payload parse/build helpers.

### UI Refactor Status

- The staged `MainWindow` split has been completed; no separate plan document is maintained now.
- `MainWindow` keeps shell-level coordination (menus, docks, toolbar, status bar, cross-panel wiring).
- Domain surfaces are already split into dedicated files:
- Animation UI: `src/ui/animation_panel.*`, `src/ui/animation_editor_controller.*`
- Component/prefab UI: `src/ui/component_panel.*`
- History/output UI: `src/ui/history_panel.*`, `src/ui/output_panel.*`
- Resource UI and helpers: `src/ui/resource_panel.*`, `src/ui/resource_panel_helpers.h`
- Inspector UI and property builders: `src/ui/inspector_panel.*`, `src/ui/inspector_property_builders.*`, `src/ui/main_window_inspector_*.cpp`
- Runtime preview flow: `src/ui/runtime_preview_controller.*`

### MainWindow File Index

- Project/workspace lifecycle:
- `src/ui/main_window_lifecycle.cpp`
- `src/ui/main_window_workspace.cpp`
- `src/ui/main_window_project_open.cpp`
- `src/ui/main_window_project_recent.cpp`
- `src/ui/main_window_project_settings.cpp`
- `src/ui/main_window_project_extensions.cpp`
- `src/ui/main_window_preferences.cpp`
- Document I/O and export:
- `src/ui/main_window_document_io.cpp`
- `src/ui/main_window_document_export.cpp`
- Node/selection/view operations:
- `src/ui/main_window_node_ops.cpp`
- `src/ui/main_window_selection.cpp`
- `src/ui/main_window_view_ops.cpp`
- `src/ui/main_window_arrange.cpp`
- Canvas/hierarchy/output/history shell wiring:
- `src/ui/main_window_canvas_setup.cpp`
- `src/ui/main_window_hierarchy_dock.cpp`
- `src/ui/main_window_hierarchy_tree.cpp`
- `src/ui/main_window_output_history.cpp`
- `src/ui/main_window_output_summary.cpp`
- `src/ui/main_window_history.cpp`
- Resource flow:
- `src/ui/main_window_resource_core.cpp`
- `src/ui/main_window_resource_view.cpp`
- `src/ui/main_window_resource_dock.cpp`
- `src/ui/main_window_resource_recent.cpp`
- `src/ui/main_window_resource_apply.cpp`
- `src/ui/main_window_resource_tools.cpp`
- Animation flow:
- `src/ui/main_window_animation.cpp`
- `src/ui/main_window_animation_edits.cpp`
- `src/ui/main_window_animation_playback.cpp`
- `src/ui/main_window_animation_panel_state.cpp`
- Inspector flow:
- `src/ui/main_window_inspector.cpp`
- `src/ui/main_window_inspector_dock.cpp`
- `src/ui/main_window_inspector_core_rows.cpp`
- `src/ui/main_window_inspector_custom_data.cpp`
- `src/ui/main_window_inspector_favorites.cpp`
- `src/ui/main_window_inspector_multi_select.cpp`
- `src/ui/main_window_inspector_abnormal.cpp`
- `src/ui/main_window_inspector_sprite_image_view.cpp`
- `src/ui/main_window_inspector_button.cpp`
- `src/ui/main_window_inspector_label.cpp`
- `src/ui/main_window_inspector_layout.cpp`
- `src/ui/main_window_inspector_scroll_view.cpp`
- `src/ui/main_window_inspector_list_view.cpp`
- `src/ui/main_window_inspector_page_view.cpp`
- `src/ui/main_window_inspector_loading_bar.cpp`
- `src/ui/main_window_inspector_slider.cpp`
- `src/ui/main_window_inspector_checkbox.cpp`
- `src/ui/main_window_inspector_text_field.cpp`
- `src/ui/main_window_inspector_rich_text.cpp`
- `src/ui/main_window_inspector_particle_system.cpp`
- Runtime/diagnostics/menu/chrome:
- `src/ui/main_window_runtime_preview.cpp`
- `src/ui/main_window_diagnostics.cpp`
- `src/ui/main_window_menu.cpp`
- `src/ui/main_window_tools_ops.cpp`
- `src/ui/main_window_feedback.cpp`
- `src/ui/main_window_ui_state.cpp`
- `src/ui/main_window_chrome.cpp`

## Project Module

- `src/modules/project/project_config.h`: project config data shape.
- `src/modules/project/project_state.h`: current project state.
- `src/modules/project/project_config_store.*`: project config read/write and path validation.
- `src/modules/project/project_module.*`: project lifecycle operations.
- `src/modules/project/project_operation_result.h`: project operation result type.

Relevant docs:

- `docs/project-format.md`
- `requirements.md` for project-management scope

## Document Module

- `src/modules/document/node_model.h`: editor node data model.
- `src/modules/document/selection_state.h`: shared selection state.
- `src/modules/document/document_state.h`: current document state, including top-level animation timeline data.
- `src/modules/document/document_module.*`: document operations and state changes.
- `src/modules/document/document_storage.*`: editor JSON load/save for UI/scene documents.
- `src/modules/document/document_node_factory.*`: first-wave node defaults and creation helpers.
- `src/modules/document/document_tree_builder.*`: document tree construction helpers.
- `src/modules/document/document_operation_result.h`: document operation result type.

Relevant docs:

- `docs/json-schema.md`
- `docs/control-spec.md`
- `docs/interaction-spec.md` for selection and mutation behavior

## Command Module

- `src/modules/command/command_module.*`: undoable document mutations and command history.

Relevant docs:

- `docs/interaction-spec.md`
- `docs/architecture.md`

## Canvas Module

- `src/modules/canvas/canvas_view.*`: canvas rendering, hit testing, selection display, drag/move behavior, and visual editing.

Relevant docs:

- `docs/interaction-spec.md`
- `docs/control-spec.md`
- `docs/architecture.md`

## Runtime Bridge

- `runtime/cocos2d-x/CocosUIJsonLoader.*`: cocos2d-x runtime loader for exported UI/scene JSON.
- `runtime/preview/main.cpp`: standalone runtime preview host process (`CocosRuntimePreview`) that launches cocos2d-x and calls `loadFromJson(path)`.
- `third_party/cocos2d-x/`: third-party cocos2d-x engine source (git submodule), used by the runtime preview target.

Relevant docs:

- `docs/runtime-contract.md`
- `docs/json-schema.md`

## Large File Guidance

Open large implementation files only after narrowing the task:

- `src/ui/main_window.cpp`
- `src/modules/command/command_module.cpp`
- `src/modules/document/document_module.cpp`
- `src/modules/canvas/canvas_view.cpp`

Prefer targeted searches for function names, signal/slot names, control type names, or JSON field names before reading these files in full.
