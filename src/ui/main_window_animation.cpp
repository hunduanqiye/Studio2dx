#include "ui/main_window.h"

#include <QDockWidget>
#include <QMenu>

#include "modules/canvas/canvas_view.h"
#include "modules/document/document_operation_result.h"
#include "ui/animation_editor_controller.h"
#include "ui/animation_panel.h"
#include "ui/runtime_preview_controller.h"

void MainWindow::setupAnimationDock()
{
    animation_dock_ = new QDockWidget(tr("Animation"), this);
    animation_dock_->setObjectName("AnimationDock");
    animation_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

    animation_panel_ = new AnimationPanel(animation_dock_);
    animation_controller_->bindUi(
        animation_panel_,
        canvas_view_,
        this,
        statusBar(),
        this,
        [](void *context, const DocumentOperationResult &result, const QString &failureTitle) {
            if (context == nullptr) {
                return;
            }
            static_cast<MainWindow *>(context)->handleDocumentResult(result, failureTitle);
        });
    animation_controller_->wirePanelSignals();
    runtime_preview_controller_->setAnimationPanel(animation_panel_);
    animation_dock_->setWidget(animation_panel_);
    addDockWidget(Qt::BottomDockWidgetArea, animation_dock_);
    tabifyDockWidget(output_dock_, animation_dock_);
    output_dock_->raise();
    window_menu_->addAction(animation_dock_->toggleViewAction());
}
