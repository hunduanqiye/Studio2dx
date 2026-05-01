#include "ui/main_window.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QMessageBox>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

void MainWindow::appendInspectorCustomDataRow(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow)
{
    auto *customDataEditor = new QTextEdit(inspector_panel_->contentWidget());
    customDataEditor->setAcceptRichText(false);
    customDataEditor->setMinimumHeight(80);
    customDataEditor->setPlainText(
        QString::fromUtf8(
            QJsonDocument(selectedNode->rawObject.value("customData").toObject()).toJson(QJsonDocument::Indented)));

    auto *applyCustomDataButton = new QPushButton(tr("Apply Custom Data"), inspector_panel_->contentWidget());
    connect(
        applyCustomDataButton,
        &QPushButton::clicked,
        this,
        [this, customDataEditor, nodeId = selectedNode->nodeId]() {
            QJsonParseError parseError;
            const QJsonDocument document =
                QJsonDocument::fromJson(customDataEditor->toPlainText().toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                QMessageBox::warning(
                    this,
                    tr("Update Custom Data Failed"),
                    tr("customData must be a valid JSON object."));
                return;
            }

            handleDocumentResult(
                context_.commandModule().setNodeCustomData(nodeId, document.object()),
                tr("Update Custom Data Failed"));
        });

    auto *customDataContainer = new QWidget(inspector_panel_->contentWidget());
    auto *customDataLayout = new QVBoxLayout(customDataContainer);
    customDataLayout->setContentsMargins(0, 0, 0, 0);
    customDataLayout->setSpacing(6);
    customDataLayout->addWidget(customDataEditor);
    customDataLayout->addWidget(applyCustomDataButton);
    addInspectorRow(tr("Custom Data"), customDataContainer);
}
