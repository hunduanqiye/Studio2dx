#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QStatusBar>

#include <algorithm>
#include <cmath>
#include <limits>

#include "app/application_context.h"
#include "modules/document/node_model.h"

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
