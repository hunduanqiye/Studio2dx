#include "ui/resource_panel.h"

#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QFileSystemModel>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPushButton>
#include <QSize>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStyle>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include "ui/resource_panel_helpers.h"

ResourcePanel::ResourcePanel(
    QAction *applyResourceAction,
    QAction *checkUnusedResourcesAction,
    QAction *locateResourceAction,
    QAction *toggleResourceLockAction,
    QAction *repairResourcesAction,
    QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);

    auto *leftPanel = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);

    auto *rightPanel = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(6);

    refresh_button_ = new QPushButton(tr("Refresh"), rightPanel);
    refresh_button_->setMinimumHeight(26);

    recent_resource_combo_ = new QComboBox(rightPanel);
    recent_resource_combo_->setEditable(false);
    recent_resource_combo_->setMinimumHeight(26);
    recent_resource_combo_->setToolTip(tr("Recently applied resource paths."));

    apply_resource_button_ = new QPushButton(tr("Apply to Selected"), rightPanel);
    apply_resource_button_->setMinimumHeight(26);
    apply_resource_button_->setToolTip(applyResourceAction->toolTip());
    connect(apply_resource_button_, &QPushButton::clicked, applyResourceAction, &QAction::trigger);

    unused_resources_button_ = new QPushButton(tr("Check Unused"), rightPanel);
    unused_resources_button_->setMinimumHeight(26);
    unused_resources_button_->setToolTip(checkUnusedResourcesAction->toolTip());
    connect(unused_resources_button_, &QPushButton::clicked, checkUnusedResourcesAction, &QAction::trigger);

    locate_resource_button_ = new QPushButton(tr("Locate References"), rightPanel);
    locate_resource_button_->setMinimumHeight(26);
    locate_resource_button_->setToolTip(locateResourceAction->toolTip());
    connect(locate_resource_button_, &QPushButton::clicked, locateResourceAction, &QAction::trigger);

    lock_resource_button_ = new QPushButton(tr("Toggle Lock"), rightPanel);
    lock_resource_button_->setMinimumHeight(26);
    lock_resource_button_->setToolTip(toggleResourceLockAction->toolTip());
    connect(lock_resource_button_, &QPushButton::clicked, toggleResourceLockAction, &QAction::trigger);

    repair_resources_button_ = new QPushButton(tr("Repair Missing"), rightPanel);
    repair_resources_button_->setMinimumHeight(26);
    repair_resources_button_->setToolTip(repairResourcesAction->toolTip());
    connect(repair_resources_button_, &QPushButton::clicked, repairResourcesAction, &QAction::trigger);

    search_edit_ = new QLineEdit(rightPanel);
    search_edit_->setMinimumHeight(26);
    search_edit_->setPlaceholderText(tr("Search project"));

    icon_view_button_ = new QToolButton(rightPanel);
    icon_view_button_->setCheckable(true);
    icon_view_button_->setAutoExclusive(true);
    icon_view_button_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    icon_view_button_->setIcon(style()->standardIcon(QStyle::SP_FileDialogInfoView));
    icon_view_button_->setToolTip(tr("Grid view"));

    list_view_button_ = new QToolButton(rightPanel);
    list_view_button_->setCheckable(true);
    list_view_button_->setAutoExclusive(true);
    list_view_button_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    list_view_button_->setIcon(style()->standardIcon(QStyle::SP_FileDialogListView));
    list_view_button_->setToolTip(tr("List view"));

    model_ = new ResourceFileSystemModel(this);
    model_->setReadOnly(false);
    model_->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);

    directory_filter_model_ = new DirectoryOnlyProxyModel(this);
    directory_filter_model_->setSourceModel(model_);

    filter_model_ = new ResourceListFilterProxyModel(this);
    filter_model_->setSourceModel(model_);
    filter_model_->setFilterCaseSensitivity(Qt::CaseInsensitive);
    filter_model_->setFilterKeyColumn(0);
    filter_model_->setRecursiveFilteringEnabled(false);

    directory_tree_ = new QTreeView(leftPanel);
    directory_tree_->setModel(directory_filter_model_);
    directory_tree_->setHeaderHidden(true);
    directory_tree_->setAlternatingRowColors(true);
    directory_tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    directory_tree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    directory_tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    directory_tree_->setDragEnabled(true);
    directory_tree_->viewport()->setAcceptDrops(true);
    directory_tree_->setDropIndicatorShown(true);
    directory_tree_->setDragDropMode(QAbstractItemView::DragDrop);
    directory_tree_->setDefaultDropAction(Qt::MoveAction);
    directory_tree_->setDragDropOverwriteMode(false);
    directory_tree_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *resourceListView = new ResourceListView(rightPanel);
    resourceListView->setModel(filter_model_);
    resourceListView->setSelectionMode(QAbstractItemView::SingleSelection);
    resourceListView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    resourceListView->setDragEnabled(true);
    resourceListView->viewport()->setAcceptDrops(true);
    resourceListView->setDropIndicatorShown(true);
    resourceListView->setDragDropMode(QAbstractItemView::DragDrop);
    resourceListView->setDefaultDropAction(Qt::MoveAction);
    resourceListView->setDragDropOverwriteMode(false);
    resourceListView->setContextMenuPolicy(Qt::CustomContextMenu);
    resourceListView->setViewMode(QListView::IconMode);
    resourceListView->setIconSize(QSize(64, 64));
    resourceListView->setResizeMode(QListView::Adjust);
    resourceListView->setMovement(QListView::Static);
    resourceListView->setGridSize(QSize(104, 92));
    resourceListView->setWordWrap(true);
    resourceListView->setUniformItemSizes(true);
    resource_list_ = resourceListView;

    preview_label_ = new QLabel(tr("No resource selected."), rightPanel);
    preview_label_->setFrameShape(QFrame::StyledPanel);
    preview_label_->setMinimumHeight(110);
    preview_label_->setMaximumHeight(150);
    preview_label_->setAlignment(Qt::AlignCenter);
    preview_label_->setWordWrap(true);
    preview_label_->setToolTip(tr("Preview of the selected image resource, or details for non-image resources."));
    preview_label_->setVisible(false);

    preview_info_label_ = new QLabel(QString(), rightPanel);
    preview_info_label_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    preview_info_label_->setWordWrap(true);
    preview_info_label_->setMinimumHeight(20);

    auto *topRowLayout = new QHBoxLayout();
    topRowLayout->setContentsMargins(0, 0, 0, 0);
    topRowLayout->setSpacing(6);
    topRowLayout->addWidget(refresh_button_, 0);
    topRowLayout->addWidget(search_edit_, 1);
    topRowLayout->addWidget(icon_view_button_, 0);
    topRowLayout->addWidget(list_view_button_, 0);

    auto *secondRowLayout = new QHBoxLayout();
    secondRowLayout->setContentsMargins(0, 0, 0, 0);
    secondRowLayout->setSpacing(6);
    secondRowLayout->addWidget(recent_resource_combo_, 1);
    secondRowLayout->addWidget(apply_resource_button_, 0);

    auto *actionRowLayout = new QHBoxLayout();
    actionRowLayout->setContentsMargins(0, 0, 0, 0);
    actionRowLayout->setSpacing(6);
    actionRowLayout->addWidget(unused_resources_button_, 0);
    actionRowLayout->addWidget(locate_resource_button_, 0);
    actionRowLayout->addWidget(lock_resource_button_, 0);
    actionRowLayout->addWidget(repair_resources_button_, 0);

    leftLayout->addWidget(directory_tree_);

    rightLayout->addLayout(topRowLayout);
    rightLayout->addLayout(secondRowLayout);
    rightLayout->addLayout(actionRowLayout);
    rightLayout->addWidget(resource_list_, 1);
    rightLayout->addWidget(preview_info_label_);

    splitter->addWidget(leftPanel);
    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes(QList<int>{220, 520});

    layout->addWidget(splitter);
}

QPushButton *ResourcePanel::refreshButton() const
{
    return refresh_button_;
}

QComboBox *ResourcePanel::recentResourceCombo() const
{
    return recent_resource_combo_;
}

QPushButton *ResourcePanel::applyResourceButton() const
{
    return apply_resource_button_;
}

QPushButton *ResourcePanel::unusedResourcesButton() const
{
    return unused_resources_button_;
}

QPushButton *ResourcePanel::locateResourceButton() const
{
    return locate_resource_button_;
}

QPushButton *ResourcePanel::lockResourceButton() const
{
    return lock_resource_button_;
}

QPushButton *ResourcePanel::repairResourcesButton() const
{
    return repair_resources_button_;
}

QLineEdit *ResourcePanel::searchEdit() const
{
    return search_edit_;
}

QToolButton *ResourcePanel::iconViewButton() const
{
    return icon_view_button_;
}

QToolButton *ResourcePanel::listViewButton() const
{
    return list_view_button_;
}

QFileSystemModel *ResourcePanel::model() const
{
    return model_;
}

QSortFilterProxyModel *ResourcePanel::directoryFilterModel() const
{
    return directory_filter_model_;
}

QSortFilterProxyModel *ResourcePanel::filterModel() const
{
    return filter_model_;
}

QTreeView *ResourcePanel::directoryTree() const
{
    return directory_tree_;
}

QListView *ResourcePanel::resourceList() const
{
    return resource_list_;
}

QLabel *ResourcePanel::previewLabel() const
{
    return preview_label_;
}

QLabel *ResourcePanel::previewInfoLabel() const
{
    return preview_info_label_;
}
