#pragma once

#include <QMainWindow>
#include <QJsonObject>
#include <QString>

class QAction;
class QDockWidget;
class QFileSystemModel;
class QFormLayout;
class QLineEdit;
class QPushButton;
class QLabel;
class QMenu;
class QSortFilterProxyModel;
class QTimer;
class QTreeView;
class QTreeWidget;
class QTreeWidgetItem;
struct DocumentOperationResult;
struct ProjectOperationResult;

class ApplicationContext;
class CanvasView;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(ApplicationContext &context, QWidget *parent = nullptr);

private:
    void createDocument();
    void openDocument();
    void saveDocument();
    void saveDocumentAs();
    void closeDocument();
    void exportDocument();
    void createProject();
    void openProject();
    void openRecentProject(const QString &projectRootPath);
    void editProjectSettings();
    void deleteSelectedNode();
    void copySelectedNode();
    void pasteNode();
    void selectAllNodes();
    void setDesignResolution();
    void switchOrientation();
    void setupWindow();
    void setupMenus();
    void setupStatusBar();
    void setupCentralCanvas();
    void setupOutputDock();
    void setupHierarchyDock();
    void setupInspectorDock();
    void setupResourceDock();
    void setupAutoSave();
    void initializeFutureWorkspaceHooks();
    void refreshUiState();
    bool isPathInsideDirectory(const QString &filePath, const QString &directoryPath) const;
    void populateHierarchyTree();
    void populateHierarchyTreeItem(QTreeWidgetItem *parentItem, const struct NodeModel &node);
    void applyHierarchyFilter();
    bool applyHierarchyFilterToItem(QTreeWidgetItem *item, const QString &filterText);
    void syncHierarchySelection();
    void updateInspectorPanel();
    void updateModuleSummary();
    void updateResourcePanel();
    void updateResourcePreview();
    void applySelectedResourceToSelectedNode();
    void repairMissingResources();
    void autoSaveDocument();
    void moveHierarchyNode(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex);
    void alignSelectedNodes(const QString &mode);
    void updateWindowTitle();
    void onHierarchySelectionChanged();
    void handleDocumentResult(const DocumentOperationResult &result, const QString &failureTitle);
    void handleProjectResult(const ProjectOperationResult &result, const QString &failureTitle);
    void addRecentProjectPath(const QString &projectRootPath);
    void refreshRecentProjectsMenu();
    void showPlaceholderMessage(const QString &message);

    ApplicationContext &context_;
    CanvasView *canvas_view_ = nullptr;
    QLabel *module_summary_label_ = nullptr;
    QDockWidget *hierarchy_dock_ = nullptr;
    QDockWidget *inspector_dock_ = nullptr;
    QDockWidget *resource_dock_ = nullptr;
    QDockWidget *output_dock_ = nullptr;
    QTreeWidget *hierarchy_tree_ = nullptr;
    QLineEdit *hierarchy_search_edit_ = nullptr;
    QTreeView *resource_tree_ = nullptr;
    QLabel *resource_preview_label_ = nullptr;
    QFileSystemModel *resource_model_ = nullptr;
    QSortFilterProxyModel *resource_filter_model_ = nullptr;
    QLineEdit *resource_search_edit_ = nullptr;
    QTimer *auto_save_timer_ = nullptr;
    QPushButton *apply_resource_button_ = nullptr;
    QPushButton *repair_resources_button_ = nullptr;
    QWidget *inspector_content_ = nullptr;
    QFormLayout *inspector_form_layout_ = nullptr;
    QPushButton *add_node_button_ = nullptr;
    QPushButton *rename_node_button_ = nullptr;
    QPushButton *toggle_visibility_button_ = nullptr;
    QPushButton *delete_node_button_ = nullptr;
    QMenu *file_menu_ = nullptr;
    QMenu *edit_menu_ = nullptr;
    QMenu *view_menu_ = nullptr;
    QMenu *help_menu_ = nullptr;
    QMenu *align_menu_ = nullptr;
    QMenu *recent_projects_menu_ = nullptr;
    QAction *new_project_action_ = nullptr;
    QAction *open_project_action_ = nullptr;
    QAction *project_settings_action_ = nullptr;
    QAction *new_ui_action_ = nullptr;
    QAction *open_ui_action_ = nullptr;
    QAction *save_action_ = nullptr;
    QAction *save_as_action_ = nullptr;
    QAction *close_ui_action_ = nullptr;
    QAction *export_action_ = nullptr;
    QAction *undo_action_ = nullptr;
    QAction *redo_action_ = nullptr;
    QAction *copy_action_ = nullptr;
    QAction *paste_action_ = nullptr;
    QAction *delete_action_ = nullptr;
    QAction *select_all_action_ = nullptr;
    QAction *center_node_action_ = nullptr;
    QAction *fit_free_action_ = nullptr;
    QAction *fit_window_action_ = nullptr;
    QAction *fit_width_action_ = nullptr;
    QAction *fit_height_action_ = nullptr;
    QAction *switch_orientation_action_ = nullptr;
    QAction *align_left_action_ = nullptr;
    QAction *align_right_action_ = nullptr;
    QAction *align_top_action_ = nullptr;
    QAction *align_bottom_action_ = nullptr;
    QAction *align_horizontal_center_action_ = nullptr;
    QAction *align_vertical_center_action_ = nullptr;
    QAction *distribute_horizontal_action_ = nullptr;
    QAction *distribute_vertical_action_ = nullptr;
    QAction *parent_align_left_action_ = nullptr;
    QAction *parent_align_right_action_ = nullptr;
    QAction *parent_align_top_action_ = nullptr;
    QAction *parent_align_bottom_action_ = nullptr;
    QAction *parent_align_horizontal_center_action_ = nullptr;
    QAction *parent_align_vertical_center_action_ = nullptr;
    QJsonObject copied_node_;
    bool has_copied_node_ = false;
};
