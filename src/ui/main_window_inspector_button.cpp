#include "ui/main_window.h"

#include <QCheckBox>
#include <QLineEdit>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorButtonRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QLineEdit *(
        const QString &initialValue,
        const QString &failureTitle,
        const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
    const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
    const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
    const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField,
    const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview)
{
    if (selectedNode->type != "Button") {
        return false;
    }

    auto *normalResourceEdit = makeImageResourceEdit(
        selectedNode->rawObject.value("normalResource").toString(),
        tr("Update Normal Resource Failed"),
        [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
            return context_.commandModule().setButtonNormalResource(nodeId, resourcePath);
        });
    normalResourceEdit->setProperty("resourceFieldName", "normalResource");
    addInspectorRow(tr("Normal Resource"), normalResourceEdit);
    addAtlasFrameRows("normalResource", tr("Normal Resource"), tr("Update Normal Atlas Resource Failed"));

    auto *pressedResourceEdit = makeImageResourceEdit(
        selectedNode->rawObject.value("pressedResource").toString(),
        tr("Update Pressed Resource Failed"),
        [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
            return context_.commandModule().setButtonPressedResource(nodeId, resourcePath);
        });
    pressedResourceEdit->setProperty("resourceFieldName", "pressedResource");
    addInspectorRow(tr("Pressed Resource"), pressedResourceEdit);
    addAtlasFrameRows("pressedResource", tr("Pressed Resource"), tr("Update Pressed Atlas Resource Failed"));

    auto *disabledResourceEdit = makeImageResourceEdit(
        selectedNode->rawObject.value("disabledResource").toString(),
        tr("Update Disabled Resource Failed"),
        [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
            return context_.commandModule().setButtonDisabledResource(nodeId, resourcePath);
        });
    disabledResourceEdit->setProperty("resourceFieldName", "disabledResource");
    addInspectorRow(tr("Disabled Resource"), disabledResourceEdit);
    addAtlasFrameRows("disabledResource", tr("Disabled Resource"), tr("Update Disabled Atlas Resource Failed"));

    auto *titleTextEdit = new QLineEdit(selectedNode->rawObject.value("titleText").toString(), inspector_panel_->contentWidget());
    connect(titleTextEdit, &QLineEdit::editingFinished, this, [this, titleTextEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setButtonTitleText(nodeId, titleTextEdit->text()),
            tr("Update Title Text Failed"));
    });
    addInspectorRow(tr("Title Text"), titleTextEdit);

    auto *scale9Check = new QCheckBox(inspector_panel_->contentWidget());
    scale9Check->setChecked(selectedNode->rawObject.value("scale9Enabled").toBool(false));
    connect(scale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "scale9Enabled", checked),
            tr("Update Scale9 Failed"));
    });
    addInspectorRow(tr("Scale9 Enabled"), scale9Check);

    addInspectorRow(
        tr("Cap Insets"),
        makeInsetsEditorForField("capInsets", tr("Update Cap Insets Failed")));

    auto *titleFontNameEdit = new QLineEdit(selectedNode->rawObject.value("titleFontName").toString(), inspector_panel_->contentWidget());
    connect(titleFontNameEdit, &QLineEdit::editingFinished, this, [this, titleFontNameEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "titleFontName", titleFontNameEdit->text()),
            tr("Update Title Font Name Failed"));
    });
    addInspectorRow(tr("Title Font Name"), titleFontNameEdit);

    auto *titleFontSizeSpin = new QSpinBox(inspector_panel_->contentWidget());
    titleFontSizeSpin->setRange(1, 9999);
    titleFontSizeSpin->setKeyboardTracking(false);
    titleFontSizeSpin->setValue(selectedNode->rawObject.value("titleFontSize").toInt(24));
    connect(titleFontSizeSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeIntField(nodeId, "titleFontSize", value),
            tr("Update Title Font Size Failed"));
    });
    addInspectorRow(tr("Title Font Size"), titleFontSizeSpin);

    addInspectorRow(tr("Title Color"), makeColorEditorForField("titleColor"));

    if (QWidget *preview = makeInspectorResourcePreview({"normalResource", "pressedResource", "disabledResource"})) {
        addInspectorRow(tr("Resource Preview"), preview);
    }

    return true;
}
