#include "ui/main_window.h"

#include <QDir>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QStatusBar>

#include "app/application_context.h"
#include "modules/document/document_module.h"
#include "modules/document/document_operation_result.h"

namespace
{
constexpr const char *kDefaultSceneDocumentName = "untitled.scene.json";
constexpr const char *kDefaultPrefabDocumentName = "untitled.prefab.json";

QString sceneDocumentFileFilter()
{
    return MainWindow::tr("Scene/UI Files (*.scene.json *.ui.json);;JSON Files (*.json)");
}

QString prefabDocumentFileFilter()
{
    return MainWindow::tr("Prefab Files (*.prefab.json);;JSON Files (*.json)");
}

bool hasSupportedEditorDocumentExtension(const QString &filePath)
{
    return filePath.endsWith(".scene.json", Qt::CaseInsensitive) ||
           filePath.endsWith(".prefab.json", Qt::CaseInsensitive) ||
           filePath.endsWith(".ui.json", Qt::CaseInsensitive) ||
           filePath.endsWith(".json", Qt::CaseInsensitive);
}
}

void MainWindow::saveDocument()
{
    QString targetFilePath = context_.documentModule().currentFilePath();
    if (targetFilePath.isEmpty()) {
        QString suggestedDirectory = context_.projectModule().uiRootPath();
        if (!QDir(suggestedDirectory).exists()) {
            suggestedDirectory = context_.projectModule().resourceRootPath();
        }
        if (!QDir(suggestedDirectory).exists()) {
            suggestedDirectory = context_.projectModule().projectRootPath();
        }
        const QString suggestedPath = QDir(suggestedDirectory).filePath(
            context_.documentModule().isPrefabDocument() ? kDefaultPrefabDocumentName : kDefaultSceneDocumentName);
        targetFilePath = QFileDialog::getSaveFileName(
            this,
            context_.documentModule().isPrefabDocument() ? tr("Save Prefab") : tr("Save Scene/UI"),
            suggestedPath,
            context_.documentModule().isPrefabDocument() ? prefabDocumentFileFilter() : sceneDocumentFileFilter());
        if (targetFilePath.isEmpty()) {
            return;
        }
    }

    if (!hasSupportedEditorDocumentExtension(targetFilePath)) {
        targetFilePath += context_.documentModule().isPrefabDocument() ? ".prefab.json" : ".scene.json";
    }

    if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
        QMessageBox::warning(
            this,
            context_.documentModule().isPrefabDocument() ? tr("Save Prefab Failed") : tr("Save Scene/UI Failed"),
            tr("Editor assets must stay inside the current project."));
        return;
    }

    handleDocumentResult(
        context_.documentModule().saveDocument(targetFilePath),
        context_.documentModule().isPrefabDocument() ? tr("Save Prefab Failed") : tr("Save Scene/UI Failed"));
}

void MainWindow::saveDocumentAs()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    QString suggestedPath = context_.documentModule().currentFilePath();
    if (suggestedPath.isEmpty()) {
        QString suggestedDirectory = context_.projectModule().uiRootPath();
        if (!QDir(suggestedDirectory).exists()) {
            suggestedDirectory = context_.projectModule().resourceRootPath();
        }
        if (!QDir(suggestedDirectory).exists()) {
            suggestedDirectory = context_.projectModule().projectRootPath();
        }
        suggestedPath = QDir(suggestedDirectory).filePath(
            context_.documentModule().isPrefabDocument() ? kDefaultPrefabDocumentName : kDefaultSceneDocumentName);
    }

    QString targetFilePath = QFileDialog::getSaveFileName(
        this,
        context_.documentModule().isPrefabDocument() ? tr("Save Prefab As") : tr("Save Scene/UI As"),
        suggestedPath,
        context_.documentModule().isPrefabDocument() ? prefabDocumentFileFilter() : sceneDocumentFileFilter());
    if (targetFilePath.isEmpty()) {
        return;
    }

    if (!hasSupportedEditorDocumentExtension(targetFilePath)) {
        targetFilePath += context_.documentModule().isPrefabDocument() ? ".prefab.json" : ".scene.json";
    }

    if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
        QMessageBox::warning(
            this,
            context_.documentModule().isPrefabDocument() ? tr("Save Prefab Failed") : tr("Save Scene/UI Failed"),
            tr("Editor assets must stay inside the current project."));
        return;
    }

    handleDocumentResult(
        context_.documentModule().saveDocument(targetFilePath),
        context_.documentModule().isPrefabDocument() ? tr("Save Prefab Failed") : tr("Save Scene/UI Failed"));
}

void MainWindow::closeDocument()
{
    DocumentModule &documentModule = context_.documentModule();
    if (!documentModule.hasOpenDocument()) {
        return;
    }

    if (documentModule.isDirty()) {
        const QMessageBox::StandardButton choice = QMessageBox::warning(
            this,
            documentModule.isPrefabDocument() ? tr("Close Prefab") : tr("Close Scene/UI"),
            documentModule.isPrefabDocument()
                ? tr("The current prefab has unsaved changes.")
                : tr("The current Scene/UI document has unsaved changes."),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);

        if (choice == QMessageBox::Cancel) {
            return;
        }

        if (choice == QMessageBox::Save) {
            QString targetFilePath = documentModule.currentFilePath();
            if (targetFilePath.isEmpty()) {
                QString suggestedDirectory = context_.projectModule().uiRootPath();
                if (!QDir(suggestedDirectory).exists()) {
                    suggestedDirectory = context_.projectModule().resourceRootPath();
                }
                if (!QDir(suggestedDirectory).exists()) {
                    suggestedDirectory = context_.projectModule().projectRootPath();
                }
                targetFilePath = QFileDialog::getSaveFileName(
                    this,
                    documentModule.isPrefabDocument() ? tr("Save Prefab") : tr("Save Scene/UI"),
                    QDir(suggestedDirectory).filePath(
                        documentModule.isPrefabDocument() ? kDefaultPrefabDocumentName : kDefaultSceneDocumentName),
                    documentModule.isPrefabDocument() ? prefabDocumentFileFilter() : sceneDocumentFileFilter());
                if (targetFilePath.isEmpty()) {
                    return;
                }

                if (!hasSupportedEditorDocumentExtension(targetFilePath)) {
                    targetFilePath += documentModule.isPrefabDocument() ? ".prefab.json" : ".scene.json";
                }

                if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
                    QMessageBox::warning(
                        this,
                        documentModule.isPrefabDocument() ? tr("Save Prefab Failed") : tr("Save Scene/UI Failed"),
                        tr("Editor assets must stay inside the current project."));
                    return;
                }
            }

            const DocumentOperationResult saveResult = documentModule.saveDocument(targetFilePath);
            if (!saveResult.success) {
                QMessageBox::warning(
                    this,
                    documentModule.isPrefabDocument() ? tr("Save Prefab Failed") : tr("Save Scene/UI Failed"),
                    saveResult.message);
                refreshUiState();
                return;
            }
        }
    }

    documentModule.clear();
    context_.commandModule().clear();
    statusBar()->showMessage(tr("Editor asset closed."), 3000);
    refreshUiState();
}

void MainWindow::recoverAutoSavedDocument()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString autosaveDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/autosave");
    const QDir autosaveDirectory(autosaveDirectoryPath);
    const QStringList backups = autosaveDirectory.entryList(QStringList{"*.autosave"}, QDir::Files, QDir::Time);
    if (backups.isEmpty()) {
        QMessageBox::information(this, tr("Recover Autosave"), tr("No autosave backups found."));
        return;
    }

    bool confirmed = false;
    const QString selectedBackup = QInputDialog::getItem(
        this,
        tr("Recover Autosave"),
        tr("Backup"),
        backups,
        0,
        false,
        &confirmed);
    if (!confirmed || selectedBackup.isEmpty()) {
        return;
    }

    const DocumentOperationResult result =
        context_.documentModule().openDocument(autosaveDirectory.filePath(selectedBackup));
    if (result.success) {
        context_.commandModule().clear();
    }
    handleDocumentResult(result, tr("Recover Autosave Failed"));
}
