#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QApplication>
#include <QAbstractSpinBox>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QDir>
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
#include <QPixmap>
#include <QPushButton>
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
#include "ui/inspector_property_builders.h"
#include "ui/inspector_panel.h"
#include "ui/resource_panel_helpers.h"

void MainWindow::updateInspectorPanel()
{
    if (inspector_panel_ == nullptr) {
        return;
    }

    if (inspector_panel_updating_) {
        return;
    }

    inspector_panel_updating_ = true;
    struct InspectorUpdateGuard
    {
        bool &flag;
        ~InspectorUpdateGuard()
        {
            flag = false;
        }
    } guard{inspector_panel_updating_};

    inspector_panel_->resetSections();

    const auto favoritesSection = createInspectorSection(inspector_panel_, tr("Favorites"), "favorites", true);
    const auto basicSection = createInspectorSection(inspector_panel_, tr("Basic"), "basic", true);
    const auto transformSection = createInspectorSection(inspector_panel_, tr("Transform"), "transform", true);
    const auto displaySection = createInspectorSection(inspector_panel_, tr("Display"), "display", true);
    const auto typeSection = createInspectorSection(inspector_panel_, tr("Type Properties"), "typeProperties", true);
    const auto extendedSection = createInspectorSection(inspector_panel_, tr("Extended Data"), "extended", false);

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

    appendInspectorAbnormalRow(selectedNode, addInspectorRow);

    appendInspectorFavoriteRows(selectedNode, addInspectorRow);

    if (populateInspectorForMultiSelection(selectedNode, addInspectorRow)) {
        return;
    }

    appendInspectorCoreRows(selectedNode, addInspectorRow);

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

    auto handleResourceEditResult = [this](const DocumentOperationResult &result, const QString &failureTitle) {
        handleDocumentResult(result, failureTitle);
        if (result.success) {
            scheduleUiRefresh();
        }
    };

    auto makeImageResourceEdit =
        [this, handleResourceEditResult](
            const QString &initialValue,
            const QString &failureTitle,
            const std::function<DocumentOperationResult(const QString &)> &submitResource) -> QLineEdit * {
        auto *resourceEdit = new ResourceDropLineEdit(
            inspector_panel_->contentWidget(),
            {},
            tr("image resource"),
            {},
            [this](const QString &message) {
                QMessageBox::warning(this, tr("Drop Resource Failed"), message);
            });
        resourceEdit->setText(initialValue);
        resourceEdit->setResourceRootPath(context_.projectModule().resourceRootPath());
        resourceEdit->setDropHandler([this, resourceEdit, submitResource, handleResourceEditResult, failureTitle](const QString &resourcePath) {
            const DocumentOperationResult result = submitResource(resourcePath);
            if (result.success) {
                resourceEdit->setText(resourcePath);
                addRecentResourcePath(resourcePath);
            }
            handleResourceEditResult(result, failureTitle);
        });
        resourceEdit->setAtlasFrameDropHandler([this, resourceEdit, handleResourceEditResult, failureTitle](const QString &atlasPath, const QString &frameName) {
            if (atlasPath.trimmed().isEmpty() || frameName.trimmed().isEmpty()) {
                return;
            }

            const QString resourceFieldName = resourceEdit->property("resourceFieldName").toString().trimmed();
            if (!supportsAtlasForResourceField(resourceFieldName)) {
                QMessageBox::warning(this, tr("Drop Resource Failed"), tr("Target field does not support atlas frames."));
                return;
            }

            const NodeModel *selectedNode = context_.documentModule().selectedNode();
            if (selectedNode == nullptr) {
                return;
            }
            const DocumentOperationResult result =
                applyAtlasFrameToNodeResource(selectedNode->nodeId, resourceFieldName, atlasPath, frameName);
            if (result.success) {
                resourceEdit->setText(QString());
                addRecentResourcePath(atlasPath);
            }
            handleResourceEditResult(result, failureTitle);
        });
        connect(resourceEdit, &QLineEdit::editingFinished, this, [resourceEdit, submitResource, handleResourceEditResult, failureTitle]() {
            const DocumentOperationResult result = submitResource(resourceEdit->text());
            handleResourceEditResult(result, failureTitle);
        });
        return resourceEdit;
    };

    auto addAtlasFrameRows =
        [this, selectedNode, &addInspectorRow](
            const QString &resourceFieldName,
            const QString &labelPrefix,
            const QString &failureTitle) {
            if (!supportsAtlasForResourceField(resourceFieldName)) {
                return;
            }

            const QString atlasFieldName = atlasFieldNameForResourceField(resourceFieldName);
            const QString frameFieldName = frameFieldNameForResourceField(resourceFieldName);
            auto currentAtlasAndFrame = [this, nodeId = selectedNode->nodeId, atlasFieldName, frameFieldName]() {
                const NodeModel *rootNode = context_.documentModule().rootNodeModel();
                const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
                if (node == nullptr) {
                    return qMakePair(QString(), QString());
                }
                return qMakePair(
                    node->rawObject.value(atlasFieldName).toString(),
                    node->rawObject.value(frameFieldName).toString());
            };

            auto *atlasEdit = new ResourceDropLineEdit(
                inspector_panel_->contentWidget(),
                {},
                tr("atlas frame"),
                {},
                [this](const QString &message) {
                    QMessageBox::warning(this, tr("Drop Resource Failed"), message);
                });
            atlasEdit->setText(selectedNode->rawObject.value(atlasFieldName).toString());
            atlasEdit->setResourceRootPath(context_.projectModule().resourceRootPath());
            connect(atlasEdit, &QLineEdit::editingFinished, this, [this, atlasEdit, resourceFieldName, failureTitle, currentAtlasAndFrame, nodeId = selectedNode->nodeId]() {
                const auto atlasAndFrame = currentAtlasAndFrame();
                const DocumentOperationResult result =
                    applyAtlasFrameToNodeResource(nodeId, resourceFieldName, atlasEdit->text(), atlasAndFrame.second);
                handleDocumentResult(result, failureTitle);
                if (result.success) {
                    scheduleUiRefresh();
                }
            });
            addInspectorRow(labelPrefix + tr(" Atlas"), atlasEdit);

            auto *frameEdit = new ResourceDropLineEdit(
                inspector_panel_->contentWidget(),
                {},
                tr("atlas frame"),
                {},
                [this](const QString &message) {
                    QMessageBox::warning(this, tr("Drop Resource Failed"), message);
                });
            frameEdit->setText(selectedNode->rawObject.value(frameFieldName).toString());
            frameEdit->setResourceRootPath(context_.projectModule().resourceRootPath());
            connect(frameEdit, &QLineEdit::editingFinished, this, [this, frameEdit, resourceFieldName, failureTitle, currentAtlasAndFrame, nodeId = selectedNode->nodeId]() {
                const auto atlasAndFrame = currentAtlasAndFrame();
                const DocumentOperationResult result =
                    applyAtlasFrameToNodeResource(nodeId, resourceFieldName, atlasAndFrame.first, frameEdit->text());
                handleDocumentResult(result, failureTitle);
                if (result.success) {
                    scheduleUiRefresh();
                }
            });
            addInspectorRow(labelPrefix + tr(" Frame"), frameEdit);

            const auto applyDroppedAtlasFrame =
                [this, atlasEdit, frameEdit, resourceFieldName, failureTitle, nodeId = selectedNode->nodeId](
                    const QString &atlasPath,
                    const QString &frameName) {
                    if (atlasPath.trimmed().isEmpty() || frameName.trimmed().isEmpty()) {
                        return;
                    }

                    const DocumentOperationResult result =
                        applyAtlasFrameToNodeResource(nodeId, resourceFieldName, atlasPath, frameName);
                    handleDocumentResult(result, failureTitle);
                    if (result.success) {
                        atlasEdit->setText(atlasPath);
                        frameEdit->setText(frameName);
                        scheduleUiRefresh();
                    }
                };
            atlasEdit->setAtlasFrameDropHandler(applyDroppedAtlasFrame);
            frameEdit->setAtlasFrameDropHandler(applyDroppedAtlasFrame);
        };

    auto makeInspectorResourcePreview = [this, selectedNode](const QStringList &fieldNames) -> QWidget * {
        QString fieldName;
        QString resourcePath;
        QString atlasPath;
        QString frameName;
        for (const QString &candidate : fieldNames) {
            const QString atlasFieldName = atlasFieldNameForResourceField(candidate);
            const QString frameFieldName = frameFieldNameForResourceField(candidate);
            const QString candidateAtlas = atlasFieldName.isEmpty()
                                               ? QString()
                                               : selectedNode->rawObject.value(atlasFieldName).toString().trimmed();
            const QString candidateFrame = frameFieldName.isEmpty()
                                               ? QString()
                                               : selectedNode->rawObject.value(frameFieldName).toString().trimmed();
            if (!candidateAtlas.isEmpty() && !candidateFrame.isEmpty()) {
                fieldName = candidate;
                atlasPath = candidateAtlas;
                frameName = candidateFrame;
                break;
            }
            const QString value = selectedNode->rawObject.value(candidate).toString().trimmed();
            if (!value.isEmpty()) {
                fieldName = candidate;
                resourcePath = value;
                break;
            }
        }

        if (resourcePath.isEmpty() && atlasPath.isEmpty()) {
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
        QString previewResourcePath = resourcePath;
        if (!atlasPath.isEmpty()) {
            infoLines << QString("%1Atlas: %2").arg(fieldName, atlasPath);
            infoLines << QString("%1Frame: %2").arg(fieldName, frameName);
            previewResourcePath = atlasTextureResourcePath(context_.projectModule().resourceRootPath(), atlasPath);
            if (previewResourcePath.isEmpty()) {
                infoLines << tr("atlas textureFileName unavailable");
            }
        } else {
            infoLines << QString("%1: %2").arg(fieldName, resourcePath);
        }

        const auto &project = context_.projectModule();
        if (!project.hasOpenProject() || !project.resourceRootAvailable()) {
            infoLines << tr("resourceRoot unavailable");
            infoLabel->setText(infoLines.join('\n'));
            layout->addWidget(previewLabel, 0, Qt::AlignTop);
            layout->addWidget(infoLabel, 1);
            return container;
        }

        const QString absolutePath = QDir(project.resourceRootPath()).filePath(previewResourcePath);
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

    if (appendInspectorLabelRows(
            selectedNode,
            addInspectorRow,
            [&](const QString &fieldName) {
                return makeColorEditor(selectedNode->rawObject, fieldName);
            })) {
    } else if (appendInspectorSpriteOrImageViewRows(
                   selectedNode,
                   addInspectorRow,
                   makeImageResourceEdit,
                   addAtlasFrameRows,
                   [&](const QString &fieldName) {
                       return makeColorEditor(selectedNode->rawObject, fieldName);
                   },
                   [&](const QString &fieldName, const QString &failureTitle) {
                       return makeInsetsEditor(selectedNode->rawObject, fieldName, failureTitle);
                   },
                   [&](const QStringList &fieldNames) {
                       return makeInspectorResourcePreview(fieldNames);
                   })) {
    } else if (appendInspectorButtonRows(
                   selectedNode,
                   addInspectorRow,
                   makeImageResourceEdit,
                   addAtlasFrameRows,
                   [&](const QString &fieldName, const QString &failureTitle) {
                       return makeInsetsEditor(selectedNode->rawObject, fieldName, failureTitle);
                   },
                   [&](const QString &fieldName) {
                       return makeColorEditor(selectedNode->rawObject, fieldName);
                   },
                   [&](const QStringList &fieldNames) {
                       return makeInspectorResourcePreview(fieldNames);
                   })) {
    } else if (appendInspectorLayoutRows(
                   selectedNode,
                   addInspectorRow,
                   makeImageResourceEdit,
                   addAtlasFrameRows,
                   [&](const QString &fieldName, const QString &failureTitle) {
                       return makeInsetsEditor(selectedNode->rawObject, fieldName, failureTitle);
                   },
                   [&](const QStringList &fieldNames) {
                       return makeInspectorResourcePreview(fieldNames);
                   })) {
    } else if (appendInspectorScrollViewRows(
                   selectedNode,
                   addInspectorRow,
                   makeImageResourceEdit,
                   addAtlasFrameRows,
                   [&](const QString &fieldName, const QString &failureTitle) {
                       return makeSizeObjectEditor(selectedNode->rawObject, fieldName, failureTitle);
                   },
                   [&](const QStringList &fieldNames) {
                       return makeInspectorResourcePreview(fieldNames);
                   })) {
    } else if (appendInspectorListViewRows(selectedNode, addInspectorRow)) {
    } else if (appendInspectorPageViewRows(selectedNode, addInspectorRow)) {
    } else if (appendInspectorLoadingBarRows(
                   selectedNode,
                   addInspectorRow,
                   makeImageResourceEdit,
                   addAtlasFrameRows,
                   [&](const QString &fieldName, const QString &failureTitle) {
                       return makeInsetsEditor(selectedNode->rawObject, fieldName, failureTitle);
                   },
                   [&](const QString &fieldName) {
                       return makeColorEditor(selectedNode->rawObject, fieldName);
                   },
                   [&](const QStringList &fieldNames) {
                       return makeInspectorResourcePreview(fieldNames);
                   })) {
    } else if (appendInspectorSliderRows(
                   selectedNode,
                   addInspectorRow,
                   makeImageResourceEdit,
                   addAtlasFrameRows,
                   [&](const QString &fieldName, const QString &failureTitle) {
                       return makeInsetsEditor(selectedNode->rawObject, fieldName, failureTitle);
                   },
                   [&](const QStringList &fieldNames) {
                       return makeInspectorResourcePreview(fieldNames);
                   })) {
    } else if (appendInspectorCheckBoxRows(
                   selectedNode,
                   addInspectorRow,
                   makeImageResourceEdit,
                   addAtlasFrameRows,
                   [&](const QStringList &fieldNames) {
                       return makeInspectorResourcePreview(fieldNames);
                   })) {
    } else if (appendInspectorTextFieldRows(
                   selectedNode,
                   addInspectorRow,
                   [&](const QString &fieldName) {
                       return makeColorEditor(selectedNode->rawObject, fieldName);
                   })) {
    } else if (appendInspectorRichTextRows(
                   selectedNode,
                   addInspectorRow,
                   [&](const QString &fieldName) {
                       return makeColorEditor(selectedNode->rawObject, fieldName);
                   })) {
    } else if (appendInspectorParticleSystemRows(
                   selectedNode,
                   addInspectorRow,
                   [&](const QStringList &fieldNames) {
                       return makeInspectorResourcePreview(fieldNames);
                   })) {
    }

    appendInspectorCustomDataRow(selectedNode, addInspectorRow);

    addInspectorRow(
        tr("Children"), new QLabel(QString::number(selectedNode->children.size()), inspector_panel_->contentWidget()));
}

void MainWindow::commitInspectorFocusEdits()
{
    QWidget *focusWidget = QApplication::focusWidget();
    if (focusWidget == nullptr) {
        return;
    }

    if (inspector_panel_ != nullptr && inspector_panel_->isAncestorOf(focusWidget)) {
        focusWidget->clearFocus();
    }
}

