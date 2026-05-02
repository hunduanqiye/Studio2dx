#include "ui/main_window.h"

#include <QCheckBox>
#include <QDockWidget>
#include <QLineEdit>
#include <QMimeData>
#include <QMenu>
#include <QMessageBox>
#include <QStatusBar>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/hierarchy_panel.h"

void MainWindow::setupHierarchyDock()
{
    hierarchy_dock_ = new QDockWidget(tr("Hierarchy"), this);
    hierarchy_dock_->setObjectName("HierarchyDock");
    hierarchy_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    hierarchy_panel_ = new HierarchyPanel(
        rename_node_action_,
        toggle_lock_action_,
        toggle_visibility_action_,
        delete_action_,
        hierarchy_dock_);
    hierarchy_panel_->setMoveNodeHandler([this](const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex) {
        moveHierarchyNode(sourceNodeId, targetParentNodeId, targetIndex);
    });
    hierarchy_panel_->setPrefabDropHandler([this](const QMimeData *mimeData, const QString &targetParentNodeId, int targetIndex) {
        if (mimeData == nullptr) {
            return;
        }

        const QString filePath = prefabFilePathFromMimeData(mimeData);
        if (filePath.isEmpty()) {
            QMessageBox::warning(this, tr("Insert Prefab Failed"), tr("Only .prefab.json files can be dragged into Hierarchy."));
            return;
        }

        QTimer::singleShot(0, this, [this, filePath, targetParentNodeId, targetIndex]() {
            int insertedCount = 0;
            const DocumentOperationResult result =
                insertPrefabTemplateFromFile(filePath, targetParentNodeId, targetIndex, &insertedCount);
            if (!result.success) {
                QMessageBox::warning(this, tr("Insert Prefab Failed"), result.message);
                refreshUiState();
                return;
            }

            statusBar()->showMessage(tr("Inserted %1 node(s) from prefab.").arg(insertedCount), 5000);
            refreshUiState();
        });
    });
    connect(hierarchy_panel_->searchEdit(), &QLineEdit::textChanged, this, &MainWindow::applyHierarchyFilter);
    connect(hierarchy_panel_->selectedBranchOnlyCheck(), &QCheckBox::toggled, this, &MainWindow::applyHierarchyFilter);
    connect(hierarchy_panel_->tree(), &QTreeWidget::itemSelectionChanged, this, &MainWindow::onHierarchySelectionChanged);
    connect(hierarchy_panel_->tree(), &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        QTreeWidget *tree = hierarchy_panel_->tree();
        QTreeWidgetItem *item = tree->itemAt(position);
        QString contextParentNodeId;
        if (item != nullptr && !item->isSelected()) {
            tree->setCurrentItem(item);
            item->setSelected(true);
        }
        if (item != nullptr) {
            contextParentNodeId = item->data(0, Qt::UserRole).toString();
        }
        if (contextParentNodeId.isEmpty()) {
            const NodeModel *selectedNode = context_.documentModule().selectedNode();
            if (selectedNode != nullptr) {
                contextParentNodeId = selectedNode->nodeId;
            } else {
                const NodeModel *rootNode = context_.documentModule().rootNodeModel();
                contextParentNodeId = rootNode != nullptr ? rootNode->nodeId : QString();
            }
        }

        QMenu menu(this);
        QMenu *createMenu = menu.addMenu(tr("Create"));
        createMenu->setEnabled(context_.documentModule().hasOpenDocument());
        populateCreateNodeMenu(createMenu, contextParentNodeId);
        menu.addAction(rename_node_action_);
        menu.addSeparator();
        menu.addAction(cut_action_);
        menu.addAction(copy_action_);
        menu.addAction(paste_action_);
        menu.addAction(delete_action_);
        menu.addSeparator();
        menu.addAction(toggle_lock_action_);
        menu.addAction(toggle_visibility_action_);
        menu.addSeparator();
        menu.addAction(group_action_);
        menu.addAction(ungroup_action_);
        menu.addAction(reset_defaults_action_);
        menu.exec(tree->viewport()->mapToGlobal(position));
    });

    hierarchy_dock_->setWidget(hierarchy_panel_);
    addDockWidget(Qt::LeftDockWidgetArea, hierarchy_dock_);
    window_menu_->addAction(hierarchy_dock_->toggleViewAction());
}
