#include "ui/main_window.h"

#include <QCheckBox>
#include <QLineEdit>
#include <QSpinBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorSliderRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QWidget *(const QString &fieldName, const QString &failureTitle)> &makeInsetsEditorForField,
    const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview)
{
    if (selectedNode->type != "Slider") {
        return false;
    }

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
            [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first]() {
                const DocumentOperationResult result =
                    context_.commandModule().setNodeStringField(nodeId, fieldName, resourceEdit->text());
                handleDocumentResult(result, tr("Update Slider Resource Failed"));
                if (result.success) {
                    updateInspectorPanel();
                }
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
        makeInsetsEditorForField("capInsets", tr("Update Cap Insets Failed")));
    if (QWidget *preview = makeInspectorResourcePreview({"thumbResource", "progressResource", "barResource"})) {
        addInspectorRow(tr("Resource Preview"), preview);
    }

    return true;
}
