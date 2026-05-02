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
        auto *resourceEdit = new ResourceDropLineEdit(
            inspector_panel_->contentWidget(),
            [fieldName = row.first](const QString &resourcePath) {
                return isCompatibleParticleResourceField(fieldName, resourcePath);
            },
            row.first == "plistResource" ? tr("plist resource") : tr("image resource"));
        resourceEdit->setText(initialValue);
        resourceEdit->setResourceRootPath(context_.projectModule().resourceRootPath());
        resourceEdit->setDropErrorHandler([this](const QString &message) {
            QMessageBox::warning(this, tr("Drop Resource Failed"), message);
        });
        resourceEdit->setDropHandler([this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, initialValue](const QString &resourcePath) mutable {
            if (!isCompatibleParticleResourceField(fieldName, resourcePath)) {
                const QString errorMessage = fieldName == "plistResource"
                                                 ? tr("Plist Resource only accepts .plist files.")
                                                 : tr("Texture Resource only accepts image files.");
                QMessageBox::warning(this, tr("Update Particle Resource Failed"), errorMessage);
                resourceEdit->setText(initialValue);
                return;
            }

            const DocumentOperationResult result =
                context_.commandModule().setNodeStringField(nodeId, fieldName, resourcePath);
            if (result.success) {
                resourceEdit->setText(resourcePath);
            } else {
                resourceEdit->setText(initialValue);
            }
            handleDocumentResult(result, tr("Update Particle Resource Failed"));
            if (result.success) {
                updateInspectorPanel();
            }
        });
        connect(resourceEdit, &QLineEdit::editingFinished, this, [this, resourceEdit, nodeId = selectedNode->nodeId, fieldName = row.first, initialValue]() mutable {
            const QString fieldValue = resourceEdit->text().trimmed();
            if (!isCompatibleParticleResourceField(fieldName, fieldValue)) {
                const QString errorMessage = fieldName == "plistResource"
                                                 ? tr("Plist Resource only accepts .plist files.")
                                                 : tr("Texture Resource only accepts image files.");
                QMessageBox::warning(this, tr("Update Particle Resource Failed"), errorMessage);
                resourceEdit->setText(initialValue);
                return;
            }

            const DocumentOperationResult result =
                context_.commandModule().setNodeStringField(nodeId, fieldName, fieldValue);
            if (result.success) {
                resourceEdit->setText(fieldValue);
            } else {
                resourceEdit->setText(initialValue);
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
