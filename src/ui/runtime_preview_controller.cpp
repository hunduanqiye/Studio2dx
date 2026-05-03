#include "ui/runtime_preview_controller.h"

#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>

#include <algorithm>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "ui/animation_panel.h"
#include "ui/main_window_helpers.h"

RuntimePreviewController::RuntimePreviewController(ApplicationContext &context, QObject *parent)
    : QObject(parent), context_(context)
{
}

RuntimePreviewController::~RuntimePreviewController()
{
    stopPreviewProcess();
}

void RuntimePreviewController::setAnimationPanel(AnimationPanel *panel)
{
    animation_panel_ = panel;
}

void RuntimePreviewController::setResolutionActions(QMenu *menu, QAction *documentAction, QAction *customAction)
{
    resolution_menu_ = menu;
    resolution_document_action_ = documentAction;
    resolution_custom_action_ = customAction;
}

void RuntimePreviewController::selectResolutionDocumentDesign()
{
    resolution_mode_ = ResolutionMode::DocumentDesign;
    saveResolutionSettings();
    refreshResolutionActions();
}

void RuntimePreviewController::selectResolutionPreset(const QSize &size, const QString &presetId)
{
    if (!size.isValid()) {
        return;
    }

    resolution_mode_ = ResolutionMode::Preset;
    preset_size_ = size;
    preset_id_ = presetId;
    saveResolutionSettings();
    refreshResolutionActions();
}

bool RuntimePreviewController::selectResolutionCustom(QWidget *dialogParent)
{
    QDialog dialog(dialogParent);
    dialog.setWindowTitle(QObject::tr("Runtime Preview Resolution"));
    auto *layout = new QFormLayout(&dialog);

    const QSize initialSize = custom_size_.isValid() ? custom_size_ : frameSize();

    auto *widthSpin = new QSpinBox(&dialog);
    widthSpin->setRange(1, kRuntimePreviewResolutionUpperBound);
    widthSpin->setValue(initialSize.width());

    auto *heightSpin = new QSpinBox(&dialog);
    heightSpin->setRange(1, kRuntimePreviewResolutionUpperBound);
    heightSpin->setValue(initialSize.height());

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(QObject::tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(QObject::tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);

    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(QObject::tr("Width"), widthSpin);
    layout->addRow(QObject::tr("Height"), heightSpin);
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        refreshResolutionActions();
        return false;
    }

    resolution_mode_ = ResolutionMode::Custom;
    custom_size_ = QSize(widthSpin->value(), heightSpin->value());
    saveResolutionSettings();
    refreshResolutionActions();
    return true;
}

QSize RuntimePreviewController::frameSize() const
{
    const QSize designSize(context_.documentModule().designWidth(), context_.documentModule().designHeight());
    if (resolution_mode_ == ResolutionMode::Preset && preset_size_.isValid()) {
        return preset_size_;
    }
    if (resolution_mode_ == ResolutionMode::Custom && custom_size_.isValid()) {
        return custom_size_;
    }
    return designSize.isValid() ? designSize : QSize(1280, 720);
}

QString RuntimePreviewController::resolutionLabel() const
{
    const QSize size = frameSize();
    if (resolution_mode_ == ResolutionMode::DocumentDesign) {
        return QObject::tr("Design Size (%1 x %2)").arg(size.width()).arg(size.height());
    }
    if (resolution_mode_ == ResolutionMode::Custom) {
        return QObject::tr("Custom (%1 x %2)").arg(size.width()).arg(size.height());
    }
    return QStringLiteral("%1 x %2").arg(size.width()).arg(size.height());
}

void RuntimePreviewController::loadResolutionSettings()
{
    QSettings settings;

    const int presetWidth = settings.value(kPreviewResolutionPresetWidthSettingsKey, 1280).toInt();
    const int presetHeight = settings.value(kPreviewResolutionPresetHeightSettingsKey, 720).toInt();
    if (presetWidth > 0 && presetHeight > 0) {
        preset_size_ = QSize(presetWidth, presetHeight);
    }

    const int customWidth = settings.value(kPreviewResolutionCustomWidthSettingsKey, 1280).toInt();
    const int customHeight = settings.value(kPreviewResolutionCustomHeightSettingsKey, 720).toInt();
    if (customWidth > 0 && customHeight > 0) {
        custom_size_ = QSize(customWidth, customHeight);
    }

    preset_id_ = settings.value(kPreviewResolutionPresetIdSettingsKey, QStringLiteral("1280x720")).toString();
    const QString mode = settings.value(kPreviewResolutionModeSettingsKey, QStringLiteral("document")).toString();
    if (mode == "preset") {
        resolution_mode_ = ResolutionMode::Preset;
    } else if (mode == "custom") {
        resolution_mode_ = ResolutionMode::Custom;
    } else {
        resolution_mode_ = ResolutionMode::DocumentDesign;
    }
}

void RuntimePreviewController::saveResolutionSettings() const
{
    QSettings settings;
    QString mode = QStringLiteral("document");
    if (resolution_mode_ == ResolutionMode::Preset) {
        mode = "preset";
    } else if (resolution_mode_ == ResolutionMode::Custom) {
        mode = "custom";
    }

    settings.setValue(kPreviewResolutionModeSettingsKey, mode);
    settings.setValue(kPreviewResolutionPresetIdSettingsKey, preset_id_);
    settings.setValue(kPreviewResolutionPresetWidthSettingsKey, preset_size_.width());
    settings.setValue(kPreviewResolutionPresetHeightSettingsKey, preset_size_.height());
    settings.setValue(kPreviewResolutionCustomWidthSettingsKey, custom_size_.width());
    settings.setValue(kPreviewResolutionCustomHeightSettingsKey, custom_size_.height());
}

void RuntimePreviewController::refreshResolutionActions()
{
    if (resolution_document_action_ != nullptr) {
        resolution_document_action_->setChecked(resolution_mode_ == ResolutionMode::DocumentDesign);
    }
    if (resolution_custom_action_ != nullptr) {
        resolution_custom_action_->setText(
            QObject::tr("Custom... (%1 x %2)").arg(custom_size_.width()).arg(custom_size_.height()));
        resolution_custom_action_->setChecked(resolution_mode_ == ResolutionMode::Custom);
    }

    if (resolution_menu_ != nullptr) {
        const QList<QAction *> actions = resolution_menu_->actions();
        for (QAction *action : actions) {
            if (action == nullptr || !action->property("runtimePreviewPreset").toBool()) {
                continue;
            }

            const int width = action->property("runtimePreviewWidth").toInt();
            const int height = action->property("runtimePreviewHeight").toInt();
            const QString presetId = action->property("runtimePreviewPresetId").toString();
            const bool selectedPreset = resolution_mode_ == ResolutionMode::Preset &&
                                        preset_size_ == QSize(width, height) &&
                                        (preset_id_.isEmpty() || preset_id_ == presetId);
            action->setChecked(selectedPreset);
        }
    }
}

RuntimePreviewController::RunResult RuntimePreviewController::runPreview()
{
    RunResult result;
    if (!context_.documentModule().hasOpenDocument()) {
        result.errorMessage = QObject::tr("No document is open for runtime preview.");
        return result;
    }

    auto &projectModule = context_.projectModule();
    if (!projectModule.hasOpenProject()) {
        result.errorMessage = QObject::tr("Open a project before running runtime preview.");
        return result;
    }

    if (!projectModule.resourceRootAvailable()) {
        result.errorMessage = QObject::tr("resourceRoot is unavailable. Fix project settings before runtime preview.");
        return result;
    }

    const QString previewProgramPath = runtimePreviewProgramPath();
    if (!QFileInfo::exists(previewProgramPath)) {
        result.errorMessage = QObject::tr("Runtime preview executable was not found.\n\nExpected path:\n%1")
                                  .arg(previewProgramPath);
        return result;
    }

    if (!preparePreviewPaths(&result.errorMessage)) {
        return result;
    }

    if (!exportPreviewSnapshot(&result.errorMessage)) {
        return result;
    }

    if (!signalPreviewReload(&result.errorMessage)) {
        return result;
    }

    if (!ensurePreviewProcessRunning(&result.startedNow, &result.restarted, &result.errorMessage)) {
        return result;
    }

    result.success = true;
    result.processId = preview_process_ != nullptr ? preview_process_->processId() : 0;
    return result;
}

bool RuntimePreviewController::preparePreviewPaths(QString *errorMessage)
{
    const QString previewDirectoryPath =
        QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/preview");
    if (!QDir().mkpath(previewDirectoryPath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QObject::tr("Failed to prepare runtime preview directory.\n\n%1").arg(previewDirectoryPath);
        }
        return false;
    }

    preview_snapshot_path_ = QDir(previewDirectoryPath).filePath("runtime_preview.scene.json");
    preview_control_file_path_ = QDir(previewDirectoryPath).filePath("runtime_preview.control.json");
    preview_log_file_path_ = QDir(previewDirectoryPath).filePath("runtime_preview.log");
    return true;
}

bool RuntimePreviewController::exportPreviewSnapshot(QString *errorMessage)
{
    const DocumentOperationResult exportResult =
        context_.documentModule().exportDocument(preview_snapshot_path_);
    if (exportResult.success) {
        return true;
    }

    if (errorMessage != nullptr) {
        *errorMessage = QObject::tr("Failed to export runtime preview snapshot.\n\n%1").arg(exportResult.message);
    }
    return false;
}

bool RuntimePreviewController::signalPreviewReload(QString *errorMessage)
{
    const QSize previewFrameSize = frameSize();
    ++preview_reload_sequence_;
    QJsonObject controlObject;
    controlObject.insert("reloadSequence", QString::number(preview_reload_sequence_));
    controlObject.insert("jsonPath", QFileInfo(preview_snapshot_path_).absoluteFilePath());
    controlObject.insert("resourceRootPath", QFileInfo(context_.projectModule().resourceRootPath()).absoluteFilePath());
    controlObject.insert("designWidth", context_.documentModule().designWidth());
    controlObject.insert("designHeight", context_.documentModule().designHeight());
    controlObject.insert("frameWidth", previewFrameSize.width());
    controlObject.insert("frameHeight", previewFrameSize.height());
    const int clipIndex =
        (animation_panel_ != nullptr && animation_panel_->clipCombo() != nullptr)
            ? std::max(0, animation_panel_->clipCombo()->currentIndex())
            : 0;
    controlObject.insert("animationClipIndex", clipIndex);
    controlObject.insert("animationLoop", true);

    QFile controlFile(preview_control_file_path_);
    if (!controlFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorMessage != nullptr) {
            *errorMessage = QObject::tr("Failed to write runtime preview control file.\n\n%1")
                                .arg(preview_control_file_path_);
        }
        return false;
    }

    controlFile.write(QJsonDocument(controlObject).toJson(QJsonDocument::Compact));
    controlFile.close();
    return true;
}

bool RuntimePreviewController::ensurePreviewProcessRunning(bool *startedNow, bool *restarted, QString *errorMessage)
{
    if (startedNow != nullptr) {
        *startedNow = false;
    }
    if (restarted != nullptr) {
        *restarted = false;
    }

    bool hadPreviousProcess = preview_process_ != nullptr;
    if (preview_process_ != nullptr &&
        preview_process_->state() == QProcess::Running) {
        if (preview_process_control_file_path_ ==
            QFileInfo(preview_control_file_path_).absoluteFilePath()) {
            return true;
        }
        stopPreviewProcess();
        hadPreviousProcess = true;
    }

    if (preview_process_ == nullptr) {
        preview_process_ = new QProcess(this);
    }

    const QString programPath = runtimePreviewProgramPath();
    preview_process_->setWorkingDirectory(QFileInfo(programPath).absolutePath());
    if (!preview_log_file_path_.isEmpty()) {
        preview_process_->setStandardOutputFile(preview_log_file_path_, QIODevice::Append);
        preview_process_->setStandardErrorFile(preview_log_file_path_, QIODevice::Append);
    }
    const QSize previewFrameSize = frameSize();
    QStringList arguments;
    arguments << "--json" << QFileInfo(preview_snapshot_path_).absoluteFilePath();
    arguments << "--resource-root" << QFileInfo(context_.projectModule().resourceRootPath()).absoluteFilePath();
    arguments << "--width" << QString::number(context_.documentModule().designWidth());
    arguments << "--height" << QString::number(context_.documentModule().designHeight());
    arguments << "--frame-width" << QString::number(previewFrameSize.width());
    arguments << "--frame-height" << QString::number(previewFrameSize.height());
    arguments << "--control-file" << QFileInfo(preview_control_file_path_).absoluteFilePath();
    preview_process_control_file_path_ = QFileInfo(preview_control_file_path_).absoluteFilePath();
    preview_process_->start(programPath, arguments);

    if (!preview_process_->waitForStarted(5000)) {
        if (errorMessage != nullptr) {
            *errorMessage = QObject::tr("Failed to launch runtime preview executable.\n\n%1\n\n%2")
                                .arg(programPath, preview_process_->errorString());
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

void RuntimePreviewController::stopPreviewProcess()
{
    if (preview_process_ == nullptr) {
        return;
    }

    if (preview_process_->state() != QProcess::NotRunning) {
        preview_process_->terminate();
        if (!preview_process_->waitForFinished(2000)) {
            preview_process_->kill();
            preview_process_->waitForFinished(2000);
        }
    }

    delete preview_process_;
    preview_process_ = nullptr;
    preview_process_control_file_path_.clear();
}
