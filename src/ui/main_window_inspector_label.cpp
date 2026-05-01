#include "ui/main_window.h"

#include <QComboBox>
#include <QLineEdit>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorLabelRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField)
{
    if (selectedNode->type != "Label") {
        return false;
    }

    auto *textEdit = new QLineEdit(selectedNode->rawObject.value("text").toString(), inspector_panel_->contentWidget());
    connect(textEdit, &QLineEdit::editingFinished, this, [this, textEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setNodeText(nodeId, textEdit->text()),
            tr("Update Text Failed"));
    });
    addInspectorRow(tr("Text"), textEdit);

    auto *fontNameEdit = new QLineEdit(selectedNode->rawObject.value("fontName").toString(), inspector_panel_->contentWidget());
    connect(fontNameEdit, &QLineEdit::editingFinished, this, [this, fontNameEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "fontName", fontNameEdit->text()),
            tr("Update Font Name Failed"));
    });
    addInspectorRow(tr("Font Name"), fontNameEdit);

    auto *fontSizeSpin = new QSpinBox(inspector_panel_->contentWidget());
    fontSizeSpin->setRange(1, 9999);
    fontSizeSpin->setKeyboardTracking(false);
    fontSizeSpin->setValue(selectedNode->rawObject.value("fontSize").toInt(24));
    connect(fontSizeSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeIntField(nodeId, "fontSize", value),
            tr("Update Font Size Failed"));
    });
    addInspectorRow(tr("Font Size"), fontSizeSpin);

    auto *horizontalAlignCombo = new QComboBox(inspector_panel_->contentWidget());
    const QStringList horizontalAligns = {"left", "center", "right"};
    horizontalAlignCombo->addItems(horizontalAligns);
    const QString currentHorizontalAlign = selectedNode->rawObject.value("horizontalAlign").toString("center");
    const int horizontalAlignIndex = horizontalAligns.indexOf(currentHorizontalAlign);
    horizontalAlignCombo->setCurrentIndex(horizontalAlignIndex >= 0 ? horizontalAlignIndex : 0);
    connect(horizontalAlignCombo, &QComboBox::currentTextChanged, this, [this, nodeId = selectedNode->nodeId](const QString &value) {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "horizontalAlign", value),
            tr("Update Horizontal Align Failed"));
    });
    addInspectorRow(tr("Horizontal Align"), horizontalAlignCombo);

    auto *verticalAlignCombo = new QComboBox(inspector_panel_->contentWidget());
    const QStringList verticalAligns = {"top", "center", "bottom"};
    verticalAlignCombo->addItems(verticalAligns);
    const QString currentVerticalAlign = selectedNode->rawObject.value("verticalAlign").toString("center");
    const int verticalAlignIndex = verticalAligns.indexOf(currentVerticalAlign);
    verticalAlignCombo->setCurrentIndex(verticalAlignIndex >= 0 ? verticalAlignIndex : 0);
    connect(verticalAlignCombo, &QComboBox::currentTextChanged, this, [this, nodeId = selectedNode->nodeId](const QString &value) {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "verticalAlign", value),
            tr("Update Vertical Align Failed"));
    });
    addInspectorRow(tr("Vertical Align"), verticalAlignCombo);

    addInspectorRow(tr("Color"), makeColorEditorForField("color"));

    return true;
}
