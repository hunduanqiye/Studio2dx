#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSize>
#include <QSpinBox>
#include <QStatusBar>

#include <algorithm>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "ui/animation_panel.h"

void MainWindow::selectRuntimePreviewResolutionDocumentDesign()
{
    runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::DocumentDesign;
    saveRuntimePreviewResolutionSettings();
    refreshRuntimePreviewResolutionActions();
    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

void MainWindow::selectRuntimePreviewResolutionPreset(const QSize &size, const QString &presetId)
{
    if (!size.isValid()) {
        return;
    }

    runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::Preset;
    runtime_preview_preset_size_ = size;
    runtime_preview_preset_id_ = presetId;
    saveRuntimePreviewResolutionSettings();
    refreshRuntimePreviewResolutionActions();
    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

void MainWindow::selectRuntimePreviewResolutionCustom()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Runtime Preview Resolution"));
    auto *layout = new QFormLayout(&dialog);

    const QSize initialSize = runtime_preview_custom_size_.isValid()
                                  ? runtime_preview_custom_size_
                                  : runtimePreviewFrameSize();

    auto *widthSpin = new QSpinBox(&dialog);
    widthSpin->setRange(1, kRuntimePreviewResolutionUpperBound);
    widthSpin->setValue(initialSize.width());

    auto *heightSpin = new QSpinBox(&dialog);
    heightSpin->setRange(1, kRuntimePreviewResolutionUpperBound);
    heightSpin->setValue(initialSize.height());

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
        refreshRuntimePreviewResolutionActions();
        return;
    }

    runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::Custom;
    runtime_preview_custom_size_ = QSize(widthSpin->value(), heightSpin->value());
    saveRuntimePreviewResolutionSettings();
    refreshRuntimePreviewResolutionActions();
    statusBar()->showMessage(
        tr("Runtime preview resolution: %1").arg(runtimePreviewResolutionLabel()),
        3000);
}

QSize MainWindow::runtimePreviewFrameSize() const
{
    const QSize designSize(context_.documentModule().designWidth(), context_.documentModule().designHeight());
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Preset &&
        runtime_preview_preset_size_.isValid()) {
        return runtime_preview_preset_size_;
    }
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Custom &&
        runtime_preview_custom_size_.isValid()) {
        return runtime_preview_custom_size_;
    }
    return designSize.isValid() ? designSize : QSize(1280, 720);
}

QString MainWindow::runtimePreviewResolutionLabel() const
{
    const QSize size = runtimePreviewFrameSize();
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::DocumentDesign) {
        return tr("Design Size (%1 x %2)").arg(size.width()).arg(size.height());
    }
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Custom) {
        return tr("Custom (%1 x %2)").arg(size.width()).arg(size.height());
    }
    return QStringLiteral("%1 x %2").arg(size.width()).arg(size.height());
}

void MainWindow::loadRuntimePreviewResolutionSettings()
{
    QSettings settings;

    const int presetWidth = settings.value(kPreviewResolutionPresetWidthSettingsKey, 1280).toInt();
    const int presetHeight = settings.value(kPreviewResolutionPresetHeightSettingsKey, 720).toInt();
    if (presetWidth > 0 && presetHeight > 0) {
        runtime_preview_preset_size_ = QSize(presetWidth, presetHeight);
    }

    const int customWidth = settings.value(kPreviewResolutionCustomWidthSettingsKey, 1280).toInt();
    const int customHeight = settings.value(kPreviewResolutionCustomHeightSettingsKey, 720).toInt();
    if (customWidth > 0 && customHeight > 0) {
        runtime_preview_custom_size_ = QSize(customWidth, customHeight);
    }

    runtime_preview_preset_id_ = settings.value(kPreviewResolutionPresetIdSettingsKey, QStringLiteral("1280x720")).toString();
    const QString mode = settings.value(kPreviewResolutionModeSettingsKey, QStringLiteral("document")).toString();
    if (mode == "preset") {
        runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::Preset;
    } else if (mode == "custom") {
        runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::Custom;
    } else {
        runtime_preview_resolution_mode_ = RuntimePreviewResolutionMode::DocumentDesign;
    }
}

void MainWindow::saveRuntimePreviewResolutionSettings() const
{
    QSettings settings;
    QString mode = QStringLiteral("document");
    if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Preset) {
        mode = "preset";
    } else if (runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Custom) {
        mode = "custom";
    }

    settings.setValue(kPreviewResolutionModeSettingsKey, mode);
    settings.setValue(kPreviewResolutionPresetIdSettingsKey, runtime_preview_preset_id_);
    settings.setValue(kPreviewResolutionPresetWidthSettingsKey, runtime_preview_preset_size_.width());
    settings.setValue(kPreviewResolutionPresetHeightSettingsKey, runtime_preview_preset_size_.height());
    settings.setValue(kPreviewResolutionCustomWidthSettingsKey, runtime_preview_custom_size_.width());
    settings.setValue(kPreviewResolutionCustomHeightSettingsKey, runtime_preview_custom_size_.height());
}

void MainWindow::refreshRuntimePreviewResolutionActions()
{
    if (runtime_preview_resolution_document_action_ != nullptr) {
        runtime_preview_resolution_document_action_->setChecked(
            runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::DocumentDesign);
    }
    if (runtime_preview_resolution_custom_action_ != nullptr) {
        runtime_preview_resolution_custom_action_->setText(
            tr("Custom... (%1 x %2)").arg(runtime_preview_custom_size_.width()).arg(runtime_preview_custom_size_.height()));
        runtime_preview_resolution_custom_action_->setChecked(
            runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Custom);
    }

    if (runtime_preview_resolution_menu_ != nullptr) {
        const QList<QAction *> actions = runtime_preview_resolution_menu_->actions();
        for (QAction *action : actions) {
            if (action == nullptr || !action->property("runtimePreviewPreset").toBool()) {
                continue;
            }

            const int width = action->property("runtimePreviewWidth").toInt();
            const int height = action->property("runtimePreviewHeight").toInt();
            const QString presetId = action->property("runtimePreviewPresetId").toString();
            const bool selectedPreset = runtime_preview_resolution_mode_ == RuntimePreviewResolutionMode::Preset &&
                                        runtime_preview_preset_size_ == QSize(width, height) &&
                                        (runtime_preview_preset_id_.isEmpty() || runtime_preview_preset_id_ == presetId);
            action->setChecked(selectedPreset);
        }
    }
}

void MainWindow::showRuntimePreview()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    auto &projectModule = context_.projectModule();
    if (!projectModule.hasOpenProject()) {
        QMessageBox::information(this, tr("Runtime Preview"), tr("Open a project before running runtime preview."));
        return;
    }

    if (!projectModule.resourceRootAvailable()) {
        QMessageBox::warning(
            this,
            tr("Runtime Preview"),
            tr("resourceRoot is unavailable. Fix project settings before runtime preview."));
        return;
    }

    const QString previewProgramPath = runtimePreviewProgramPath();
    if (!QFileInfo::exists(previewProgramPath)) {
        QMessageBox::warning(
            this,
            tr("Runtime Preview"),
            tr("Runtime preview executable was not found.\n\nExpected path:\n%1")
                .arg(previewProgramPath));
        return;
    }

    QString errorMessage;
    if (!prepareRuntimePreviewPaths(&errorMessage)) {
        QMessageBox::warning(this, tr("Runtime Preview"), errorMessage);
        return;
    }

    if (!exportRuntimePreviewSnapshot(&errorMessage)) {
        QMessageBox::warning(this, tr("Runtime Preview"), errorMessage);
        return;
    }

    if (!signalRuntimePreviewReload(&errorMessage)) {
        QMessageBox::warning(this, tr("Runtime Preview"), errorMessage);
        return;
    }

    bool startedNow = false;
    bool restarted = false;
    if (!ensureRuntimePreviewProcessRunning(&startedNow, &restarted, &errorMessage)) {
        QMessageBox::warning(this, tr("Runtime Preview"), errorMessage);
        return;
    }

    if (startedNow) {
        statusBar()->showMessage(
            restarted
                ? tr("Runtime preview restarted (PID %1).").arg(runtime_preview_process_->processId())
                : tr("Runtime preview started (PID %1).").arg(runtime_preview_process_->processId()),
            4000);
        return;
    }

    statusBar()->showMessage(tr("Runtime preview reloaded."), 4000);
}

bool MainWindow::prepareRuntimePreviewPaths(QString *errorMessage)
{
    const QString previewDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/preview");
    if (!QDir().mkpath(previewDirectoryPath)) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Failed to prepare runtime preview directory.\n\n%1").arg(previewDirectoryPath);
        }
        return false;
    }

    runtime_preview_snapshot_path_ = QDir(previewDirectoryPath).filePath("runtime_preview.ui.json");
    runtime_preview_control_file_path_ = QDir(previewDirectoryPath).filePath("runtime_preview.control.json");
    return true;
}

bool MainWindow::exportRuntimePreviewSnapshot(QString *errorMessage)
{
    const DocumentOperationResult exportResult =
        context_.documentModule().exportDocument(runtime_preview_snapshot_path_);
    if (exportResult.success) {
        return true;
    }

    if (errorMessage != nullptr) {
        *errorMessage = tr("Failed to export runtime preview snapshot.\n\n%1").arg(exportResult.message);
    }
    return false;
}

bool MainWindow::signalRuntimePreviewReload(QString *errorMessage)
{
    const QSize frameSize = runtimePreviewFrameSize();
    ++runtime_preview_reload_sequence_;
    QJsonObject controlObject;
    controlObject.insert("reloadSequence", QString::number(runtime_preview_reload_sequence_));
    controlObject.insert("jsonPath", QFileInfo(runtime_preview_snapshot_path_).absoluteFilePath());
    controlObject.insert("resourceRootPath", QFileInfo(context_.projectModule().resourceRootPath()).absoluteFilePath());
    controlObject.insert("designWidth", context_.documentModule().designWidth());
    controlObject.insert("designHeight", context_.documentModule().designHeight());
    controlObject.insert("frameWidth", frameSize.width());
    controlObject.insert("frameHeight", frameSize.height());
    const int clipIndex =
        (animation_panel_ != nullptr && animation_panel_->clipCombo() != nullptr)
            ? std::max(0, animation_panel_->clipCombo()->currentIndex())
            : 0;
    controlObject.insert(
        "animationClipIndex",
        clipIndex);
    controlObject.insert("animationLoop", true);

    QFile controlFile(runtime_preview_control_file_path_);
    if (!controlFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Failed to write runtime preview control file.\n\n%1")
                                .arg(runtime_preview_control_file_path_);
        }
        return false;
    }

    controlFile.write(QJsonDocument(controlObject).toJson(QJsonDocument::Compact));
    controlFile.close();
    return true;
}

bool MainWindow::ensureRuntimePreviewProcessRunning(bool *startedNow, bool *restarted, QString *errorMessage)
{
    if (startedNow != nullptr) {
        *startedNow = false;
    }
    if (restarted != nullptr) {
        *restarted = false;
    }

    bool hadPreviousProcess = runtime_preview_process_ != nullptr;
    if (runtime_preview_process_ != nullptr &&
        runtime_preview_process_->state() == QProcess::Running) {
        if (runtime_preview_process_control_file_path_ ==
            QFileInfo(runtime_preview_control_file_path_).absoluteFilePath()) {
            return true;
        }
        stopRuntimePreviewProcess();
        hadPreviousProcess = true;
    }

    if (runtime_preview_process_ == nullptr) {
        runtime_preview_process_ = new QProcess(this);
    }

    runtime_preview_process_->setWorkingDirectory(QFileInfo(runtimePreviewProgramPath()).absolutePath());
    const QSize frameSize = runtimePreviewFrameSize();
    QStringList arguments;
    arguments << "--json" << QFileInfo(runtime_preview_snapshot_path_).absoluteFilePath();
    arguments << "--resource-root" << QFileInfo(context_.projectModule().resourceRootPath()).absoluteFilePath();
    arguments << "--width" << QString::number(context_.documentModule().designWidth());
    arguments << "--height" << QString::number(context_.documentModule().designHeight());
    arguments << "--frame-width" << QString::number(frameSize.width());
    arguments << "--frame-height" << QString::number(frameSize.height());
    arguments << "--control-file" << QFileInfo(runtime_preview_control_file_path_).absoluteFilePath();
    runtime_preview_process_control_file_path_ = QFileInfo(runtime_preview_control_file_path_).absoluteFilePath();
    runtime_preview_process_->start(runtimePreviewProgramPath(), arguments);

    if (!runtime_preview_process_->waitForStarted(5000)) {
        if (errorMessage != nullptr) {
            *errorMessage = tr("Failed to launch runtime preview executable.\n\n%1\n\n%2")
                                .arg(runtimePreviewProgramPath(), runtime_preview_process_->errorString());
        }
        return false;
    }

    if (startedNow != nullptr) {
        *startedNow = true;
    }
    if (restarted != nullptr) {
        *restarted = hadPreviousProcess;
    }
    return true;
}

void MainWindow::stopRuntimePreviewProcess()
{
    if (runtime_preview_process_ == nullptr) {
        return;
    }

    if (runtime_preview_process_->state() != QProcess::NotRunning) {
        runtime_preview_process_->terminate();
        if (!runtime_preview_process_->waitForFinished(2000)) {
            runtime_preview_process_->kill();
            runtime_preview_process_->waitForFinished(2000);
        }
    }

    runtime_preview_process_->deleteLater();
    runtime_preview_process_ = nullptr;
    runtime_preview_process_control_file_path_.clear();
}
