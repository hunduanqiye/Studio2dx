#include "ui/main_window.h"

#include <QCheckBox>
#include <QLineEdit>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorTextFieldRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField)
{
    if (selectedNode->type != "TextField") {
        return false;
    }

    const QVector<QPair<QString, QString>> stringRows = {
        {"text", tr("Text")},
        {"placeholder", tr("Placeholder")},
        {"fontName", tr("Font Name")}};
    for (const auto &row : stringRows) {
        auto *textEdit = new QLineEdit(selectedNode->rawObject.value(row.first).toString(), inspector_panel_->contentWidget());
        connect(
            textEdit,
            &QLineEdit::editingFinished,
            this,
            [this, textEdit, nodeId = selectedNode->nodeId, fieldName = row.first]() {
                handleDocumentResult(
                    context_.commandModule().setNodeStringField(nodeId, fieldName, textEdit->text()),
                    tr("Update TextField Failed"));
            });
        addInspectorRow(row.second, textEdit);
    }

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

    auto *maxLengthEnabledCheck = new QCheckBox(inspector_panel_->contentWidget());
    maxLengthEnabledCheck->setChecked(selectedNode->rawObject.value("maxLengthEnabled").toBool(false));
    connect(maxLengthEnabledCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "maxLengthEnabled", checked),
            tr("Update Max Length Enabled Failed"));
    });
    addInspectorRow(tr("Max Length Enabled"), maxLengthEnabledCheck);

    auto *maxLengthSpin = new QSpinBox(inspector_panel_->contentWidget());
    maxLengthSpin->setRange(0, 999999);
    maxLengthSpin->setKeyboardTracking(false);
    maxLengthSpin->setValue(selectedNode->rawObject.value("maxLength").toInt(0));
    connect(maxLengthSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeIntField(nodeId, "maxLength", value),
            tr("Update Max Length Failed"));
    });
    addInspectorRow(tr("Max Length"), maxLengthSpin);

    auto *passwordEnabledCheck = new QCheckBox(inspector_panel_->contentWidget());
    passwordEnabledCheck->setChecked(selectedNode->rawObject.value("passwordEnabled").toBool(false));
    connect(passwordEnabledCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "passwordEnabled", checked),
            tr("Update Password Enabled Failed"));
    });
    addInspectorRow(tr("Password Enabled"), passwordEnabledCheck);

    return true;
}
