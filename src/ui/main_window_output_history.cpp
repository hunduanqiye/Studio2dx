#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAction>
#include <QClipboard>
#include <QDir>
#include <QDockWidget>
#include <QGuiApplication>
#include <QMenu>
#include <QListWidget>
#include <QPushButton>
#include <QStatusBar>
#include <QTextEdit>
#include <QWidget>

#include <algorithm>

#include "app/application_context.h"
#include "modules/command/command_module.h"
#include "modules/document/document_module.h"
#include "modules/document/node_model.h"
#include "modules/project/project_module.h"
#include "ui/history_panel.h"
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


void MainWindow::setupHistoryDock()
{
    history_dock_ = new QDockWidget(tr("History"), this);
    history_dock_->setObjectName("HistoryDock");
    history_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    history_panel_ = new HistoryPanel(history_dock_);
    history_dock_->setWidget(history_panel_);
    addDockWidget(Qt::BottomDockWidgetArea, history_dock_);
    tabifyDockWidget(output_dock_, history_dock_);
    output_dock_->raise();
    window_menu_->addAction(history_dock_->toggleViewAction());
}


void MainWindow::updateModuleSummary()
{
    const auto &project = context_.projectModule();
    const auto &document = context_.documentModule();

    QStringList lines;
    lines << QString("ProjectModule: %1")
                 .arg(project.hasOpenProject() ? project.projectRootPath() : "no project loaded");
    if (project.hasOpenProject()) {
        lines << QString("project.json: %1").arg(project.projectConfigPath());
        lines << QString("resourceRoot: %1 (%2)")
                     .arg(project.resourceRootPath(),
                          project.resourceRootAvailable() ? "available" : "missing");
        lines << QString("uiRoot: %1").arg(project.uiRootPath());
        lines << QString("exportRoot: %1 (%2)")
                     .arg(project.exportRootPath(),
                          project.exportRootAvailable() ? "available" : "missing");
    }
    lines << QString("DocumentModule: %1")
                 .arg(document.hasOpenDocument()
                          ? (document.currentFilePath().isEmpty() ? "unsaved document" : document.currentFilePath())
                          : "no document opened");
    if (document.hasOpenDocument()) {
        lines << QString("formatVersion: %1").arg(document.formatVersion());
        lines << QString("designResolution: %1 x %2")
                     .arg(document.designWidth())
                     .arg(document.designHeight());
        lines << QString("animationClips: %1").arg(document.animations().size());
        if (document.selectedNode() != nullptr) {
            lines << QString("selectedNode: %1 [%2]")
                         .arg(document.selectedNode()->name, document.selectedNode()->type);
        }

        if (project.hasOpenProject() && project.resourceRootAvailable() && document.rootNodeModel() != nullptr) {
            QVector<MissingResourceRef> missingResources;
            collectMissingResourceRefs(
                *document.rootNodeModel(),
                QDir(project.resourceRootPath()),
                &missingResources);
            lines << QString("missingResources: %1").arg(missingResources.size());
            const int previewCount = std::min(static_cast<int>(missingResources.size()), 5);
            for (int i = 0; i < previewCount; ++i) {
                const MissingResourceRef &missing = missingResources.at(i);
                lines << QString("  missing: %1.%2 -> %3")
                             .arg(missing.nodeId, missing.fieldName, missing.resourcePath);
            }
        }
    }
    lines << QString("Document dirty state: %1")
                 .arg(document.isDirty() ? "dirty" : "clean");

    if (output_panel_ != nullptr && output_panel_->textEdit() != nullptr) {
        output_panel_->textEdit()->setPlainText(lines.join('\n'));
    }
}


void MainWindow::updateHistoryPanel()
{
    if (history_panel_ == nullptr || history_panel_->historyList() == nullptr) {
        return;
    }

    history_panel_->historyList()->clear();
    const QStringList labels = context_.commandModule().historyLabels();
    if (labels.isEmpty()) {
        history_panel_->historyList()->addItem(tr("No edit history."));
        return;
    }

    for (const QString &label : labels) {
        history_panel_->historyList()->addItem(label);
    }
}

