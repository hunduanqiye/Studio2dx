cmake_minimum_required(VERSION 3.21)

project(CocosEditor VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

qt_standard_project_setup()

qt_add_executable(CocosEditor
    WIN32
    src/main.cpp
    src/app/application_context.h
    src/app/application_context.cpp
    src/modules/project/project_config.h
    src/modules/project/project_config_store.h
    src/modules/project/project_config_store.cpp
    src/modules/project/project_operation_result.h
    src/modules/project/project_state.h
    src/modules/project/project_module.h
    src/modules/project/project_module.cpp
    src/modules/document/document_state.h
    src/modules/document/document_operation_result.h
    src/modules/document/document_node_factory.h
    src/modules/document/document_node_factory.cpp
    src/modules/document/node_model.h
    src/modules/document/selection_state.h
    src/modules/document/document_tree_builder.h
    src/modules/document/document_tree_builder.cpp
    src/modules/document/document_storage.h
    src/modules/document/document_storage.cpp
    src/modules/document/document_module.h
    src/modules/document/document_module.cpp
    src/modules/command/command_module.h
    src/modules/command/command_module.cpp
    src/modules/canvas/canvas_view.h
    src/modules/canvas/canvas_view.cpp
    src/ui/hierarchy_panel.h
    src/ui/hierarchy_panel.cpp
    src/ui/inspector_panel.h
    src/ui/inspector_panel.cpp
    src/ui/animation_panel.h
    src/ui/animation_panel.cpp
    src/ui/animation_editor_controller.h
    src/ui/animation_editor_controller.cpp
    src/ui/component_panel.h
    src/ui/component_panel.cpp
    src/ui/history_panel.h
    src/ui/history_panel.cpp
    src/ui/resource_panel.h
    src/ui/resource_panel.cpp
    src/ui/output_panel.h
    src/ui/output_panel.cpp
    src/ui/runtime_preview_controller.h
    src/ui/runtime_preview_controller.cpp
    src/ui/main_window.h
    src/ui/main_window_helpers.h
    src/ui/editor_widget_helpers.h
    src/ui/resource_panel_helpers.h
    src/ui/inspector_property_builders.h
    src/ui/inspector_property_builders.cpp
    src/ui/main_window.cpp
    src/ui/main_window_lifecycle.cpp
    src/ui/main_window_resource_recent.cpp
    src/ui/main_window_resource_dock.cpp
    src/ui/main_window_resource_apply.cpp
    src/ui/main_window_resource_core.cpp
    src/ui/main_window_resource_tools.cpp
    src/ui/main_window_resource_view.cpp
    src/ui/main_window_animation.cpp
    src/ui/main_window_animation_edits.cpp
    src/ui/main_window_animation_panel_state.cpp
    src/ui/main_window_animation_playback.cpp
    src/ui/main_window_component.cpp
    src/ui/main_window_workspace.cpp
    src/ui/main_window_project_open.cpp
    src/ui/main_window_project_settings.cpp
    src/ui/main_window_project_extensions.cpp
    src/ui/main_window_project_recent.cpp
    src/ui/main_window_preferences.cpp
    src/ui/main_window_tools_ops.cpp
    src/ui/main_window_document_export.cpp
    src/ui/main_window_document_io.cpp
    src/ui/main_window_node_ops.cpp
    src/ui/main_window_runtime_preview.cpp
    src/ui/main_window_view_ops.cpp
    src/ui/main_window_diagnostics.cpp
    src/ui/main_window_selection.cpp
    src/ui/main_window_hierarchy_dock.cpp
    src/ui/main_window_hierarchy_tree.cpp
    src/ui/main_window_ui_state.cpp
    src/ui/main_window_chrome.cpp
    src/ui/main_window_menu.cpp
    src/ui/main_window_canvas_setup.cpp
    src/ui/main_window_arrange.cpp
    src/ui/main_window_feedback.cpp
    src/ui/main_window_output_history.cpp
    src/ui/main_window_output_summary.cpp
    src/ui/main_window_history.cpp
    src/ui/main_window_inspector_dock.cpp
    src/ui/main_window_inspector_core_rows.cpp
    src/ui/main_window_inspector_custom_data.cpp
    src/ui/main_window_inspector_abnormal.cpp
    src/ui/main_window_inspector_button.cpp
    src/ui/main_window_inspector_checkbox.cpp
    src/ui/main_window_inspector_favorites.cpp
    src/ui/main_window_inspector_label.cpp
    src/ui/main_window_inspector_layout.cpp
    src/ui/main_window_inspector_list_view.cpp
    src/ui/main_window_inspector_loading_bar.cpp
    src/ui/main_window_inspector_multi_select.cpp
    src/ui/main_window_inspector_page_view.cpp
    src/ui/main_window_inspector_particle_system.cpp
    src/ui/main_window_inspector_rich_text.cpp
    src/ui/main_window_inspector_scroll_view.cpp
    src/ui/main_window_inspector_slider.cpp
    src/ui/main_window_inspector_sprite_image_view.cpp
    src/ui/main_window_inspector_text_field.cpp
    src/ui/main_window_inspector.cpp
)

option(
    COCOSEDITOR_ENABLE_RUNTIME_PREVIEW
    "Build standalone cocos2d-x runtime preview executable when cocos2d-x source is available."
    ON
)
set(
    COCOSEDITOR_COCOS2DX_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cocos2d-x"
    CACHE PATH
    "Path to cocos2d-x source tree used by runtime preview."
)

target_link_libraries(CocosEditor
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
)

target_include_directories(CocosEditor
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

set_target_properties(CocosEditor PROPERTIES
    OUTPUT_NAME "CocosEditor"
)

if (COCOSEDITOR_ENABLE_RUNTIME_PREVIEW)
    if (WIN32 AND NOT MSVC)
        message(STATUS "Runtime preview disabled: selected cocos2d-x source requires MSVC on Windows, current compiler is not MSVC.")
    elseif (EXISTS "${COCOSEDITOR_COCOS2DX_DIR}/CMakeLists.txt")
        add_subdirectory(
            "${COCOSEDITOR_COCOS2DX_DIR}"
            "${CMAKE_BINARY_DIR}/third_party/cocos2d-x"
            EXCLUDE_FROM_ALL
        )

        set(_cocos_target "")
        foreach (_candidate IN ITEMS cocos2d cocos2d::cocos2d libcocos2d)
            if (TARGET "${_candidate}")
                set(_cocos_target "${_candidate}")
                break()
            endif ()
        endforeach ()

        if (_cocos_target STREQUAL "")
            message(FATAL_ERROR "Unable to find a cocos2d-x library target after adding ${COCOSEDITOR_COCOS2DX_DIR}.")
        endif ()

        add_executable(CocosRuntimePreview
            runtime/preview/main.cpp
            runtime/cocos2d-x/CocosUIAnimationRuntime.h
            runtime/cocos2d-x/CocosUIAnimationRuntime.cpp
            runtime/cocos2d-x/CocosUIJsonLoader.h
            runtime/cocos2d-x/CocosUIJsonLoader.cpp
        )

        target_include_directories(CocosRuntimePreview
            PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR}
                ${COCOSEDITOR_COCOS2DX_DIR}/external
                ${COCOSEDITOR_COCOS2DX_DIR}/external/rapidjson/include
        )

        target_link_libraries(CocosRuntimePreview
            PRIVATE
                ${_cocos_target}
        )

        set_target_properties(CocosRuntimePreview PROPERTIES
            OUTPUT_NAME "CocosRuntimePreview"
        )
    else ()
        message(STATUS "Runtime preview disabled: cocos2d-x source tree not found at ${COCOSEDITOR_COCOS2DX_DIR}.")
    endif ()
endif ()

# Auto-deploy Qt runtime DLLs for local debugging on Windows.
if (WIN32)
    get_target_property(_qt_core_location Qt6::Core IMPORTED_LOCATION_DEBUG)
    if (NOT _qt_core_location)
        get_target_property(_qt_core_location Qt6::Core IMPORTED_LOCATION_RELEASE)
    endif ()

    if (_qt_core_location)
        get_filename_component(_qt_bin_dir "${_qt_core_location}" DIRECTORY)
        set(_windeployqt "${_qt_bin_dir}/windeployqt.exe")
        if (EXISTS "${_windeployqt}")
            add_custom_command(TARGET CocosEditor POST_BUILD
                COMMAND "${_windeployqt}" --no-translations --no-opengl-sw --$<IF:$<CONFIG:Debug>,debug,release> "$<TARGET_FILE:CocosEditor>"
                COMMENT "Deploying Qt runtime with windeployqt"
                VERBATIM
            )
        endif ()
    endif ()
endif ()
