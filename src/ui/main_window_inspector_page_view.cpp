#include "ui/main_window.h"

#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorPageViewRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow)
{
    if (selectedNode->type != "PageView") {
        return false;
    }

    auto *directionCombo = new QComboBox(inspector_panel_->contentWidget());
    const QStringList directions = {"horizontal", "vertical"};
    directionCombo->addItems(directions);
    const QString currentDirection = selectedNode->rawObject.value("direction").toString("horizontal");
    const int directionIndex = directions.indexOf(currentDirection);
    directionCombo->setCurrentIndex(directionIndex >= 0 ? directionIndex : 0);
    connect(directionCombo, &QComboBox::currentTextChanged, this, [this, nodeId = selectedNode->nodeId](const QString &value) {
        handleDocumentResult(
            context_.commandModule().setNodeStringField(nodeId, "direction", value),
            tr("Update Page Direction Failed"));
    });
    addInspectorRow(tr("Direction"), directionCombo);

    auto *pageIndexSpin = new QSpinBox(inspector_panel_->contentWidget());
    pageIndexSpin->setRange(0, 999999);
    pageIndexSpin->setKeyboardTracking(false);
    pageIndexSpin->setValue(selectedNode->rawObject.value("pageIndex").toInt(0));
    connect(pageIndexSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
        handleDocumentResult(
            context_.commandModule().setNodeIntField(nodeId, "pageIndex", value),
            tr("Update Page Index Failed"));
    });
    addInspectorRow(tr("Page Index"), pageIndexSpin);

    auto *bounceCheck = new QCheckBox(inspector_panel_->contentWidget());
    bounceCheck->setChecked(selectedNode->rawObject.value("bounceEnabled").toBool(false));
    connect(bounceCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "bounceEnabled", checked),
            tr("Update Bounce Failed"));
    });
    addInspectorRow(tr("Bounce Enabled"), bounceCheck);

    auto *indicatorCheck = new QCheckBox(inspector_panel_->contentWidget());
    indicatorCheck->setChecked(selectedNode->rawObject.value("indicatorEnabled").toBool(false));
    connect(indicatorCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
        handleDocumentResult(
            context_.commandModule().setNodeBoolField(nodeId, "indicatorEnabled", checked),
            tr("Update Indicator Failed"));
    });
    addInspectorRow(tr("Indicator Enabled"), indicatorCheck);

    return true;
}
