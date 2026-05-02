#pragma once

#include <QWidget>

#include <functional>

class QAction;
class QCheckBox;
class QLineEdit;
class QMimeData;
class QString;
class QToolButton;
class QTreeWidget;

class HierarchyPanel : public QWidget
{
public:
    explicit HierarchyPanel(
        QAction *renameAction,
        QAction *toggleLockAction,
        QAction *toggleVisibilityAction,
        QAction *deleteAction,
        QWidget *parent = nullptr);

    QTreeWidget *tree() const;
    QLineEdit *searchEdit() const;
    QCheckBox *selectedBranchOnlyCheck() const;
    QToolButton *renameButton() const;
    QToolButton *toggleLockButton() const;
    QToolButton *toggleVisibilityButton() const;
    QToolButton *deleteButton() const;
    void setMoveNodeHandler(
        std::function<void(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex)> handler);
    void setPrefabDropHandler(
        std::function<void(const QMimeData *mimeData, const QString &targetParentNodeId, int targetIndex)> handler);

private:
    QTreeWidget *tree_ = nullptr;
    QLineEdit *search_edit_ = nullptr;
    QCheckBox *selected_branch_only_check_ = nullptr;
    QToolButton *rename_button_ = nullptr;
    QToolButton *toggle_lock_button_ = nullptr;
    QToolButton *toggle_visibility_button_ = nullptr;
    QToolButton *delete_button_ = nullptr;
};
