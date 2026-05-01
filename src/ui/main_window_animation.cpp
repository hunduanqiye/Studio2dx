#include "ui/main_window.h"

#include <QComboBox>
#include <QDockWidget>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>
#include <QCheckBox>

#include <algorithm>
#include <cmath>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/node_model.h"
#include "ui/animation_panel.h"
#include "ui/main_window_helpers.h"

void MainWindow::setupAnimationDock()
{
    animation_dock_ = new QDockWidget(tr("Animation"), this);
    animation_dock_->setObjectName("AnimationDock");
    animation_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

    animation_panel_ = new AnimationPanel(animation_dock_);
    connect(animation_panel_->addKeyframeButton(), &QPushButton::clicked, this, &MainWindow::addAnimationKeyframe);
    connect(animation_panel_->addEventButton(), &QPushButton::clicked, this, &MainWindow::addAnimationEvent);
    connect(animation_panel_->previewButton(), &QPushButton::clicked, this, &MainWindow::previewAnimation);
    connect(animation_panel_->playButton(), &QPushButton::clicked, this, &MainWindow::playAnimationPlayback);
    connect(animation_panel_->pauseButton(), &QPushButton::clicked, this, &MainWindow::pauseAnimationPlayback);
    connect(animation_panel_->stopButton(), &QPushButton::clicked, this, &MainWindow::stopAnimationPlayback);
    connect(animation_panel_->newClipButton(), &QPushButton::clicked, this, [this]() {
        if (!context_.documentModule().hasOpenDocument()) {
            return;
        }

        QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
        QJsonObject clip = createDefaultAnimationClip();
        clip.insert("name", QString("Clip %1").arg(animations.size() + 1));
        animations.push_back(clip);
        handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Add Animation Clip Failed"));
        if (animation_panel_->clipCombo() != nullptr) {
            animation_panel_->clipCombo()->setCurrentIndex(animations.size() - 1);
        }
    });
    connect(animation_panel_->clipCombo(), &QComboBox::currentIndexChanged, this, [this]() {
        if (animation_playback_running_ || animation_playback_paused_) {
            stopAnimationPlayback();
        }
        updateAnimationPanel();
    });
    connect(animation_panel_->clipNameEdit(), &QLineEdit::editingFinished, this, [this]() {
        if (!context_.documentModule().hasOpenDocument()) {
            return;
        }
        QJsonObject clip = animationClipAt(context_.documentModule().animations(), animation_panel_->clipCombo()->currentIndex());
        clip.insert("name", animation_panel_->clipNameEdit()->text().trimmed().isEmpty()
                                ? QString("Clip %1").arg(animation_panel_->clipCombo()->currentIndex() + 1)
                                : animation_panel_->clipNameEdit()->text().trimmed());
        applyCurrentAnimationClip(clip);
    });
    connect(animation_panel_->fpsSpin(), &QSpinBox::valueChanged, this, [this](int value) {
        QJsonObject clip = animationClipAt(context_.documentModule().animations(), animation_panel_->clipCombo()->currentIndex());
        clip.insert("fps", value);
        applyCurrentAnimationClip(clip);
    });
    connect(animation_panel_->durationSpin(), &QSpinBox::valueChanged, this, [this](int value) {
        QJsonObject clip = animationClipAt(context_.documentModule().animations(), animation_panel_->clipCombo()->currentIndex());
        clip.insert("durationFrames", value);
        if (animation_panel_->frameSpin() != nullptr) {
            animation_panel_->frameSpin()->setMaximum(value);
        }
        applyCurrentAnimationClip(clip);
    });
    animation_playback_timer_ = new QTimer(this);
    animation_playback_timer_->setTimerType(Qt::PreciseTimer);
    connect(animation_playback_timer_, &QTimer::timeout, this, &MainWindow::advanceAnimationPlayback);
    connect(animation_panel_->timelineList(), &QListWidget::currentItemChanged, this, [this](QListWidgetItem *current) {
        if (current == nullptr || !current->data(kTimelineFrameRole).isValid()) {
            return;
        }

        animation_panel_->frameSpin()->setValue(current->data(kTimelineFrameRole).toInt());
        if (current->data(kTimelineKindRole).toString() == "keyframe") {
            animation_panel_->curveCombo()->blockSignals(true);
            const QJsonObject clip = animationClipAt(context_.documentModule().animations(), animation_panel_->clipCombo()->currentIndex());
            for (const QJsonValue &value : clip.value("keyframes").toArray()) {
                if (!value.isObject()) {
                    continue;
                }
                const QJsonObject keyframe = value.toObject();
                if (keyframe.value("nodeId").toString() == current->data(kTimelineNodeIdRole).toString() &&
                    keyframe.value("frame").toInt(0) == current->data(kTimelineFrameRole).toInt()) {
                    const int curveIndex = animation_panel_->curveCombo()->findText(keyframe.value("curve").toString("Linear"));
                    animation_panel_->curveCombo()->setCurrentIndex(curveIndex >= 0 ? curveIndex : 0);
                    break;
                }
            }
            animation_panel_->curveCombo()->blockSignals(false);
        }
    });
    connect(animation_panel_->curveCombo(), &QComboBox::currentTextChanged, this, [this](const QString &curve) {
        if (!context_.documentModule().hasOpenDocument() || animation_panel_->timelineList() == nullptr) {
            return;
        }

        QListWidgetItem *current = animation_panel_->timelineList()->currentItem();
        if (current == nullptr || current->data(kTimelineKindRole).toString() != "keyframe") {
            return;
        }

        QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
        int clipIndex = animation_panel_->clipCombo()->currentIndex();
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
                keyframe.insert("curve", curve);
            }
            keyframes.push_back(keyframe);
        }
        clip.insert("keyframes", sortedKeyframes(keyframes));
        animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
        handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Update Keyframe Curve Failed"));
    });
    animation_dock_->setWidget(animation_panel_);
    addDockWidget(Qt::BottomDockWidgetArea, animation_dock_);
    tabifyDockWidget(output_dock_, animation_dock_);
    output_dock_->raise();
    window_menu_->addAction(animation_dock_->toggleViewAction());
}

void MainWindow::updateAnimationPanel()
{
    if (animation_panel_ == nullptr || animation_panel_->timelineList() == nullptr ||
        animation_panel_->clipCombo() == nullptr || animation_panel_->clipNameEdit() == nullptr ||
        animation_panel_->fpsSpin() == nullptr || animation_panel_->durationSpin() == nullptr ||
        animation_panel_->frameSpin() == nullptr) {
        return;
    }

    const bool hasDocument = context_.documentModule().hasOpenDocument();
    animation_panel_->timelineList()->clear();
    if (!hasDocument) {
        animation_panel_->clipCombo()->clear();
        refreshAnimationPlaybackControls();
        return;
    }

    const int previousIndex = std::max(0, animation_panel_->clipCombo()->currentIndex());
    const QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    const int clipIndex = std::min(previousIndex, static_cast<int>(animations.size()) - 1);
    const QJsonObject clip = animations.at(clipIndex).toObject();

    animation_panel_->clipCombo()->blockSignals(true);
    animation_panel_->clipCombo()->clear();
    for (int index = 0; index < animations.size(); ++index) {
        animation_panel_->clipCombo()->addItem(animations.at(index).toObject().value("name").toString(QString("Clip %1").arg(index + 1)));
    }
    animation_panel_->clipCombo()->setCurrentIndex(clipIndex);
    animation_panel_->clipCombo()->blockSignals(false);

    animation_panel_->clipNameEdit()->blockSignals(true);
    animation_panel_->clipNameEdit()->setText(clip.value("name").toString("Default"));
    animation_panel_->clipNameEdit()->blockSignals(false);

    animation_panel_->fpsSpin()->blockSignals(true);
    animation_panel_->fpsSpin()->setValue(clip.value("fps").toInt(60));
    animation_panel_->fpsSpin()->blockSignals(false);

    const int durationFrames = clip.value("durationFrames").toInt(120);
    animation_panel_->durationSpin()->blockSignals(true);
    animation_panel_->durationSpin()->setValue(durationFrames);
    animation_panel_->durationSpin()->blockSignals(false);

    animation_panel_->frameSpin()->setMaximum(durationFrames);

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
        animation_panel_->timelineList()->addItem(tr("No timeline items."));
        refreshAnimationPlaybackControls();
        return;
    }

    for (const TimelineRow &row : rows) {
        auto *item = new QListWidgetItem(row.label, animation_panel_->timelineList());
        item->setData(kTimelineKindRole, row.kind);
        item->setData(kTimelineFrameRole, row.frame);
        item->setData(kTimelineNodeIdRole, row.nodeId);
    }

    refreshAnimationPlaybackControls();
}

void MainWindow::applyCurrentAnimationClip(const QJsonObject &clip)
{
    if (!context_.documentModule().hasOpenDocument() || animation_panel_ == nullptr || animation_panel_->clipCombo() == nullptr) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = animation_panel_->clipCombo()->currentIndex();
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Update Timeline Failed"));
}

void MainWindow::addAnimationKeyframe()
{
    if (animation_panel_ == nullptr || animation_panel_->timelineList() == nullptr || !context_.documentModule().hasOpenDocument()) {
        return;
    }

    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr || animation_panel_->frameSpin() == nullptr || animation_panel_->curveCombo() == nullptr) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = animation_panel_->clipCombo() != nullptr ? animation_panel_->clipCombo()->currentIndex() : 0;
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }

    QJsonObject clip = animations.at(clipIndex).toObject();
    const QJsonObject keyframe =
        createNodeKeyframe(*selectedNode, animation_panel_->frameSpin()->value(), animation_panel_->curveCombo()->currentText());
    clip.insert("keyframes", upsertKeyframe(clip.value("keyframes").toArray(), keyframe));
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Add Keyframe Failed"));
}

void MainWindow::addAnimationEvent()
{
    if (animation_panel_ == nullptr || animation_panel_->timelineList() == nullptr || !context_.documentModule().hasOpenDocument() ||
        animation_panel_->frameSpin() == nullptr) {
        return;
    }

    bool confirmed = false;
    const QString eventName = QInputDialog::getText(
        this,
        tr("Animation Event"),
        tr("Event Name"),
        QLineEdit::Normal,
        tr("event"),
        &confirmed);
    if (!confirmed || eventName.trimmed().isEmpty()) {
        return;
    }

    QJsonArray animations = normalizedAnimations(context_.documentModule().animations());
    int clipIndex = animation_panel_->clipCombo() != nullptr ? animation_panel_->clipCombo()->currentIndex() : 0;
    if (clipIndex < 0 || clipIndex >= animations.size()) {
        clipIndex = 0;
    }

    QJsonObject clip = animations.at(clipIndex).toObject();
    QJsonArray events = clip.value("events").toArray();
    QJsonObject event;
    event.insert("frame", animation_panel_->frameSpin()->value());
    event.insert("name", eventName.trimmed());
    event.insert("payload", QJsonObject{});
    events.push_back(event);
    clip.insert("events", events);
    animations.replace(clipIndex, normalizedAnimationClip(clip, clipIndex));
    handleDocumentResult(context_.commandModule().setAnimations(animations), tr("Add Animation Event Failed"));
}
