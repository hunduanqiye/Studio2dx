#include "ui/main_window.h"

#include <QLineEdit>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorRichTextRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField)
{
    if (selectedNode->type != "RichText") {
        return false;
    }

    auto *textEdit = new QLineEdit(selectedNode->rawObject.value("text").toString(), inspector_panel_->contentWidget());
    connect(textEdit, &QLineEdit::editingFinished, this, [this, textEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setNodeText(nodeId, textEdit->text()),
            tr("Update Rich Text Failed"));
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
    addInspectorRow(tr("Color"), makeColorEditorForField("color"));

    return true;
}
