#include "ui/animation_editor_controller.h"

#include <QCheckBox>
#include <QComboBox>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>

#include <algorithm>
#include <cmath>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"
#include "ui/animation_panel.h"
#include "ui/main_window_helpers.h"

AnimationEditorController::AnimationEditorController(ApplicationContext &context, QObject *parent)
    : QObject(parent), context_(context)
{
}

void AnimationEditorController::bindUi(
    AnimationPanel *panel,
    CanvasView *canvasView,
    QWidget *dialogParent,
    QStatusBar *statusBar,
    void *documentResultContext,
    DocumentResultCallback documentResultCallback)
{
    panel_ = panel;
    canvas_view_ = canvasView;
    dialog_parent_ = dialogParent;
    status_bar_ = statusBar;
    document_result_context_ = documentResultContext;
    document_result_callback_ = documentResultCallback;
}

void AnimationEditorController::wirePanelSignals()
{
    if (signals_wired_ || panel_ == nullptr) {
        return;
    }
    signals_wired_ = true;

    connect(panel_->addKeyframeButton(), &QPushButton::clicked, this, &AnimationEditorController::addKeyframe);
    connect(panel_->addEventButton(), &QPushButton::clicked, this, &AnimationEditorController::addEvent);
    connect(panel_->previewButton(), &QPushButton::clicked, this, &AnimationEditorController::preview);
    connect(panel_->playButton(), &QPushButton::clicked, this, &AnimationEditorController::play);
    connect(panel_->pauseButton(), &QPushButton::clicked, this, &AnimationEditorController::pause);
    connect(panel_->stopButton(), &QPushButton::clicked, this, &AnimationEditorController::stop);

    connect(panel_->newClipButton(), &QPushButton::clicked, this, [this]() {
        if (!context_.documentModule().hasOpenDocument()) {
            return;
        }

        QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
        QJsonObject clip = createDefaultAnimationClip();
        clip.insert("name", QString("Clip %1").arg(animations.size() + 1));
        animations.push_back(clip);
        submitDocumentResult(context_.commandModule().setAnimations(animations), QObject::tr("Add Animation Clip Failed"));
        if (panel_->clipCombo() != nullptr) {
            panel_->clipCombo()->setCurrentIndex(animations.size() - 1);
        }
    });

    connect(panel_->clipCombo(), &QComboBox::currentIndexChanged, this, [this]() {
        if (playback_running_ || playback_paused_) {
            stop();
        }
        updatePanel();
    });

    connect(panel_->clipNameEdit(), &QLineEdit::editingFinished, this, [this]() {
        if (!context_.documentModule().hasOpenDocument()) {
            return;
        }

        QJsonObject clip = animationClipAt(context_.documentModule().animations(), panel_->clipCombo()->currentIndex());
        clip.insert(
            "name",
            panel_->clipNameEdit()->text().trimmed().isEmpty()
                ? QString("Clip %1").arg(panel_->clipCombo()->currentIndex() + 1)
                : panel_->clipNameEdit()->text().trimmed());
        applyCurrentClip(clip);
    });

    connect(panel_->fpsSpin(), &QSpinBox::valueChanged, this, [this](int value) {
        QJsonObject clip = animationClipAt(context_.documentModule().animations(), panel_->clipCombo()->currentIndex());
        clip.insert("fps", value);
        applyCurrentClip(clip);
    });

    connect(panel_->durationSpin(), &QSpinBox::valueChanged, this, [this](int value) {
        QJsonObject clip = animationClipAt(context_.documentModule().animations(), panel_->clipCombo()->currentIndex());
        clip.insert("durationFrames", value);
        if (panel_->frameSpin() != nullptr) {
            panel_->frameSpin()->setMaximum(value);
        }
        applyCurrentClip(clip);
    });

    if (playback_timer_ == nullptr) {
        playback_timer_ = new QTimer(this);
        playback_timer_->setTimerType(Qt::PreciseTimer);
        connect(playback_timer_, &QTimer::timeout, this, &AnimationEditorController::advancePlayback);
    }

    const auto syncCurveForCurrentFrame = [this]() {
        if (panel_ == nullptr ||
            panel_->curveCombo() == nullptr ||
            panel_->frameSpin() == nullptr ||
            panel_->clipCombo() == nullptr ||
            !context_.documentModule().hasOpenDocument()) {
            return;
        }

        QString targetNodeId;
        if (panel_->timelineList() != nullptr) {
            QListWidgetItem *current = panel_->timelineList()->currentItem();
            if (current != nullptr &&
                current->data(kTimelineKindRole).toString() == "keyframe" &&
                current->data(kTimelineFrameRole).toInt() == panel_->frameSpin()->value()) {
                targetNodeId = current->data(kTimelineNodeIdRole).toString();
            }
        }

        if (targetNodeId.isEmpty()) {
            const NodeModel *selectedNode = context_.documentModule().selectedNode();
            if (selectedNode != nullptr) {
                targetNodeId = selectedNode->nodeId;
            }
        }

        QString curve = QStringLiteral("Linear");
        if (!targetNodeId.isEmpty()) {
            const QJsonObject clip = animationClipAt(
                context_.documentModule().animations(),
                panel_->clipCombo()->currentIndex());
            for (const QJsonValue &value : clip.value("keyframes").toArray()) {
                if (!value.isObject()) {
                    continue;
                }
                const QJsonObject keyframe = value.toObject();
                if (keyframe.value("nodeId").toString() == targetNodeId &&
                    keyframe.value("frame").toInt(0) == panel_->frameSpin()->value()) {
                    curve = normalizedAnimationCurve(keyframe.value("curve").toString("Linear"));
                    break;
                }
            }
        }

        panel_->curveCombo()->blockSignals(true);
        const int curveIndex = panel_->curveCombo()->findText(curve);
        panel_->curveCombo()->setCurrentIndex(curveIndex >= 0 ? curveIndex : 0);
        panel_->curveCombo()->blockSignals(false);
    };

    connect(panel_->timelineList(), &QListWidget::currentItemChanged, this, [this, syncCurveForCurrentFrame](QListWidgetItem *current) {
        if (current == nullptr || !current->data(kTimelineFrameRole).isValid()) {
            return;
        }

        panel_->frameSpin()->setValue(current->data(kTimelineFrameRole).toInt());
        syncCurveForCurrentFrame();
    });

    connect(panel_->frameSpin(), &QSpinBox::valueChanged, this, [syncCurveForCurrentFrame](int) {
        syncCurveForCurrentFrame();
    });

    connect(panel_->curveCombo(), &QComboBox::currentTextChanged, this, [this](const QString &curve) {
        if (!context_.documentModule().hasOpenDocument() || panel_->timelineList() == nullptr) {
            return;
        }

        QListWidgetItem *current = panel_->timelineList()->currentItem();
        if (current == nullptr || current->data(kTimelineKindRole).toString() != "keyframe") {
            return;
        }

        QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
        int clipIndex = panel_->clipCombo()->currentIndex();
        if (clipIndex < 0 || clipIndex >= animations.size()) {
            clipIndex = 0;
        }

        QJsonObject clip = animations.at(clipIndex).toObject();
        QJsonArray keyframes;
        const QString nodeId = current->data(kTimelineNodeIdRole).toString();
        const int frame = current->data(kTimelineFrameRole).toInt();
        for (const QJsonValue &value : clip.value("keyframes").toArray()) {
            if (!value.isObject()) {
                continue;
            }
            QJsonObject keyframe = value.toObject();
            if (keyframe.value("nodeId").toString() == nodeId && keyframe.value("frame").toInt(0) == frame) {
                keyframe.insert("curve", normalizedAnimationCurve(curve));
            }
            keyframes.push_back(keyframe);
        }
        clip.insert("keyframes", sortedKeyframes(keyframes));
        animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
        submitDocumentResult(context_.commandModule().setAnimations(animations), QObject::tr("Update Keyframe Curve Failed"));
    });
}

void AnimationEditorController::updatePanel()
{
    if (panel_ == nullptr || panel_->timelineList() == nullptr ||
        panel_->clipCombo() == nullptr || panel_->clipNameEdit() == nullptr ||
        panel_->fpsSpin() == nullptr || panel_->durationSpin() == nullptr ||
        panel_->frameSpin() == nullptr) {
        return;
    }

    const bool hasDocument = context_.documentModule().hasOpenDocument();
    panel_->timelineList()->clear();
    if (!hasDocument) {
        panel_->clipCombo()->clear();
        refreshPlaybackControls();
        return;
    }

    const int previousIndex = std::max(0, panel_->clipCombo()->currentIndex());
    const QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    const int clipIndex = std::min(previousIndex, static_cast<int>(animations.size()) - 1);
    const QJsonObject clip = animations.at(clipIndex).toObject();

    panel_->clipCombo()->blockSignals(true);
    panel_->clipCombo()->clear();
    for (int index = 0; index < animations.size(); ++index) {
        panel_->clipCombo()->addItem(animations.at(index).toObject().value("name").toString(QString("Clip %1").arg(index + 1)));
    }
    panel_->clipCombo()->setCurrentIndex(clipIndex);
    panel_->clipCombo()->blockSignals(false);

    panel_->clipNameEdit()->blockSignals(true);
    panel_->clipNameEdit()->setText(clip.value("name").toString("Default"));
    panel_->clipNameEdit()->blockSignals(false);

    panel_->fpsSpin()->blockSignals(true);
    panel_->fpsSpin()->setValue(clip.value("fps").toInt(60));
    panel_->fpsSpin()->blockSignals(false);

    const int durationFrames = clip.value("durationFrames").toInt(120);
    panel_->durationSpin()->blockSignals(true);
    panel_->durationSpin()->setValue(durationFrames);
    panel_->durationSpin()->blockSignals(false);

    panel_->frameSpin()->setMaximum(durationFrames);

    struct TimelineRow
    {
        int frame = 0;
        QString label;
        QString kind;
        QString nodeId;
    };
    QVector<TimelineRow> rows;
    const QJsonArray keyframes = clip.value("keyframes").toArray();
    for (const QJsonValue &value : keyframes) {
        if (value.isObject()) {
            const QJsonObject item = value.toObject();
            rows.push_back({
                item.value("frame").toInt(0),
                timelineItemLabel(item, "keyframe"),
                "keyframe",
                item.value("nodeId").toString()});
        }
    }
    const QJsonArray events = clip.value("events").toArray();
    for (const QJsonValue &value : events) {
        if (value.isObject()) {
            const QJsonObject item = value.toObject();
            rows.push_back({item.value("frame").toInt(0), timelineItemLabel(item, "event"), "event", QString()});
        }
    }

    std::sort(rows.begin(), rows.end(), [](const TimelineRow &left, const TimelineRow &right) {
        return left.frame < right.frame;
    });

    if (rows.isEmpty()) {
        panel_->timelineList()->addItem(QObject::tr("No timeline items."));
        refreshPlaybackControls();
        return;
    }

    for (const TimelineRow &row : rows) {
        auto *item = new QListWidgetItem(row.label, panel_->timelineList());
        item->setData(kTimelineKindRole, row.kind);
        item->setData(kTimelineFrameRole, row.frame);
        item->setData(kTimelineNodeIdRole, row.nodeId);
    }

    refreshPlaybackControls();
}

void AnimationEditorController::applyCurrentClip(const QJsonObject &clip)
{
    if (!context_.documentModule().hasOpenDocument() || panel_ == nullptr || panel_->clipCombo() == nullptr) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = panel_->clipCombo()->currentIndex();
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    submitDocumentResult(context_.commandModule().setAnimations(animations), QObject::tr("Update Timeline Failed"));
}

void AnimationEditorController::addKeyframe()
{
    if (panel_ == nullptr || panel_->timelineList() == nullptr || !context_.documentModule().hasOpenDocument()) {
        return;
    }

    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || panel_->frameSpin() == nullptr || panel_->curveCombo() == nullptr) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = panel_->clipCombo() != nullptr ? panel_->clipCombo()->currentIndex() : 0;
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }

    QJsonObject clip = animations.at(clipIndex).toObject();
    const QJsonObject keyframe =
        createNodeKeyframe(*selectedNode, panel_->frameSpin()->value(), panel_->curveCombo()->currentText());
    clip.insert("keyframes", upsertKeyframe(clip.value("keyframes").toArray(), keyframe));
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    submitDocumentResult(context_.commandModule().setAnimations(animations), QObject::tr("Add Keyframe Failed"));
}

void AnimationEditorController::addEvent()
{
    if (panel_ == nullptr || panel_->timelineList() == nullptr || !context_.documentModule().hasOpenDocument() ||
        panel_->frameSpin() == nullptr) {
        return;
    }

    bool confirmed = false;
    const QString eventName = QInputDialog::getText(
        dialog_parent_,
        QObject::tr("Animation Event"),
        QObject::tr("Event Name"),
        QLineEdit::Normal,
        QObject::tr("event"),
        &confirmed);
    if (!confirmed || eventName.trimmed().isEmpty()) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = panel_->clipCombo() != nullptr ? panel_->clipCombo()->currentIndex() : 0;
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }

    QJsonObject clip = animations.at(clipIndex).toObject();
    QJsonArray events = clip.value("events").toArray();
    QJsonObject event;
    event.insert("frame", panel_->frameSpin()->value());
    event.insert("name", eventName.trimmed());
    event.insert("payload", QJsonObject{});
    events.push_back(event);
    clip.insert("events", events);
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    submitDocumentResult(context_.commandModule().setAnimations(animations), QObject::tr("Add Animation Event Failed"));
}

bool AnimationEditorController::hasTimelineItems(const QJsonObject &clip) const
{
    return !clip.value("keyframes").toArray().isEmpty() || !clip.value("events").toArray().isEmpty();
}

void AnimationEditorController::applyPreviewFrame(const QJsonObject &clip, int frame, bool showStatusMessage)
{
    if (!hasTimelineItems(clip)) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        if (showStatusMessage && status_bar_ != nullptr) {
            status_bar_->showMessage(QObject::tr("No animation timeline items to preview."), 3000);
        }
        return;
    }

    const QHash<QString, QJsonObject> overrides = sampledAnimationOverrides(clip, frame);
    QStringList triggeredEvents;
    for (const QJsonValue &value : clip.value("events").toArray()) {
        if (value.isObject() && value.toObject().value("frame").toInt(0) == frame) {
            triggeredEvents.push_back(value.toObject().value("name").toString("event"));
        }
    }

    if (canvas_view_ != nullptr) {
        QString label = QObject::tr("Animation Preview: %1 frame %2").arg(clip.value("name").toString("Default")).arg(frame);
        if (!triggeredEvents.isEmpty()) {
            label += QObject::tr(" events: %1").arg(triggeredEvents.join(", "));
        }
        canvas_view_->setAnimationPreviewOverrides(overrides, label);
    }

    if (showStatusMessage && status_bar_ != nullptr) {
        status_bar_->showMessage(
            QObject::tr("Animation preview applied at frame %1 with %2 keyed node(s).").arg(frame).arg(overrides.size()),
            3000);
    }
}

void AnimationEditorController::refreshPlaybackControls()
{
    if (panel_ == nullptr || panel_->playButton() == nullptr || panel_->pauseButton() == nullptr ||
        panel_->stopButton() == nullptr || panel_->loopCheck() == nullptr ||
        panel_->frameSpin() == nullptr) {
        return;
    }

    const bool hasDocument = context_.documentModule().hasOpenDocument();
    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        panel_->clipCombo() != nullptr ? panel_->clipCombo()->currentIndex() : 0);
    const bool hasTimeline = hasDocument && hasTimelineItems(clip);
    const bool isPlaying = playback_running_ && playback_timer_ != nullptr && playback_timer_->isActive();
    const bool isPaused = playback_paused_ && !isPlaying;
    const bool canStopAtCurrentFrame = hasTimeline && (isPlaying || isPaused || panel_->frameSpin()->value() != 0);

    panel_->playButton()->setEnabled(hasTimeline && !isPlaying);
    panel_->pauseButton()->setEnabled(isPlaying);
    panel_->stopButton()->setEnabled(canStopAtCurrentFrame);
    panel_->loopCheck()->setEnabled(hasDocument);
}

void AnimationEditorController::play()
{
    if (!context_.documentModule().hasOpenDocument()) {
        refreshPlaybackControls();
        return;
    }

    if (panel_ == nullptr || panel_->frameSpin() == nullptr) {
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        panel_->clipCombo() != nullptr ? panel_->clipCombo()->currentIndex() : 0);
    if (!hasTimelineItems(clip)) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        if (status_bar_ != nullptr) {
            status_bar_->showMessage(QObject::tr("No animation timeline items to preview."), 3000);
        }
        refreshPlaybackControls();
        return;
    }

    if (playback_timer_ == nullptr) {
        playback_timer_ = new QTimer(this);
        playback_timer_->setTimerType(Qt::PreciseTimer);
        connect(playback_timer_, &QTimer::timeout, this, &AnimationEditorController::advancePlayback);
    }

    const int fps = std::clamp(clip.value("fps").toInt(60), 1, 240);
    const double frameDurationMs = 1000.0 / static_cast<double>(fps);
    const int intervalMs = std::max(1, static_cast<int>(std::floor(frameDurationMs * 0.5)));
    if (playback_timer_->interval() != intervalMs) {
        playback_timer_->setInterval(intervalMs);
    }

    playback_running_ = true;
    playback_paused_ = false;
    playback_accumulated_ms_ = 0.0;
    playback_elapsed_timer_.restart();
    if (!playback_timer_->isActive()) {
        playback_timer_->start();
    }

    const int durationFrames = std::max(0, clip.value("durationFrames").toInt(120));
    const bool loopEnabled = panel_->loopCheck() != nullptr ? panel_->loopCheck()->isChecked() : true;
    if (panel_->frameSpin()->value() > durationFrames) {
        panel_->frameSpin()->setValue(durationFrames);
    } else if (!loopEnabled && panel_->frameSpin()->value() >= durationFrames && durationFrames > 0) {
        panel_->frameSpin()->setValue(0);
    }

    applyPreviewFrame(clip, panel_->frameSpin()->value(), false);
    if (status_bar_ != nullptr) {
        status_bar_->showMessage(QObject::tr("Animation playback started."), 2000);
    }
    refreshPlaybackControls();
}

void AnimationEditorController::pause()
{
    if (!playback_running_ || playback_timer_ == nullptr) {
        refreshPlaybackControls();
        return;
    }

    playback_timer_->stop();
    playback_running_ = false;
    playback_paused_ = true;
    if (status_bar_ != nullptr) {
        status_bar_->showMessage(QObject::tr("Animation playback paused."), 2000);
    }
    refreshPlaybackControls();
}

void AnimationEditorController::stop()
{
    if (playback_timer_ != nullptr) {
        playback_timer_->stop();
    }

    playback_running_ = false;
    playback_paused_ = false;
    playback_accumulated_ms_ = 0.0;

    if (panel_ != nullptr && panel_->frameSpin() != nullptr) {
        panel_->frameSpin()->setValue(0);
    }

    if (context_.documentModule().hasOpenDocument()) {
        const QJsonObject clip = animationClipAt(
            context_.documentModule().animations(),
            panel_ != nullptr && panel_->clipCombo() != nullptr ? panel_->clipCombo()->currentIndex() : 0);
        applyPreviewFrame(clip, 0, false);
    } else if (canvas_view_ != nullptr) {
        canvas_view_->clearAnimationPreviewOverrides();
    }

    if (status_bar_ != nullptr) {
        status_bar_->showMessage(QObject::tr("Animation playback stopped."), 2000);
    }
    refreshPlaybackControls();
}

void AnimationEditorController::advancePlayback()
{
    if (!playback_running_ || !context_.documentModule().hasOpenDocument() || panel_ == nullptr || panel_->frameSpin() == nullptr) {
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        panel_->clipCombo() != nullptr ? panel_->clipCombo()->currentIndex() : 0);
    if (!hasTimelineItems(clip)) {
        stop();
        return;
    }

    const int fps = std::clamp(clip.value("fps").toInt(60), 1, 240);
    const double frameDurationMs = 1000.0 / static_cast<double>(fps);
    if (playback_timer_ != nullptr) {
        const int intervalMs = std::max(1, static_cast<int>(std::floor(frameDurationMs * 0.5)));
        if (playback_timer_->interval() != intervalMs) {
            playback_timer_->setInterval(intervalMs);
        }
    }

    if (!playback_elapsed_timer_.isValid()) {
        playback_elapsed_timer_.start();
    }
    playback_accumulated_ms_ += static_cast<double>(playback_elapsed_timer_.restart());

    int frameSteps = static_cast<int>(std::floor(playback_accumulated_ms_ / frameDurationMs));
    if (frameSteps <= 0) {
        return;
    }
    const int maxStepsPerTick = 12;
    frameSteps = std::min(frameSteps, maxStepsPerTick);
    playback_accumulated_ms_ -= frameDurationMs * static_cast<double>(frameSteps);

    const int durationFrames = std::max(0, clip.value("durationFrames").toInt(120));
    const bool loopEnabled = panel_->loopCheck() != nullptr ? panel_->loopCheck()->isChecked() : true;

    int nextFrame = panel_->frameSpin()->value();
    if (loopEnabled) {
        const int cycleLength = durationFrames + 1;
        nextFrame = cycleLength > 0 ? (nextFrame + frameSteps) % cycleLength : 0;
    } else {
        nextFrame = std::min(durationFrames, nextFrame + frameSteps);
        if (nextFrame >= durationFrames) {
            playback_running_ = false;
            playback_paused_ = true;
            if (playback_timer_ != nullptr) {
                playback_timer_->stop();
            }
        }
    }

    panel_->frameSpin()->setValue(nextFrame);
    applyPreviewFrame(clip, nextFrame, false);

    if (!playback_running_ && status_bar_ != nullptr) {
        status_bar_->showMessage(QObject::tr("Animation playback reached end frame."), 2500);
    }
    refreshPlaybackControls();
}

void AnimationEditorController::preview()
{
    if (!context_.documentModule().hasOpenDocument()) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        if (status_bar_ != nullptr) {
            status_bar_->showMessage(QObject::tr("No animation timeline items to preview."), 3000);
        }
        refreshPlaybackControls();
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        panel_ != nullptr && panel_->clipCombo() != nullptr ? panel_->clipCombo()->currentIndex() : 0);
    applyPreviewFrame(clip, panel_ != nullptr && panel_->frameSpin() != nullptr ? panel_->frameSpin()->value() : 0, true);
    refreshPlaybackControls();
}

void AnimationEditorController::handleDocumentClosed()
{
    if (playback_timer_ != nullptr) {
        playback_timer_->stop();
    }
    playback_running_ = false;
    playback_paused_ = false;
    playback_accumulated_ms_ = 0.0;
    if (canvas_view_ != nullptr) {
        canvas_view_->clearAnimationPreviewOverrides();
    }
}

void AnimationEditorController::submitDocumentResult(const DocumentOperationResult &result, const QString &failureTitle) const
{
    if (document_result_callback_ != nullptr) {
        document_result_callback_(document_result_context_, result, failureTitle);
    }
}
