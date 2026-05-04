#include "ui/animation_panel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

AnimationPanel::AnimationPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *clipRow = new QHBoxLayout();
    clip_combo_ = new QComboBox(this);
    new_clip_button_ = new QPushButton(tr("New Clip"), this);
    clipRow->addWidget(new QLabel(tr("Clip"), this));
    clipRow->addWidget(clip_combo_, 1);
    clipRow->addWidget(new_clip_button_);

    auto *metadataRow = new QHBoxLayout();
    clip_name_edit_ = new QLineEdit(this);
    fps_spin_ = new QSpinBox(this);
    fps_spin_->setRange(1, 240);
    duration_spin_ = new QSpinBox(this);
    duration_spin_->setRange(1, 99999);
    metadataRow->addWidget(new QLabel(tr("Name"), this));
    metadataRow->addWidget(clip_name_edit_, 1);
    metadataRow->addWidget(new QLabel(tr("FPS"), this));
    metadataRow->addWidget(fps_spin_);
    metadataRow->addWidget(new QLabel(tr("Duration"), this));
    metadataRow->addWidget(duration_spin_);

    auto *timelineRow = new QHBoxLayout();
    frame_spin_ = new QSpinBox(this);
    frame_spin_->setRange(0, 99999);
    curve_combo_ = new QComboBox(this);
    curve_combo_->addItems({
        tr("Linear"),
        tr("InSine"),
        tr("OutSine"),
        tr("InOutSine"),
        tr("InQuad"),
        tr("OutQuad"),
        tr("InOutQuad"),
        tr("InCubic"),
        tr("OutCubic"),
        tr("InOutCubic"),
        tr("InQuart"),
        tr("OutQuart"),
        tr("InOutQuart"),
        tr("InQuint"),
        tr("OutQuint"),
        tr("InOutQuint"),
        tr("InExpo"),
        tr("OutExpo"),
        tr("InOutExpo"),
        tr("InCirc"),
        tr("OutCirc"),
        tr("InOutCirc"),
        tr("InBack"),
        tr("OutBack"),
        tr("InOutBack"),
        tr("InBounce"),
        tr("OutBounce"),
        tr("InOutBounce"),
        tr("InElastic"),
        tr("OutElastic"),
        tr("InOutElastic")});
    timelineRow->addWidget(new QLabel(tr("Frame"), this));
    timelineRow->addWidget(frame_spin_);
    timelineRow->addWidget(curve_combo_);

    auto *buttonRow = new QHBoxLayout();
    add_keyframe_button_ = new QPushButton(tr("Keyframe"), this);
    add_event_button_ = new QPushButton(tr("Event"), this);
    preview_button_ = new QPushButton(tr("Preview"), this);
    play_button_ = new QPushButton(tr("Play"), this);
    pause_button_ = new QPushButton(tr("Pause"), this);
    stop_button_ = new QPushButton(tr("Stop"), this);
    loop_check_ = new QCheckBox(tr("Loop"), this);
    loop_check_->setChecked(true);
    buttonRow->addWidget(add_keyframe_button_);
    buttonRow->addWidget(add_event_button_);
    buttonRow->addWidget(preview_button_);
    buttonRow->addWidget(play_button_);
    buttonRow->addWidget(pause_button_);
    buttonRow->addWidget(stop_button_);
    buttonRow->addWidget(loop_check_);

    timeline_list_ = new QListWidget(this);
    timeline_list_->setAlternatingRowColors(true);

    layout->addLayout(clipRow);
    layout->addLayout(metadataRow);
    layout->addLayout(timelineRow);
    layout->addLayout(buttonRow);
    layout->addWidget(timeline_list_);
}

QComboBox *AnimationPanel::clipCombo() const
{
    return clip_combo_;
}

QPushButton *AnimationPanel::newClipButton() const
{
    return new_clip_button_;
}

QLineEdit *AnimationPanel::clipNameEdit() const
{
    return clip_name_edit_;
}

QSpinBox *AnimationPanel::fpsSpin() const
{
    return fps_spin_;
}

QSpinBox *AnimationPanel::durationSpin() const
{
    return duration_spin_;
}

QSpinBox *AnimationPanel::frameSpin() const
{
    return frame_spin_;
}

QComboBox *AnimationPanel::curveCombo() const
{
    return curve_combo_;
}

QPushButton *AnimationPanel::addKeyframeButton() const
{
    return add_keyframe_button_;
}

QPushButton *AnimationPanel::addEventButton() const
{
    return add_event_button_;
}

QPushButton *AnimationPanel::previewButton() const
{
    return preview_button_;
}

QPushButton *AnimationPanel::playButton() const
{
    return play_button_;
}

QPushButton *AnimationPanel::pauseButton() const
{
    return pause_button_;
}

QPushButton *AnimationPanel::stopButton() const
{
    return stop_button_;
}

QCheckBox *AnimationPanel::loopCheck() const
{
    return loop_check_;
}

QListWidget *AnimationPanel::timelineList() const
{
    return timeline_list_;
}
