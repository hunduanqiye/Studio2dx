#pragma once

#include <QMainWindow>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QSize>
#include <QString>
#include <functional>

class QAction;
class QActionGroup;
class QCloseEvent;
class QDockWidget;
class QCheckBox;
class QFileSystemModel;
class QComboBox;
class QLineEdit;
class QListView;
class QListWidget;
class QPushButton;
class QLabel;
class QTextEdit;
class QMenu;
class QProcess;
class QSortFilterProxyModel;
class QSpinBox;
class QTimer;
class QTreeView;
class QTreeWidget;
class QTreeWidgetItem;
class QToolButton;
class QVBoxLayout;
struct DocumentOperationResult;
struct ProjectOperationResult;

class ApplicationContext;
class AnimationPanel;
class CanvasView;
class ComponentPanel;
class HistoryPanel;
class HierarchyPanel;
class InspectorPanel;
class OutputPanel;
class ResourcePanel;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(ApplicationContext &context, QWidget *parent = nullptr);

private:
    enum class RuntimePreviewResolutionMode
    {
        DocumentDesign,
        Preset,
        Custom
    };

    enum class ResourceRightViewMode
    {
        IconGrid,
        List
    };

    void createDocument();
    void openDocument();
    void saveDocument();
    void saveDocumentAs();
    void closeDocument();
    void recoverAutoSavedDocument();
    void exportDocument();
    void createProject();
    void openProject();
    void openRecentProject(const QString &projectRootPath);
    void openFavoriteProject(const QString &projectRootPath);
    void editProjectSettings();
    void toggleCurrentProjectFavorite();
    void editEditorPreferences();
    void applyEditorPreferences();
    void registerCustomControlType();
    void editScriptBindingPlaceholder();
    void editRuntimeDataInjection();
    void managePlugins();
    void createCustomExporter();
    void addCustomPanelExtension();
    void importCsbFile();
    void migrateCocostudioProject();
    void convertLegacyData();
    void openBuildScriptEntry();
    void createPackageEntry();
    void runReleaseCheck();
    void runResourceSpecCheck();
    void deleteSelectedNode();
    void cutSelectedNode();
    void copySelectedNode();
    void pasteNode();
    void groupSelectedNodes();
    void ungroupSelectedNode();
    void batchRenameSelectedNodes();
    void configureFavoriteProperties();
    void resetSelectedNodeToDefaults();
    void findReplaceNodeNames();
    void selectAllNodes();
    void addChildNode();
    void addChildNodeOfType(const QString &type, const QString &parentNodeId = QString());
    void populateCreateNodeMenu(QMenu *menu, const QString &parentNodeId);
    void renameSelectedNode();
    void toggleSelectedNodeLock();
    void toggleSelectedNodeVisibility();
    void setDesignResolution();
    void switchOrientation();
    void showStaticPreview();
    void showRuntimePreview();
    void selectRuntimePreviewResolutionDocumentDesign();
    void selectRuntimePreviewResolutionPreset(const QSize &size, const QString &presetId);
    void selectRuntimePreviewResolutionCustom();
    QSize runtimePreviewFrameSize() const;
    QString runtimePreviewResolutionLabel() const;
    void loadRuntimePreviewResolutionSettings();
    void saveRuntimePreviewResolutionSettings() const;
    void refreshRuntimePreviewResolutionActions();
    bool ensureRuntimePreviewProcessRunning(bool *startedNow, bool *restarted, QString *errorMessage);
    bool exportRuntimePreviewSnapshot(QString *errorMessage);
    bool signalRuntimePreviewReload(QString *errorMessage);
    bool prepareRuntimePreviewPaths(QString *errorMessage);
    void stopRuntimePreviewProcess();
    void setupWindow();
    void setupMenus();
    void setupMainToolBar();
    void setupStatusBar();
    void setupCentralCanvas();
    void setupOutputDock();
    void setupHistoryDock();
    void setupAnimationDock();
    void setupComponentDock();
    void setupHierarchyDock();
    void setupInspectorDock();
    bool populateInspectorForMultiSelection(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow);
    void appendInspectorFavoriteRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow);
    void appendInspectorCoreRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow);
    void appendInspectorCustomDataRow(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow);
    void appendInspectorAbnormalRow(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow);
    bool appendInspectorRichTextRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField);
    bool appendInspectorParticleSystemRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorTextFieldRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField);
    bool appendInspectorCheckBoxRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorSliderRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorLoadingBarRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
        const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorPageViewRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow);
    bool appendInspectorListViewRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow);
    bool appendInspectorScrollViewRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeSizeObjectEditorForField,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorLayoutRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorLabelRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField);
    bool appendInspectorButtonRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QLineEdit *(
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
        const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
        const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorSpriteOrImageViewRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QLineEdit *(
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
        const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField,
        const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    void setupResourceDock();
    void setupAutoSave();
    void initializeFutureWorkspaceHooks();
    void restoreWorkspaceLayout();
    void saveWorkspaceLayout() const;
    void applyDefaultWorkspaceLayout(bool showMessage);
    void resetWorkspaceLayout();
    void refreshUiState();
    void scheduleUiRefresh();
    bool isPathInsideDirectory(const QString &filePath, const QString &directoryPath) const;
    void populateHierarchyTree();
    void populateHierarchyTreeItem(QTreeWidgetItem *parentItem, const struct NodeModel &node);
    void applyHierarchyFilter();
    bool applyHierarchyFilterToItem(QTreeWidgetItem *item, const QString &filterText);
    void syncHierarchySelection();
    void updateInspectorPanel();
    void updateModuleSummary();
    void updateHistoryPanel();
    void updateAnimationPanel();
    void applyCurrentAnimationClip(const QJsonObject &clip);
    void addAnimationKeyframe();
    void addAnimationEvent();
    void previewAnimation();
    void playAnimationPlayback();
    void pauseAnimationPlayback();
    void stopAnimationPlayback();
    void advanceAnimationPlayback();
    bool hasAnimationTimelineItems(const QJsonObject &clip) const;
    void applyAnimationPreviewFrame(const QJsonObject &clip, int frame, bool showStatusMessage);
    void refreshAnimationPlaybackControls();
    void saveSelectedAsPrefab();
    void saveComponentTemplate();
    void saveNodeFragment();
    void insertPrefabTemplate();
    void syncPrefabInstances();
    void exportTeamSharedTemplate();
    void refreshComponentTemplates();
    void updateResourcePanel();
    void updateResourcePreview();
    void applyResourceRightViewMode(ResourceRightViewMode mode, bool persist);
    ResourceRightViewMode loadResourceRightViewMode() const;
    void saveResourceRightViewMode(ResourceRightViewMode mode) const;
    QString selectedProjectFilePath() const;
    bool isPathInsideResourceRoot(const QString &path) const;
    QString selectedResourceRelativePath(const QString &absolutePath) const;
    QSize resolveImagePixelSizeForResource(const QString &resourcePath) const;
    DocumentOperationResult applyResourceToNodeWithSpriteAutoSize(
        const QString &nodeId,
        const QString &resourcePath);
    DocumentOperationResult createSpriteNodeFromResource(
        const QString &parentNodeId,
        const QString &resourcePath,
        double x,
        double y);
    void applySelectedResourceToSelectedNode();
    void applyRecentResourceToSelectedNode(const QString &resourcePath);
    void addRecentResourcePath(const QString &resourcePath);
    void refreshRecentResources();
    void checkUnusedResources();
    void locateSelectedResourceReferences();
    void toggleSelectedResourceLock();
    void repairMissingResources();
    void showDocumentChangeDiff();
    void autoSaveDocument();
    void applyCurrentRecentResourceToSelectedNode();
    void moveHierarchyNode(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex);
    void alignSelectedNodes(const QString &mode);
    void updateWindowTitle();
    void onHierarchySelectionChanged();
    void handleDocumentResult(const DocumentOperationResult &result, const QString &failureTitle);
    void handleProjectResult(const ProjectOperationResult &result, const QString &failureTitle);
    void addRecentProjectPath(const QString &projectRootPath);
    void refreshRecentProjectsMenu();
    void refreshFavoriteProjectsMenu();
    bool isProjectFavorite(const QString &projectRootPath) const;
    void showPlaceholderMessage(const QString &message);
    void closeEvent(QCloseEvent *event) override;

    ApplicationContext &context_;
    CanvasView *canvas_view_ = nullptr;
    QDockWidget *hierarchy_dock_ = nullptr;
    QDockWidget *inspector_dock_ = nullptr;
    QDockWidget *resource_dock_ = nullptr;
    QDockWidget *output_dock_ = nullptr;
    QDockWidget *history_dock_ = nullptr;
    QDockWidget *animation_dock_ = nullptr;
    QDockWidget *component_dock_ = nullptr;
    AnimationPanel *animation_panel_ = nullptr;
    OutputPanel *output_panel_ = nullptr;
    ComponentPanel *component_panel_ = nullptr;
    HistoryPanel *history_panel_ = nullptr;
    HierarchyPanel *hierarchy_panel_ = nullptr;
    QTimer *animation_playback_timer_ = nullptr;
    bool animation_playback_running_ = false;
    bool animation_playback_paused_ = false;
    QElapsedTimer animation_playback_elapsed_timer_;
    double animation_playback_accumulated_ms_ = 0.0;
    ResourcePanel *resource_panel_ = nullptr;
    QTreeView *resource_directory_tree_ = nullptr;
    QListView *resource_list_ = nullptr;
    QLabel *resource_preview_label_ = nullptr;
    QLabel *resource_preview_info_label_ = nullptr;
    QComboBox *recent_resource_combo_ = nullptr;
    QFileSystemModel *resource_model_ = nullptr;
    QSortFilterProxyModel *resource_directory_filter_model_ = nullptr;
    QSortFilterProxyModel *resource_filter_model_ = nullptr;
    QLineEdit *resource_search_edit_ = nullptr;
    QToolButton *resource_view_icon_button_ = nullptr;
    QToolButton *resource_view_list_button_ = nullptr;
    QTimer *auto_save_timer_ = nullptr;
    QPushButton *apply_resource_button_ = nullptr;
    QPushButton *unused_resources_button_ = nullptr;
    QPushButton *locate_resource_button_ = nullptr;
    QPushButton *lock_resource_button_ = nullptr;
    QPushButton *repair_resources_button_ = nullptr;
    InspectorPanel *inspector_panel_ = nullptr;
    QMenu *file_menu_ = nullptr;
    QMenu *edit_menu_ = nullptr;
    QMenu *node_menu_ = nullptr;
    QMenu *arrange_menu_ = nullptr;
    QMenu *view_menu_ = nullptr;
    QMenu *resources_menu_ = nullptr;
    QMenu *tools_menu_ = nullptr;
    QMenu *window_menu_ = nullptr;
    QMenu *help_menu_ = nullptr;
    QMenu *align_menu_ = nullptr;
    QMenu *recent_projects_menu_ = nullptr;
    QMenu *favorite_projects_menu_ = nullptr;
    QAction *new_project_action_ = nullptr;
    QAction *open_project_action_ = nullptr;
    QAction *toggle_favorite_project_action_ = nullptr;
    QAction *project_settings_action_ = nullptr;
    QAction *preferences_action_ = nullptr;
    QAction *register_custom_control_action_ = nullptr;
    QAction *team_shared_template_action_ = nullptr;
    QAction *change_diff_action_ = nullptr;
    QAction *script_binding_action_ = nullptr;
    QAction *runtime_data_action_ = nullptr;
    QAction *manage_plugins_action_ = nullptr;
    QAction *create_custom_exporter_action_ = nullptr;
    QAction *add_custom_panel_action_ = nullptr;
    QAction *import_csb_action_ = nullptr;
    QAction *migrate_cocostudio_action_ = nullptr;
    QAction *convert_legacy_data_action_ = nullptr;
    QAction *build_script_action_ = nullptr;
    QAction *package_action_ = nullptr;
    QAction *release_check_action_ = nullptr;
    QAction *resource_spec_check_action_ = nullptr;
    QAction *new_ui_action_ = nullptr;
    QAction *open_ui_action_ = nullptr;
    QAction *save_action_ = nullptr;
    QAction *save_as_action_ = nullptr;
    QAction *close_ui_action_ = nullptr;
    QAction *recover_autosave_action_ = nullptr;
    QAction *export_action_ = nullptr;
    QAction *undo_action_ = nullptr;
    QAction *redo_action_ = nullptr;
    QAction *repeat_action_ = nullptr;
    QAction *cut_action_ = nullptr;
    QAction *copy_action_ = nullptr;
    QAction *paste_action_ = nullptr;
    QAction *group_action_ = nullptr;
    QAction *ungroup_action_ = nullptr;
    QAction *batch_rename_action_ = nullptr;
    QAction *favorite_properties_action_ = nullptr;
    QAction *reset_defaults_action_ = nullptr;
    QAction *find_replace_names_action_ = nullptr;
    QAction *delete_action_ = nullptr;
    QAction *select_all_action_ = nullptr;
    QAction *add_node_action_ = nullptr;
    QAction *rename_node_action_ = nullptr;
    QAction *toggle_lock_action_ = nullptr;
    QAction *toggle_visibility_action_ = nullptr;
    QAction *center_node_action_ = nullptr;
    QAction *reset_workspace_action_ = nullptr;
    QAction *design_resolution_action_ = nullptr;
    QAction *fit_free_action_ = nullptr;
    QAction *fit_window_action_ = nullptr;
    QAction *fit_width_action_ = nullptr;
    QAction *fit_height_action_ = nullptr;
    QAction *switch_orientation_action_ = nullptr;
    QAction *static_preview_action_ = nullptr;
    QAction *quick_preview_action_ = nullptr;
    QMenu *runtime_preview_resolution_menu_ = nullptr;
    QActionGroup *runtime_preview_resolution_group_ = nullptr;
    QAction *runtime_preview_resolution_document_action_ = nullptr;
    QAction *runtime_preview_resolution_custom_action_ = nullptr;
    QAction *safe_area_preview_action_ = nullptr;
    QAction *rulers_action_ = nullptr;
    QAction *reference_lines_action_ = nullptr;
    QAction *parent_links_action_ = nullptr;
    QAction *node_labels_action_ = nullptr;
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
    QAction *apply_resource_action_ = nullptr;
    QAction *apply_recent_resource_action_ = nullptr;
    QAction *check_unused_resources_action_ = nullptr;
    QAction *locate_resource_action_ = nullptr;
    QAction *toggle_resource_lock_action_ = nullptr;
    QAction *repair_resources_action_ = nullptr;
    QJsonObject copied_node_;
    bool has_copied_node_ = false;
    bool ui_refresh_scheduled_ = false;
    QProcess *runtime_preview_process_ = nullptr;
    QString runtime_preview_snapshot_path_;
    QString runtime_preview_control_file_path_;
    QString runtime_preview_process_control_file_path_;
    qint64 runtime_preview_reload_sequence_ = 0;
    RuntimePreviewResolutionMode runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::DocumentDesign;
    ResourceRightViewMode resource_right_view_mode_ = ResourceRightViewMode::IconGrid;
    QSize runtime_preview_preset_size_ = QSize(1280, 720);
    QString runtime_preview_preset_id_ = QStringLiteral("1280x720");
    QSize runtime_preview_custom_size_ = QSize(1280, 720);
};
