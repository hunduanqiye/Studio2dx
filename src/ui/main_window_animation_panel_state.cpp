#include "ui/main_window.h"

#include <QComboBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QSpinBox>

#include <algorithm>

#include "app/application_context.h"
#include "ui/animation_panel.h"
#include "ui/main_window_helpers.h"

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
