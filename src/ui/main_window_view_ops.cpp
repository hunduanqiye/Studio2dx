#include "ui/main_window.h"

#include <QDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QVBoxLayout>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"

void MainWindow::setDesignResolution()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Design Resolution"));
    auto *layout = new QFormLayout(&dialog);

    auto *widthSpin = new QSpinBox(&dialog);
    widthSpin->setRange(1, 100000);
    widthSpin->setValue(context_.documentModule().designWidth());

    auto *heightSpin = new QSpinBox(&dialog);
    heightSpin->setRange(1, 100000);
    heightSpin->setValue(context_.documentModule().designHeight());

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);

    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(tr("Width"), widthSpin);
    layout->addRow(tr("Height"), heightSpin);
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    handleDocumentResult(
        context_.commandModule().setDesignResolution(widthSpin->value(), heightSpin->value()),
        tr("Update Design Resolution Failed"));
}

void MainWindow::switchOrientation()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    const int width = context_.documentModule().designWidth();
    const int height = context_.documentModule().designHeight();
    if (width == height) {
        statusBar()->showMessage(tr("Square design resolution has no alternate orientation."), 3000);
        return;
    }

    handleDocumentResult(
        context_.commandModule().setDesignResolution(height, width),
        tr("Switch Orientation Failed"));
}

void MainWindow::showStaticPreview()
{
    if (!context_.documentModule().hasOpenDocument()) {
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Static Preview - %1").arg(context_.documentModule().displayName()));
    dialog.resize(960, 640);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *preview = new CanvasView(&dialog);
    preview->setDocumentModule(&context_.documentModule());
    preview->setResourceRootPath(context_.projectModule().resourceRootPath());
    preview->setFitMode(CanvasView::FitMode::FitWindow);
    preview->setSafeAreaPreviewEnabled(safe_area_preview_action_->isChecked());
    preview->setNodeLabelsVisible(node_labels_action_->isChecked());
    layout->addWidget(preview);

    dialog.exec();
}
