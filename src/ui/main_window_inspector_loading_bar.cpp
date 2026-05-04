#include "ui/main_window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorLoadingBarRows(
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
    if (selectedNode->type != "LoadingBar") {
        return false;
    }

    auto *resourceEdit = makeImageResourceEdit(
        selectedNode->rawObject.value("resource").toString(),
        tr("Update Resource Failed"),
        [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
            return context_.commandModule().setNodeResource(nodeId, resourcePath);
    });
    resourceEdit->setProperty("resourceFieldName", "resource");
    addInspectorRow(tr("Resource"), resourceEdit);
    addAtlasFrameRows("resource", tr("Resource"), tr("Update Atlas Resource Failed"));

    auto *percentSpin = new QSpinBox(inspector_panel_->contentWidget());
    percentSpin->setRange(0, 100);
    percentSpin->setKeyboardTracking(false);
    percentSpin->setValue(selectedNode->rawObject.value("percent").toInt(100));
    connect(percentSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeIntField(nodeId, "percent", value),
            tr("Update Percent Failed"));
    });
    addInspectorRow(tr("Percent"), percentSpin);

    auto *directionCombo = new QComboBox(inspector_panel_->contentWidget());
    const QStringList directions = {"leftToRight", "rightToLeft"};
    directionCombo->addItems(directions);
    const QString currentDirection = selectedNode->rawObject.value("direction").toString("leftToRight");
    const int directionIndex = directions.indexOf(currentDirection);
    directionCombo->setCurrentIndex(directionIndex >= 0 ? directionIndex : 0);
    connect(directionCombo, &QComboBox::currentTextChanged, this, [this, nodeId = selectedNode->nodeId](const QString &value) {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "direction", value),
            tr("Update Loading Direction Failed"));
    });
    addInspectorRow(tr("Direction"), directionCombo);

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
    addInspectorRow(tr("Color"), makeColorEditorForField("color"));
    if (QWidget *preview = makeInspectorResourcePreview({"resource"})) {
        addInspectorRow(tr("Resource Preview"), preview);
    }

    return true;
}
