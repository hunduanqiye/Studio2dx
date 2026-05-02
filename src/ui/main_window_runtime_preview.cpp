#include "ui/main_window.h"

#include <QMessageBox>
#include <QStatusBar>

#include "app/application_context.h"
#include "ui/runtime_preview_controller.h"

void MainWindow::selectRuntimePreviewResolutionDocumentDesign()
{
    runtime_preview_controller_->selectResolutionDocumentDesign();
    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

void MainWindow::selectRuntimePreviewResolutionPreset(const QSize &size, const QString &presetId)
{
    runtime_preview_controller_->selectResolutionPreset(size, presetId);
    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

void MainWindow::selectRuntimePreviewResolutionCustom()
{
    if (!runtime_preview_controller_->selectResolutionCustom(this)) {
        return;
    }

    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

QSize MainWindow::runtimePreviewFrameSize() const
{
    return runtime_preview_controller_->frameSize();
}

QString MainWindow::runtimePreviewResolutionLabel() const
{
    return runtime_preview_controller_->resolutionLabel();
}

void MainWindow::loadRuntimePreviewResolutionSettings()
{
    runtime_preview_controller_->loadResolutionSettings();
}

void MainWindow::saveRuntimePreviewResolutionSettings() const
{
    runtime_preview_controller_->saveResolutionSettings();
}

void MainWindow::refreshRuntimePreviewResolutionActions()
{
    runtime_preview_controller_->refreshResolutionActions();
}

void MainWindow::showRuntimePreview()
{
    if (context_.documentModule().hasOpenDocument() && context_.documentModule().isPrefabDocument()) {
        QMessageBox::warning(this, tr("Runtime Preview"), tr("Runtime preview is unavailable while editing a prefab asset."));
        return;
    }

    const RuntimePreviewController::RunResult result = runtime_preview_controller_->runPreview();
    if (!result.success) {
        QMessageBox::warning(this, tr("Runtime Preview"), result.errorMessage);
        return;
    }

    if (result.startedNow) {
        statusBar()->showMessage(
            result.restarted
                ? tr("Runtime preview restarted (PID %1).").arg(result.processId)
                : tr("Runtime preview started (PID %1).").arg(result.processId),
            4000);
        return;
    }

    statusBar()->showMessage(tr("Runtime preview reloaded."), 4000);
}

void MainWindow::stopRuntimePreviewProcess()
{
    runtime_preview_controller_->stopPreviewProcess();
}
