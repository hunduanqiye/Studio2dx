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
    src/ui/main_window.h
    src/ui/main_window.cpp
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
