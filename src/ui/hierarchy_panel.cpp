#include "ui/hierarchy_panel.h"

#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QStyle>
#include <QString>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "ui/editor_widget_helpers.h"

namespace
{
void configureHierarchyButton(QToolButton *button, const QIcon &icon, const QString &tooltip)
{
    if (button == nullptr) {
        return;
    }
    button->setIcon(icon);
    button->setFixedSize(26, 24);
    button->setAutoRaise(false);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setToolTip(tooltip);
    button->setFocusPolicy(Qt::NoFocus);
}
}

HierarchyPanel::HierarchyPanel(
    QAction *renameAction,
    QAction *toggleLockAction,
    QAction *toggleVisibilityAction,
    QAction *deleteAction,
    QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto *buttonRow = new QHBoxLayout();
    buttonRow->setContentsMargins(0, 0, 0, 0);
    buttonRow->setSpacing(4);

    rename_button_ = new QToolButton(this);
    toggle_lock_button_ = new QToolButton(this);
    toggle_visibility_button_ = new QToolButton(this);
    delete_button_ = new QToolButton(this);

    configureHierarchyButton(rename_button_, style()->standardIcon(QStyle::SP_FileDialogDetailedView), renameAction->toolTip());
    configureHierarchyButton(toggle_lock_button_, style()->standardIcon(QStyle::SP_MessageBoxWarning), toggleLockAction->toolTip());
    configureHierarchyButton(toggle_visibility_button_, style()->standardIcon(QStyle::SP_DesktopIcon), toggleVisibilityAction->toolTip());
    configureHierarchyButton(delete_button_, style()->standardIcon(QStyle::SP_TrashIcon), deleteAction->toolTip());

    connect(rename_button_, &QToolButton::clicked, renameAction, &QAction::trigger);
    connect(delete_button_, &QToolButton::clicked, deleteAction, &QAction::trigger);
    connect(toggle_lock_button_, &QToolButton::clicked, toggleLockAction, &QAction::trigger);
    connect(toggle_visibility_button_, &QToolButton::clicked, toggleVisibilityAction, &QAction::trigger);

    buttonRow->addWidget(rename_button_);
    buttonRow->addWidget(toggle_lock_button_);
    buttonRow->addWidget(toggle_visibility_button_);
    buttonRow->addWidget(delete_button_);
    buttonRow->addStretch();

    search_edit_ = new QLineEdit(this);
    search_edit_->setPlaceholderText(tr("Search nodes"));

    selected_branch_only_check_ = new QCheckBox(tr("Selected branch only"), this);

    auto *filterRow = new QHBoxLayout();
    filterRow->setContentsMargins(0, 0, 0, 0);
    filterRow->setSpacing(6);
    filterRow->addWidget(search_edit_, 1);
    filterRow->addWidget(selected_branch_only_check_, 0);

    auto *hierarchyTree = new HierarchyTreeWidget(this);
    tree_ = hierarchyTree;
    tree_->setHeaderLabels({tr("Node"), tr("Type")});
    tree_->setRootIsDecorated(true);
    tree_->setAlternatingRowColors(true);
    tree_->setUniformRowHeights(true);
    tree_->setIndentation(14);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree_->setDragEnabled(true);
    tree_->setAcceptDrops(true);
    tree_->setDropIndicatorShown(true);
    tree_->setDragDropMode(QAbstractItemView::DragDrop);
    tree_->setDefaultDropAction(Qt::CopyAction);
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    layout->addLayout(buttonRow);
    layout->addLayout(filterRow);
    layout->addWidget(tree_);
}

QTreeWidget *HierarchyPanel::tree() const
{
    return tree_;
}

QLineEdit *HierarchyPanel::searchEdit() const
{
    return search_edit_;
}

QCheckBox *HierarchyPanel::selectedBranchOnlyCheck() const
{
    return selected_branch_only_check_;
}

QToolButton *HierarchyPanel::renameButton() const
{
    return rename_button_;
}

QToolButton *HierarchyPanel::toggleLockButton() const
{
    return toggle_lock_button_;
}

QToolButton *HierarchyPanel::toggleVisibilityButton() const
{
    return toggle_visibility_button_;
}

QToolButton *HierarchyPanel::deleteButton() const
{
    return delete_button_;
}

void HierarchyPanel::setMoveNodeHandler(
    std::function<void(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex)> handler)
{
    if (auto *hierarchyTree = static_cast<HierarchyTreeWidget *>(tree_)) {
        hierarchyTree->setMoveNodeHandler(std::move(handler));
    }
}

void HierarchyPanel::setPrefabDropHandler(
    std::function<void(const QMimeData *mimeData, const QString &targetParentNodeId, int targetIndex)> handler)
{
    if (auto *hierarchyTree = static_cast<HierarchyTreeWidget *>(tree_)) {
        hierarchyTree->setPrefabDropHandler(std::move(handler));
    }
}
