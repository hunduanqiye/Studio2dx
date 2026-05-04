#include "ui/main_window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>

#include <functional>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorScrollViewRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QLineEdit *(
        const QString &initialValue,
        const QString &failureTitle,
        const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
    const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
    const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeSizeObjectEditorForField,
    const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview)
{
    if (selectedNode->type != "ScrollView") {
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

    addInspectorRow(
        tr("Inner Size"),
        makeSizeObjectEditorForField("innerSize", tr("Update Inner Size Failed")));

    auto *directionCombo = new QComboBox(inspector_panel_->contentWidget());
    const QStringList directions = {"vertical", "horizontal", "both"};
    directionCombo->addItems(directions);
    const QString currentDirection = selectedNode->rawObject.value("direction").toString("vertical");
    const int directionIndex = directions.indexOf(currentDirection);
    directionCombo->setCurrentIndex(directionIndex >= 0 ? directionIndex : 0);
    connect(directionCombo, &QComboBox::currentTextChanged, this, [this, nodeId = selectedNode->nodeId](const QString &value) {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "direction", value),
            tr("Update Scroll Direction Failed"));
    });
    addInspectorRow(tr("Direction"), directionCombo);

    auto *bounceCheck = new QCheckBox(inspector_panel_->contentWidget());
    bounceCheck->setChecked(selectedNode->rawObject.value("bounceEnabled").toBool(false));
    connect(bounceCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "bounceEnabled", checked),
            tr("Update Bounce Failed"));
    });
    addInspectorRow(tr("Bounce Enabled"), bounceCheck);

    auto *scrollBarCheck = new QCheckBox(inspector_panel_->contentWidget());
    scrollBarCheck->setChecked(selectedNode->rawObject.value("scrollBarEnabled").toBool(true));
    connect(scrollBarCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "scrollBarEnabled", checked),
            tr("Update Scroll Bar Failed"));
    });
    addInspectorRow(tr("Scroll Bar Enabled"), scrollBarCheck);

    auto *clippingCheck = new QCheckBox(inspector_panel_->contentWidget());
    clippingCheck->setChecked(selectedNode->rawObject.value("clippingEnabled").toBool(true));
    connect(clippingCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "clippingEnabled", checked),
            tr("Update Clipping Failed"));
    });
    addInspectorRow(tr("Clipping Enabled"), clippingCheck);

    if (QWidget *preview = makeInspectorResourcePreview({"backgroundResource"})) {
        addInspectorRow(tr("Resource Preview"), preview);
    }

    return true;
}
