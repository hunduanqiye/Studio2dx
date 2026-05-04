#include "ui/main_window.h"

#include <QCheckBox>
#include <QLineEdit>

#include <functional>

#include "app/application_context.h"
#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

bool MainWindow::appendInspectorCheckBoxRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow,
    const std::function<QLineEdit *(
        const QString &initialValue,
        const QString &failureTitle,
        const std::function<DocumentOperationResult(const QString &)> &submitResource)> &makeImageResourceEdit,
    const std::function<void(const QString &, const QString &, const QString &)> &addAtlasFrameRows,
    const std::function<QWidget *(const QStringList &fieldNames)> &makeInspectorResourcePreview)
{
    if (selectedNode->type != "CheckBox") {
        return false;
    }

    const QVector<QPair<QString, QString>> resourceRows = {
        {"backgroundResource", tr("Background Resource")},
        {"backgroundSelectedResource", tr("Selected Background")},
        {"crossResource", tr("Cross Resource")},
        {"backgroundDisabledResource", tr("Disabled Background")},
        {"crossDisabledResource", tr("Disabled Cross")}};
    for (const auto &row : resourceRows) {
        auto *resourceEdit = makeImageResourceEdit(
            selectedNode->rawObject.value(row.first).toString(),
            tr("Update CheckBox Resource Failed"),
            [this, nodeId = selectedNode->nodeId, fieldName = row.first](const QString &resourcePath) {
                return context_.commandModule().setNodeStringField(nodeId, fieldName, resourcePath);
            });
        resourceEdit->setProperty("resourceFieldName", row.first);
        addInspectorRow(row.second, resourceEdit);
        addAtlasFrameRows(row.first, row.second, tr("Update CheckBox Atlas Resource Failed"));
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

    return true;
}
