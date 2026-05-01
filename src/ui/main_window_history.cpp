#include "ui/main_window.h"

#include <QDockWidget>
#include <QListWidget>
#include <QMenu>

#include "app/application_context.h"
#include "ui/history_panel.h"

void MainWindow::setupHistoryDock()
{
    history_dock_ = new QDockWidget(tr("History"), this);
    history_dock_->setObjectName("HistoryDock");
    history_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    history_panel_ = new HistoryPanel(history_dock_);
    history_dock_->setWidget(history_panel_);
    addDockWidget(Qt::BottomDockWidgetArea, history_dock_);
    tabifyDockWidget(output_dock_, history_dock_);
    output_dock_->raise();
    window_menu_->addAction(history_dock_->toggleViewAction());
}

void MainWindow::updateHistoryPanel()
{
    if (history_panel_ == nullptr || history_panel_->historyList() == nullptr) {
        return;
    }

    history_panel_->historyList()->clear();
    const QStringList labels = context_.commandModule().historyLabels();
    if (labels.isEmpty()) {
        history_panel_->historyList()->addItem(tr("No edit history."));
        return;
    }

    for (const QString &label : labels) {
        history_panel_->historyList()->addItem(label);
    }
}
