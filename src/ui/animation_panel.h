#pragma once

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

class AnimationPanel : public QWidget
{
public:
    explicit AnimationPanel(QWidget *parent = nullptr);

    QComboBox *clipCombo() const;
    QPushButton *newClipButton() const;
    QLineEdit *clipNameEdit() const;
    QSpinBox *fpsSpin() const;
    QSpinBox *durationSpin() const;
    QSpinBox *frameSpin() const;
    QComboBox *curveCombo() const;
    QPushButton *addKeyframeButton() const;
    QPushButton *addEventButton() const;
    QPushButton *previewButton() const;
    QPushButton *playButton() const;
    QPushButton *pauseButton() const;
    QPushButton *stopButton() const;
    QCheckBox *loopCheck() const;
    QListWidget *timelineList() const;

private:
    QComboBox *clip_combo_ = nullptr;
    QPushButton *new_clip_button_ = nullptr;
    QLineEdit *clip_name_edit_ = nullptr;
    QSpinBox *fps_spin_ = nullptr;
    QSpinBox *duration_spin_ = nullptr;
    QSpinBox *frame_spin_ = nullptr;
    QComboBox *curve_combo_ = nullptr;
    QPushButton *add_keyframe_button_ = nullptr;
    QPushButton *add_event_button_ = nullptr;
    QPushButton *preview_button_ = nullptr;
    QPushButton *play_button_ = nullptr;
    QPushButton *pause_button_ = nullptr;
    QPushButton *stop_button_ = nullptr;
    QCheckBox *loop_check_ = nullptr;
    QListWidget *timeline_list_ = nullptr;
};
