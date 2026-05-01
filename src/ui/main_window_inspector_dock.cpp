#include "ui/main_window.h"

#include <QDockWidget>
#include <QMenu>

#include "ui/inspector_panel.h"

void MainWindow::setupInspectorDock()
{
    inspector_dock_ = new QDockWidget(tr("Inspector"), this);
    inspector_dock_->setObjectName("InspectorDock");
    inspector_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    inspector_panel_ = new InspectorPanel(inspector_dock_);
    inspector_dock_->setWidget(inspector_panel_);
    addDockWidget(Qt::RightDockWidgetArea, inspector_dock_);
    window_menu_->addAction(inspector_dock_->toggleViewAction());
}
