#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>

class AnimationPanel;
class ApplicationContext;
class CanvasView;
class QStatusBar;
class QTimer;
class QWidget;
struct DocumentOperationResult;

class AnimationEditorController : public QObject
{
public:
    using DocumentResultCallback = void (*)(void *, const DocumentOperationResult &, const QString &);

    explicit AnimationEditorController(ApplicationContext &context, QObject *parent = nullptr);

    void bindUi(
        AnimationPanel *panel,
        CanvasView *canvasView,
        QWidget *dialogParent,
        QStatusBar *statusBar,
        void *documentResultContext,
        DocumentResultCallback documentResultCallback);
    void wirePanelSignals();

    void updatePanel();
    void applyCurrentClip(const QJsonObject &clip);
    void addKeyframe();
    void addEvent();
    void preview();
    void play();
    void pause();
    void stop();
    void advancePlayback();
    void handleDocumentClosed();
    void refreshPlaybackControls();

private:
    bool hasTimelineItems(const QJsonObject &clip) const;
    void applyPreviewFrame(const QJsonObject &clip, int frame, bool showStatusMessage);
    void submitDocumentResult(const DocumentOperationResult &result, const QString &failureTitle) const;

    ApplicationContext &context_;
    AnimationPanel *panel_ = nullptr;
    CanvasView *canvas_view_ = nullptr;
    QWidget *dialog_parent_ = nullptr;
    QStatusBar *status_bar_ = nullptr;
    void *document_result_context_ = nullptr;
    DocumentResultCallback document_result_callback_ = nullptr;
    QTimer *playback_timer_ = nullptr;
    bool playback_running_ = false;
    bool playback_paused_ = false;
    QElapsedTimer playback_elapsed_timer_;
    double playback_accumulated_ms_ = 0.0;
    bool signals_wired_ = false;
};
