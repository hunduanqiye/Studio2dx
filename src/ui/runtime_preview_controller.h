#pragma once

#include <QSize>
#include <QString>
#include <QObject>

class QAction;
class AnimationPanel;
class ApplicationContext;
class QMenu;
class QProcess;
class QWidget;

class RuntimePreviewController : public QObject
{
public:
    struct RunResult
    {
        bool success = false;
        bool startedNow = false;
        bool restarted = false;
        qint64 processId = 0;
        QString errorMessage;
    };

    explicit RuntimePreviewController(ApplicationContext &context, QObject *parent = nullptr);
    ~RuntimePreviewController() override;

    void setAnimationPanel(AnimationPanel *panel);
    void setResolutionActions(QMenu *menu, QAction *documentAction, QAction *customAction);

    void selectResolutionDocumentDesign();
    void selectResolutionPreset(const QSize &size, const QString &presetId);
    bool selectResolutionCustom(QWidget *dialogParent);

    QSize frameSize() const;
    QString resolutionLabel() const;
    void loadResolutionSettings();
    void saveResolutionSettings() const;
    void refreshResolutionActions();

    RunResult runPreview();
    void stopPreviewProcess();

private:
    enum class ResolutionMode
    {
        DocumentDesign,
        Preset,
        Custom
    };

    bool preparePreviewPaths(QString *errorMessage);
    bool exportPreviewSnapshot(QString *errorMessage);
    bool signalPreviewReload(QString *errorMessage);
    bool ensurePreviewProcessRunning(bool *startedNow, bool *restarted, QString *errorMessage);

    ApplicationContext &context_;
    AnimationPanel *animation_panel_ = nullptr;
    QMenu *resolution_menu_ = nullptr;
    QAction *resolution_document_action_ = nullptr;
    QAction *resolution_custom_action_ = nullptr;
    QProcess *preview_process_ = nullptr;
    QString preview_snapshot_path_;
    QString preview_control_file_path_;
    QString preview_log_file_path_;
    QString preview_process_control_file_path_;
    qint64 preview_reload_sequence_ = 0;
    ResolutionMode resolution_mode_ = ResolutionMode::DocumentDesign;
    QSize preset_size_ = QSize(1280, 720);
    QString preset_id_ = QStringLiteral("1280x720");
    QSize custom_size_ = QSize(1280, 720);
};
