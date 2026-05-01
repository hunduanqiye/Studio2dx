#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAbstractSpinBox>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStatusBar>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"
#include "ui/resource_panel_helpers.h"

namespace
{
void clearLayoutItems(QLayout *layout)
{
    if (layout == nullptr) {
        return;
    }

    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QLayout *childLayout = item->layout()) {
            clearLayoutItems(childLayout);
            delete childLayout;
        } else if (QWidget *widget = item->widget()) {
            delete widget;
        }
        delete item;
    }
}
}

void MainWindow::setupInspectorDock()
{
    inspector_dock_ = new QDockWidget(tr("Inspector"), this);
    inspector_dock_->setObjectName("InspectorDock");
    inspector_dock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    inspector_panel_ = new InspectorPanel(inspector_dock_);
    inspector_dock_->setWidget(inspector_panel_);
    addDockWidget(Qt::RightDockWidgetArea, inspector_dock_);
    window_menu_->addAction(inspector_dock_->toggleViewAction());
}

void MainWindow::updateInspectorPanel()
{
    if (inspector_panel_->sectionsLayout() == nullptr || inspector_panel_->sectionsContainer() == nullptr) {
        return;
    }

    clearLayoutItems(inspector_panel_->sectionsLayout());

    auto makeSection = [this](const QString &title, const QString &key, bool defaultExpanded) {
        auto *section = new QWidget(inspector_panel_->sectionsContainer());
        auto *sectionLayout = new QVBoxLayout(section);
        sectionLayout->setContentsMargins(0, 0, 0, 0);
        sectionLayout->setSpacing(0);

        auto *header = new QToolButton(section);
        header->setObjectName("InspectorSectionHeader");
        header->setText(title);
        header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        header->setCheckable(true);
        header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        auto *body = new QWidget(section);
        body->setObjectName("InspectorSectionBody");
        auto *bodyLayout = new QFormLayout(body);
        bodyLayout->setContentsMargins(10, 8, 10, 8);
        bodyLayout->setHorizontalSpacing(10);
        bodyLayout->setVerticalSpacing(6);
        bodyLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

        const QString settingsKey = QString("inspector/section/%1").arg(key);
        const bool expanded = QSettings().value(settingsKey, defaultExpanded).toBool();
        header->setChecked(expanded);
        header->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        body->setVisible(expanded);

        connect(header, &QToolButton::toggled, body, [header, body, settingsKey](bool checked) {
            body->setVisible(checked);
            header->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
            QSettings().setValue(settingsKey, checked);
        });

        sectionLayout->addWidget(header);
        sectionLayout->addWidget(body);
        section->setVisible(false);
        inspector_panel_->sectionsLayout()->addWidget(section);
        return std::pair<QWidget *, QFormLayout *>(section, bodyLayout);
    };

    const auto favoritesSection = makeSection(tr("Favorites"), "favorites", true);
    const auto basicSection = makeSection(tr("Basic"), "basic", true);
    const auto transformSection = makeSection(tr("Transform"), "transform", true);
    const auto displaySection = makeSection(tr("Display"), "display", true);
    const auto typeSection = makeSection(tr("Type Properties"), "typeProperties", true);
    const auto extendedSection = makeSection(tr("Extended Data"), "extended", false);

    auto normalizedLabel = [](const QString &label) {
        return label.trimmed().toLower();
    };

    auto addInspectorRow = [&](const QString &label, QWidget *field) {
        QWidget *targetSection = typeSection.first;
        QFormLayout *targetForm = typeSection.second;
        const QString key = normalizedLabel(label);
        if (key == "favorites" || key.startsWith("favorite ")) {
            targetSection = favoritesSection.first;
            targetForm = favoritesSection.second;
        } else if (key == "name" || key == "state" || key == "abnormal" || key == "type" ||
                   key == "node id" || key == "business id" || key == "tag" || key == "z order" ||
                   key == "children") {
            targetSection = basicSection.first;
            targetForm = basicSection.second;
        } else if (key == "x" || key == "y" || key == "scale x" || key == "scale y" ||
                   key == "rotation" || key == "width" || key == "height" ||
                   key == "anchor x" || key == "anchor y") {
            targetSection = transformSection.first;
            targetForm = transformSection.second;
        } else if (key == "visible" || key == "locked" || key == "opacity" || key == "cascade opacity") {
            targetSection = displaySection.first;
            targetForm = displaySection.second;
        } else if (key == "custom data") {
            targetSection = extendedSection.first;
            targetForm = extendedSection.second;
        }

        targetSection->setVisible(true);
        targetForm->addRow(label, field);
    };

    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        addInspectorRow(tr("State"), new QLabel(tr("No node selected."), inspector_panel_->contentWidget()));
        return;
    }

    if (selectedNode->abnormal) {
        auto *abnormalLabel = new QLabel(selectedNode->abnormalReason, inspector_panel_->contentWidget());
        abnormalLabel->setWordWrap(true);
        addInspectorRow(tr("Abnormal"), abnormalLabel);
    }

    const QStringList favoriteProperties =
        QSettings().value("inspector/favoriteProperties", QStringList{"Name", "X", "Y", "Width", "Height"}).toStringList();
    if (!favoriteProperties.isEmpty()) {
        auto favoriteValue = [selectedNode](const QString &propertyName) {
            const QString normalized = propertyName.trimmed().toLower();
            if (normalized == "name") {
                return selectedNode->name;
            }
            if (normalized == "type") {
                return selectedNode->type;
            }
            if (normalized == "id" || normalized == "business id") {
                return selectedNode->id;
            }
            if (normalized == "tag") {
                return QString::number(selectedNode->tag);
            }
            if (normalized == "zorder" || normalized == "z order") {
                return QString::number(selectedNode->zOrder);
            }
            if (normalized == "x") {
                return QString::number(selectedNode->x);
            }
            if (normalized == "y") {
                return QString::number(selectedNode->y);
            }
            if (normalized == "width") {
                return QString::number(selectedNode->width);
            }
            if (normalized == "height") {
                return QString::number(selectedNode->height);
            }
            if (normalized == "opacity") {
                return QString::number(selectedNode->opacity);
            }
            if (normalized == "cascade opacity" || normalized == "cascadeopacity" ||
                normalized == "cascade opacity enabled" || normalized == "cascadeopacityenabled") {
                return selectedNode->cascadeOpacityEnabled ? QStringLiteral("true") : QStringLiteral("false");
            }
            if (selectedNode->rawObject.contains(propertyName)) {
                const QJsonValue value = selectedNode->rawObject.value(propertyName);
                if (value.isString()) {
                    return value.toString();
                }
                if (value.isDouble()) {
                    return QString::number(value.toDouble());
                }
                if (value.isBool()) {
                    return value.toBool() ? QString("true") : QString("false");
                }
                if (value.isObject()) {
                    return QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
                }
            }
            return QString("-");
        };

        auto *favoritesLabel = new QLabel(tr("Configured in File > Favorite Properties"), inspector_panel_->contentWidget());
        favoritesLabel->setWordWrap(true);
        addInspectorRow(tr("Favorites"), favoritesLabel);
        for (const QString &propertyName : favoriteProperties) {
            addInspectorRow(
                tr("Favorite %1").arg(propertyName),
                new QLabel(favoriteValue(propertyName), inspector_panel_->contentWidget()));
        }
    }

    const QStringList selectedNodeIds = context_.documentModule().selection().selectedNodeIds;
    if (selectedNodeIds.size() > 1) {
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
            return;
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
        return;
    }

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

    auto makeColorEditor = [this, nodeId = selectedNode->nodeId](const QJsonObject &source, const QString &fieldName) {
        QJsonObject color = source.value(fieldName).toObject();
        auto *container = new QWidget(inspector_panel_->contentWidget());
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);

        auto makeChannelSpin = [container](int value) {
            auto *spin = new QSpinBox(container);
            spin->setRange(0, 255);
            spin->setKeyboardTracking(false);
            spin->setValue(value);
            return spin;
        };

        auto *redSpin = makeChannelSpin(color.value("r").toInt(255));
        auto *greenSpin = makeChannelSpin(color.value("g").toInt(255));
        auto *blueSpin = makeChannelSpin(color.value("b").toInt(255));

        layout->addWidget(new QLabel(tr("R"), container));
        layout->addWidget(redSpin);
        layout->addWidget(new QLabel(tr("G"), container));
        layout->addWidget(greenSpin);
        layout->addWidget(new QLabel(tr("B"), container));
        layout->addWidget(blueSpin);

        auto updateColor = [this, nodeId, fieldName, redSpin, greenSpin, blueSpin]() {
            QJsonObject nextColor;
            nextColor.insert("r", redSpin->value());
            nextColor.insert("g", greenSpin->value());
            nextColor.insert("b", blueSpin->value());
            handleDocumentResult(
                context_.commandModule().setNodeObjectField(nodeId, fieldName, nextColor),
                tr("Update Color Failed"));
        };
        connect(redSpin, &QSpinBox::valueChanged, this, updateColor);
        connect(greenSpin, &QSpinBox::valueChanged, this, updateColor);
        connect(blueSpin, &QSpinBox::valueChanged, this, updateColor);
        return container;
    };

    auto makeInsetsEditor = [this, nodeId = selectedNode->nodeId](
                                const QJsonObject &source,
                                const QString &fieldName,
                                const QString &failureTitle) {
        QJsonObject insets = source.value(fieldName).toObject();
        auto *container = new QWidget(inspector_panel_->contentWidget());
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);

        auto makeInsetSpin = [container](int value) {
            auto *spin = new QSpinBox(container);
            spin->setRange(-999999, 999999);
            spin->setKeyboardTracking(false);
            spin->setValue(value);
            return spin;
        };

        auto *leftSpin = makeInsetSpin(insets.value("left").toInt(0));
        auto *topSpin = makeInsetSpin(insets.value("top").toInt(0));
        auto *rightSpin = makeInsetSpin(insets.value("right").toInt(0));
        auto *bottomSpin = makeInsetSpin(insets.value("bottom").toInt(0));

        layout->addWidget(new QLabel(tr("L"), container));
        layout->addWidget(leftSpin);
        layout->addWidget(new QLabel(tr("T"), container));
        layout->addWidget(topSpin);
        layout->addWidget(new QLabel(tr("R"), container));
        layout->addWidget(rightSpin);
        layout->addWidget(new QLabel(tr("B"), container));
        layout->addWidget(bottomSpin);

        auto updateInsets = [this, nodeId, fieldName, failureTitle, leftSpin, topSpin, rightSpin, bottomSpin]() {
            QJsonObject nextInsets;
            nextInsets.insert("left", leftSpin->value());
            nextInsets.insert("top", topSpin->value());
            nextInsets.insert("right", rightSpin->value());
            nextInsets.insert("bottom", bottomSpin->value());
            handleDocumentResult(
                context_.commandModule().setNodeObjectField(nodeId, fieldName, nextInsets),
                failureTitle);
        };
        connect(leftSpin, &QSpinBox::valueChanged, this, updateInsets);
        connect(topSpin, &QSpinBox::valueChanged, this, updateInsets);
        connect(rightSpin, &QSpinBox::valueChanged, this, updateInsets);
        connect(bottomSpin, &QSpinBox::valueChanged, this, updateInsets);
        return container;
    };

    auto makeSizeObjectEditor = [this, nodeId = selectedNode->nodeId](
                                    const QJsonObject &source,
                                    const QString &fieldName,
                                    const QString &failureTitle) {
        QJsonObject size = source.value(fieldName).toObject();
        auto *container = new QWidget(inspector_panel_->contentWidget());
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);

        auto makeDimensionSpin = [container](int value) {
            auto *spin = new QSpinBox(container);
            spin->setRange(0, 999999);
            spin->setKeyboardTracking(false);
            spin->setValue(value);
            return spin;
        };

        auto *widthSpin = makeDimensionSpin(size.value("width").toInt(0));
        auto *heightSpin = makeDimensionSpin(size.value("height").toInt(0));

        layout->addWidget(new QLabel(tr("W"), container));
        layout->addWidget(widthSpin);
        layout->addWidget(new QLabel(tr("H"), container));
        layout->addWidget(heightSpin);

        auto updateSize = [this, nodeId, fieldName, failureTitle, widthSpin, heightSpin]() {
            QJsonObject nextSize;
            nextSize.insert("width", widthSpin->value());
            nextSize.insert("height", heightSpin->value());
            handleDocumentResult(
                context_.commandModule().setNodeObjectField(nodeId, fieldName, nextSize),
                failureTitle);
        };
        connect(widthSpin, &QSpinBox::valueChanged, this, updateSize);
        connect(heightSpin, &QSpinBox::valueChanged, this, updateSize);
        return container;
    };

    auto makeStringCombo = [this, nodeId = selectedNode->nodeId](
                               const QString &fieldName,
                               const QStringList &values,
                               const QString &currentValue,
                               const QString &failureTitle) {
        auto *combo = new QComboBox(inspector_panel_->contentWidget());
        combo->addItems(values);
        const int currentIndex = values.indexOf(currentValue);
        combo->setCurrentIndex(currentIndex >= 0 ? currentIndex : 0);
        connect(combo, &QComboBox::currentTextChanged, this, [this, nodeId, fieldName, failureTitle](const QString &value) {
            handleDocumentResult(
                context_.commandModule().setNodeStringField(nodeId, fieldName, value),
                failureTitle);
        });
        return combo;
    };

    auto handleResourceEditResult = [this](const DocumentOperationResult &result, const QString &failureTitle) {
        handleDocumentResult(result, failureTitle);
        if (result.success) {
            updateInspectorPanel();
        }
    };

    auto makeImageResourceEdit =
        [this, handleResourceEditResult](
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource) -> QLineEdit * {
        auto *resourceEdit = new ResourceDropLineEdit(inspector_panel_->contentWidget());
        resourceEdit->setText(initialValue);
        resourceEdit->setResourceRootPath(context_.projectModule().resourceRootPath());
        resourceEdit->setDropErrorHandler([this](const QString &message) {
            QMessageBox::warning(this, tr("Drop Resource Failed"), message);
        });
        resourceEdit->setDropHandler([this, resourceEdit, submitResource, handleResourceEditResult, failureTitle](const QString &resourcePath) {
            const DocumentOperationResult result = submitResource(resourcePath);
            if (result.success) {
                resourceEdit->setText(resourcePath);
                addRecentResourcePath(resourcePath);
            }
            handleResourceEditResult(result, failureTitle);
        });
        connect(resourceEdit, &QLineEdit::editingFinished, this, [resourceEdit, submitResource, handleResourceEditResult, failureTitle]() {
            const DocumentOperationResult result = submitResource(resourceEdit->text());
            handleResourceEditResult(result, failureTitle);
        });
        return resourceEdit;
    };

    auto makeInspectorResourcePreview = [this, selectedNode](const QStringList &fieldNames) -> QWidget * {
        QString fieldName;
        QString resourcePath;
        for (const QString &candidate : fieldNames) {
            const QString value = selectedNode->rawObject.value(candidate).toString().trimmed();
            if (!value.isEmpty()) {
                fieldName = candidate;
                resourcePath = value;
                break;
            }
        }

        if (resourcePath.isEmpty()) {
            return nullptr;
        }

        auto *container = new QWidget(inspector_panel_->contentWidget());
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(8);

        auto *previewLabel = new QLabel(container);
        previewLabel->setFixedSize(120, 120);
        previewLabel->setFrameShape(QFrame::StyledPanel);
        previewLabel->setAlignment(Qt::AlignCenter);
        previewLabel->setText(tr("No preview"));

        auto *infoLabel = new QLabel(container);
        infoLabel->setWordWrap(true);
        infoLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

        QStringList infoLines;
        infoLines << QString("%1: %2").arg(fieldName, resourcePath);

        const auto &project = context_.projectModule();
        if (!project.hasOpenProject() || !project.resourceRootAvailable()) {
            infoLines << tr("resourceRoot unavailable");
            infoLabel->setText(infoLines.join('\n'));
            layout->addWidget(previewLabel, 0, Qt::AlignTop);
            layout->addWidget(infoLabel, 1);
            return container;
        }

        const QString absolutePath = QDir(project.resourceRootPath()).filePath(resourcePath);
        const QFileInfo fileInfo(absolutePath);
        if (!fileInfo.exists()) {
            infoLines << tr("missing: %1").arg(absolutePath);
            infoLabel->setText(infoLines.join('\n'));
            layout->addWidget(previewLabel, 0, Qt::AlignTop);
            layout->addWidget(infoLabel, 1);
            return container;
        }

        if (!fileInfo.isFile()) {
            infoLines << tr("not a file");
            infoLabel->setText(infoLines.join('\n'));
            layout->addWidget(previewLabel, 0, Qt::AlignTop);
            layout->addWidget(infoLabel, 1);
            return container;
        }

        if (isSupportedImageResourcePath(absolutePath)) {
            const QPixmap pixmap(absolutePath);
            if (!pixmap.isNull()) {
                previewLabel->setPixmap(pixmap.scaled(previewLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                previewLabel->setText(QString());
                infoLines << QString("%1 x %2").arg(pixmap.width()).arg(pixmap.height());
            } else {
                infoLines << tr("image decode failed");
            }
        } else {
            infoLines << tr("non-image resource");
        }

        infoLabel->setText(infoLines.join('\n'));
        layout->addWidget(previewLabel, 0, Qt::AlignTop);
        layout->addWidget(infoLabel, 1);
        return container;
    };

    if (selectedNode->type == "Label") {
        auto *textEdit = new QLineEdit(selectedNode->rawObject.value("text").toString(), inspector_panel_->contentWidget());
        connect(textEdit, &QLineEdit::editingFinished, this, [this, textEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setNodeText(nodeId, textEdit->text()),
                tr("Update Text Failed"));
        });
        addInspectorRow(tr("Text"), textEdit);

        auto *fontNameEdit = new QLineEdit(selectedNode->rawObject.value("fontName").toString(), inspector_panel_->contentWidget());
        connect(fontNameEdit, &QLineEdit::editingFinished, this, [this, fontNameEdit, nodeId = selectedNode->nodeId]() {
            handleDocumentResult(
                context_.commandModule().setNodeStringField(nodeId, "fontName", fontNameEdit->text()),
                tr("Update Font Name Failed"));
        });
        auto *fontSizeSpin = new QSpinBox(inspector_panel_->contentWidget());
        fontSizeSpin->setRange(1, 9999);
        fontSizeSpin->setKeyboardTracking(false);
        fontSizeSpin->setValue(selectedNode->rawObject.value("fontSize").toInt(24));
        connect(fontSizeSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "fontSize", value),
                tr("Update Font Size Failed"));
        });
        addInspectorRow(tr("Font Name"), fontNameEdit);
        addInspectorRow(tr("Font Size"), fontSizeSpin);
        addInspectorRow(
            tr("Horizontal Align"),
            makeStringCombo(
                "horizontalAlign",
                {"left", "center", "right"},
                selectedNode->rawObject.value("horizontalAlign").toString("center"),
                tr("Update Horizontal Align Failed")));
        addInspectorRow(
            tr("Vertical Align"),
            makeStringCombo(
                "verticalAlign",
                {"top", "center", "bottom"},
                selectedNode->rawObject.value("verticalAlign").toString("center"),
                tr("Update Vertical Align Failed")));
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));
    } else if (selectedNode->type == "Sprite" || selectedNode->type == "ImageView") {
        QLineEdit *resourceEdit = nullptr;
        if (selectedNode->type == "Sprite") {
            resourceEdit = makeImageResourceEdit(
                selectedNode->rawObject.value("resource").toString(),
                tr("Update Resource Failed"),
                [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
                    return applyResourceToNodeWithSpriteAutoSize(nodeId, resourcePath);
                });
        } else {
            resourceEdit = new QLineEdit(selectedNode->rawObject.value("resource").toString(), inspector_panel_->contentWidget());
            connect(resourceEdit, &QLineEdit::editingFinished, this, [this, resourceEdit, nodeId = selectedNode->nodeId, handleResourceEditResult]() {
                handleResourceEditResult(
                    context_.commandModule().setNodeResource(nodeId, resourceEdit->text()),
                    tr("Update Resource Failed"));
            });
        }
        addInspectorRow(tr("Resource"), resourceEdit);
        if (selectedNode->type == "Sprite") {
            auto *resetSizeButton = new QPushButton(tr("Reset To Image Size"), inspector_panel_->contentWidget());
            const QSize imageSize = resolveImagePixelSizeForResource(selectedNode->rawObject.value("resource").toString());
            if (imageSize.isEmpty()) {
                resetSizeButton->setEnabled(false);
                resetSizeButton->setToolTip(tr("Current resource is unavailable or not a decodable image under resourceRoot."));
            } else {
                resetSizeButton->setToolTip(tr("Set size to %1 x %2").arg(imageSize.width()).arg(imageSize.height()));
                connect(resetSizeButton, &QPushButton::clicked, this, [this, nodeId = selectedNode->nodeId, imageSize]() {
                    QJsonObject sizeObject;
                    sizeObject.insert("width", imageSize.width());
                    sizeObject.insert("height", imageSize.height());
                    handleDocumentResult(
                        context_.commandModule().setNodeObjectField(nodeId, "size", sizeObject),
                        tr("Reset Sprite Size Failed"));
                });
            }
            addInspectorRow(tr("Size"), resetSizeButton);
        }
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));

        if (selectedNode->type == "ImageView") {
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
                makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        }
        if (QWidget *preview = makeInspectorResourcePreview({"resource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "Button") {
        auto *normalResourceEdit = makeImageResourceEdit(
            selectedNode->rawObject.value("normalResource").toString(),
            tr("Update Normal Resource Failed"),
            [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
                return context_.commandModule().setButtonNormalResource(nodeId, resourcePath);
            });
        addInspectorRow(tr("Normal Resource"), normalResourceEdit);

        auto *pressedResourceEdit = makeImageResourceEdit(
            selectedNode->rawObject.value("pressedResource").toString(),
            tr("Update Pressed Resource Failed"),
            [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
                return context_.commandModule().setButtonPressedResource(nodeId, resourcePath);
            });
        addInspectorRow(tr("Pressed Resource"), pressedResourceEdit);

        auto *disabledResourceEdit = makeImageResourceEdit(
            selectedNode->rawObject.value("disabledResource").toString(),
            tr("Update Disabled Resource Failed"),
            [this, nodeId = selectedNode->nodeId](const QString &resourcePath) {
                return context_.commandModule().setButtonDisabledResource(nodeId, resourcePath);
            });
        addInspectorRow(tr("Disabled Resource"), disabledResourceEdit);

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
        auto *titleFontNameEdit = new QLineEdit(selectedNode->rawObject.value("titleFontName").toString(), inspector_panel_->contentWidget());
        connect(
            titleFontNameEdit,
            &QLineEdit::editingFinished,
            this,
            [this, titleFontNameEdit, nodeId = selectedNode->nodeId]() {
                handleDocumentResult(
                    context_.commandModule().setNodeStringField(nodeId, "titleFontName", titleFontNameEdit->text()),
                    tr("Update Title Font Name Failed"));
            });
        auto *titleFontSizeSpin = new QSpinBox(inspector_panel_->contentWidget());
        titleFontSizeSpin->setRange(1, 9999);
        titleFontSizeSpin->setKeyboardTracking(false);
        titleFontSizeSpin->setValue(selectedNode->rawObject.value("titleFontSize").toInt(24));
        connect(titleFontSizeSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "titleFontSize", value),
                tr("Update Title Font Size Failed"));
        });
        addInspectorRow(tr("Scale9 Enabled"), scale9Check);
        addInspectorRow(
            tr("Cap Insets"),
            makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        addInspectorRow(tr("Title Font Name"), titleFontNameEdit);
        addInspectorRow(tr("Title Font Size"), titleFontSizeSpin);
        addInspectorRow(tr("Title Color"), makeColorEditor(selectedNode->rawObject, "titleColor"));
        if (QWidget *preview = makeInspectorResourcePreview({"normalResource", "pressedResource", "disabledResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "Layout") {
        auto *backgroundResourceEdit =
            new QLineEdit(selectedNode->rawObject.value("backgroundResource").toString(), inspector_panel_->contentWidget());
        connect(
            backgroundResourceEdit,
            &QLineEdit::editingFinished,
            this,
            [this, backgroundResourceEdit, nodeId = selectedNode->nodeId, handleResourceEditResult]() {
                handleResourceEditResult(
                    context_.commandModule().setLayoutBackgroundResource(nodeId, backgroundResourceEdit->text()),
                    tr("Update Background Resource Failed"));
            });
        addInspectorRow(tr("Background Resource"), backgroundResourceEdit);

        auto *clippingCheck = new QCheckBox(inspector_panel_->contentWidget());
        clippingCheck->setChecked(selectedNode->rawObject.value("clippingEnabled").toBool(false));
        connect(clippingCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "clippingEnabled", checked),
                tr("Update Clipping Failed"));
        });
        auto *backgroundScale9Check = new QCheckBox(inspector_panel_->contentWidget());
        backgroundScale9Check->setChecked(selectedNode->rawObject.value("backgroundScale9Enabled").toBool(false));
        connect(backgroundScale9Check, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "backgroundScale9Enabled", checked),
                tr("Update Background Scale9 Failed"));
        });
        addInspectorRow(tr("Clipping Enabled"), clippingCheck);
        addInspectorRow(tr("Background Scale9"), backgroundScale9Check);
        addInspectorRow(
            tr("Background Cap Insets"),
            makeInsetsEditor(selectedNode->rawObject, "backgroundCapInsets", tr("Update Background Cap Insets Failed")));
        addInspectorRow(
            tr("Layout Type"),
            makeStringCombo(
                "layoutType",
                {"absolute", "horizontal", "vertical"},
                selectedNode->rawObject.value("layoutType").toString("absolute"),
                tr("Update Layout Type Failed")));
        addInspectorRow(
            tr("Padding"),
            makeInsetsEditor(selectedNode->rawObject, "padding", tr("Update Padding Failed")));
        if (QWidget *preview = makeInspectorResourcePreview({"backgroundResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "ScrollView") {
        auto *backgroundResourceEdit =
            new QLineEdit(selectedNode->rawObject.value("backgroundResource").toString(), inspector_panel_->contentWidget());
        connect(
            backgroundResourceEdit,
            &QLineEdit::editingFinished,
            this,
            [this, backgroundResourceEdit, nodeId = selectedNode->nodeId, handleResourceEditResult]() {
                handleResourceEditResult(
                    context_.commandModule().setLayoutBackgroundResource(nodeId, backgroundResourceEdit->text()),
                    tr("Update Background Resource Failed"));
            });
        addInspectorRow(tr("Background Resource"), backgroundResourceEdit);

        addInspectorRow(
            tr("Inner Size"),
            makeSizeObjectEditor(selectedNode->rawObject, "innerSize", tr("Update Inner Size Failed")));
        addInspectorRow(
            tr("Direction"),
            makeStringCombo(
                "direction",
                {"vertical", "horizontal", "both"},
                selectedNode->rawObject.value("direction").toString("vertical"),
                tr("Update Scroll Direction Failed")));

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
    } else if (selectedNode->type == "ListView") {
        addInspectorRow(
            tr("Direction"),
            makeStringCombo(
                "direction",
                {"vertical", "horizontal"},
                selectedNode->rawObject.value("direction").toString("vertical"),
                tr("Update List Direction Failed")));
        addInspectorRow(
            tr("Gravity"),
            makeStringCombo(
                "gravity",
                {"left", "center", "right"},
                selectedNode->rawObject.value("gravity").toString("center"),
                tr("Update List Gravity Failed")));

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
    } else if (selectedNode->type == "PageView") {
        addInspectorRow(
            tr("Direction"),
            makeStringCombo(
                "direction",
                {"horizontal", "vertical"},
                selectedNode->rawObject.value("direction").toString("horizontal"),
                tr("Update Page Direction Failed")));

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
    } else if (selectedNode->type == "LoadingBar") {
        auto *resourceEdit = new QLineEdit(selectedNode->rawObject.value("resource").toString(), inspector_panel_->contentWidget());
        connect(resourceEdit, &QLineEdit::editingFinished, this, [this, resourceEdit, nodeId = selectedNode->nodeId, handleResourceEditResult]() {
            handleResourceEditResult(
                context_.commandModule().setNodeResource(nodeId, resourceEdit->text()),
                tr("Update Resource Failed"));
        });
        addInspectorRow(tr("Resource"), resourceEdit);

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
        addInspectorRow(
            tr("Direction"),
            makeStringCombo(
                "direction",
                {"leftToRight", "rightToLeft"},
                selectedNode->rawObject.value("direction").toString("leftToRight"),
                tr("Update Loading Direction Failed")));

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
            makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));
        if (QWidget *preview = makeInspectorResourcePreview({"resource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "Slider") {
        const QVector<QPair<QString, QString>> resourceRows = {
            {"barResource", tr("Bar Resource")},
            {"progressResource", tr("Progress Resource")},
            {"thumbResource", tr("Thumb Resource")}};
        for (const auto &row : resourceRows) {
            auto *resourceEdit = new QLineEdit(selectedNode->rawObject.value(row.first).toString(), inspector_panel_->contentWidget());
            connect(
                resourceEdit,
                &QLineEdit::editingFinished,
                this,
                [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, handleResourceEditResult]() {
                    handleResourceEditResult(
                        context_.commandModule().setNodeStringField(nodeId, fieldName, resourceEdit->text()),
                        tr("Update Slider Resource Failed"));
                });
            addInspectorRow(row.second, resourceEdit);
        }

        auto *percentSpin = new QSpinBox(inspector_panel_->contentWidget());
        percentSpin->setRange(0, 100);
        percentSpin->setKeyboardTracking(false);
        percentSpin->setValue(selectedNode->rawObject.value("percent").toInt(50));
        connect(percentSpin, &QSpinBox::valueChanged, this, [this, nodeId = selectedNode->nodeId](int value) {
            handleDocumentResult(
                context_.commandModule().setNodeIntField(nodeId, "percent", value),
                tr("Update Percent Failed"));
        });
        addInspectorRow(tr("Percent"), percentSpin);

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
            makeInsetsEditor(selectedNode->rawObject, "capInsets", tr("Update Cap Insets Failed")));
        if (QWidget *preview = makeInspectorResourcePreview({"thumbResource", "progressResource", "barResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "CheckBox") {
        const QVector<QPair<QString, QString>> resourceRows = {
            {"backgroundResource", tr("Background Resource")},
            {"backgroundSelectedResource", tr("Selected Background")},
            {"crossResource", tr("Cross Resource")},
            {"backgroundDisabledResource", tr("Disabled Background")},
            {"crossDisabledResource", tr("Disabled Cross")}};
        for (const auto &row : resourceRows) {
            auto *resourceEdit = new QLineEdit(selectedNode->rawObject.value(row.first).toString(), inspector_panel_->contentWidget());
            connect(
                resourceEdit,
                &QLineEdit::editingFinished,
                this,
                [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, handleResourceEditResult]() {
                    handleResourceEditResult(
                        context_.commandModule().setNodeStringField(nodeId, fieldName, resourceEdit->text()),
                        tr("Update CheckBox Resource Failed"));
                });
            addInspectorRow(row.second, resourceEdit);
        }

        auto *selectedCheck = new QCheckBox(inspector_panel_->contentWidget());
        selectedCheck->setChecked(selectedNode->rawObject.value("selected").toBool(false));
        connect(selectedCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "selected", checked),
                tr("Update Selected Failed"));
        });
        addInspectorRow(tr("Selected"), selectedCheck);
        if (QWidget *preview = makeInspectorResourcePreview(
                {"crossResource", "backgroundSelectedResource", "backgroundResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    } else if (selectedNode->type == "TextField") {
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
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));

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
    } else if (selectedNode->type == "RichText") {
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
        addInspectorRow(tr("Color"), makeColorEditor(selectedNode->rawObject, "color"));
    } else if (selectedNode->type == "ParticleSystem") {
        const QVector<QPair<QString, QString>> resourceRows = {
            {"plistResource", tr("Plist Resource")},
            {"textureResource", tr("Texture Resource")}};
        for (const auto &row : resourceRows) {
            const QString initialValue = selectedNode->rawObject.value(row.first).toString();
            auto *resourceEdit = new QLineEdit(initialValue, inspector_panel_->contentWidget());
            connect(
                resourceEdit,
                &QLineEdit::editingFinished,
                this,
                [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, committedValue = initialValue, handleResourceEditResult]() mutable {
                    const QString fieldValue = resourceEdit->text().trimmed();
                    if (!isCompatibleParticleResourceField(fieldName, fieldValue)) {
                        const QString errorMessage = fieldName == "plistResource"
                                                         ? tr("Plist Resource only accepts .plist files.")
                                                         : tr("Texture Resource only accepts image files.");
                        QMessageBox::warning(this, tr("Update Particle Resource Failed"), errorMessage);
                        resourceEdit->setText(committedValue);
                        return;
                    }
                    const DocumentOperationResult result =
                        context_.commandModule().setNodeStringField(nodeId, fieldName, fieldValue);
                    if (result.success) {
                        committedValue = fieldValue;
                    }
                    handleResourceEditResult(result, tr("Update Particle Resource Failed"));
                });
            addInspectorRow(row.second, resourceEdit);
        }

        auto *autoRemoveCheck = new QCheckBox(inspector_panel_->contentWidget());
        autoRemoveCheck->setChecked(selectedNode->rawObject.value("autoRemoveOnFinish").toBool(false));
        connect(autoRemoveCheck, &QCheckBox::toggled, this, [this, nodeId = selectedNode->nodeId](bool checked) {
            handleDocumentResult(
                context_.commandModule().setNodeBoolField(nodeId, "autoRemoveOnFinish", checked),
                tr("Update Auto Remove Failed"));
        });
        addInspectorRow(tr("Auto Remove On Finish"), autoRemoveCheck);
        if (QWidget *preview = makeInspectorResourcePreview({"textureResource", "plistResource"})) {
            addInspectorRow(tr("Resource Preview"), preview);
        }
    }

    auto *customDataEditor = new QTextEdit(inspector_panel_->contentWidget());
    customDataEditor->setAcceptRichText(false);
    customDataEditor->setMinimumHeight(80);
    customDataEditor->setPlainText(QString::fromUtf8(QJsonDocument(
        selectedNode->rawObject.value("customData").toObject()).toJson(QJsonDocument::Indented)));

    auto *applyCustomDataButton = new QPushButton(tr("Apply Custom Data"), inspector_panel_->contentWidget());
    connect(
        applyCustomDataButton,
        &QPushButton::clicked,
        this,
        [this, customDataEditor, nodeId = selectedNode->nodeId]() {
            QJsonParseError parseError;
            const QJsonDocument document =
                QJsonDocument::fromJson(customDataEditor->toPlainText().toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                QMessageBox::warning(
                    this,
                    tr("Update Custom Data Failed"),
                    tr("customData must be a valid JSON object."));
                return;
            }

            handleDocumentResult(
                context_.commandModule().setNodeCustomData(nodeId, document.object()),
                tr("Update Custom Data Failed"));
        });

    auto *customDataContainer = new QWidget(inspector_panel_->contentWidget());
    auto *customDataLayout = new QVBoxLayout(customDataContainer);
    customDataLayout->setContentsMargins(0, 0, 0, 0);
    customDataLayout->setSpacing(6);
    customDataLayout->addWidget(customDataEditor);
    customDataLayout->addWidget(applyCustomDataButton);
    addInspectorRow(tr("Custom Data"), customDataContainer);

    addInspectorRow(
        tr("Children"), new QLabel(QString::number(selectedNode->children.size()), inspector_panel_->contentWidget()));
}

void MainWindow::moveHierarchyNode(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex)
{
    if (sourceNodeId.isEmpty()) {
        return;
    }

    handleDocumentResult(
        context_.commandModule().moveNodeToParent(sourceNodeId, targetParentNodeId, targetIndex),
        tr("Move Node Failed"));
}

void MainWindow::alignSelectedNodes(const QString &mode)
{
    const NodeModel *rootNode = context_.documentModule().rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    struct AlignNode
    {
        QString nodeId;
        double x = 0.0;
        double y = 0.0;
        double width = 0.0;
        double height = 0.0;
        double anchorX = 0.5;
        double anchorY = 0.5;
        double left = 0.0;
        double right = 0.0;
        double bottom = 0.0;
        double top = 0.0;
        double centerX = 0.0;
        double centerY = 0.0;
        double parentWidth = 0.0;
        double parentHeight = 0.0;
    };

    const bool parentAlignMode = mode.startsWith("parent");
    QVector<AlignNode> nodes;
    for (const QString &nodeId : context_.documentModule().selection().selectedNodeIds) {
        const NodeModel *node = findNodeById(*rootNode, nodeId);
        if (node == nullptr || node->nodeId == "root") {
            continue;
        }

        const NodeModel *parentNode = parentAlignMode ? findParentNodeById(*rootNode, nodeId) : nullptr;
        if (parentAlignMode && parentNode == nullptr) {
            continue;
        }

        AlignNode alignNode;
        alignNode.nodeId = node->nodeId;
        alignNode.x = node->x;
        alignNode.y = node->y;
        alignNode.width = std::abs(node->width * node->scaleX);
        alignNode.height = std::abs(node->height * node->scaleY);
        if (parentNode != nullptr) {
            alignNode.parentWidth = std::abs(parentNode->width);
            alignNode.parentHeight = std::abs(parentNode->height);
        }
        alignNode.anchorX = node->anchorX;
        alignNode.anchorY = node->anchorY;
        alignNode.left = alignNode.x - alignNode.anchorX * alignNode.width;
        alignNode.right = alignNode.left + alignNode.width;
        alignNode.bottom = alignNode.y - alignNode.anchorY * alignNode.height;
        alignNode.top = alignNode.bottom + alignNode.height;
        alignNode.centerX = (alignNode.left + alignNode.right) * 0.5;
        alignNode.centerY = (alignNode.bottom + alignNode.top) * 0.5;
        nodes.push_back(alignNode);
    }

    if (parentAlignMode && nodes.isEmpty()) {
        statusBar()->showMessage(tr("Select at least one non-root node to align to parent."), 3000);
        return;
    }

    if (!parentAlignMode && nodes.size() < 2) {
        statusBar()->showMessage(tr("Select at least two non-root nodes to align."), 3000);
        return;
    }

    double minLeft = std::numeric_limits<double>::max();
    double maxRight = std::numeric_limits<double>::lowest();
    double minBottom = std::numeric_limits<double>::max();
    double maxTop = std::numeric_limits<double>::lowest();
    for (const AlignNode &node : nodes) {
        minLeft = std::min(minLeft, node.left);
        maxRight = std::max(maxRight, node.right);
        minBottom = std::min(minBottom, node.bottom);
        maxTop = std::max(maxTop, node.top);
    }

    const double targetCenterX = (minLeft + maxRight) * 0.5;
    const double targetCenterY = (minBottom + maxTop) * 0.5;
    QVector<NodePositionChange> changes;

    if (parentAlignMode) {
        for (const AlignNode &node : nodes) {
            NodePositionChange change;
            change.nodeId = node.nodeId;
            change.x = node.x;
            change.y = node.y;

            if (mode == "parentLeft") {
                change.x = node.anchorX * node.width;
            } else if (mode == "parentRight") {
                change.x = node.parentWidth - (1.0 - node.anchorX) * node.width;
            } else if (mode == "parentHorizontalCenter") {
                change.x = node.parentWidth * 0.5 - (0.5 - node.anchorX) * node.width;
            } else if (mode == "parentCenter") {
                change.x = node.parentWidth * 0.5 - (0.5 - node.anchorX) * node.width;
                change.y = node.parentHeight * 0.5 - (0.5 - node.anchorY) * node.height;
            } else if (mode == "parentTop") {
                change.y = node.parentHeight - (1.0 - node.anchorY) * node.height;
            } else if (mode == "parentBottom") {
                change.y = node.anchorY * node.height;
            } else if (mode == "parentVerticalCenter") {
                change.y = node.parentHeight * 0.5 - (0.5 - node.anchorY) * node.height;
            } else {
                return;
            }

            changes.push_back(change);
        }

        handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Align Nodes To Parent Failed"));
        return;
    }

    if (mode == "horizontalDistribute" || mode == "verticalDistribute") {
        if (nodes.size() < 3) {
            statusBar()->showMessage(tr("Select at least three non-root nodes to distribute."), 3000);
            return;
        }

        if (mode == "horizontalDistribute") {
            std::sort(nodes.begin(), nodes.end(), [](const AlignNode &left, const AlignNode &right) {
                return left.left < right.left;
            });

            double totalWidth = 0.0;
            for (const AlignNode &node : nodes) {
                totalWidth += node.width;
            }

            const double gap = (maxRight - minLeft - totalWidth) / (nodes.size() - 1);
            double cursor = minLeft;
            for (const AlignNode &node : nodes) {
                changes.push_back(NodePositionChange{node.nodeId, cursor + node.anchorX * node.width, node.y});
                cursor += node.width + gap;
            }
        } else {
            std::sort(nodes.begin(), nodes.end(), [](const AlignNode &left, const AlignNode &right) {
                return left.bottom < right.bottom;
            });

            double totalHeight = 0.0;
            for (const AlignNode &node : nodes) {
                totalHeight += node.height;
            }

            const double gap = (maxTop - minBottom - totalHeight) / (nodes.size() - 1);
            double cursor = minBottom;
            for (const AlignNode &node : nodes) {
                changes.push_back(NodePositionChange{node.nodeId, node.x, cursor + node.anchorY * node.height});
                cursor += node.height + gap;
            }
        }

        handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Distribute Nodes Failed"));
        return;
    }

    for (const AlignNode &node : nodes) {
        NodePositionChange change;
        change.nodeId = node.nodeId;
        change.x = node.x;
        change.y = node.y;

        if (mode == "left") {
            change.x = minLeft + node.anchorX * node.width;
        } else if (mode == "right") {
            change.x = maxRight - (1.0 - node.anchorX) * node.width;
        } else if (mode == "horizontalCenter") {
            change.x = targetCenterX - (0.5 - node.anchorX) * node.width;
        } else if (mode == "top") {
            change.y = maxTop - (1.0 - node.anchorY) * node.height;
        } else if (mode == "bottom") {
            change.y = minBottom + node.anchorY * node.height;
        } else if (mode == "verticalCenter") {
            change.y = targetCenterY - (0.5 - node.anchorY) * node.height;
        } else {
            return;
        }

        changes.push_back(change);
    }

    handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Align Nodes Failed"));
}

