#pragma once

#include <QWidget>

class QAction;
class QFileSystemModel;
class QLabel;
class QComboBox;
class QLineEdit;
class QListView;
class QPushButton;
class QSortFilterProxyModel;
class QToolButton;
class QTreeView;

class ResourcePanel : public QWidget
{
public:
    explicit ResourcePanel(
        QAction *applyResourceAction,
        QAction *checkUnusedResourcesAction,
        QAction *locateResourceAction,
        QAction *toggleResourceLockAction,
        QAction *repairResourcesAction,
        QWidget *parent = nullptr);

    QPushButton *refreshButton() const;
    QComboBox *recentResourceCombo() const;
    QPushButton *applyResourceButton() const;
    QPushButton *unusedResourcesButton() const;
    QPushButton *locateResourceButton() const;
    QPushButton *lockResourceButton() const;
    QPushButton *repairResourcesButton() const;
    QLineEdit *searchEdit() const;
    QToolButton *iconViewButton() const;
    QToolButton *listViewButton() const;
    QFileSystemModel *model() const;
    QSortFilterProxyModel *directoryFilterModel() const;
    QSortFilterProxyModel *filterModel() const;
    QTreeView *directoryTree() const;
    QListView *resourceList() const;
    QLabel *previewLabel() const;
    QLabel *previewInfoLabel() const;

private:
    QPushButton *refresh_button_ = nullptr;
    QComboBox *recent_resource_combo_ = nullptr;
    QPushButton *apply_resource_button_ = nullptr;
    QPushButton *unused_resources_button_ = nullptr;
    QPushButton *locate_resource_button_ = nullptr;
    QPushButton *lock_resource_button_ = nullptr;
    QPushButton *repair_resources_button_ = nullptr;
    QLineEdit *search_edit_ = nullptr;
    QToolButton *icon_view_button_ = nullptr;
    QToolButton *list_view_button_ = nullptr;
    QFileSystemModel *model_ = nullptr;
    QSortFilterProxyModel *directory_filter_model_ = nullptr;
    QSortFilterProxyModel *filter_model_ = nullptr;
    QTreeView *directory_tree_ = nullptr;
    QListView *resource_list_ = nullptr;
    QLabel *preview_label_ = nullptr;
    QLabel *preview_info_label_ = nullptr;
};
