#include "ui/main_window.h"

#include "ui/animation_editor_controller.h"

void MainWindow::refreshAnimationPlaybackControls()
{
    animation_controller_->refreshPlaybackControls();
}

void MainWindow::playAnimationPlayback()
{
    animation_controller_->play();
}

void MainWindow::pauseAnimationPlayback()
{
    animation_controller_->pause();
}

void MainWindow::stopAnimationPlayback()
{
    animation_controller_->stop();
}

void MainWindow::advanceAnimationPlayback()
{
    animation_controller_->advancePlayback();
}

void MainWindow::previewAnimation()
{
    animation_controller_->preview();
}
