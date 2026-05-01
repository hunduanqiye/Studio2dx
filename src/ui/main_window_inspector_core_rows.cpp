#include "ui/main_window.h"

#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

void MainWindow::appendInspectorCoreRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow)
{
    auto *nameEdit = new QLineEdit(selectedNode->name, inspector_panel_->contentWidget());
    connect(nameEdit, &QLineEdit::editingFinished, this, [this, nameEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().renameNode(nodeId, nameEdit->text()),
            tr("Rename Node Failed"));
    });

    auto *visibleCheck = new QCheckBox(inspector_panel_->contentWidget());
    visibleCheck->setChecked(selectedNode->visible);
    connect(visibleCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeVisible(nodeId, checked),
            tr("Update Visibility Failed"));
    });

    auto *lockedCheck = new QCheckBox(inspector_panel_->contentWidget());
    lockedCheck->setChecked(selectedNode->locked);
    lockedCheck->setEnabled(selectedNode->nodeId != "root");
    connect(lockedCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "locked", checked),
            tr("Update Lock Failed"));
    });

    auto *opacitySpin = new QSpinBox(inspector_panel_->contentWidget());
    opacitySpin->setRange(0, 255);
    opacitySpin->setKeyboardTracking(false);
    opacitySpin->setValue(selectedNode->opacity);
    connect(opacitySpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeOpacity(nodeId, value),
            tr("Update Opacity Failed"));
    });

    auto *cascadeOpacityCheck = new QCheckBox(inspector_panel_->contentWidget());
    cascadeOpacityCheck->setChecked(selectedNode->cascadeOpacityEnabled);
    connect(cascadeOpacityCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "cascadeOpacityEnabled", checked),
            tr("Update Cascade Opacity Failed"));
    });

    auto *idEdit = new QLineEdit(selectedNode->id, inspector_panel_->contentWidget());
    connect(idEdit, &QLineEdit::editingFinished, this, [this, idEdit, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setNodeBusinessId(nodeId, idEdit->text()),
            tr("Update Business ID Failed"));
    });

    auto *tagSpin = new QSpinBox(inspector_panel_->contentWidget());
    tagSpin->setRange(-999999999, 999999999);
    tagSpin->setKeyboardTracking(false);
    tagSpin->setValue(selectedNode->tag);
    connect(tagSpin, &QAbstractSpinBox::editingFinished, this, [this, tagSpin, nodeId = selectedNode->nodeId]() {
        handleDocumentResult(
            context_.commandModule().setNodeTag(nodeId, tagSpin->value()),
            tr("Update Tag Failed"));
    });

    auto *zOrderSpin = new QSpinBox(inspector_panel_->contentWidget());
    zOrderSpin->setRange(-999999999, 999999999);
    zOrderSpin->setKeyboardTracking(false);
    zOrderSpin->setValue(selectedNode->zOrder);
    connect(zOrderSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeZOrder(nodeId, value),
            tr("Update Z Order Failed"));
    });

    auto *xSpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    xSpin->setRange(-999999.0, 999999.0);
    xSpin->setDecimals(2);
    xSpin->setKeyboardTracking(false);
    xSpin->setValue(selectedNode->x);
    connect(xSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().moveNodeX(nodeId, value),
            tr("Update Position X Failed"));
    });

    auto *ySpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    ySpin->setRange(-999999.0, 999999.0);
    ySpin->setDecimals(2);
    ySpin->setKeyboardTracking(false);
    ySpin->setValue(selectedNode->y);
    connect(ySpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().moveNodeY(nodeId, value),
            tr("Update Position Y Failed"));
    });

    auto *scaleXSpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    scaleXSpin->setRange(-9999.0, 9999.0);
    scaleXSpin->setDecimals(3);
    scaleXSpin->setKeyboardTracking(false);
    scaleXSpin->setValue(selectedNode->scaleX);
    connect(scaleXSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeScaleX(nodeId, value),
            tr("Update Scale X Failed"));
    });

    auto *scaleYSpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    scaleYSpin->setRange(-9999.0, 9999.0);
    scaleYSpin->setDecimals(3);
    scaleYSpin->setKeyboardTracking(false);
    scaleYSpin->setValue(selectedNode->scaleY);
    connect(scaleYSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeScaleY(nodeId, value),
            tr("Update Scale Y Failed"));
    });

    auto *rotationSpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    rotationSpin->setRange(-360000.0, 360000.0);
    rotationSpin->setDecimals(2);
    rotationSpin->setKeyboardTracking(false);
    rotationSpin->setValue(selectedNode->rotation);
    connect(rotationSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeRotation(nodeId, value),
            tr("Update Rotation Failed"));
    });

    auto *widthSpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    widthSpin->setRange(-999999.0, 999999.0);
    widthSpin->setDecimals(2);
    widthSpin->setKeyboardTracking(false);
    widthSpin->setValue(selectedNode->width);
    connect(widthSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeWidth(nodeId, value),
            tr("Update Width Failed"));
    });

    auto *heightSpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    heightSpin->setRange(-999999.0, 999999.0);
    heightSpin->setDecimals(2);
    heightSpin->setKeyboardTracking(false);
    heightSpin->setValue(selectedNode->height);
    connect(heightSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeHeight(nodeId, value),
            tr("Update Height Failed"));
    });

    auto *anchorXSpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    anchorXSpin->setRange(-999.0, 999.0);
    anchorXSpin->setDecimals(3);
    anchorXSpin->setKeyboardTracking(false);
    anchorXSpin->setValue(selectedNode->anchorX);
    connect(anchorXSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeAnchorX(nodeId, value),
            tr("Update Anchor X Failed"));
    });

    auto *anchorYSpin = new QDoubleSpinBox(inspector_panel_->contentWidget());
    anchorYSpin->setRange(-999.0, 999.0);
    anchorYSpin->setDecimals(3);
    anchorYSpin->setKeyboardTracking(false);
    anchorYSpin->setValue(selectedNode->anchorY);
    connect(anchorYSpin, &QDoubleSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](double value) {
        handleDocumentResult(
            context_.commandModule().setNodeAnchorY(nodeId, value),
            tr("Update Anchor Y Failed"));
    });

    addInspectorRow(tr("Name"), nameEdit);
    addInspectorRow(tr("Type"), new QLabel(selectedNode->type, inspector_panel_->contentWidget()));
    addInspectorRow(tr("Node ID"), new QLabel(selectedNode->nodeId, inspector_panel_->contentWidget()));
    addInspectorRow(tr("Business ID"), idEdit);
    addInspectorRow(tr("Tag"), tagSpin);
    addInspectorRow(tr("Z Order"), zOrderSpin);
    addInspectorRow(tr("X"), xSpin);
    addInspectorRow(tr("Y"), ySpin);
    addInspectorRow(tr("Scale X"), scaleXSpin);
    addInspectorRow(tr("Scale Y"), scaleYSpin);
    addInspectorRow(tr("Rotation"), rotationSpin);
    addInspectorRow(tr("Width"), widthSpin);
    addInspectorRow(tr("Height"), heightSpin);
    addInspectorRow(tr("Anchor X"), anchorXSpin);
    addInspectorRow(tr("Anchor Y"), anchorYSpin);
    addInspectorRow(tr("Visible"), visibleCheck);
    addInspectorRow(tr("Locked"), lockedCheck);
    addInspectorRow(tr("Opacity"), opacitySpin);
    addInspectorRow(tr("Cascade Opacity"), cascadeOpacityCheck);
}
