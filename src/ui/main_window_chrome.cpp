#include "ui/main_window.h"

#include <QStatusBar>
#include <QToolBar>

void MainWindow::setupMainToolBar()
{
    QToolBar *toolbar = addToolBar(tr("Main"));
    toolbar->setObjectName("MainToolBar");
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    toolbar->addAction(new_ui_action_);
    toolbar->addAction(open_ui_action_);
    toolbar->addAction(save_action_);
    toolbar->addSeparator();
    toolbar->addAction(undo_action_);
    toolbar->addAction(redo_action_);
    toolbar->addSeparator();
    toolbar->addAction(add_node_action_);
    toolbar->addAction(delete_action_);
    toolbar->addSeparator();
    toolbar->addAction(quick_preview_action_);
    toolbar->addAction(export_action_);
}

void MainWindow::setupStatusBar()
{
    statusBar()->showMessage("Ready. ProjectModule and DocumentModule are attached.", 3000);
}
