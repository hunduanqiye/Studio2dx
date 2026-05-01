#include "ui/main_window.h"
#include <QAction>
#include <QClipboard>
#include <QDockWidget>
#include <QGuiApplication>
#include <QMenu>
#include <QPushButton>
#include <QStatusBar>
#include <QTextEdit>
#include <QWidget>

#include "ui/output_panel.h"

void MainWindow::setupOutputDock()
{
    output_dock_ = new QDockWidget(tr("Output"), this);
    output_dock_->setObjectName("OutputDock");
    output_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    output_panel_ = new OutputPanel(output_dock_);
    auto copyOutput = [this]() {
        if (output_panel_ == nullptr || output_panel_->textEdit() == nullptr) {
            return;
        }
        const QString selected = output_panel_->textEdit()->textCursor().selectedText();
        const QString text = selected.isEmpty() ? output_panel_->textEdit()->toPlainText() : selected;
        if (text.isEmpty()) {
            return;
        }
        QGuiApplication::clipboard()->setText(text);
        statusBar()->showMessage(tr("Output copied."), 2000);
    };

    auto clearOutput = [this]() {
        if (output_panel_ == nullptr || output_panel_->textEdit() == nullptr) {
            return;
        }
        output_panel_->textEdit()->clear();
        statusBar()->showMessage(tr("Output cleared."), 2000);
    };

    connect(output_panel_->copyButton(), &QPushButton::clicked, this, copyOutput);
    connect(output_panel_->clearButton(), &QPushButton::clicked, this, clearOutput);
    connect(output_panel_->textEdit(), &QTextEdit::customContextMenuRequested, this, [this, copyOutput, clearOutput](const QPoint &position) {
        if (output_panel_ == nullptr || output_panel_->textEdit() == nullptr) {
            return;
        }
        QMenu menu(this);
        QAction *copyAction = menu.addAction(tr("Copy"));
        QAction *clearAction = menu.addAction(tr("Clear"));
        copyAction->setEnabled(!output_panel_->textEdit()->toPlainText().isEmpty());
        clearAction->setEnabled(!output_panel_->textEdit()->toPlainText().isEmpty());
        QAction *selected = menu.exec(output_panel_->textEdit()->viewport()->mapToGlobal(position));
        if (selected == copyAction) {
            copyOutput();
        } else if (selected == clearAction) {
            clearOutput();
        }
    });

    output_dock_->setWidget(output_panel_);
    addDockWidget(Qt::BottomDockWidgetArea, output_dock_);
    window_menu_->addAction(output_dock_->toggleViewAction());
}




