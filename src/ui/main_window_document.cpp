#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMenu>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSet>
#include <QSpinBox>
#include <QStatusBar>
#include <QStringList>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/command/command_module.h"
#include "modules/document/document_module.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/document_state.h"
#include "modules/document/document_storage.h"
#include "modules/document/node_model.h"
#include "modules/project/project_config.h"
#include "modules/project/project_module.h"
#include "modules/project/project_operation_result.h"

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
        const QString suggestedPath = QDir(suggestedDirectory).filePath("untitled.ui.json");
        targetFilePath = QFileDialog::getSaveFileName(
            this,
            tr("Save UI"),
            suggestedPath,
            tr("UI Files (*.ui.json);;JSON Files (*.json)"));
        if (targetFilePath.isEmpty()) {
            return;
        }
    }

    if (!targetFilePath.endsWith(".ui.json", Qt::CaseInsensitive) &&
        !targetFilePath.endsWith(".json", Qt::CaseInsensitive)) {
        targetFilePath += ".ui.json";
    }

    if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
        QMessageBox::warning(this, tr("Save UI Failed"), tr("UI files must stay inside the current project."));
        return;
    }

    handleDocumentResult(context_.documentModule().saveDocument(targetFilePath), tr("Save UI Failed"));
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
        suggestedPath = QDir(suggestedDirectory).filePath("untitled.ui.json");
    }

    QString targetFilePath = QFileDialog::getSaveFileName(
        this,
        tr("Save UI As"),
        suggestedPath,
        tr("UI Files (*.ui.json);;JSON Files (*.json)"));
    if (targetFilePath.isEmpty()) {
        return;
    }

    if (!targetFilePath.endsWith(".ui.json", Qt::CaseInsensitive) &&
        !targetFilePath.endsWith(".json", Qt::CaseInsensitive)) {
        targetFilePath += ".ui.json";
    }

    if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
        QMessageBox::warning(this, tr("Save UI Failed"), tr("UI files must stay inside the current project."));
        return;
    }

    handleDocumentResult(context_.documentModule().saveDocument(targetFilePath), tr("Save UI Failed"));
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
            tr("Close UI"),
            tr("The current UI document has unsaved changes."),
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
                    tr("Save UI"),
                    QDir(suggestedDirectory).filePath("untitled.ui.json"),
                    tr("UI Files (*.ui.json);;JSON Files (*.json)"));
                if (targetFilePath.isEmpty()) {
                    return;
                }

                if (!targetFilePath.endsWith(".ui.json", Qt::CaseInsensitive) &&
                    !targetFilePath.endsWith(".json", Qt::CaseInsensitive)) {
                    targetFilePath += ".ui.json";
                }

                if (!isPathInsideDirectory(targetFilePath, context_.projectModule().projectRootPath())) {
                    QMessageBox::warning(
                        this,
                        tr("Save UI Failed"),
                        tr("UI files must stay inside the current project."));
                    return;
                }
            }

            const DocumentOperationResult saveResult = documentModule.saveDocument(targetFilePath);
            if (!saveResult.success) {
                QMessageBox::warning(this, tr("Save UI Failed"), saveResult.message);
                refreshUiState();
                return;
            }
        }
    }

    documentModule.clear();
    context_.commandModule().clear();
    statusBar()->showMessage(tr("UI document closed."), 3000);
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

void MainWindow::exportDocument()
{
    const auto &project = context_.projectModule();
    if (!project.hasOpenProject()) {
        return;
    }

    if (context_.documentModule().hasOpenDocument() && context_.documentModule().isDirty()) {
        const QMessageBox::StandardButton saveChoice = QMessageBox::warning(
            this,
            tr("Unsaved Document"),
            tr("Current UI document has unsaved changes.\nSave before exporting all UI bundles?"),
            QMessageBox::Save | QMessageBox::Cancel,
            QMessageBox::Save);
        if (saveChoice != QMessageBox::Save) {
            statusBar()->showMessage(tr("Export cancelled."), 3000);
            return;
        }

        saveDocument();
        if (context_.documentModule().isDirty()) {
            statusBar()->showMessage(tr("Export cancelled because the current document was not saved."), 5000);
            return;
        }
    }

    if (!QDir(project.uiRootPath()).exists()) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("uiRoot is unavailable. Fix project settings before exporting."));
        return;
    }

    if (!project.resourceRootAvailable()) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("resourceRoot is unavailable. Fix project settings before exporting."));
        return;
    }

    QString defaultBundleRoot = project.exportRootPath();
    if (defaultBundleRoot.trimmed().isEmpty() || !QDir(defaultBundleRoot).exists()) {
        defaultBundleRoot = project.projectRootPath();
    }
    const QString bundleRootPath = QFileDialog::getExistingDirectory(
        this,
        tr("Export All UI Bundles"),
        defaultBundleRoot,
        QFileDialog::ShowDirsOnly);
    if (bundleRootPath.isEmpty()) {
        return;
    }

    auto normalizedAbsolutePath = [](const QString &path) {
        return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    };
    const QString normalizedBundleRootPath = normalizedAbsolutePath(bundleRootPath);
    QStringList protectedDirectories = {
        normalizedAbsolutePath(project.projectRootPath()),
        normalizedAbsolutePath(project.resourceRootPath()),
        normalizedAbsolutePath(project.uiRootPath())};
    if (protectedDirectories.contains(normalizedBundleRootPath)) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("Selected export directory is protected. Choose a dedicated bundle directory."));
        return;
    }

    QVector<QString> uiFilePaths;
    QDirIterator uiIterator(
        project.uiRootPath(),
        QStringList{"*.ui.json"},
        QDir::Files,
        QDirIterator::Subdirectories);
    while (uiIterator.hasNext()) {
        uiFilePaths.push_back(QFileInfo(uiIterator.next()).absoluteFilePath());
    }

    if (uiFilePaths.isEmpty()) {
        QMessageBox::information(
            this,
            tr("Export All UI Bundles"),
            tr("No UI files (*.ui.json) found under uiRoot."));
        return;
    }

    std::sort(uiFilePaths.begin(), uiFilePaths.end());

    QVector<BundleDocument> documents;
    documents.reserve(uiFilePaths.size());
    QHash<QString, QString> bundlePathOwners;
    QStringList loadFailures;
    QStringList bundlePathCollisions;
    QStringList absoluteIssues;
    QStringList outsideIssues;
    QStringList missingIssues;
    QSet<QString> allReferencedPaths;
    const QDir resourceRoot(project.resourceRootPath());
    for (const QString &uiFilePath : uiFilePaths) {
        DocumentState loadedState;
        const DocumentOperationResult loadResult = DocumentStorage::load(uiFilePath, &loadedState);
        if (!loadResult.success) {
            loadFailures << QString("%1 (%2)")
                               .arg(normalizedProjectRelativePath(project.projectRootPath(), uiFilePath), loadResult.message);
            continue;
        }

        QString bundleRelativeJsonPath = relativePathInsideDirectory(uiFilePath, project.resourceRootPath());
        if (bundleRelativeJsonPath.isEmpty()) {
            bundleRelativeJsonPath = QString("ui/%1").arg(QFileInfo(uiFilePath).fileName());
        }
        bundleRelativeJsonPath = normalizeResourcePath(bundleRelativeJsonPath);

        const QString existingOwner = bundlePathOwners.value(bundleRelativeJsonPath);
        if (!existingOwner.isEmpty() && existingOwner != uiFilePath) {
            bundlePathCollisions << QString("%1 <= %2, %3")
                                        .arg(bundleRelativeJsonPath,
                                             normalizedProjectRelativePath(project.projectRootPath(), existingOwner),
                                             normalizedProjectRelativePath(project.projectRootPath(), uiFilePath));
            continue;
        }
        bundlePathOwners.insert(bundleRelativeJsonPath, uiFilePath);

        QVector<MissingResourceRef> absoluteResources;
        QVector<MissingResourceRef> outsideResources;
        QVector<MissingResourceRef> missingResources;
        collectAbsoluteResourceRefs(loadedState.rootNodeModel, &absoluteResources);
        collectOutsideResourceRefs(loadedState.rootNodeModel, &outsideResources);
        collectMissingResourceRefs(loadedState.rootNodeModel, resourceRoot, &missingResources);

        auto appendIssueLines = [&project, &uiFilePath](const QVector<MissingResourceRef> &issues, QStringList *target) {
            if (target == nullptr) {
                return;
            }
            for (const MissingResourceRef &issue : issues) {
                target->push_back(QString("%1: %2.%3 -> %4")
                                      .arg(normalizedProjectRelativePath(project.projectRootPath(), uiFilePath),
                                           issue.nodeId,
                                           issue.fieldName,
                                           issue.resourcePath));
            }
        };
        appendIssueLines(absoluteResources, &absoluteIssues);
        appendIssueLines(outsideResources, &outsideIssues);
        appendIssueLines(missingResources, &missingIssues);

        QSet<QString> referencedPaths;
        collectReferencedResourcePaths(loadedState.rootNodeModel, &referencedPaths);
        allReferencedPaths.unite(referencedPaths);

        documents.push_back(BundleDocument{
            uiFilePath,
            normalizedProjectRelativePath(project.projectRootPath(), uiFilePath),
            bundleRelativeJsonPath,
            loadedState});
    }

    if (!loadFailures.isEmpty() || !bundlePathCollisions.isEmpty() ||
        !absoluteIssues.isEmpty() || !outsideIssues.isEmpty() || !missingIssues.isEmpty()) {
        QStringList details;
        auto appendTop = [&details](const QStringList &lines, int maxCount, const QString &header) {
            if (lines.isEmpty()) {
                return;
            }
            details << header;
            const int count = std::min(maxCount, static_cast<int>(lines.size()));
            for (int i = 0; i < count; ++i) {
                details << lines.at(i);
            }
        };
        appendTop(loadFailures, 20, tr("Load failures:"));
        appendTop(bundlePathCollisions, 20, tr("Bundle path collisions:"));
        appendTop(absoluteIssues, 20, tr("Absolute resource paths:"));
        appendTop(outsideIssues, 20, tr("Outside resourceRoot paths:"));
        appendTop(missingIssues, 20, tr("Missing resource files:"));

        QMessageBox::warning(
            this,
            tr("Export Validation"),
            tr("Export stopped.\nUI files scanned: %1\nLoad failures: %2\nBundle path collisions: %3\nAbsolute resource paths: %4\nOutside resourceRoot paths: %5\nMissing resource files: %6\n\n%7")
                .arg(uiFilePaths.size())
                .arg(loadFailures.size())
                .arg(bundlePathCollisions.size())
                .arg(absoluteIssues.size())
                .arg(outsideIssues.size())
                .arg(missingIssues.size())
                .arg(details.join('\n')));
        return;
    }

    if (documents.isEmpty()) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("No valid UI files found under uiRoot."));
        return;
    }

    const QDir bundleRoot(bundleRootPath);
    const QFileInfoList existingEntries =
        bundleRoot.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries, QDir::DirsFirst | QDir::Name);
    if (!existingEntries.isEmpty()) {
        const QMessageBox::StandardButton clearChoice = QMessageBox::warning(
            this,
            tr("Clear Export Directory"),
            tr("The selected export directory is not empty.\n\n%1\n\nClear all existing files before export?")
                .arg(QDir::toNativeSeparators(bundleRootPath)),
            QMessageBox::Yes | QMessageBox::Cancel,
            QMessageBox::Cancel);
        if (clearChoice != QMessageBox::Yes) {
            statusBar()->showMessage(tr("Export cancelled."), 3000);
            return;
        }

        QStringList clearFailures;
        if (!clearDirectoryContents(bundleRootPath, &clearFailures)) {
            QMessageBox::warning(
                this,
                tr("Export All UI Bundles Failed"),
                tr("Failed to clear export directory.\n\n%1")
                    .arg(clearFailures.join('\n')));
            return;
        }
    }

    QStringList saveFailures;
    for (const BundleDocument &document : documents) {
        const QString bundleJsonPath = QFileInfo(QDir(bundleRootPath).filePath(document.bundleRelativeJsonPath)).absoluteFilePath();
        const DocumentOperationResult saveResult = DocumentStorage::save(bundleJsonPath, document.state);
        if (!saveResult.success) {
            saveFailures << QString("%1 (%2)").arg(document.sourceProjectRelativePath, saveResult.message);
        }
    }
    if (!saveFailures.isEmpty()) {
        QMessageBox::warning(
            this,
            tr("Export All UI Bundles Failed"),
            tr("Some UI files failed to export.\n\n%1")
                .arg(saveFailures.mid(0, 20).join('\n')));
        return;
    }

    const PublishBundleResult copyResult =
        copyReferencedResourcesToDirectory(allReferencedPaths, project.resourceRootPath(), bundleRootPath);
    const bool hasFailures = copyResult.missingResourceCount > 0 || !copyResult.copyFailedPaths.isEmpty();

    QStringList summaryLines;
    summaryLines << tr("Bundle root: %1").arg(QDir::toNativeSeparators(bundleRootPath));
    summaryLines << tr("UI files exported: %1").arg(documents.size());
    summaryLines << tr("Resources copied: %1").arg(copyResult.copiedResourceCount);
    if (copyResult.missingResourceCount > 0) {
        summaryLines << tr("Missing resources skipped: %1").arg(copyResult.missingResourceCount);
    }
    if (!copyResult.copyFailedPaths.isEmpty()) {
        summaryLines << tr("Resource copy failures: %1").arg(copyResult.copyFailedPaths.size());
    }
    summaryLines << tr("loadFromJson examples:");
    const int previewCount = std::min(20, static_cast<int>(documents.size()));
    for (int i = 0; i < previewCount; ++i) {
        summaryLines << QString("  %1").arg(documents.at(i).bundleRelativeJsonPath);
    }

    if (hasFailures) {
        QMessageBox::warning(this, tr("Export All UI Bundles"), summaryLines.join('\n'));
    } else {
        statusBar()->showMessage(tr("All UI bundles exported."), 5000);
        QMessageBox::information(this, tr("Export All UI Bundles"), summaryLines.join('\n'));
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(bundleRootPath));
}

void MainWindow::setDesignResolution()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Design Resolution"));
    auto *layout = new QFormLayout(&dialog);

    auto *widthSpin = new QSpinBox(&dialog);
    widthSpin->setRange(1, 100000);
    widthSpin->setValue(context_.documentModule().designWidth());

    auto *heightSpin = new QSpinBox(&dialog);
    heightSpin->setRange(1, 100000);
    heightSpin->setValue(context_.documentModule().designHeight());

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);

    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(tr("Width"), widthSpin);
    layout->addRow(tr("Height"), heightSpin);
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    handleDocumentResult(
        context_.commandModule().setDesignResolution(widthSpin->value(), heightSpin->value()),
        tr("Update Design Resolution Failed"));
}

void MainWindow::switchOrientation()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    const int width = context_.documentModule().designWidth();
    const int height = context_.documentModule().designHeight();
    if (width == height) {
        statusBar()->showMessage(tr("Square design resolution has no alternate orientation."), 3000);
        return;
    }

    handleDocumentResult(
        context_.commandModule().setDesignResolution(height, width),
        tr("Switch Orientation Failed"));
}

void MainWindow::showStaticPreview()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Static Preview - %1").arg(context_.documentModule().displayName()));
    dialog.resize(960, 640);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *preview = new CanvasView(&dialog);
    preview->setDocumentModule(&context_.documentModule());
    preview->setResourceRootPath(context_.projectModule().resourceRootPath());
    preview->setFitMode(CanvasView::FitMode::FitWindow);
    preview->setSafeAreaPreviewEnabled(safe_area_preview_action_->isChecked());
    preview->setNodeLabelsVisible(node_labels_action_->isChecked());
    layout->addWidget(preview);

    dialog.exec();
}


