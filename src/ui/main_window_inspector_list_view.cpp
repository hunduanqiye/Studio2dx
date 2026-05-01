#include "ui/main_window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorListViewRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow)
{
    if (selectedNode->type != "ListView") {
        return false;
    }

    auto *directionCombo = new QComboBox(inspector_panel_->contentWidget());
    const QStringList directions = {"vertical", "horizontal"};
    directionCombo->addItems(directions);
    const QString currentDirection = selectedNode->rawObject.value("direction").toString("vertical");
    const int directionIndex = directions.indexOf(currentDirection);
    directionCombo->setCurrentIndex(directionIndex >= 0 ? directionIndex : 0);
    connect(directionCombo, &QComboBox::currentTextChanged, this, [this, nodeId = selectedNode->nodeId](const QString &value) {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "direction", value),
            tr("Update List Direction Failed"));
    });
    addInspectorRow(tr("Direction"), directionCombo);

    auto *gravityCombo = new QComboBox(inspector_panel_->contentWidget());
    const QStringList gravities = {"left", "center", "right"};
    gravityCombo->addItems(gravities);
    const QString currentGravity = selectedNode->rawObject.value("gravity").toString("center");
    const int gravityIndex = gravities.indexOf(currentGravity);
    gravityCombo->setCurrentIndex(gravityIndex >= 0 ? gravityIndex : 0);
    connect(gravityCombo, &QComboBox::currentTextChanged, this, [this, nodeId = selectedNode->nodeId](const QString &value) {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "gravity", value),
            tr("Update List Gravity Failed"));
    });
    addInspectorRow(tr("Gravity"), gravityCombo);

    auto *itemMarginSpin = new QSpinBox(inspector_panel_->contentWidget());
    itemMarginSpin->setRange(0, 999999);
    itemMarginSpin->setKeyboardTracking(false);
    itemMarginSpin->setValue(selectedNode->rawObject.value("itemMargin").toInt(0));
    connect(itemMarginSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeIntField(nodeId, "itemMargin", value),
            tr("Update Item Margin Failed"));
    });
    addInspectorRow(tr("Item Margin"), itemMarginSpin);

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

    return true;
}
