#include "ui/main_window.h"

#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"
#include "ui/resource_panel_helpers.h"

bool MainWindow::appendInspectorParticleSystemRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview)
{
    if (selectedNode->type != "ParticleSystem") {
        return false;
    }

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
            [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, committedValue = initialValue]() mutable {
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
                handleDocumentResult(result, tr("Update Particle Resource Failed"));
                if (result.success) {
                    updateInspectorPanel();
                }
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

    return true;
}
