#include "ui/main_window.h"

#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QLineEdit>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/hierarchy_panel.h"

void MainWindow::populateHierarchyTree()
{
    QTreeWidget *tree = hierarchy_panel_->tree();
    tree->blockSignals(true);
    tree->clear();

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode != nullptr) {
        auto *rootItem = new QTreeWidgetItem();
        populateHierarchyTreeItem(rootItem, *rootNode);
        tree->addTopLevelItem(rootItem);
        rootItem->setExpanded(true);
    }

    tree->blockSignals(false);
    applyHierarchyFilter();
}

void MainWindow::populateHierarchyTreeItem(QTreeWidgetItem *parentItem, const NodeModel &node)
{
    parentItem->setText(0, node.name);
    QString typeText = node.type;
    if (node.abnormal) {
        typeText += tr(" [abnormal]");
    }
    if (node.locked) {
        typeText += tr(" [locked]");
    }
    parentItem->setText(1, typeText);
    parentItem->setData(0, Qt::UserRole, node.nodeId);
    parentItem->setToolTip(
        0,
        node.abnormal
            ? node.abnormalReason
            : (node.locked ? tr("Locked nodes are skipped by canvas hit testing and box selection.") : QString()));
    if (node.abnormal) {
        parentItem->setForeground(0, QBrush(QColor("#f4b860")));
        parentItem->setForeground(1, QBrush(QColor("#f4b860")));
    } else if (node.locked) {
        parentItem->setForeground(0, QBrush(QColor("#a8b0c0")));
        parentItem->setForeground(1, QBrush(QColor("#a8b0c0")));
    } else {
        parentItem->setForeground(1, QBrush(QColor("#8d96a8")));
    }

    for (const NodeModel &child : node.children) {
        auto *childItem = new QTreeWidgetItem(parentItem);
        populateHierarchyTreeItem(childItem, child);
    }
}

void MainWindow::applyHierarchyFilter()
{
    if (hierarchy_panel_ == nullptr || hierarchy_panel_->tree() == nullptr || hierarchy_panel_->searchEdit() == nullptr) {
        return;
    }

    QTreeWidget *tree = hierarchy_panel_->tree();
    const QString filterText = hierarchy_panel_->searchEdit()->text().trimmed();
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        applyHierarchyFilterToItem(tree->topLevelItem(i), filterText);
    }
}

bool MainWindow::applyHierarchyFilterToItem(QTreeWidgetItem *item, const QString &filterText)
{
    if (item == nullptr) {
        return false;
    }

    bool childMatched = false;
    for (int i = 0; i < item->childCount(); ++i) {
        childMatched = applyHierarchyFilterToItem(item->child(i), filterText) || childMatched;
    }

    const QString nodeText = QString("%1 %2 %3")
                                 .arg(item->text(0), item->text(1), item->data(0, Qt::UserRole).toString());
    const QString nodeId = item->data(0, Qt::UserRole).toString();
    const QString primaryNodeId = context_.documentModule().selection().primaryNodeId;
    const bool branchOnly =
        hierarchy_panel_ != nullptr &&
        hierarchy_panel_->selectedBranchOnlyCheck()->isChecked() &&
        !primaryNodeId.isEmpty();
    const bool branchMatched =
        !branchOnly ||
        nodeId == primaryNodeId ||
        nodeId.startsWith(primaryNodeId + '/') ||
        primaryNodeId.startsWith(nodeId + '/');
    const bool selfMatched = filterText.isEmpty() || nodeText.contains(filterText, Qt::CaseInsensitive);
    const bool matched = (selfMatched && branchMatched) || childMatched;
    item->setHidden(!matched);
    if ((!filterText.isEmpty() || branchOnly) && childMatched) {
        item->setExpanded(true);
    }
    return matched;
}

void MainWindow::syncHierarchySelection()
{
    QTreeWidget *tree = hierarchy_panel_->tree();
    tree->blockSignals(true);
    tree->clearSelection();

    const QString primaryNodeId = context_.documentModule().selection().primaryNodeId;
    const QStringList selectedNodeIds = context_.documentModule().selection().selectedNodeIds;
    if (!selectedNodeIds.isEmpty()) {
        QList<QTreeWidgetItem *> items =
            tree->findItems(QString(), Qt::MatchContains | Qt::MatchRecursive, 0);
        for (QTreeWidgetItem *item : items) {
            const QString nodeId = item->data(0, Qt::UserRole).toString();
            if (selectedNodeIds.contains(nodeId)) {
                item->setSelected(true);
            }

            if (nodeId == primaryNodeId) {
                tree->setCurrentItem(item);
            }
        }
    }

    tree->blockSignals(false);
}
