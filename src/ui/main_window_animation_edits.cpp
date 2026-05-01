#include "ui/main_window.h"

#include <QInputDialog>
#include <QComboBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QSpinBox>

#include "app/application_context.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/node_model.h"
#include "ui/animation_panel.h"
#include "ui/main_window_helpers.h"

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
