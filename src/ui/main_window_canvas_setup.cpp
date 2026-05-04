#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QPointF>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"

void MainWindow::setupCentralCanvas()
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    canvas_view_ = new CanvasView(central);
    canvas_view_->setDocumentModule(&context_.documentModule());
    canvas_view_->setSelectionHandlers(
        [this](const QString &nodeId, bool toggleSelection) {
            commitInspectorFocusEdits();
            const bool selected = toggleSelection
                                      ? context_.documentModule().toggleNodeSelection(nodeId)
                                      : context_.documentModule().selectSingleNode(nodeId);
            if (selected) {
                refreshUiState();
            }
        },
        [this](const QStringList &nodeIds, const QString &primaryNodeId) {
            commitInspectorFocusEdits();
            if (context_.documentModule().selectNodes(nodeIds, primaryNodeId)) {
                refreshUiState();
            }
        },
        [this]() {
            commitInspectorFocusEdits();
            context_.documentModule().clearSelection();
            refreshUiState();
        });
    canvas_view_->setMoveNodeHandler([this](const QString &nodeId, double x, double y) {
        handleDocumentResult(context_.commandModule().moveNode(nodeId, x, y), tr("Move Node Failed"));
    });
    canvas_view_->setMoveNodesHandler([this](const QVector<QString> &nodeIds, const QVector<QPointF> &positions) {
        QVector<NodePositionChange> changes;
        const int count = std::min(nodeIds.size(), positions.size());
        for (int i = 0; i < count; ++i) {
            changes.push_back(NodePositionChange{nodeIds.at(i), positions.at(i).x(), positions.at(i).y()});
        }
        handleDocumentResult(context_.commandModule().moveNodes(changes), tr("Move Nodes Failed"));
    });
    canvas_view_->setDuplicateNodeHandler([this](const QString &nodeId, const QPointF &position) {
        const NodeModel *rootNode = context_.documentModule().rootNodeModel();
        const NodeModel *node = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
        const NodeModel *parentNode = rootNode != nullptr ? findParentNodeById(*rootNode, nodeId) : nullptr;
        if (node == nullptr || parentNode == nullptr || node->nodeId == "root") {
            return;
        }

        QJsonObject duplicateObject = node->rawObject;
        QJsonObject transform = duplicateObject.value("transform").toObject();
        transform.insert("x", position.x());
        transform.insert("y", position.y());
        duplicateObject.insert("transform", transform);

        handleDocumentResult(
            context_.commandModule().insertChildNode(parentNode->nodeId, duplicateObject),
            tr("Duplicate Node Failed"));
    });
    canvas_view_->setCreateSpriteFromResourceHandler([this](const QString &resourcePath, double x, double y) {
        const NodeModel *rootNode = context_.documentModule().rootNodeModel();
        const QString parentNodeId = rootNode != nullptr ? rootNode->nodeId : QString();
        const DocumentOperationResult result = createSpriteNodeFromResource(parentNodeId, resourcePath, x, y);
        if (result.success) {
            addRecentResourcePath(resourcePath);
        }
        handleDocumentResult(result, tr("Create Sprite Failed"));
    });
    canvas_view_->setReplaceResourceHandler([this](const QString &nodeId, const QString &resourcePath) {
        const DocumentOperationResult result = applyResourceToNodeWithSpriteAutoSize(nodeId, resourcePath);
        if (result.success) {
            addRecentResourcePath(resourcePath);
        }
        handleDocumentResult(result, tr("Replace Resource Failed"));
    });
    canvas_view_->setReplaceAtlasFrameHandler([this](const QString &nodeId, const QString &atlasPath, const QString &frameName) {
        const DocumentOperationResult result = applyAtlasFrameToNodeWithDefaultField(nodeId, atlasPath, frameName);
        if (result.success) {
            addRecentResourcePath(atlasPath);
        }
        handleDocumentResult(result, tr("Replace Atlas Frame Failed"));
    });

    layout->addWidget(canvas_view_, 1);
    setCentralWidget(central);
}
