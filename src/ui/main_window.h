#pragma once

#include <QMainWindow>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QSize>
#include <QString>
#include <functional>

class QAction;
class QActionGroup;
class QAbstractListModel;
class QCloseEvent;
class QDockWidget;
class QCheckBox;
class QFileSystemModel;
class QComboBox;
class QLineEdit;
class QListView;
class QListWidget;
class QMimeData;
class QPushButton;
class QLabel;
class QTextEdit;
class QMenu;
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
class AnimationEditorController;
class OutputPanel;
class ResourcePanel;
class RuntimePreviewController;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(ApplicationContext &context, QWidget *parent = nullptr);

private:
    enum class ResourceRightViewMode
    {
        IconGrid,
        List
    };

    enum class ResourceListContentMode
    {
        Filesystem,
        AtlasFrames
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
        const std::function<QLineEdit *(
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
        const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorSliderRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QLineEdit *(
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
        const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
        const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorLoadingBarRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QLineEdit *(
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
        const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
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
        const std::function<QLineEdit *(
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
        const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
        const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeSizeObjectEditorForField,
        const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview);
    bool appendInspectorLayoutRows(
        const struct NodeModel *selectedNode,
        const std::function<void(const QString &, QWidget *)> &addInspectorRow,
        const std::function<QLineEdit *(
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
        const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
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
        const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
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
        const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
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
    bool isSceneUiFilePath(const QString &filePath) const;
    bool isPrefabFilePath(const QString &filePath) const;
    bool openEditorAsset(const QString &filePath, const QString &failureTitle);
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
    void refreshAnimationPlaybackControls();
    void insertPrefabTemplate();
    void syncPrefabInstances();
    QString prefabFilePathFromMimeData(const QMimeData *mimeData) const;
    DocumentOperationResult insertPrefabTemplateFromFile(
        const QString &filePath,
        const QString &targetParentNodeId,
        int targetIndex,
        int *insertedCount = nullptr);
    void exportTeamSharedTemplate();
    void refreshComponentTemplates();
    QString createPrefabFromNodeIdAtDirectory(
        const QString &nodeId,
        const QString &targetDirectoryPath,
        QString *errorMessage = nullptr);
    QString createUniquePrefabFilePath(const QString &targetDirectoryPath, const QString &nodeName) const;
    void updateResourcePanel();
    void updateResourcePreview();
    void rebindResourceListSelectionPreview();
    void applyResourceSearchFilter(const QString &text);
    void enterAtlasFrameListMode(const QString &atlasAbsolutePath);
    void leaveAtlasFrameListMode();
    bool resourceListInAtlasFrameMode() const;
    bool selectedAtlasFrame(QString *atlasPath, QString *frameName) const;
    void applyResourceRightViewMode(ResourceRightViewMode mode, bool persist);
    ResourceRightViewMode loadResourceRightViewMode() const;
    void saveResourceRightViewMode(ResourceRightViewMode mode) const;
    QString selectedProjectFilePath() const;
    bool isPathInsideResourceRoot(const QString &path) const;
    QString selectedResourceRelativePath(const QString &absolutePath) const;
    QSize resolveImagePixelSizeForResource(const QString &resourcePath) const;
    QSize resolveAtlasFramePixelSizeForResource(const QString &atlasPath, const QString &frameName) const;
    DocumentOperationResult applyAtlasFrameToNodeResource(
        const QString &nodeId,
        const QString &resourceFieldName,
        const QString &atlasPath,
        const QString &frameName);
    QString defaultResourceFieldForNode(const QString &nodeId) const;
    DocumentOperationResult applyAtlasFrameToNodeWithDefaultField(
        const QString &nodeId,
        const QString &atlasPath,
        const QString &frameName);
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
    void commitInspectorFocusEdits();
    void handleDocumentResult(const DocumentOperationResult &result, const QString &failureTitle);
    void handleProjectResult(const ProjectOperationResult &result, const QString &failureTitle);
    void addRecentProjectPath(const QString &projectRootPath);
    void refreshRecentProjectsMenu();
    void refreshFavoriteProjectsMenu();
    bool isProjectFavorite(const QString &projectRootPath) const;
    void showPlaceholderMessage(const QString &message);
    void closeEvent(QCloseEvent *event) override;

    ApplicationContext &context_;
    QPointer<CanvasView> canvas_view_;
    QPointer<QDockWidget> hierarchy_dock_;
    QPointer<QDockWidget> inspector_dock_;
    QPointer<QDockWidget> resource_dock_;
    QPointer<QDockWidget> output_dock_;
    QPointer<QDockWidget> history_dock_;
    QPointer<QDockWidget> animation_dock_;
    QPointer<QDockWidget> component_dock_;
    QPointer<AnimationPanel> animation_panel_;
    QPointer<OutputPanel> output_panel_;
    QPointer<ComponentPanel> component_panel_;
    AnimationEditorController *animation_controller_ = nullptr;
    RuntimePreviewController *runtime_preview_controller_ = nullptr;
    QPointer<HistoryPanel> history_panel_;
    QPointer<HierarchyPanel> hierarchy_panel_;
    QPointer<ResourcePanel> resource_panel_;
    QPointer<QTreeView> resource_directory_tree_;
    QPointer<QListView> resource_list_;
    QPointer<QLabel> resource_preview_label_;
    QPointer<QLabel> resource_preview_info_label_;
    QPointer<QComboBox> recent_resource_combo_;
    QPointer<QFileSystemModel> resource_model_;
    QPointer<QSortFilterProxyModel> resource_directory_filter_model_;
    QPointer<QSortFilterProxyModel> resource_filter_model_;
    QPointer<QAbstractListModel> resource_atlas_frame_model_;
    QPointer<QLineEdit> resource_search_edit_;
    QPointer<QToolButton> resource_view_icon_button_;
    QPointer<QToolButton> resource_view_list_button_;
    QPointer<QTimer> auto_save_timer_;
    QPointer<QPushButton> apply_resource_button_;
    QPointer<QPushButton> unused_resources_button_;
    QPointer<QPushButton> locate_resource_button_;
    QPointer<QPushButton> lock_resource_button_;
    QPointer<QPushButton> repair_resources_button_;
    QPointer<InspectorPanel> inspector_panel_;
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
    bool inspector_panel_updating_ = false;
    ResourceRightViewMode resource_right_view_mode_ = ResourceRightViewMode::IconGrid;
    ResourceListContentMode resource_list_content_mode_ = ResourceListContentMode::Filesystem;
    QString resource_search_text_;
    QString atlas_list_source_absolute_path_;
    QString atlas_list_source_relative_path_;
    QString atlas_list_source_directory_absolute_path_;
};
