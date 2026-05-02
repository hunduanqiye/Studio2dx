#include "ui/main_window.h"

#include "ui/animation_editor_controller.h"

void MainWindow::applyCurrentAnimationClip(const QJsonObject &clip)
{
    animation_controller_->applyCurrentClip(clip);
}

void MainWindow::addAnimationKeyframe()
{
    animation_controller_->addKeyframe();
}

void MainWindow::addAnimationEvent()
{
    animation_controller_->addEvent();
}
