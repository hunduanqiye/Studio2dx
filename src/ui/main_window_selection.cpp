#include "ui/main_window.h"

#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QToolButton>

#include "app/application_context.h"
#include "ui/hierarchy_panel.h"
#include "modules/document/node_model.h"

void MainWindow::updateWindowTitle()
{
    const auto &project = context_.projectModule();
    const auto &document = context_.documentModule();
    QStringList segments;
    segments << "CocosEditor";

    if (project.hasOpenProject()) {
        segments << project.projectName();
    }

    if (document.hasOpenDocument()) {
        QString documentTitle = document.displayName();
        if (document.isDirty()) {
            documentTitle += "*";
        }
        segments << documentTitle;
    }

    setWindowTitle(segments.join(" - "));
}

void MainWindow::onHierarchySelectionChanged()
{
    commitInspectorFocusEdits();

    QTreeWidget *tree = hierarchy_panel_->tree();
    const QList<QTreeWidgetItem *> selectedItems = tree->selectedItems();
    if (selectedItems.isEmpty()) {
        context_.documentModule().clearSelection();
        refreshUiState();
        return;
    }

    QStringList selectedNodeIds;
    for (QTreeWidgetItem *item : selectedItems) {
        selectedNodeIds.push_back(item->data(0, Qt::UserRole).toString());
    }

    QTreeWidgetItem *currentItem = tree->currentItem();
    const QString primaryNodeId =
        currentItem != nullptr ? currentItem->data(0, Qt::UserRole).toString() : selectedNodeIds.back();
    if (context_.documentModule().selectNodes(selectedNodeIds, primaryNodeId)) {
        const NodeModel *selectedNode = context_.documentModule().selectedNode();
        rename_node_action_->setEnabled(true);
        hierarchy_panel_->renameButton()->setEnabled(true);
        toggle_lock_action_->setEnabled(primaryNodeId != "root");
        hierarchy_panel_->toggleLockButton()->setEnabled(primaryNodeId != "root");
        toggle_visibility_action_->setEnabled(primaryNodeId != "root");
        hierarchy_panel_->toggleVisibilityButton()->setEnabled(primaryNodeId != "root");
        if (selectedNode != nullptr) {
            const QString lockText = selectedNode->locked ? tr("Unlock") : tr("Lock");
            const QString visibilityText = selectedNode->visible ? tr("Hide") : tr("Show");
            hierarchy_panel_->toggleLockButton()->setText(lockText);
            toggle_lock_action_->setText(lockText);
            hierarchy_panel_->toggleVisibilityButton()->setText(visibilityText);
            toggle_visibility_action_->setText(visibilityText);
        }
        hierarchy_panel_->deleteButton()->setEnabled(primaryNodeId != "root");
        delete_action_->setEnabled(primaryNodeId != "root");
        updateInspectorPanel();
        updateModuleSummary();
    }
}
