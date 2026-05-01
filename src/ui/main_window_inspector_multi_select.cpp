#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QSpinBox>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::populateInspectorForMultiSelection(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow)
{
    const QStringList selectedNodeIds = context_.documentModule().selection().selectedNodeIds;
    if (selectedNodeIds.size() <= 1) {
        return false;
    }

    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    QVector<const NodeModel *> selectedNodes;
    QStringList editableNodeIds;
    for (const QString &nodeId : selectedNodeIds) {
        const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
        if (node == nullptr || node->nodeId == "root") {
            continue;
        }
        selectedNodes.push_back(node);
        editableNodeIds.push_back(node->nodeId);
    }

    if (selectedNodes.isEmpty()) {
        addInspectorRow(tr("State"), new QLabel(tr("No editable nodes selected."), inspector_panel_->contentWidget()));
        return true;
    }

    auto *stateLabel = new QLabel(tr("%1 nodes selected").arg(selectedNodes.size()), inspector_panel_->contentWidget());

    QString typeLabel = selectedNodes.first()->type;
    for (const NodeModel *node : selectedNodes) {
        if (node->type != typeLabel) {
            typeLabel = tr("Mixed");
            break;
        }
    }

    auto *visibleCheck = new QCheckBox(inspector_panel_->contentWidget());
    visibleCheck->setTristate(true);
    bool firstVisible = selectedNodes.first()->visible;
    bool mixedVisible = false;
    for (const NodeModel *node : selectedNodes) {
        mixedVisible = mixedVisible || node->visible != firstVisible;
    }
    visibleCheck->setCheckState(mixedVisible ? Qt::PartiallyChecked : (firstVisible ? Qt::Checked : Qt::Unchecked));
    connect(visibleCheck, &QCheckBox::checkStateChanged, this, [this, editableNodeIds](Qt::CheckState state) {
        if (state == Qt::PartiallyChecked) {
            return;
        }
        handleDocumentResult(
            context_.commandModule().setNodesVisible(editableNodeIds, state == Qt::Checked),
            tr("Update Visibility Failed"));
    });

    auto *opacitySpin = new QSpinBox(inspector_panel_->contentWidget());
    opacitySpin->setRange(0, 255);
    opacitySpin->setKeyboardTracking(false);
    opacitySpin->setValue(selectedNode->opacity);
    connect(opacitySpin, &QSpinBox::valueChanged, this, [this, editableNodeIds](int value) {
        handleDocumentResult(
            context_.commandModule().setNodesOpacity(editableNodeIds, value),
            tr("Update Opacity Failed"));
    });

    auto *tagSpin = new QSpinBox(inspector_panel_->contentWidget());
    tagSpin->setRange(-999999999, 999999999);
    tagSpin->setKeyboardTracking(false);
    tagSpin->setValue(selectedNode->tag);
    connect(tagSpin, &QAbstractSpinBox::editingFinished, this, [this, tagSpin, editableNodeIds]() {
        handleDocumentResult(
            context_.commandModule().setNodesTag(editableNodeIds, tagSpin->value()),
            tr("Update Tag Failed"));
    });

    auto *zOrderSpin = new QSpinBox(inspector_panel_->contentWidget());
    zOrderSpin->setRange(-999999999, 999999999);
    zOrderSpin->setKeyboardTracking(false);
    zOrderSpin->setValue(selectedNode->zOrder);
    connect(zOrderSpin, &QSpinBox::valueChanged, this, [this, editableNodeIds](int value) {
        handleDocumentResult(
            context_.commandModule().setNodesZOrder(editableNodeIds, value),
            tr("Update Z Order Failed"));
    });

    auto makeDoubleSpin = [this](double value) {
        auto *spin = new QDoubleSpinBox(inspector_panel_->contentWidget());
        spin->setRange(-999999.0, 999999.0);
        spin->setDecimals(3);
        spin->setKeyboardTracking(false);
        spin->setValue(value);
        return spin;
    };

    auto *xSpin = makeDoubleSpin(selectedNode->x);
    connect(xSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        QVector<NodePositionChange> changes;
        const NodeModel *rootNode = context_.documentModule().rootNodeModel();
        for (const QString &nodeId : editableNodeIds) {
            const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
            if (node != nullptr) {
                changes.push_back(NodePositionChange{nodeId, value, node->y});
            }
        }
        handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Update Position X Failed"));
    });

    auto *ySpin = makeDoubleSpin(selectedNode->y);
    connect(ySpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        QVector<NodePositionChange> changes;
        const NodeModel *rootNode = context_.documentModule().rootNodeModel();
        for (const QString &nodeId : editableNodeIds) {
            const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
            if (node != nullptr) {
                changes.push_back(NodePositionChange{nodeId, node->x, value});
            }
        }
        handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Update Position Y Failed"));
    });

    auto *scaleXSpin = makeDoubleSpin(selectedNode->scaleX);
    connect(scaleXSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        handleDocumentResult(context_.commandModule().setNodesScaleX(editableNodeIds, value), tr("Update Scale X Failed"));
    });

    auto *scaleYSpin = makeDoubleSpin(selectedNode->scaleY);
    connect(scaleYSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        handleDocumentResult(context_.commandModule().setNodesScaleY(editableNodeIds, value), tr("Update Scale Y Failed"));
    });

    auto *rotationSpin = makeDoubleSpin(selectedNode->rotation);
    connect(rotationSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        handleDocumentResult(context_.commandModule().setNodesRotation(editableNodeIds, value), tr("Update Rotation Failed"));
    });

    auto *widthSpin = makeDoubleSpin(selectedNode->width);
    connect(widthSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        handleDocumentResult(context_.commandModule().setNodesWidth(editableNodeIds, value), tr("Update Width Failed"));
    });

    auto *heightSpin = makeDoubleSpin(selectedNode->height);
    connect(heightSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        handleDocumentResult(context_.commandModule().setNodesHeight(editableNodeIds, value), tr("Update Height Failed"));
    });

    auto *anchorXSpin = makeDoubleSpin(selectedNode->anchorX);
    anchorXSpin->setRange(-999.0, 999.0);
    connect(anchorXSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        handleDocumentResult(context_.commandModule().setNodesAnchorX(editableNodeIds, value), tr("Update Anchor X Failed"));
    });

    auto *anchorYSpin = makeDoubleSpin(selectedNode->anchorY);
    anchorYSpin->setRange(-999.0, 999.0);
    connect(anchorYSpin, &QDoubleSpinBox::valueChanged, this, [this, editableNodeIds](double value) {
        handleDocumentResult(context_.commandModule().setNodesAnchorY(editableNodeIds, value), tr("Update Anchor Y Failed"));
    });

    addInspectorRow(tr("State"), stateLabel);
    addInspectorRow(tr("Type"), new QLabel(typeLabel, inspector_panel_->contentWidget()));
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
    addInspectorRow(tr("Opacity"), opacitySpin);
    return true;
}
