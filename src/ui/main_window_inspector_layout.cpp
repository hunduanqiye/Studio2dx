#include "ui/main_window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>

#include <functional>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorLayoutRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QLineEdit *(
        const QString &initialValue,
        const QString &failureTitle,
        const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
    const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
    const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
    const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview)
{
    if (selectedNode->type != "Layout") {
        return false;
    }

    auto *backgroundResourceEdit = makeImageResourceEdit(
        selectedNode->rawObject.value("backgroundResource").toString(),
        tr("Update Background Resource Failed"),
        [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
            return context_.commandModule().setLayoutBackgroundResource(nodeId, resourcePath);
        });
    backgroundResourceEdit->setProperty("resourceFieldName", "backgroundResource");
    addInspectorRow(tr("Background Resource"), backgroundResourceEdit);
    addAtlasFrameRows("backgroundResource", tr("Background Resource"), tr("Update Background Atlas Resource Failed"));

    auto *clippingCheck = new QCheckBox(inspector_panel_->contentWidget());
    clippingCheck->setChecked(selectedNode->rawObject.value("clippingEnabled").toBool(false));
    connect(clippingCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "clippingEnabled", checked),
            tr("Update Clipping Failed"));
    });
    addInspectorRow(tr("Clipping Enabled"), clippingCheck);

    auto *backgroundScale9Check = new QCheckBox(inspector_panel_->contentWidget());
    backgroundScale9Check->setChecked(selectedNode->rawObject.value("backgroundScale9Enabled").toBool(false));
    connect(backgroundScale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "backgroundScale9Enabled", checked),
            tr("Update Background Scale9 Failed"));
    });
    addInspectorRow(tr("Background Scale9"), backgroundScale9Check);

    addInspectorRow(
        tr("Background Cap Insets"),
        makeInsetsEditorForField("backgroundCapInsets", tr("Update Background Cap Insets Failed")));

    auto *layoutTypeCombo = new QComboBox(inspector_panel_->contentWidget());
    const QStringList layoutTypes = {"absolute", "horizontal", "vertical"};
    layoutTypeCombo->addItems(layoutTypes);
    const QString currentLayoutType = selectedNode->rawObject.value("layoutType").toString("absolute");
    const int layoutTypeIndex = layoutTypes.indexOf(currentLayoutType);
    layoutTypeCombo->setCurrentIndex(layoutTypeIndex >= 0 ? layoutTypeIndex : 0);
    connect(layoutTypeCombo, &QComboBox::currentTextChanged, this, [this, nodeId = selectedNode->nodeId](const QString &value) {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "layoutType", value),
            tr("Update Layout Type Failed"));
    });
    addInspectorRow(tr("Layout Type"), layoutTypeCombo);

    addInspectorRow(
        tr("Padding"),
        makeInsetsEditorForField("padding", tr("Update Padding Failed")));

    if (QWidget *preview = makeInspectorResourcePreview({"backgroundResource"})) {
        addInspectorRow(tr("Resource Preview"), preview);
    }

    return true;
}
