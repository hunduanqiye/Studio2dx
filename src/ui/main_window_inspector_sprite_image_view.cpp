#include "ui/main_window.h"

#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>

#include <functional>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorSpriteOrImageViewRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QLineEdit *(
        const QString &initialValue,
        const QString &failureTitle,
        const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
    const std::function<QWidget *(const QString &fieldName)> &makeColorEditorForField,
    const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
    const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview)
{
    if (selectedNode->type != "Sprite" && selectedNode->type != "ImageView") {
        return false;
    }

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
        connect(resourceEdit, &QLineEdit::editingFinished, this, [this, resourceEdit, nodeId = selectedNode->nodeId]() {
            const DocumentOperationResult result = context_.commandModule().setNodeResource(nodeId, resourceEdit->text());
            handleDocumentResult(result, tr("Update Resource Failed"));
            if (result.success) {
                updateInspectorPanel();
            }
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

    addInspectorRow(tr("Color"), makeColorEditorForField("color"));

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
            makeInsetsEditorForField("capInsets", tr("Update Cap Insets Failed")));
    }

    if (QWidget *preview = makeInspectorResourcePreview({"resource"})) {
        addInspectorRow(tr("Resource Preview"), preview);
    }

    return true;
}
