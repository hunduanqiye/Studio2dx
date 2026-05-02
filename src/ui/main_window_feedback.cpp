#include "ui/main_window.h"

#include <QMessageBox>
#include <QStatusBar>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "modules/project/project_operation_result.h"

void MainWindow::handleDocumentResult(const DocumentOperationResult &result, const QString &failureTitle)
{
    if (!result.success) {
        QMessageBox::warning(this, failureTitle, result.message);
        scheduleUiRefresh();
        return;
    }

    statusBar()->showMessage(result.message, result.warningOnly ? 8000 : 5000);
    scheduleUiRefresh();
}

void MainWindow::handleProjectResult(const ProjectOperationResult &result, const QString &failureTitle)
{
    if (!result.success) {
        QMessageBox::warning(this, failureTitle, result.message);
        scheduleUiRefresh();
        return;
    }

    if (context_.documentModule().hasOpenDocument()) {
        context_.documentModule().clear();
    }
    context_.commandModule().clear();
    addRecentProjectPath(context_.projectModule().projectRootPath());
    refreshFavoriteProjectsMenu();
    statusBar()->showMessage(result.message, result.warningOnly ? 8000 : 5000);
    if (result.warningOnly) {
        QMessageBox::warning(this, tr("Project Opened With Warnings"), result.message);
    }
    refreshComponentTemplates();
    scheduleUiRefresh();
}

void MainWindow::showPlaceholderMessage(const QString &message)
{
    statusBar()->showMessage(message, 5000);
    updateModuleSummary();
}
