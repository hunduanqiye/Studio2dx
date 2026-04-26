#pragma once

#include <QMainWindow>
#include <QString>

class QAction;
class QLabel;
class QMenu;

class ApplicationContext;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(ApplicationContext &context, QWidget *parent = nullptr);

private:
    void createProject();
    void openProject();
    void setupWindow();
    void setupMenus();
    void setupStatusBar();
    void setupCentralPlaceholder();
    void initializeFutureWorkspaceHooks();
    void refreshUiState();
    void updateModuleSummary();
    void updateWindowTitle();
    void handleProjectResult(const class ProjectOperationResult &result, const QString &failureTitle);
    void showPlaceholderMessage(const QString &message);

    ApplicationContext &context_;
    QLabel *canvas_placeholder_label_ = nullptr;
    QLabel *module_summary_label_ = nullptr;
    QMenu *file_menu_ = nullptr;
    QMenu *edit_menu_ = nullptr;
    QMenu *view_menu_ = nullptr;
    QMenu *help_menu_ = nullptr;
    QAction *new_project_action_ = nullptr;
    QAction *open_project_action_ = nullptr;
    QAction *new_ui_action_ = nullptr;
    QAction *open_ui_action_ = nullptr;
    QAction *save_action_ = nullptr;
};
