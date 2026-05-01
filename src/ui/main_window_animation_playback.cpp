#include "ui/main_window.h"

#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QStatusBar>
#include <QSpinBox>
#include <QTimer>

#include <algorithm>
#include <cmath>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "ui/animation_panel.h"
#include "ui/main_window_helpers.h"

bool MainWindow::hasAnimationTimelineItems(const QJsonObject &clip) const
{
    return !clip.value("keyframes").toArray().isEmpty() || !clip.value("events").toArray().isEmpty();
}

void MainWindow::applyAnimationPreviewFrame(const QJsonObject &clip, int frame, bool showStatusMessage)
{
    if (!hasAnimationTimelineItems(clip)) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        if (showStatusMessage) {
            statusBar()->showMessage(tr("No animation timeline items to preview."), 3000);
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
        QString label = tr("Animation Preview: %1 frame %2").arg(clip.value("name").toString("Default")).arg(frame);
        if (!triggeredEvents.isEmpty()) {
            label += tr(" events: %1").arg(triggeredEvents.join(", "));
        }
        canvas_view_->setAnimationPreviewOverrides(overrides, label);
    }

    if (showStatusMessage) {
        statusBar()->showMessage(
            tr("Animation preview applied at frame %1 with %2 keyed node(s).").arg(frame).arg(overrides.size()),
            3000);
    }
}

void MainWindow::refreshAnimationPlaybackControls()
{
    if (animation_panel_ == nullptr || animation_panel_->playButton() == nullptr || animation_panel_->pauseButton() == nullptr ||
        animation_panel_->stopButton() == nullptr || animation_panel_->loopCheck() == nullptr ||
        animation_panel_->frameSpin() == nullptr) {
        return;
    }

    const bool hasDocument = context_.documentModule().hasOpenDocument();
    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        animation_panel_->clipCombo() != nullptr ? animation_panel_->clipCombo()->currentIndex() : 0);
    const bool hasTimeline = hasDocument && hasAnimationTimelineItems(clip);
    const bool isPlaying =
        animation_playback_running_ && animation_playback_timer_ != nullptr && animation_playback_timer_->isActive();
    const bool isPaused = animation_playback_paused_ && !isPlaying;
    const bool canStopAtCurrentFrame = hasTimeline && (isPlaying || isPaused || animation_panel_->frameSpin()->value() != 0);

    animation_panel_->playButton()->setEnabled(hasTimeline && !isPlaying);
    animation_panel_->pauseButton()->setEnabled(isPlaying);
    animation_panel_->stopButton()->setEnabled(canStopAtCurrentFrame);
    animation_panel_->loopCheck()->setEnabled(hasDocument);
}

void MainWindow::playAnimationPlayback()
{
    if (!context_.documentModule().hasOpenDocument()) {
        refreshAnimationPlaybackControls();
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        animation_panel_->clipCombo() != nullptr ? animation_panel_->clipCombo()->currentIndex() : 0);
    if (!hasAnimationTimelineItems(clip)) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        statusBar()->showMessage(tr("No animation timeline items to preview."), 3000);
        refreshAnimationPlaybackControls();
        return;
    }

    if (animation_playback_timer_ == nullptr) {
        animation_playback_timer_ = new QTimer(this);
        animation_playback_timer_->setTimerType(Qt::PreciseTimer);
        connect(animation_playback_timer_, &QTimer::timeout, this, &MainWindow::advanceAnimationPlayback);
    }

    const int fps = std::clamp(clip.value("fps").toInt(60), 1, 240);
    const double frameDurationMs = 1000.0 / static_cast<double>(fps);
    const int intervalMs = std::max(1, static_cast<int>(std::floor(frameDurationMs * 0.5)));
    if (animation_playback_timer_->interval() != intervalMs) {
        animation_playback_timer_->setInterval(intervalMs);
    }

    animation_playback_running_ = true;
    animation_playback_paused_ = false;
    animation_playback_accumulated_ms_ = 0.0;
    animation_playback_elapsed_timer_.restart();
    if (!animation_playback_timer_->isActive()) {
        animation_playback_timer_->start();
    }

    if (animation_panel_->frameSpin() != nullptr) {
        const int durationFrames = std::max(0, clip.value("durationFrames").toInt(120));
        const bool loopEnabled = animation_panel_->loopCheck() != nullptr ? animation_panel_->loopCheck()->isChecked() : true;
        if (animation_panel_->frameSpin()->value() > durationFrames) {
            animation_panel_->frameSpin()->setValue(durationFrames);
        } else if (!loopEnabled && animation_panel_->frameSpin()->value() >= durationFrames && durationFrames > 0) {
            animation_panel_->frameSpin()->setValue(0);
        }
    }
    applyAnimationPreviewFrame(clip, animation_panel_->frameSpin() != nullptr ? animation_panel_->frameSpin()->value() : 0, false);
    statusBar()->showMessage(tr("Animation playback started."), 2000);
    refreshAnimationPlaybackControls();
}

void MainWindow::pauseAnimationPlayback()
{
    if (!animation_playback_running_ || animation_playback_timer_ == nullptr) {
        refreshAnimationPlaybackControls();
        return;
    }

    animation_playback_timer_->stop();
    animation_playback_running_ = false;
    animation_playback_paused_ = true;
    statusBar()->showMessage(tr("Animation playback paused."), 2000);
    refreshAnimationPlaybackControls();
}

void MainWindow::stopAnimationPlayback()
{
    if (animation_playback_timer_ != nullptr) {
        animation_playback_timer_->stop();
    }

    animation_playback_running_ = false;
    animation_playback_paused_ = false;
    animation_playback_accumulated_ms_ = 0.0;

    if (animation_panel_->frameSpin() != nullptr) {
        animation_panel_->frameSpin()->setValue(0);
    }

    if (context_.documentModule().hasOpenDocument()) {
        const QJsonObject clip = animationClipAt(
            context_.documentModule().animations(),
            animation_panel_->clipCombo() != nullptr ? animation_panel_->clipCombo()->currentIndex() : 0);
        applyAnimationPreviewFrame(clip, 0, false);
    } else if (canvas_view_ != nullptr) {
        canvas_view_->clearAnimationPreviewOverrides();
    }

    statusBar()->showMessage(tr("Animation playback stopped."), 2000);
    refreshAnimationPlaybackControls();
}

void MainWindow::advanceAnimationPlayback()
{
    if (!animation_playback_running_ || !context_.documentModule().hasOpenDocument() || animation_panel_->frameSpin() == nullptr) {
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        animation_panel_->clipCombo() != nullptr ? animation_panel_->clipCombo()->currentIndex() : 0);
    if (!hasAnimationTimelineItems(clip)) {
        stopAnimationPlayback();
        return;
    }

    const int fps = std::clamp(clip.value("fps").toInt(60), 1, 240);
    const double frameDurationMs = 1000.0 / static_cast<double>(fps);
    if (animation_playback_timer_ != nullptr) {
        const int intervalMs = std::max(1, static_cast<int>(std::floor(frameDurationMs * 0.5)));
        if (animation_playback_timer_->interval() != intervalMs) {
            animation_playback_timer_->setInterval(intervalMs);
        }
    }

    if (!animation_playback_elapsed_timer_.isValid()) {
        animation_playback_elapsed_timer_.start();
    }
    animation_playback_accumulated_ms_ += static_cast<double>(animation_playback_elapsed_timer_.restart());

    int frameSteps = static_cast<int>(std::floor(animation_playback_accumulated_ms_ / frameDurationMs));
    if (frameSteps <= 0) {
        return;
    }
    const int maxStepsPerTick = 12;
    frameSteps = std::min(frameSteps, maxStepsPerTick);
    animation_playback_accumulated_ms_ -= frameDurationMs * static_cast<double>(frameSteps);

    const int durationFrames = std::max(0, clip.value("durationFrames").toInt(120));
    const bool loopEnabled = animation_panel_->loopCheck() != nullptr ? animation_panel_->loopCheck()->isChecked() : true;

    int nextFrame = animation_panel_->frameSpin()->value();
    if (loopEnabled) {
        const int cycleLength = durationFrames + 1;
        nextFrame = cycleLength > 0 ? (nextFrame + frameSteps) % cycleLength : 0;
    } else {
        nextFrame = std::min(durationFrames, nextFrame + frameSteps);
        if (nextFrame >= durationFrames) {
            animation_playback_running_ = false;
            animation_playback_paused_ = true;
            if (animation_playback_timer_ != nullptr) {
                animation_playback_timer_->stop();
            }
        }
    }

    animation_panel_->frameSpin()->setValue(nextFrame);
    applyAnimationPreviewFrame(clip, nextFrame, false);

    if (!animation_playback_running_) {
        statusBar()->showMessage(tr("Animation playback reached end frame."), 2500);
    }
    refreshAnimationPlaybackControls();
}

void MainWindow::previewAnimation()
{
    if (!context_.documentModule().hasOpenDocument()) {
        if (canvas_view_ != nullptr) {
            canvas_view_->clearAnimationPreviewOverrides();
        }
        statusBar()->showMessage(tr("No animation timeline items to preview."), 3000);
        refreshAnimationPlaybackControls();
        return;
    }

    const QJsonObject clip = animationClipAt(
        context_.documentModule().animations(),
        animation_panel_->clipCombo() != nullptr ? animation_panel_->clipCombo()->currentIndex() : 0);
    applyAnimationPreviewFrame(clip, animation_panel_->frameSpin() != nullptr ? animation_panel_->frameSpin()->value() : 0, true);
    refreshAnimationPlaybackControls();
}
