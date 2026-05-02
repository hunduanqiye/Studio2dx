#include "modules/canvas/canvas_view.h"

#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QJsonObject>
#include <QJsonValue>
#include <QLineF>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QTextBoundaryFinder>
#include <QStringList>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "modules/document/document_module.h"
#include "modules/document/node_model.h"
#include "modules/document/selection_state.h"

namespace
{
constexpr double kMinimumZoom = 0.1;
constexpr double kMaximumZoom = 4.0;
constexpr double kFallbackNodeSize = 24.0;
constexpr double kDragThreshold = 4.0;
constexpr double kSnapThresholdScreen = 8.0;
constexpr double kFitViewportMargin = 48.0;
constexpr double kMaximumNodeCoordinate = 999999.0;
constexpr double kRuntimeTextMetricCompensation = 1.0;

QColor colorFromObject(const QJsonObject &object, const QString &fieldName, const QColor &fallback)
{
    const QJsonObject color = object.value(fieldName).toObject();
    if (color.isEmpty()) {
        return fallback;
    }

    return QColor(
        color.value("r").toInt(fallback.red()),
        color.value("g").toInt(fallback.green()),
        color.value("b").toInt(fallback.blue()));
}

QString fileNameOrPlaceholder(const QString &path, const QString &placeholder)
{
    if (path.trimmed().isEmpty()) {
        return placeholder;
    }

    return QFileInfo(path).fileName();
}

bool usesScale9Preview(const NodeModel &node)
{
    if (node.type == "Layout") {
        return node.rawObject.value("backgroundScale9Enabled").toBool(false);
    }
    if (node.type == "ScrollView") {
        return node.rawObject.value("backgroundScale9Enabled").toBool(false);
    }
    if (node.type == "ImageView" || node.type == "Button" || node.type == "LoadingBar") {
        return node.rawObject.value("scale9Enabled").toBool(false);
    }

    return false;
}

QJsonObject capInsetsForNode(const NodeModel &node)
{
    if (node.type == "Layout" || node.type == "ScrollView") {
        return node.rawObject.value("backgroundCapInsets").toObject();
    }

    return node.rawObject.value("capInsets").toObject();
}

bool drawScale9Pixmap(
    QPainter *painter,
    const QRectF &targetBounds,
    const QPixmap &pixmap,
    const QJsonObject &insets,
    double edgeScaleX = 1.0,
    double edgeScaleY = 1.0)
{
    if (painter == nullptr || pixmap.isNull() || !targetBounds.isValid()) {
        return false;
    }

    const int sourceWidth = pixmap.width();
    const int sourceHeight = pixmap.height();
    if (sourceWidth <= 0 || sourceHeight <= 0) {
        return false;
    }

    // JSON keeps edge insets. Runtime converts these to cocos Rect capInsets.
    // Here we apply the effective edge-based 9-slice directly for preview parity.
    int left = std::max(0, insets.value("left").toInt(0));
    int top = std::max(0, insets.value("top").toInt(0));
    int right = std::max(0, insets.value("right").toInt(0));
    int bottom = std::max(0, insets.value("bottom").toInt(0));

    if (left == 0 && top == 0 && right == 0 && bottom == 0) {
        left = sourceWidth / 3;
        top = sourceHeight / 3;
        right = sourceWidth / 3;
        bottom = sourceHeight / 3;
    }

    left = std::min(left, sourceWidth);
    right = std::min(right, std::max(0, sourceWidth - left));
    top = std::min(top, sourceHeight);
    bottom = std::min(bottom, std::max(0, sourceHeight - top));

    const int centerWidth = sourceWidth - left - right;
    const int centerHeight = sourceHeight - top - bottom;

    if (centerWidth <= 0 || centerHeight <= 0) {
        return false;
    }

    edgeScaleX = std::max(0.0, edgeScaleX);
    edgeScaleY = std::max(0.0, edgeScaleY);
    double targetLeft = left * edgeScaleX;
    double targetRight = right * edgeScaleX;
    double targetTop = top * edgeScaleY;
    double targetBottom = bottom * edgeScaleY;
    double targetCenterWidth = targetBounds.width() - targetLeft - targetRight;
    double targetCenterHeight = targetBounds.height() - targetTop - targetBottom;

    if (targetCenterWidth < 0.0) {
        const double edgeWidth = targetLeft + targetRight;
        if (edgeWidth <= 0.0) {
            return false;
        }
        const double scale = targetBounds.width() / edgeWidth;
        targetLeft *= scale;
        targetRight *= scale;
        targetCenterWidth = 0.0;
    }

    if (targetCenterHeight < 0.0) {
        const double edgeHeight = targetTop + targetBottom;
        if (edgeHeight <= 0.0) {
            return false;
        }
        const double scale = targetBounds.height() / edgeHeight;
        targetTop *= scale;
        targetBottom *= scale;
        targetCenterHeight = 0.0;
    }

    const QRect sourceRects[9] = {
        QRect(0, 0, left, top),
        QRect(left, 0, centerWidth, top),
        QRect(left + centerWidth, 0, right, top),
        QRect(0, top, left, centerHeight),
        QRect(left, top, centerWidth, centerHeight),
        QRect(left + centerWidth, top, right, centerHeight),
        QRect(0, top + centerHeight, left, bottom),
        QRect(left, top + centerHeight, centerWidth, bottom),
        QRect(left + centerWidth, top + centerHeight, right, bottom)};

    const double x0 = targetBounds.left();
    const double x1 = x0 + targetLeft;
    const double x2 = x1 + targetCenterWidth;
    const double y0 = targetBounds.top();
    const double y1 = y0 + targetTop;
    const double y2 = y1 + targetCenterHeight;

    const QRectF targetRects[9] = {
        QRectF(x0, y0, targetLeft, targetTop),
        QRectF(x1, y0, targetCenterWidth, targetTop),
        QRectF(x2, y0, targetRight, targetTop),
        QRectF(x0, y1, targetLeft, targetCenterHeight),
        QRectF(x1, y1, targetCenterWidth, targetCenterHeight),
        QRectF(x2, y1, targetRight, targetCenterHeight),
        QRectF(x0, y2, targetLeft, targetBottom),
        QRectF(x1, y2, targetCenterWidth, targetBottom),
        QRectF(x2, y2, targetRight, targetBottom)};

    for (int i = 0; i < 9; ++i) {
        if (sourceRects[i].width() <= 0 || sourceRects[i].height() <= 0) {
            continue;
        }
        if (targetRects[i].width() <= 0.0 || targetRects[i].height() <= 0.0) {
            continue;
        }
        painter->drawPixmap(targetRects[i], pixmap, sourceRects[i]);
    }

    return true;
}

bool isWhiteColor(const QColor &color)
{
    return color.red() == 255 && color.green() == 255 && color.blue() == 255;
}

QPixmap colorMultipliedPixmap(const QPixmap &pixmap, const QColor &tint)
{
    if (pixmap.isNull() || isWhiteColor(tint)) {
        return pixmap;
    }

    QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_Multiply);
    painter.fillRect(image.rect(), QColor(tint.red(), tint.green(), tint.blue(), 255));
    painter.end();
    return QPixmap::fromImage(image);
}

void drawPixmapWithOptionalFlip(
    QPainter *painter,
    const QRectF &target,
    const QPixmap &pixmap,
    const QRectF &source,
    bool flipX,
    bool flipY)
{
    if (painter == nullptr || pixmap.isNull() || !target.isValid()) {
        return;
    }

    painter->save();
    if (flipX || flipY) {
        painter->translate(target.center());
        painter->scale(flipX ? -1.0 : 1.0, flipY ? -1.0 : 1.0);
        const QRectF localRect(
            -target.width() * 0.5,
            -target.height() * 0.5,
            target.width(),
            target.height());
        painter->drawPixmap(localRect, pixmap, source);
    } else {
        painter->drawPixmap(target, pixmap, source);
    }
    painter->restore();
}

bool drawPixmapToPolygon(
    QPainter *painter,
    const QPixmap &pixmap,
    const QRectF &sourceRect,
    const QPolygonF &targetPolygon)
{
    if (painter == nullptr || pixmap.isNull() || targetPolygon.size() < 4) {
        return false;
    }

    const QRect sourceInt = sourceRect.toAlignedRect().intersected(pixmap.rect());
    if (sourceInt.width() <= 0 || sourceInt.height() <= 0) {
        return false;
    }

    const QPixmap sourcePixmap = sourceInt == pixmap.rect() ? pixmap : pixmap.copy(sourceInt);
    if (sourcePixmap.isNull()) {
        return false;
    }

    QPolygonF sourceQuad;
    sourceQuad << QPointF(0.0, 0.0)
               << QPointF(sourcePixmap.width(), 0.0)
               << QPointF(sourcePixmap.width(), sourcePixmap.height())
               << QPointF(0.0, sourcePixmap.height());

    QPolygonF destinationQuad;
    destinationQuad << targetPolygon.at(0)
                    << targetPolygon.at(1)
                    << targetPolygon.at(2)
                    << targetPolygon.at(3);

    QTransform transform;
    if (!QTransform::quadToQuad(sourceQuad, destinationQuad, transform)) {
        return false;
    }

    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->setTransform(transform, true);
    painter->drawPixmap(QPointF(0.0, 0.0), sourcePixmap);
    painter->restore();
    return true;
}

bool drawScale9PixmapWithOptionalFlip(
    QPainter *painter,
    const QRectF &targetBounds,
    const QPixmap &pixmap,
    const QJsonObject &insets,
    bool flipX,
    bool flipY,
    double edgeScaleX = 1.0,
    double edgeScaleY = 1.0)
{
    if (!flipX && !flipY) {
        return drawScale9Pixmap(painter, targetBounds, pixmap, insets, edgeScaleX, edgeScaleY);
    }

    if (painter == nullptr || pixmap.isNull() || !targetBounds.isValid()) {
        return false;
    }

    painter->save();
    painter->translate(targetBounds.center());
    painter->scale(flipX ? -1.0 : 1.0, flipY ? -1.0 : 1.0);
    const QRectF localRect(
        -targetBounds.width() * 0.5,
        -targetBounds.height() * 0.5,
        targetBounds.width(),
        targetBounds.height());
    const bool drew = drawScale9Pixmap(painter, localRect, pixmap, insets, edgeScaleX, edgeScaleY);
    painter->restore();
    return drew;
}

double clampedPercentValue(const QJsonObject &object, const QString &fieldName, double fallback)
{
    const QJsonValue value = object.value(fieldName);
    double percent = fallback;
    if (value.isDouble()) {
        percent = value.toDouble(fallback);
    } else if (value.isString()) {
        bool ok = false;
        const double parsed = value.toString().toDouble(&ok);
        if (ok) {
            percent = parsed;
        }
    }

    return std::clamp(percent, 0.0, 100.0);
}

int utf8LikeLength(const QString &value)
{
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, value);
    int count = 0;
    finder.toStart();
    int position = finder.position();
    while (position != -1) {
        position = finder.toNextBoundary();
        if (position != -1) {
            ++count;
        }
    }
    return count;
}

QVector<NodeModel> sortedChildren(const NodeModel &node)
{
    QVector<NodeModel> children = node.children;
    std::stable_sort(children.begin(), children.end(), [](const NodeModel &left, const NodeModel &right) {
        return left.zOrder < right.zOrder;
    });
    return children;
}

QVector<NodeModel> orderedChildrenForContainer(const NodeModel &node)
{
    if (node.type == "ListView" || node.type == "PageView") {
        return node.children;
    }
    return sortedChildren(node);
}

double previewScaledWidth(const NodeModel &node)
{
    return std::abs(node.width * node.scaleX);
}

double previewScaledHeight(const NodeModel &node)
{
    return std::abs(node.height * node.scaleY);
}

bool isFontFileCandidate(const QString &value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    if (trimmed.contains('/') || trimmed.contains('\\')) {
        return true;
    }

    const QString suffix = QFileInfo(trimmed).suffix().toLower();
    return suffix == "ttf" || suffix == "ttc" || suffix == "otf" || suffix == "woff" || suffix == "woff2";
}

bool boolLikeValue(const QJsonObject &object, const QString &fieldName, bool fallback = false)
{
    const QJsonValue value = object.value(fieldName);
    if (value.isBool()) {
        return value.toBool();
    }
    if (value.isDouble()) {
        return std::abs(value.toDouble()) > 1e-6;
    }
    if (value.isString()) {
        const QString normalized = value.toString().trimmed().toLower();
        if (normalized == "true" || normalized == "1" || normalized == "yes" || normalized == "on") {
            return true;
        }
        if (normalized == "false" || normalized == "0" || normalized == "no" || normalized == "off") {
            return false;
        }
    }
    return fallback;
}

struct NodeBounds
{
    double left = 0.0;
    double right = 0.0;
    double bottom = 0.0;
    double top = 0.0;
    double centerX = 0.0;
    double centerY = 0.0;
};

NodeBounds boundsForNode(const NodeModel &node, const QPointF &position)
{
    const double width = std::abs(node.width * node.scaleX);
    const double height = std::abs(node.height * node.scaleY);
    NodeBounds bounds;
    bounds.left = position.x() - node.anchorX * width;
    bounds.right = bounds.left + width;
    bounds.bottom = position.y() - node.anchorY * height;
    bounds.top = bounds.bottom + height;
    bounds.centerX = (bounds.left + bounds.right) * 0.5;
    bounds.centerY = (bounds.bottom + bounds.top) * 0.5;
    return bounds;
}

bool isFinitePoint(const QPointF &point)
{
    return std::isfinite(point.x()) && std::isfinite(point.y());
}

bool isReasonableCoordinate(double value)
{
    return std::isfinite(value) && std::abs(value) <= kMaximumNodeCoordinate;
}

bool isReasonablePoint(const QPointF &point)
{
    return isReasonableCoordinate(point.x()) && isReasonableCoordinate(point.y());
}

QPointF sanitizeDraggedPosition(const QPointF &candidate, const QPointF &fallback)
{
    if (!isReasonablePoint(candidate)) {
        return fallback;
    }

    return candidate;
}
}

CanvasView::CanvasView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(480, 320);
    setMouseTracking(true);
    setAcceptDrops(true);
    setFocusPolicy(Qt::StrongFocus);
}

void CanvasView::setDocumentModule(DocumentModule *documentModule)
{
    document_module_ = documentModule;
    update();
}

void CanvasView::setResourceRootPath(const QString &resourceRootPath)
{
    resource_root_path_ = resourceRootPath;
    update();
}

void CanvasView::setFitMode(FitMode fitMode)
{
    fit_mode_ = fitMode;
    update();
}

CanvasView::FitMode CanvasView::fitMode() const
{
    return fit_mode_;
}

void CanvasView::setSafeAreaPreviewEnabled(bool enabled)
{
    safe_area_preview_enabled_ = enabled;
    update();
}

bool CanvasView::safeAreaPreviewEnabled() const
{
    return safe_area_preview_enabled_;
}

void CanvasView::setRulersVisible(bool visible)
{
    rulers_visible_ = visible;
    update();
}

bool CanvasView::rulersVisible() const
{
    return rulers_visible_;
}

void CanvasView::setReferenceLinesVisible(bool visible)
{
    reference_lines_visible_ = visible;
    update();
}

bool CanvasView::referenceLinesVisible() const
{
    return reference_lines_visible_;
}

void CanvasView::setParentLinksVisible(bool visible)
{
    parent_links_visible_ = visible;
    update();
}

bool CanvasView::parentLinksVisible() const
{
    return parent_links_visible_;
}

void CanvasView::setNodeLabelsVisible(bool visible)
{
    node_labels_visible_ = visible;
    update();
}

bool CanvasView::nodeLabelsVisible() const
{
    return node_labels_visible_;
}

void CanvasView::setSelectionHandlers(
    std::function<void(const QString &nodeId, bool toggleSelection)> selectNodeHandler,
    std::function<void(const QStringList &nodeIds, const QString &primaryNodeId)> selectNodesHandler,
    std::function<void()> clearSelectionHandler)
{
    select_node_handler_ = std::move(selectNodeHandler);
    select_nodes_handler_ = std::move(selectNodesHandler);
    clear_selection_handler_ = std::move(clearSelectionHandler);
}

void CanvasView::setMoveNodeHandler(std::function<void(const QString &nodeId, double x, double y)> moveNodeHandler)
{
    move_node_handler_ = std::move(moveNodeHandler);
}

void CanvasView::setMoveNodesHandler(
    std::function<void(const QVector<QString> &nodeIds, const QVector<QPointF> &positions)> moveNodesHandler)
{
    move_nodes_handler_ = std::move(moveNodesHandler);
}

void CanvasView::setDuplicateNodeHandler(
    std::function<void(const QString &nodeId, const QPointF &position)> duplicateNodeHandler)
{
    duplicate_node_handler_ = std::move(duplicateNodeHandler);
}

void CanvasView::setCreateSpriteFromResourceHandler(
    std::function<void(const QString &resourcePath, double x, double y)> createSpriteFromResourceHandler)
{
    create_sprite_from_resource_handler_ = std::move(createSpriteFromResourceHandler);
}

void CanvasView::setReplaceResourceHandler(
    std::function<void(const QString &nodeId, const QString &resourcePath)> replaceResourceHandler)
{
    replace_resource_handler_ = std::move(replaceResourceHandler);
}

void CanvasView::setAnimationPreviewOverrides(const QHash<QString, QJsonObject> &overrides, const QString &label)
{
    animation_preview_overrides_ = overrides;
    animation_preview_label_ = label;
    update();
}

void CanvasView::clearAnimationPreviewOverrides()
{
    animation_preview_overrides_.clear();
    animation_preview_label_.clear();
    update();
}

void CanvasView::refresh()
{
    update();
}

void CanvasView::dragEnterEvent(QDragEnterEvent *event)
{
    if (!resourcePathFromDrop(*event).isEmpty()) {
        event->acceptProposedAction();
        return;
    }

    QWidget::dragEnterEvent(event);
}

void CanvasView::dropEvent(QDropEvent *event)
{
    const QString resourcePath = resourcePathFromDrop(*event);
    if (resourcePath.isEmpty()) {
        QWidget::dropEvent(event);
        return;
    }

    bool handled = false;
    const QString targetNodeId = hitTest(event->position().toPoint());
    if (!targetNodeId.isEmpty() && replace_resource_handler_) {
        replace_resource_handler_(targetNodeId, resourcePath);
        handled = true;
    } else if (targetNodeId.isEmpty() && create_sprite_from_resource_handler_ &&
               isSupportedImageResource(resourcePath)) {
        const QPointF designPosition = screenToDesignPosition(event->position());
        create_sprite_from_resource_handler_(resourcePath, designPosition.x(), designPosition.y());
        handled = true;
    }

    if (handled) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void CanvasView::mouseMoveEvent(QMouseEvent *event)
{
    if (panning_) {
        pan_ += event->position() - last_mouse_position_;
        last_mouse_position_ = event->position();
        update();
        event->accept();
        return;
    }

    if (drag_.hasCandidate) {
        drag_.currentScreenPosition = event->position();
        if (!drag_.dragging) {
            const QPointF delta = drag_.currentScreenPosition - drag_.pressScreenPosition;
            drag_.dragging = delta.manhattanLength() >= kDragThreshold;
        }

        if (drag_.dragging) {
            if (drag_.nodes.size() > 1) {
                snap_lines_.clear();
                for (DragState::NodeState &nodeState : drag_.nodes) {
                    nodeState.previewNodePosition = dragPreviewPositionForNode(drag_.currentScreenPosition, nodeState);
                }
            } else {
                drag_.previewNodePosition = snappedDragPreviewPosition(dragPreviewPosition(drag_.currentScreenPosition));
                if (!drag_.nodes.isEmpty()) {
                    drag_.nodes[0].previewNodePosition = drag_.previewNodePosition;
                }
            }
            update();
        }

        event->accept();
        return;
    }

    if (box_selection_.hasCandidate) {
        box_selection_.currentScreenPosition = event->position();
        if (!box_selection_.selecting) {
            const QPointF delta = box_selection_.currentScreenPosition - box_selection_.pressScreenPosition;
            box_selection_.selecting = delta.manhattanLength() >= kDragThreshold;
        }

        if (box_selection_.selecting) {
            update();
        }

        event->accept();
        return;
    }

    QWidget::mouseMoveEvent(event);
}

void CanvasView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::MiddleButton) {
        panning_ = true;
        last_mouse_position_ = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton) {
        drag_ = DragState{};
        box_selection_ = BoxSelectionState{};

        const QString nodeId = hitTest(event->position().toPoint());
        const bool toggleSelection = event->modifiers().testFlag(Qt::ControlModifier);
        const bool nodeWasSelected =
            document_module_ != nullptr && document_module_->selection().selectedNodeIds.contains(nodeId);
        const bool keepMultiSelection =
            nodeWasSelected && document_module_ != nullptr && document_module_->selection().selectedNodeIds.size() > 1;
        if (!nodeId.isEmpty() && select_node_handler_) {
            if (toggleSelection) {
                select_node_handler_(nodeId, true);
                event->accept();
                return;
            }

            if (!keepMultiSelection) {
                select_node_handler_(nodeId, false);
            }
        } else if (nodeId.isEmpty() && clear_selection_handler_) {
            const bool additiveSelection = toggleSelection;
            if (!additiveSelection) {
                clear_selection_handler_();
            }

            box_selection_.pressScreenPosition = event->position();
            box_selection_.currentScreenPosition = event->position();
            box_selection_.additive = additiveSelection;
            box_selection_.hasCandidate = true;
        }

        if (!nodeId.isEmpty() && nodeId != "root" && document_module_ != nullptr && document_module_->hasOpenDocument()) {
            const NodeModel *rootNode = document_module_->rootNodeModel();
            const NodeModel *pressedNode = rootNode != nullptr ? findNodeById(*rootNode, nodeId) : nullptr;
            QTransform parentContentToWorld;
            if (pressedNode != nullptr &&
                parentContentToWorldForNode(*rootNode, nodeId, QTransform(), &parentContentToWorld)) {
                drag_.nodeId = nodeId;
                drag_.pressScreenPosition = event->position();
                drag_.currentScreenPosition = event->position();
                drag_.startNodePosition = QPointF(pressedNode->x, pressedNode->y);
                drag_.previewNodePosition = drag_.startNodePosition;
                drag_.parentContentToWorld = parentContentToWorld;
                drag_.hasCandidate = true;

                QStringList dragNodeIds = document_module_->selection().selectedNodeIds;
                if (dragNodeIds.isEmpty() || !dragNodeIds.contains(nodeId)) {
                    dragNodeIds = {nodeId};
                }

                for (const QString &dragNodeId : dragNodeIds) {
                    if (dragNodeId == "root") {
                        continue;
                    }

                    const NodeModel *dragNode = findNodeById(*rootNode, dragNodeId);
                    QTransform dragParentContentToWorld;
                    if (dragNode == nullptr ||
                        !parentContentToWorldForNode(*rootNode, dragNodeId, QTransform(), &dragParentContentToWorld)) {
                        continue;
                    }

                    DragState::NodeState nodeState;
                    nodeState.nodeId = dragNodeId;
                    nodeState.startNodePosition = QPointF(dragNode->x, dragNode->y);
                    nodeState.previewNodePosition = nodeState.startNodePosition;
                    nodeState.parentContentToWorld = dragParentContentToWorld;
                    drag_.nodes.push_back(nodeState);
                }
            }
        }

        event->accept();
        return;
    }

    QWidget::mousePressEvent(event);
}

void CanvasView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::MiddleButton && panning_) {
        panning_ = false;
        unsetCursor();
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && drag_.hasCandidate) {
        if (drag_.dragging) {
            const bool duplicateDrag =
                event->modifiers().testFlag(Qt::AltModifier) &&
                drag_.nodes.size() <= 1 &&
                duplicate_node_handler_;
            if (duplicateDrag) {
                const QPointF finalPosition = snappedDragPreviewPosition(dragPreviewPosition(event->position()));
                duplicate_node_handler_(drag_.nodeId, finalPosition);
            } else if (drag_.nodes.size() > 1 && move_nodes_handler_) {
                QVector<QString> nodeIds;
                QVector<QPointF> positions;
                for (const DragState::NodeState &nodeState : drag_.nodes) {
                    nodeIds.push_back(nodeState.nodeId);
                    positions.push_back(dragPreviewPositionForNode(event->position(), nodeState));
                }
                move_nodes_handler_(nodeIds, positions);
            } else if (move_node_handler_) {
                const QPointF finalPosition = snappedDragPreviewPosition(dragPreviewPosition(event->position()));
                move_node_handler_(drag_.nodeId, finalPosition.x(), finalPosition.y());
            }
        }
        drag_ = DragState{};
        snap_lines_.clear();
        update();
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && box_selection_.hasCandidate) {
        if (box_selection_.selecting && select_nodes_handler_) {
            QStringList selectedNodeIds = nodeIdsInScreenRect(boxSelectionRect());
            QString primaryNodeId = selectedNodeIds.isEmpty() ? QString() : selectedNodeIds.back();

            if (!selectedNodeIds.isEmpty() && box_selection_.additive && document_module_ != nullptr) {
                QStringList mergedNodeIds = document_module_->selection().selectedNodeIds;
                for (const QString &nodeId : selectedNodeIds) {
                    if (!mergedNodeIds.contains(nodeId)) {
                        mergedNodeIds.push_back(nodeId);
                    }
                }
                selectedNodeIds = mergedNodeIds;
            } else if (selectedNodeIds.isEmpty() && box_selection_.additive && document_module_ != nullptr) {
                const QStringList existingNodeIds = document_module_->selection().selectedNodeIds;
                if (!existingNodeIds.isEmpty()) {
                    primaryNodeId = document_module_->selection().primaryNodeId;
                }
            }

            if (!selectedNodeIds.isEmpty()) {
                select_nodes_handler_(selectedNodeIds, primaryNodeId);
            }
        }

        box_selection_ = BoxSelectionState{};
        update();
        event->accept();
        return;
    }

    QWidget::mouseReleaseEvent(event);
}

void CanvasView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), QColor(34, 37, 42));

    drawDocument(&painter);
    drawSnapLines(&painter);
    drawBoxSelection(&painter);
    drawRulers(&painter);
}

void CanvasView::wheelEvent(QWheelEvent *event)
{
    const double zoomFactor = event->angleDelta().y() > 0 ? 1.1 : 0.9;
    fit_mode_ = FitMode::Free;
    zoom_ = std::clamp(zoom_ * zoomFactor, kMinimumZoom, kMaximumZoom);
    update();
    event->accept();
}

QTransform CanvasView::worldToScreenTransform() const
{
    const int designWidth = document_module_ != nullptr ? document_module_->designWidth() : 1280;
    const int designHeight = document_module_ != nullptr ? document_module_->designHeight() : 720;

    QTransform transform;
    transform.translate(width() * 0.5 + pan_.x(), height() * 0.5 + pan_.y());
    const double currentZoom = effectiveZoom();
    transform.scale(currentZoom, -currentZoom);
    transform.translate(-designWidth * 0.5, -designHeight * 0.5);
    return transform;
}

QTransform CanvasView::screenToWorldTransform() const
{
    bool invertible = false;
    const QTransform inverted = worldToScreenTransform().inverted(&invertible);
    return invertible ? inverted : QTransform();
}

double CanvasView::effectiveZoom() const
{
    if (fit_mode_ == FitMode::Free) {
        return zoom_;
    }

    const int designWidth = document_module_ != nullptr ? document_module_->designWidth() : 1280;
    const int designHeight = document_module_ != nullptr ? document_module_->designHeight() : 720;
    if (designWidth <= 0 || designHeight <= 0) {
        return zoom_;
    }

    const double availableWidth = std::max(1.0, width() - kFitViewportMargin * 2.0);
    const double availableHeight = std::max(1.0, height() - kFitViewportMargin * 2.0);
    const double fitWidthZoom = availableWidth / designWidth;
    const double fitHeightZoom = availableHeight / designHeight;

    if (fit_mode_ == FitMode::FitWidth) {
        return std::clamp(fitWidthZoom, kMinimumZoom, kMaximumZoom);
    }
    if (fit_mode_ == FitMode::FitHeight) {
        return std::clamp(fitHeightZoom, kMinimumZoom, kMaximumZoom);
    }

    return std::clamp(std::min(fitWidthZoom, fitHeightZoom), kMinimumZoom, kMaximumZoom);
}

QRectF CanvasView::designScreenRect() const
{
    const int designWidth = document_module_ != nullptr ? document_module_->designWidth() : 1280;
    const int designHeight = document_module_ != nullptr ? document_module_->designHeight() : 720;
    return worldToScreenTransform().mapRect(QRectF(0.0, 0.0, designWidth, designHeight)).normalized();
}

QVector<CanvasView::HitRegion> CanvasView::buildHitRegions() const
{
    QVector<HitRegion> regions;
    if (document_module_ == nullptr || !document_module_->hasOpenDocument()) {
        return regions;
    }

    const NodeModel *rootNode = document_module_->rootNodeModel();
    if (rootNode == nullptr) {
        return regions;
    }

    int order = 0;
    collectHitRegions(&regions, *rootNode, QTransform(), &order);
    return regions;
}

void CanvasView::collectHitRegions(
    QVector<HitRegion> *regions,
    const NodeModel &node,
    const QTransform &parentContentToWorld,
    int *order) const
{
    if (regions == nullptr || order == nullptr || !node.visible) {
        return;
    }

    const QTransform contentToWorld =
        [&]() {
            QPointF previewPosition;
            if (drag_.dragging && dragPreviewPositionForNode(node.nodeId, &previewPosition)) {
                return nodeContentToWorld(node, parentContentToWorld, previewPosition);
            }
            return nodeContentToWorld(node, parentContentToWorld);
        }();
    if (node.nodeId != "root" && !node.locked) {
        HitRegion region;
        region.nodeId = node.nodeId;
        region.polygon = nodeScreenPolygon(node, contentToWorld);
        region.order = (*order)++;
        regions->push_back(region);
    }

    const ContainerPreviewState state = buildContainerPreviewState(node, contentToWorld);
    for (const NodeModel &child : state.orderedChildren) {
        collectHitRegions(regions, child, state.childParentContentToWorld, order);
    }
}

void CanvasView::drawDocument(QPainter *painter)
{
    if (document_module_ == nullptr || !document_module_->hasOpenDocument()) {
        painter->setPen(QColor(190, 198, 208));
        painter->drawText(rect(), Qt::AlignCenter, tr("Open or create a Scene/UI document to show the canvas."));
        return;
    }

    drawDesignBackground(painter);
    drawReferenceLines(painter);

    const NodeModel *rootNode = document_module_->rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    drawNode(painter, *rootNode, QTransform(), 0, 255);
    if (!animation_preview_label_.isEmpty()) {
        painter->save();
        painter->setPen(QColor(42, 54, 74));
        painter->setBrush(QColor(255, 255, 255, 220));
        const QRectF labelRect = rect().adjusted(14, 14, -14, -14);
        painter->drawText(labelRect, Qt::AlignTop | Qt::AlignLeft, animation_preview_label_);
        painter->restore();
    }
}

void CanvasView::drawDesignBackground(QPainter *painter) const
{
    const QRectF designRect = designScreenRect();
    painter->fillRect(designRect, QColor(0, 0, 0));

    painter->setPen(QPen(QColor(58, 66, 78), 1.0));
    const double gridStep = 64.0 * effectiveZoom();
    if (gridStep >= 8.0) {
        for (double x = designRect.left(); x <= designRect.right(); x += gridStep) {
            painter->drawLine(QPointF(x, designRect.top()), QPointF(x, designRect.bottom()));
        }
        for (double y = designRect.top(); y <= designRect.bottom(); y += gridStep) {
            painter->drawLine(QPointF(designRect.left(), y), QPointF(designRect.right(), y));
        }
    }

    painter->setPen(QPen(QColor(116, 126, 142), 2.0));
    drawSafeAreaPreview(painter, designRect);
    painter->drawRect(designRect);
}

void CanvasView::drawRulers(QPainter *painter) const
{
    if (!rulers_visible_ || document_module_ == nullptr || !document_module_->hasOpenDocument()) {
        return;
    }

    const int designWidth = document_module_->designWidth();
    const int designHeight = document_module_->designHeight();
    if (designWidth <= 0 || designHeight <= 0) {
        return;
    }

    const QRectF designRect = designScreenRect();
    const QTransform transform = worldToScreenTransform();
    const double zoom = std::max(effectiveZoom(), kMinimumZoom);
    double majorStep = 50.0;
    while (majorStep * zoom < 64.0) {
        majorStep *= 2.0;
    }
    while (majorStep * zoom > 160.0 && majorStep > 10.0) {
        majorStep *= 0.5;
    }
    const double minorStep = majorStep * 0.5;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setFont(QFont(painter->font().family(), 8));

    const QRectF horizontalRuler(designRect.left(), designRect.top() - 22.0, designRect.width(), 22.0);
    const QRectF verticalRuler(designRect.left() - 42.0, designRect.top(), 42.0, designRect.height());
    painter->fillRect(horizontalRuler, QColor(245, 247, 250, 232));
    painter->fillRect(verticalRuler, QColor(245, 247, 250, 232));
    painter->setPen(QPen(QColor(135, 145, 160), 1.0));
    painter->drawRect(horizontalRuler);
    painter->drawRect(verticalRuler);

    auto drawHorizontalTick = [&](double x, bool major) {
        const double screenX = transform.map(QPointF(x, 0.0)).x();
        if (screenX < horizontalRuler.left() || screenX > horizontalRuler.right()) {
            return;
        }
        const double tickHeight = major ? 11.0 : 6.0;
        painter->drawLine(QPointF(screenX, horizontalRuler.bottom()), QPointF(screenX, horizontalRuler.bottom() - tickHeight));
        if (major) {
            painter->drawText(QRectF(screenX + 3.0, horizontalRuler.top() + 2.0, 56.0, 14.0), QString::number(static_cast<int>(x)));
        }
    };

    auto drawVerticalTick = [&](double y, bool major) {
        const double screenY = transform.map(QPointF(0.0, y)).y();
        if (screenY < verticalRuler.top() || screenY > verticalRuler.bottom()) {
            return;
        }
        const double tickWidth = major ? 11.0 : 6.0;
        painter->drawLine(QPointF(verticalRuler.right(), screenY), QPointF(verticalRuler.right() - tickWidth, screenY));
        if (major) {
            painter->drawText(QRectF(verticalRuler.left() + 3.0, screenY - 7.0, 32.0, 14.0), Qt::AlignRight | Qt::AlignVCenter, QString::number(static_cast<int>(y)));
        }
    };

    for (double x = 0.0; x <= designWidth; x += minorStep) {
        drawHorizontalTick(x, std::fmod(x, majorStep) == 0.0);
    }
    for (double y = 0.0; y <= designHeight; y += minorStep) {
        drawVerticalTick(y, std::fmod(y, majorStep) == 0.0);
    }

    painter->restore();
}

void CanvasView::drawReferenceLines(QPainter *painter) const
{
    if (!reference_lines_visible_ || document_module_ == nullptr || !document_module_->hasOpenDocument()) {
        return;
    }

    const double designWidth = document_module_->designWidth();
    const double designHeight = document_module_->designHeight();
    if (designWidth <= 0.0 || designHeight <= 0.0) {
        return;
    }

    const QTransform transform = worldToScreenTransform();
    const auto verticalLine = [&](double x) {
        return QLineF(transform.map(QPointF(x, 0.0)), transform.map(QPointF(x, designHeight)));
    };
    const auto horizontalLine = [&](double y) {
        return QLineF(transform.map(QPointF(0.0, y)), transform.map(QPointF(designWidth, y)));
    };

    painter->save();
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(QColor(78, 149, 224, 150), 1.0, Qt::DashLine));
    painter->drawLine(verticalLine(designWidth * 0.5));
    painter->drawLine(horizontalLine(designHeight * 0.5));

    painter->setPen(QPen(QColor(78, 149, 224, 90), 1.0, Qt::DotLine));
    painter->drawLine(verticalLine(designWidth / 3.0));
    painter->drawLine(verticalLine(designWidth * 2.0 / 3.0));
    painter->drawLine(horizontalLine(designHeight / 3.0));
    painter->drawLine(horizontalLine(designHeight * 2.0 / 3.0));
    painter->restore();
}

void CanvasView::drawSafeAreaPreview(QPainter *painter, const QRectF &designRect) const
{
    if (!safe_area_preview_enabled_ || document_module_ == nullptr || !document_module_->hasOpenDocument()) {
        return;
    }

    const double designWidth = document_module_->designWidth();
    const double designHeight = document_module_->designHeight();
    if (designWidth <= 0.0 || designHeight <= 0.0) {
        return;
    }

    const bool landscape = designWidth > designHeight;
    const double topInset = landscape ? std::clamp(designHeight * 0.03, 8.0, 32.0)
                                      : std::clamp(designHeight * 0.054, 12.0, 64.0);
    const double bottomInset = std::clamp(designHeight * (landscape ? 0.056 : 0.042), 8.0, 48.0);
    const double sideInset = landscape ? std::clamp(designWidth * 0.054, 12.0, 64.0)
                                       : std::clamp(designWidth * 0.018, 0.0, 24.0);
    const QRectF safeWorldRect(
        sideInset,
        bottomInset,
        std::max(1.0, designWidth - sideInset * 2.0),
        std::max(1.0, designHeight - topInset - bottomInset));
    const QRectF safeRect = worldToScreenTransform().mapRect(safeWorldRect).normalized();

    QPainterPath outsidePath;
    outsidePath.addRect(designRect);
    QPainterPath safePath;
    safePath.addRect(safeRect);

    painter->save();
    painter->fillPath(outsidePath.subtracted(safePath), QColor(210, 80, 80, 38));
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(QColor(224, 92, 92), 1.5, Qt::DashLine));
    painter->drawRect(safeRect);

    if (safeRect.width() >= 96.0 && safeRect.height() >= 36.0) {
        painter->setPen(QColor(160, 54, 54));
        painter->drawText(safeRect.adjusted(8, 6, -8, -6), Qt::AlignTop | Qt::AlignLeft, tr("Safe Area"));
    }
    painter->restore();
}

void CanvasView::drawNode(
    QPainter *painter,
    const NodeModel &node,
    const QTransform &parentContentToWorld,
    int depth,
    int inheritedOpacity)
{
    const NodeModel effectiveNode = nodeWithAnimationPreview(node);
    if (!effectiveNode.visible) {
        return;
    }
    const int parentOpacity = std::clamp(inheritedOpacity, 0, 255);
    const int selfOpacity = std::clamp(effectiveNode.opacity, 0, 255);
    NodeModel renderedNode = effectiveNode;
    renderedNode.opacity = std::clamp(
        static_cast<int>(std::lround((static_cast<double>(parentOpacity) * static_cast<double>(selfOpacity)) / 255.0)),
        0,
        255);

    QPointF previewPosition;
    const QTransform contentToWorld =
        drag_.dragging && dragPreviewPositionForNode(renderedNode.nodeId, &previewPosition)
            ? nodeContentToWorld(renderedNode, parentContentToWorld, previewPosition)
            : nodeContentToWorld(renderedNode, parentContentToWorld);
    const QPolygonF polygon = nodeScreenPolygon(renderedNode, contentToWorld);
    const QRectF bounds = nodeScreenBounds(renderedNode, polygon, contentToWorld);

    if (parent_links_visible_ && renderedNode.nodeId != "root") {
        painter->save();
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(118, 139, 170, 120), 1.0, Qt::DashLine));
        const QPointF parentOrigin = worldToScreenTransform().map(parentContentToWorld.map(QPointF(0.0, 0.0)));
        const QPointF childAnchor = worldToScreenTransform().map(parentContentToWorld.map(QPointF(renderedNode.x, renderedNode.y)));
        painter->drawLine(parentOrigin, childAnchor);
        painter->setBrush(QColor(118, 139, 170, 160));
        painter->setPen(Qt::NoPen);
        painter->drawEllipse(parentOrigin, 2.5, 2.5);
        painter->drawEllipse(childAnchor, 2.5, 2.5);
        painter->restore();
    }

    drawNodeBody(painter, renderedNode, polygon, bounds);
    drawNodeLabel(painter, renderedNode, bounds);
    drawSelection(painter, renderedNode, polygon, contentToWorld);

    bool clipApplied = false;
    if (shouldClipChildren(renderedNode)) {
        const QPainterPath clipPath = clipPathForNode(polygon, bounds);
        if (!clipPath.isEmpty()) {
            painter->save();
            painter->setClipPath(clipPath, Qt::IntersectClip);
            clipApplied = true;
        }
    }

    const ContainerPreviewState state = buildContainerPreviewState(renderedNode, contentToWorld);
    const int inheritedOpacityForChildren = renderedNode.cascadeOpacityEnabled ? renderedNode.opacity : 255;
    for (const NodeModel &child : state.orderedChildren) {
        drawNode(painter, child, state.childParentContentToWorld, depth + 1, inheritedOpacityForChildren);
    }

    if (clipApplied) {
        painter->restore();
    }

    if (renderedNode.type == "PageView") {
        drawPageViewIndicator(painter, renderedNode, contentToWorld, bounds);
    }
}

void CanvasView::drawNodeBody(QPainter *painter, const NodeModel &node, const QPolygonF &polygon, const QRectF &bounds) const
{
    const bool isRootNode = node.nodeId == "root";
    const bool isSelected =
        document_module_ != nullptr && document_module_->selection().selectedNodeIds.contains(node.nodeId);

    const int alpha = std::clamp(node.opacity, 0, 255);
    QColor outline(73, 91, 118, alpha);
    QColor fill(229, 235, 242, std::max(44, alpha / 3));

    if (node.type == "Layout" || node.type == "ScrollView" || node.type == "ListView" || node.type == "PageView") {
        fill = QColor(203, 232, 219, std::max(48, alpha / 3));
        outline = QColor(55, 123, 92, alpha);
    } else if (node.type == "Button" || node.type == "Slider" || node.type == "CheckBox" || node.type == "LoadingBar") {
        fill = QColor(229, 219, 190, std::max(70, alpha / 2));
        outline = QColor(139, 104, 44, alpha);
    } else if (node.type == "Label" || node.type == "TextField" || node.type == "RichText") {
        fill = QColor(255, 255, 255, std::max(20, alpha / 5));
        outline = QColor(84, 96, 118, alpha);
    } else if (node.type == "Sprite" || node.type == "ImageView") {
        fill = QColor(209, 224, 244, std::max(55, alpha / 3));
        outline = QColor(62, 105, 155, alpha);
    } else if (node.type == "ParticleSystem") {
        fill = QColor(220, 214, 244, std::max(60, alpha / 3));
        outline = QColor(108, 89, 165, alpha);
    }

    if (node.type == "ParticleSystem") {
        painter->setBrush(fill);
        painter->setPen(QPen(outline, 1.2));
        painter->drawPolygon(polygon);

        const QString plistResource = node.rawObject.value("plistResource").toString();
        const QString textureResource = node.rawObject.value("textureResource").toString();
        const auto resourceMissing = [this](const QString &resourcePath) {
            if (resourcePath.trimmed().isEmpty() || resource_root_path_.isEmpty()) {
                return false;
            }
            return !QFileInfo(QDir(resource_root_path_).filePath(resourcePath)).exists();
        };
        const bool missingPlist = resourceMissing(plistResource);
        const bool missingTexture = resourceMissing(textureResource);
        const bool hasMissingResource = missingPlist || missingTexture;

        if (bounds.width() >= 90.0 && bounds.height() >= 34.0) {
            QStringList lines;
            lines.push_back(tr("Particle"));
            lines.push_back(
                plistResource.trimmed().isEmpty()
                    ? tr("plist: (none)")
                    : tr("plist: %1").arg(QFileInfo(plistResource).fileName()));
            if (!textureResource.trimmed().isEmpty()) {
                lines.push_back(tr("tex: %1").arg(QFileInfo(textureResource).fileName()));
            }
            if (hasMissingResource) {
                QStringList missingFields;
                if (missingPlist) {
                    missingFields.push_back(tr("missing plist"));
                }
                if (missingTexture) {
                    missingFields.push_back(tr("missing tex"));
                }
                lines.push_back(missingFields.join(", "));
            }

            painter->setPen(hasMissingResource ? QColor(146, 82, 56) : QColor(72, 59, 112));
            painter->drawText(bounds.adjusted(6, 4, -6, -4), Qt::AlignCenter | Qt::TextWordWrap, lines.join('\n'));
        }
        return;
    }

    if (node.type == "Label" || node.type == "RichText" || node.type == "TextField") {
        // cocos2d-x ui::Text / ui::TextField / ui::RichText do not render a widget background.
        return;
    }

    if (node.type == "Node" && !isSelected) {
        // Keep Node visually empty in normal state to match runtime behavior.
        return;
    }

    const auto absoluteResourcePath = [this](const QString &resourcePath) -> QString {
        if (resourcePath.trimmed().isEmpty() || resource_root_path_.isEmpty()) {
            return QString();
        }
        return QDir(resource_root_path_).filePath(resourcePath);
    };
    const auto loadPixmap = [&](const QString &resourcePath) -> QPixmap {
        return QPixmap(absoluteResourcePath(resourcePath));
    };
    const auto drawFallbackBody = [&]() {
        painter->setBrush(fill);
        painter->setPen(QPen(outline, 1.2));
        painter->drawPolygon(polygon);
    };
    const auto drawMissingResourceLabel = [&](const QString &resourcePath) {
        if (resourcePath.trimmed().isEmpty() || bounds.width() < 80.0 || bounds.height() < 28.0) {
            return;
        }
        painter->setPen(QColor(146, 82, 56));
        painter->drawText(
            bounds.adjusted(6, 4, -6, -4),
            Qt::AlignCenter | Qt::TextWordWrap,
            tr("Missing\n%1").arg(QFileInfo(resourcePath).fileName()));
    };
    const auto nodeScreenScale = [&](double *scaleX, double *scaleY) {
        if (scaleX == nullptr || scaleY == nullptr) {
            return;
        }
        *scaleX = std::abs(node.scaleX) * effectiveZoom();
        *scaleY = std::abs(node.scaleY) * effectiveZoom();
        if (node.width > 1e-6 && polygon.size() >= 2) {
            *scaleX = std::max(0.0, QLineF(polygon.at(0), polygon.at(1)).length() / node.width);
        }
        if (node.height > 1e-6 && polygon.size() >= 3) {
            *scaleY = std::max(0.0, QLineF(polygon.at(1), polygon.at(2)).length() / node.height);
        }
    };

    const auto drawTexturedRect = [&](const QString &resourcePath,
                                      const QRectF &targetRect,
                                      bool useScale9,
                                      const QJsonObject &capInsets,
                                      const QColor &tint,
                                      bool flipX,
                                      bool flipY,
                                      const QRectF *sourceRectOverride,
                                      const QPolygonF *targetPolygonOverride,
                                      double scale9EdgeScaleX,
                                      double scale9EdgeScaleY) -> bool {
        const QPixmap sourcePixmap = loadPixmap(resourcePath);
        if (sourcePixmap.isNull() || targetRect.width() <= 0.0 || targetRect.height() <= 0.0) {
            return false;
        }

        const QPixmap drawPixmap = colorMultipliedPixmap(sourcePixmap, tint);
        painter->setOpacity(alpha / 255.0);
        bool drew = false;
        if (useScale9 && sourceRectOverride == nullptr) {
            drew = drawScale9PixmapWithOptionalFlip(
                painter,
                targetRect,
                drawPixmap,
                capInsets,
                flipX,
                flipY,
                scale9EdgeScaleX,
                scale9EdgeScaleY);
        }

        if (!drew) {
            const QRectF sourceRect = sourceRectOverride == nullptr
                                          ? QRectF(drawPixmap.rect())
                                          : sourceRectOverride->intersected(QRectF(drawPixmap.rect()));
            if (targetPolygonOverride != nullptr && !flipX && !flipY) {
                drew = drawPixmapToPolygon(painter, drawPixmap, sourceRect, *targetPolygonOverride);
            }
            if (!drew) {
                drawPixmapWithOptionalFlip(painter, targetRect, drawPixmap, sourceRect, flipX, flipY);
                drew = true;
            }
        }
        painter->setOpacity(1.0);
        return drew;
    };

    if (node.type == "LoadingBar") {
        const QString resourcePath = node.rawObject.value("resource").toString();
        const double percent = clampedPercentValue(node.rawObject, "percent", 100.0) / 100.0;
        const bool fillFromRight =
            node.rawObject.value("direction").toString("leftToRight").toLower() == "righttoleft";
        const double fillWidth = bounds.width() * percent;
        const QRectF fillRect(
            fillFromRight ? bounds.right() - fillWidth : bounds.left(),
            bounds.top(),
            std::max(0.0, fillWidth),
            bounds.height());
        const bool scale9Enabled = boolLikeValue(node.rawObject, "scale9Enabled", false);
        const QColor tint = colorFromObject(node.rawObject, "color", QColor(255, 255, 255));
        double scale9EdgeScaleX = 1.0;
        double scale9EdgeScaleY = 1.0;
        nodeScreenScale(&scale9EdgeScaleX, &scale9EdgeScaleY);

        bool drew = false;
        if (scale9Enabled) {
            drew = drawTexturedRect(
                resourcePath,
                fillRect,
                true,
                node.rawObject.value("capInsets").toObject(),
                tint,
                false,
                false,
                nullptr,
                nullptr,
                scale9EdgeScaleX,
                scale9EdgeScaleY);
        } else {
            const QPixmap pixmap = loadPixmap(resourcePath);
            if (!pixmap.isNull() && fillRect.width() > 0.0 && fillRect.height() > 0.0) {
                const QPixmap tinted = colorMultipliedPixmap(pixmap, tint);
                const QRectF sourceRect(0.0, 0.0, tinted.width() * percent, tinted.height());
                painter->setOpacity(alpha / 255.0);
                drawPixmapWithOptionalFlip(painter, fillRect, tinted, sourceRect, false, false);
                painter->setOpacity(1.0);
                drew = true;
            }
        }

        if (!drew) {
            drawFallbackBody();
        }
        if (!resourcePath.trimmed().isEmpty() && loadPixmap(resourcePath).isNull()) {
            drawMissingResourceLabel(resourcePath);
        }
        return;
    }

    if (node.type == "Slider") {
        const QString barResource = node.rawObject.value("barResource").toString();
        const QString progressResource = node.rawObject.value("progressResource").toString();
        const QString thumbResource = node.rawObject.value("thumbResource").toString();
        const double percent = clampedPercentValue(node.rawObject, "percent", 50.0) / 100.0;
        const bool scale9Enabled = boolLikeValue(node.rawObject, "scale9Enabled", false);
        const QJsonObject capInsets = node.rawObject.value("capInsets").toObject();
        double scale9EdgeScaleX = 1.0;
        double scale9EdgeScaleY = 1.0;
        nodeScreenScale(&scale9EdgeScaleX, &scale9EdgeScaleY);

        bool drewAny = false;
        if (drawTexturedRect(
                barResource,
                bounds,
                scale9Enabled,
                capInsets,
                QColor(255, 255, 255),
                false,
                false,
                nullptr,
                nullptr,
                scale9EdgeScaleX,
                scale9EdgeScaleY)) {
            drewAny = true;
        }

        const QRectF progressRect(bounds.left(), bounds.top(), bounds.width() * percent, bounds.height());
        if (!progressResource.trimmed().isEmpty() && progressRect.width() > 0.0 && progressRect.height() > 0.0) {
            if (scale9Enabled) {
                if (drawTexturedRect(
                        progressResource,
                        progressRect,
                        true,
                        capInsets,
                        QColor(255, 255, 255),
                        false,
                        false,
                        nullptr,
                        nullptr,
                        scale9EdgeScaleX,
                        scale9EdgeScaleY)) {
                    drewAny = true;
                }
            } else {
                const QPixmap progressPixmap = loadPixmap(progressResource);
                if (!progressPixmap.isNull()) {
                    const QRectF sourceRect(
                        0.0,
                        0.0,
                        progressPixmap.width() * percent,
                        progressPixmap.height());
                    painter->setOpacity(alpha / 255.0);
                    drawPixmapWithOptionalFlip(painter, progressRect, progressPixmap, sourceRect, false, false);
                    painter->setOpacity(1.0);
                    drewAny = true;
                }
            }
        }

        if (!thumbResource.trimmed().isEmpty()) {
            const QPixmap thumbPixmap = loadPixmap(thumbResource);
            if (!thumbPixmap.isNull()) {
                double screenScaleX = 1.0;
                double screenScaleY = 1.0;
                nodeScreenScale(&screenScaleX, &screenScaleY);
                const double thumbWidth = thumbPixmap.width() * screenScaleX;
                const double thumbHeight = thumbPixmap.height() * screenScaleY;
                const QPointF thumbCenter(bounds.left() + bounds.width() * percent, bounds.center().y());
                const QRectF thumbRect(
                    thumbCenter.x() - thumbWidth * 0.5,
                    thumbCenter.y() - thumbHeight * 0.5,
                    thumbWidth,
                    thumbHeight);
                painter->setOpacity(alpha / 255.0);
                drawPixmapWithOptionalFlip(
                    painter,
                    thumbRect,
                    thumbPixmap,
                    QRectF(thumbPixmap.rect()),
                    false,
                    false);
                painter->setOpacity(1.0);
                drewAny = true;
            }
        }

        if (!drewAny) {
            drawFallbackBody();
        }

        if (!barResource.trimmed().isEmpty() && loadPixmap(barResource).isNull()) {
            drawMissingResourceLabel(barResource);
        } else if (!progressResource.trimmed().isEmpty() && loadPixmap(progressResource).isNull()) {
            drawMissingResourceLabel(progressResource);
        } else if (!thumbResource.trimmed().isEmpty() && loadPixmap(thumbResource).isNull()) {
            drawMissingResourceLabel(thumbResource);
        }
        return;
    }

    if (node.type == "CheckBox") {
        const QString backgroundResource = node.rawObject.value("backgroundResource").toString();
        const QString crossResource = node.rawObject.value("crossResource").toString();
        const bool selected = boolLikeValue(node.rawObject, "selected", false);

        bool drew = drawTexturedRect(
            backgroundResource,
            bounds,
            false,
            QJsonObject{},
            QColor(255, 255, 255),
            false,
            false,
            nullptr,
            nullptr,
            1.0,
            1.0);
        if (!drew) {
            drawFallbackBody();
        }

        if (selected) {
            drawTexturedRect(
                crossResource,
                bounds,
                false,
                QJsonObject{},
                QColor(255, 255, 255),
                false,
                false,
                nullptr,
                nullptr,
                1.0,
                1.0);
        }

        if (!backgroundResource.trimmed().isEmpty() && loadPixmap(backgroundResource).isNull()) {
            drawMissingResourceLabel(backgroundResource);
        } else if (selected && !crossResource.trimmed().isEmpty() && loadPixmap(crossResource).isNull()) {
            drawMissingResourceLabel(crossResource);
        }
        return;
    }

    const QString resourcePath = resourcePathForNode(node);
    const bool flipX = node.type == "Sprite" && boolLikeValue(node.rawObject, "flipX", false);
    const bool flipY = node.type == "Sprite" && boolLikeValue(node.rawObject, "flipY", false);
    double nodeScale9EdgeScaleX = 1.0;
    double nodeScale9EdgeScaleY = 1.0;
    nodeScreenScale(&nodeScale9EdgeScaleX, &nodeScale9EdgeScaleY);
    QColor tint(255, 255, 255);
    if (node.type == "Sprite" || node.type == "ImageView") {
        tint = colorFromObject(node.rawObject, "color", QColor(255, 255, 255));
    }

    bool drewNodeTexture = false;
    if ((node.type == "Layout" || node.type == "ScrollView") &&
        !boolLikeValue(node.rawObject, "backgroundScale9Enabled", false)) {
        const QPixmap pixmap = loadPixmap(resourcePath);
        if (!pixmap.isNull() && bounds.width() > 2.0 && bounds.height() > 2.0) {
            const QPixmap tinted = colorMultipliedPixmap(pixmap, tint);
            double screenScaleX = 1.0;
            double screenScaleY = 1.0;
            nodeScreenScale(&screenScaleX, &screenScaleY);
            const double targetWidth = tinted.width() * screenScaleX;
            const double targetHeight = tinted.height() * screenScaleY;
            const QRectF targetRect(
                bounds.center().x() - targetWidth * 0.5,
                bounds.center().y() - targetHeight * 0.5,
                targetWidth,
                targetHeight);
            painter->setOpacity(alpha / 255.0);
            drawPixmapWithOptionalFlip(painter, targetRect, tinted, QRectF(tinted.rect()), false, false);
            painter->setOpacity(1.0);
            drewNodeTexture = true;
        }
    } else {
        drewNodeTexture = drawTexturedRect(
            resourcePath,
            bounds,
            usesScale9Preview(node),
            capInsetsForNode(node),
            tint,
            flipX,
            flipY,
            nullptr,
            &polygon,
            nodeScale9EdgeScaleX,
            nodeScale9EdgeScaleY);
    }

    if (!drewNodeTexture) {
        const bool skipRootLayoutPlaceholder =
            isRootNode && node.type == "Layout" && resourcePath.trimmed().isEmpty();
        const bool runtimeTransparentPlaceholder =
            node.type == "ListView" || node.type == "PageView";
        if (!skipRootLayoutPlaceholder && !runtimeTransparentPlaceholder) {
            drawFallbackBody();
        }
    }

    if ((node.type == "Sprite" || node.type == "ImageView" || node.type == "Button" || node.type == "Layout") &&
        !resourcePath.trimmed().isEmpty() && loadPixmap(resourcePath).isNull()) {
        drawMissingResourceLabel(resourcePath);
    }

    if (isRootNode) {
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(60, 130, 205), 1.5, Qt::DashLine));
        painter->drawPolygon(polygon);
    }
}

void CanvasView::drawNodeLabel(QPainter *painter, const NodeModel &node, const QRectF &bounds) const
{
    if (node.nodeId == "root") {
        return;
    }
    if (node.type == "ParticleSystem") {
        return;
    }

    const QString nodeText = textForNode(node);
    if (!nodeText.isEmpty()) {
        const double insetX =
            node.type == "TextField" ? std::min(3.0, std::max(1.0, bounds.width() * 0.015)) : 0.0;
        const double insetY =
            node.type == "TextField" ? std::min(2.0, std::max(0.5, bounds.height() * 0.02)) : 0.0;
        const QRectF textRect = bounds.adjusted(insetX, insetY, -insetX, -insetY);
        if (textRect.width() < 6.0 || textRect.height() < 1.2) {
            return;
        }

        QColor textColor = colorFromObject(node.rawObject, node.type == "Button" ? "titleColor" : "color", QColor(32, 42, 56));
        textColor.setAlpha(std::clamp(node.opacity, 0, 255));
        if (node.type == "TextField" && node.rawObject.value("text").toString().isEmpty()) {
            // cocos2d::TextFieldTTF default placeholder color is medium gray.
            textColor = QColor(127, 127, 127, std::clamp(node.opacity, 0, 255));
        }
        if (node.type == "Label" &&
            node.rawObject.value("fontName").toString().trimmed().isEmpty() &&
            hasAncestorType(node.nodeId, QStringLiteral("ScrollView"))) {
            // Match cocos2d-x runtime's darker + slightly cooler system-font text inside ScrollView.
            textColor.setRed(static_cast<int>(std::round(textColor.red() * 0.29)));
            textColor.setGreen(static_cast<int>(std::round(textColor.green() * 0.33)));
            textColor.setBlue(static_cast<int>(std::round(textColor.blue() * 0.39)));
        }
        const int modelFontSize = node.rawObject.value(node.type == "Button" ? "titleFontSize" : "fontSize").toInt(14);
        const double screenScaleY = node.height > 1e-6 ? std::max(0.01, bounds.height() / node.height) : effectiveZoom();
        const double scaledFontSize = modelFontSize * screenScaleY * kRuntimeTextMetricCompensation;
        double fittedFontSize = std::max(1.0, std::min(scaledFontSize, textRect.height()));

        Qt::Alignment textAlignment = Qt::AlignCenter;
        if (node.type == "TextField") {
            textAlignment = Qt::AlignLeft | Qt::AlignVCenter;
        } else if (node.type == "RichText") {
            // Runtime RichText currently has no align fields and renders text from left by default.
            textAlignment = Qt::AlignLeft | Qt::AlignVCenter;
        } else if (node.type != "Button") {
            const QString horizontal = node.rawObject.value("horizontalAlign").toString("center").toLower();
            const QString vertical = node.rawObject.value("verticalAlign").toString("center").toLower();
            textAlignment = Qt::Alignment{};
            textAlignment |= horizontal == "left" ? Qt::AlignLeft : (horizontal == "right" ? Qt::AlignRight : Qt::AlignHCenter);
            textAlignment |= vertical == "top" ? Qt::AlignTop : (vertical == "bottom" ? Qt::AlignBottom : Qt::AlignVCenter);
        }

        QFont font = runtimeLikeFont(node, fittedFontSize);
        painter->setFont(font);
        painter->setPen(textColor);

        if (node.type == "Label" || node.type == "RichText") {
            const int drawFlags = static_cast<int>(textAlignment) | Qt::TextWordWrap;
            const QRectF measured = painter->boundingRect(textRect, drawFlags, nodeText);
            if (measured.width() > 1.0 && measured.height() > 1.0) {
                const double widthFit = textRect.width() / measured.width();
                const double heightFit = textRect.height() / measured.height();
                const double fitScale = std::min(1.0, std::min(widthFit, heightFit));
                if (fitScale < 0.999) {
                    fittedFontSize = std::max(1.0, fittedFontSize * fitScale);
                    font = runtimeLikeFont(node, fittedFontSize);
                    painter->setFont(font);
                }
            }
        }

        const bool singleLine = node.type == "Button" || node.type == "TextField";
        if (singleLine) {
            painter->drawText(textRect, textAlignment | Qt::TextSingleLine, nodeText);
        } else {
            painter->drawText(textRect, textAlignment | Qt::TextWordWrap, nodeText);
        }
        return;
    }

    if (!node_labels_visible_) {
        return;
    }

    if (bounds.width() >= 56.0 && bounds.height() >= 22.0) {
        painter->setPen(QColor(48, 58, 74));
        painter->drawText(bounds.adjusted(4, 3, -4, -3), Qt::AlignTop | Qt::AlignLeft, fileNameOrPlaceholder(resourcePathForNode(node), node.name));
    }
}

void CanvasView::drawSelection(
    QPainter *painter,
    const NodeModel &node,
    const QPolygonF &polygon,
    const QTransform &contentToWorld) const
{
    if (document_module_ == nullptr || node.nodeId.isEmpty()) {
        return;
    }

    const SelectionState &selection = document_module_->selection();
    if (!selection.selectedNodeIds.contains(node.nodeId)) {
        return;
    }

    const bool isPrimary = selection.primaryNodeId == node.nodeId;
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(isPrimary ? QColor(255, 179, 64) : QColor(92, 149, 255), isPrimary ? 2.4 : 1.8));
    painter->drawPolygon(polygon);

    if (isPrimary) {
        const QPointF anchorWorld = contentToWorld.map(QPointF(node.anchorX * node.width, node.anchorY * node.height));
        const QPointF anchorPoint = worldToScreenTransform().map(anchorWorld);
        painter->setBrush(QColor(255, 179, 64));
        painter->setPen(Qt::NoPen);
        painter->drawEllipse(anchorPoint, 4.0, 4.0);
    }
}

void CanvasView::drawBoxSelection(QPainter *painter) const
{
    if (!box_selection_.selecting) {
        return;
    }

    const QRectF selectionRect = boxSelectionRect();
    painter->setBrush(QColor(92, 149, 255, 42));
    painter->setPen(QPen(QColor(92, 149, 255), 1.2, Qt::DashLine));
    painter->drawRect(selectionRect);
}

void CanvasView::drawSnapLines(QPainter *painter) const
{
    if (snap_lines_.isEmpty()) {
        return;
    }

    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(QColor(44, 183, 205), 1.4, Qt::DashLine));
    for (const QLineF &line : snap_lines_) {
        painter->drawLine(line);
    }
}

QTransform CanvasView::nodeContentToWorld(const NodeModel &node, const QTransform &parentContentToWorld) const
{
    return nodeContentToWorld(node, parentContentToWorld, QPointF(node.x, node.y));
}

QTransform CanvasView::nodeContentToWorld(
    const NodeModel &node,
    const QTransform &parentContentToWorld,
    const QPointF &positionOverride) const
{
    QTransform local;
    local.translate(positionOverride.x(), positionOverride.y());
    local.rotate(node.rotation);
    local.scale(node.scaleX, node.scaleY);
    local.translate(-node.anchorX * node.width, -node.anchorY * node.height);
    return parentContentToWorld * local;
}

bool CanvasView::parentContentToWorldForNode(
    const NodeModel &node,
    const QString &nodeId,
    const QTransform &parentContentToWorld,
    QTransform *result) const
{
    if (result == nullptr) {
        return false;
    }

    if (node.nodeId == nodeId) {
        *result = parentContentToWorld;
        return true;
    }

    const QTransform contentToWorld = nodeContentToWorld(node, parentContentToWorld);
    const ContainerPreviewState state = buildContainerPreviewState(node, contentToWorld);
    for (const NodeModel &child : state.orderedChildren) {
        if (parentContentToWorldForNode(child, nodeId, state.childParentContentToWorld, result)) {
            return true;
        }
    }

    return false;
}

const NodeModel *CanvasView::findNodeById(const NodeModel &node, const QString &nodeId) const
{
    if (node.nodeId == nodeId) {
        return &node;
    }

    for (const NodeModel &child : node.children) {
        const NodeModel *match = findNodeById(child, nodeId);
        if (match != nullptr) {
            return match;
        }
    }

    return nullptr;
}

const NodeModel *CanvasView::findParentNodeById(const NodeModel &node, const QString &nodeId) const
{
    for (const NodeModel &child : node.children) {
        if (child.nodeId == nodeId) {
            return &node;
        }

        const NodeModel *match = findParentNodeById(child, nodeId);
        if (match != nullptr) {
            return match;
        }
    }

    return nullptr;
}

bool CanvasView::dragPreviewPositionForNode(const QString &nodeId, QPointF *position) const
{
    if (position == nullptr) {
        return false;
    }

    for (const DragState::NodeState &nodeState : drag_.nodes) {
        if (nodeState.nodeId == nodeId) {
            *position = nodeState.previewNodePosition;
            return true;
        }
    }

    if (drag_.nodeId == nodeId) {
        *position = drag_.previewNodePosition;
        return true;
    }

    return false;
}

QPolygonF CanvasView::nodeScreenPolygon(const NodeModel &node, const QTransform &contentToWorld) const
{
    const double width = node.width > 0.0 ? node.width : kFallbackNodeSize;
    const double height = node.height > 0.0 ? node.height : kFallbackNodeSize;
    const QPolygonF localPolygon(QRectF(0.0, 0.0, width, height));
    return worldToScreenTransform().map(contentToWorld.map(localPolygon));
}

QRectF CanvasView::nodeScreenBounds(const NodeModel &node, const QPolygonF &polygon, const QTransform &contentToWorld) const
{
    if (node.width > 0.0 && node.height > 0.0) {
        return polygon.boundingRect();
    }

    const QPointF anchorWorld = contentToWorld.map(QPointF(node.anchorX * node.width, node.anchorY * node.height));
    const QPointF anchorScreen = worldToScreenTransform().map(anchorWorld);
    return QRectF(
        anchorScreen.x() - kFallbackNodeSize * 0.5,
        anchorScreen.y() - kFallbackNodeSize * 0.5,
        kFallbackNodeSize,
        kFallbackNodeSize);
}

bool CanvasView::shouldClipChildren(const NodeModel &node) const
{
    if (node.type == "PageView") {
        return true;
    }

    if (node.type == "Layout" || node.type == "ScrollView" || node.type == "ListView") {
        return node.rawObject.value("clippingEnabled").toBool(false);
    }

    return false;
}

QPainterPath CanvasView::clipPathForNode(const QPolygonF &polygon, const QRectF &bounds) const
{
    QPainterPath clipPath;
    if (!polygon.isEmpty()) {
        clipPath.addPolygon(polygon);
        return clipPath;
    }

    if (bounds.isValid() && !bounds.isEmpty()) {
        clipPath.addRect(bounds);
    }
    return clipPath;
}

CanvasView::ContainerPreviewState CanvasView::buildContainerPreviewState(
    const NodeModel &node,
    const QTransform &contentToWorld) const
{
    ContainerPreviewState state;
    state.orderedChildren = orderedChildrenForContainer(node);
    state.childParentContentToWorld = contentToWorld;

    if (state.orderedChildren.isEmpty()) {
        return state;
    }

    const bool scrollLike = node.type == "ScrollView" || node.type == "ListView" || node.type == "PageView";
    if (!scrollLike) {
        return state;
    }

    const double contentWidth = std::max(0.0, node.width);
    const double contentHeight = std::max(0.0, node.height);
    double innerWidth = contentWidth;
    double innerHeight = contentHeight;

    if (node.type == "ScrollView") {
        const QJsonObject innerSize = node.rawObject.value("innerSize").toObject();
        innerWidth = std::max(contentWidth, innerSize.value("width").toDouble(contentWidth));
        innerHeight = std::max(contentHeight, innerSize.value("height").toDouble(contentHeight));
    } else {
        if (node.type == "PageView") {
            for (NodeModel &child : state.orderedChildren) {
                child.width = node.width;
                child.height = node.height;
            }
        }

        const bool horizontal =
            node.rawObject.value("direction").toString(node.type == "PageView" ? "horizontal" : "vertical").toLower() ==
            "horizontal";
        const double itemMargin = node.type == "ListView" ? node.rawObject.value("itemMargin").toDouble(0.0) : 0.0;

        if (horizontal) {
            double totalWidth = 0.0;
            for (int i = 0; i < state.orderedChildren.size(); ++i) {
                totalWidth += previewScaledWidth(state.orderedChildren.at(i));
                if (i > 0) {
                    totalWidth += itemMargin;
                }
            }
            innerWidth = std::max(contentWidth, totalWidth);
            innerHeight = contentHeight;
        } else {
            double totalHeight = 0.0;
            for (int i = 0; i < state.orderedChildren.size(); ++i) {
                totalHeight += previewScaledHeight(state.orderedChildren.at(i));
                if (i > 0) {
                    totalHeight += itemMargin;
                }
            }
            innerWidth = contentWidth;
            innerHeight = std::max(contentHeight, totalHeight);
        }

        const QString gravity = node.type == "ListView"
                                    ? node.rawObject.value("gravity").toString("center").toLower()
                                    : QStringLiteral("center");

        if (horizontal) {
            double leftBoundary = 0.0;
            for (int i = 0; i < state.orderedChildren.size(); ++i) {
                NodeModel &child = state.orderedChildren[i];
                const double scaledWidth = previewScaledWidth(child);
                const double scaledHeight = previewScaledHeight(child);
                const double marginLeft = (i == 0) ? 0.0 : itemMargin;
                double finalPosX = leftBoundary + child.anchorX * scaledWidth + marginLeft;
                double finalPosY = innerHeight - (1.0 - child.anchorY) * scaledHeight;
                if (gravity == "right") {
                    finalPosY = child.anchorY * scaledHeight;
                } else if (gravity == "center") {
                    finalPosY = innerHeight * 0.5 - scaledHeight * (0.5 - child.anchorY);
                }

                child.x = finalPosX;
                child.y = finalPosY;
                leftBoundary = finalPosX + (1.0 - child.anchorX) * scaledWidth;
            }
        } else {
            double topBoundary = innerHeight;
            for (int i = 0; i < state.orderedChildren.size(); ++i) {
                NodeModel &child = state.orderedChildren[i];
                const double scaledWidth = previewScaledWidth(child);
                const double scaledHeight = previewScaledHeight(child);
                const double marginTop = (i == 0) ? 0.0 : itemMargin;
                double finalPosX = child.anchorX * scaledWidth;
                if (gravity == "right") {
                    finalPosX = innerWidth - (1.0 - child.anchorX) * scaledWidth;
                } else if (gravity == "center") {
                    finalPosX = innerWidth * 0.5 - scaledWidth * (0.5 - child.anchorX);
                }
                const double finalPosY = topBoundary - (1.0 - child.anchorY) * scaledHeight - marginTop;

                child.x = finalPosX;
                child.y = finalPosY;
                topBoundary = finalPosY - child.anchorY * scaledHeight;
            }
        }
    }

    QPointF innerPosition(0.0, contentHeight - innerHeight);
    if (node.type == "PageView") {
        const int pageIndex = pageViewPreviewChildIndex(node);
        if (pageIndex >= 0 && pageIndex < state.orderedChildren.size()) {
            const NodeModel &currentPage = state.orderedChildren.at(pageIndex);
            const double scaledWidth = previewScaledWidth(currentPage);
            const double scaledHeight = previewScaledHeight(currentPage);
            const double left = currentPage.x - currentPage.anchorX * scaledWidth;
            const double bottom = currentPage.y - currentPage.anchorY * scaledHeight;
            const double centerX = left + scaledWidth * 0.5;
            const double centerY = bottom + scaledHeight * 0.5;
            innerPosition = QPointF(contentWidth * 0.5 - centerX, contentHeight * 0.5 - centerY);

            if (!node.rawObject.value("bounceEnabled").toBool(false)) {
                const double minX = contentWidth - innerWidth;
                const double minY = contentHeight - innerHeight;
                innerPosition.setX(std::clamp(innerPosition.x(), minX, 0.0));
                innerPosition.setY(std::clamp(innerPosition.y(), minY, 0.0));
            }
        }
    }

    state.childParentContentToWorld.translate(innerPosition.x(), innerPosition.y());
    return state;
}

void CanvasView::drawPageViewIndicator(
    QPainter *painter,
    const NodeModel &node,
    const QTransform &contentToWorld,
    const QRectF &bounds) const
{
    if (painter == nullptr || node.type != "PageView") {
        return;
    }

    const int pageCount = node.children.size();
    if (!boolLikeValue(node.rawObject, "indicatorEnabled", false) || pageCount <= 1) {
        return;
    }

    const int currentIndex = pageViewPreviewChildIndex(node);
    if (currentIndex < 0) {
        return;
    }

    if (!bounds.isValid() || bounds.width() <= 1.0 || bounds.height() <= 1.0) {
        return;
    }

    const QString direction = node.rawObject.value("direction").toString("horizontal").toLower();
    const bool horizontal = direction != "vertical";

    const QPointF indicatorAnchor = horizontal ? QPointF(0.5, 0.1) : QPointF(0.1, 0.5);
    const QPointF localCenter(node.width * indicatorAnchor.x(), node.height * indicatorAnchor.y());
    const QPointF centerScreen = worldToScreenTransform().map(contentToWorld.map(localCenter));

    // cocos2d-x UIPageViewIndicator defaults:
    // - dot texture 32x32
    // - space between nodes = 23
    const double dotDiameterLocal = 32.0;
    const double dotRadiusLocal = dotDiameterLocal * 0.5;
    const double stepLocal = dotDiameterLocal + 23.0;
    const QPointF axisLocal = horizontal ? QPointF(1.0, 0.0) : QPointF(0.0, -1.0);

    const QPointF stepScreenPoint = worldToScreenTransform().map(contentToWorld.map(localCenter + axisLocal * stepLocal));
    const QPointF axisScreenVector = stepScreenPoint - centerScreen;
    const double axisLength = std::hypot(axisScreenVector.x(), axisScreenVector.y());
    if (axisLength < 1e-6) {
        return;
    }
    const QPointF axis = axisScreenVector / axisLength;

    const QPointF radiusXPoint = worldToScreenTransform().map(contentToWorld.map(localCenter + QPointF(dotRadiusLocal, 0.0)));
    const QPointF radiusYPoint = worldToScreenTransform().map(contentToWorld.map(localCenter + QPointF(0.0, dotRadiusLocal)));
    const double radiusX = std::max(1.5, QLineF(centerScreen, radiusXPoint).length());
    const double radiusY = std::max(1.5, QLineF(centerScreen, radiusYPoint).length());
    const double spacing = axisLength;
    const double startOffset = -0.5 * spacing * static_cast<double>(pageCount - 1);

    painter->save();
    painter->setPen(Qt::NoPen);
    for (int i = 0; i < pageCount; ++i) {
        const QPointF dotCenter = centerScreen + axis * (startOffset + i * spacing);
        painter->setBrush(i == currentIndex ? QColor(96, 96, 255, 252) : QColor(126, 150, 182, 212));
        painter->drawEllipse(dotCenter, radiusX, radiusY);
    }
    painter->restore();
}

QString CanvasView::runtimeLikeFontFamily(const QString &fontName, const QString &nodeType) const
{
    const QString trimmed = fontName.trimmed();
    if (!trimmed.isEmpty()) {
        const auto cached = loaded_font_family_cache_.constFind(trimmed);
        if (cached != loaded_font_family_cache_.constEnd()) {
            return *cached;
        }

        QString resolvedFamily;
        if (isFontFileCandidate(trimmed)) {
            QString absolutePath;
            QFileInfo directInfo(trimmed);
            if (directInfo.isAbsolute()) {
                absolutePath = directInfo.absoluteFilePath();
            } else if (!resource_root_path_.isEmpty()) {
                absolutePath = QFileInfo(QDir(resource_root_path_).filePath(trimmed)).absoluteFilePath();
            } else {
                absolutePath = directInfo.absoluteFilePath();
            }

            if (!absolutePath.isEmpty() && QFileInfo::exists(absolutePath)) {
                const int fontId = QFontDatabase::addApplicationFont(absolutePath);
                if (fontId >= 0) {
                    const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
                    if (!families.isEmpty()) {
                        resolvedFamily = families.first();
                    }
                }
            }
        }

        if (resolvedFamily.isEmpty()) {
            const QFontDatabase database;
            const QStringList families = database.families();
            if (families.contains(trimmed, Qt::CaseInsensitive)) {
                resolvedFamily = trimmed;
            } else {
                const QFont probeFont(trimmed);
                const QString probeFamily = QFontInfo(probeFont).family();
                if (!probeFamily.trimmed().isEmpty()) {
                    resolvedFamily = probeFamily;
                }
            }
        }

        if (!resolvedFamily.isEmpty()) {
            loaded_font_family_cache_.insert(trimmed, resolvedFamily);
            return resolvedFamily;
        }
    }

    const QString cacheKey = QStringLiteral("default");
    const auto cachedDefault = runtime_like_default_font_family_cache_.constFind(cacheKey);
    if (cachedDefault != runtime_like_default_font_family_cache_.constEnd()) {
        return *cachedDefault;
    }

    const QFontDatabase database;
    const QStringList families = database.families();
    const bool preferArialFallback = nodeType == "Label" || nodeType == "RichText";
    if (preferArialFallback) {
        for (const QString &family : families) {
            if (family.compare(QStringLiteral("Arial"), Qt::CaseInsensitive) == 0) {
                runtime_like_default_font_family_cache_.insert(cacheKey, family);
                return family;
            }
        }
    }
    const QStringList preferredFamilies = {
        // runtime empty fontName on win32 falls back to DEFAULT_GUI_FONT family
        QStringLiteral("MS Shell Dlg 2"),
        QStringLiteral("Microsoft Sans Serif"),
        QStringLiteral("Tahoma"),
        QStringLiteral("Segoe UI"),
        QStringLiteral("SimSun"),
        QStringLiteral("NSimSun"),
        QStringLiteral("Arial"),
        QStringLiteral("Helvetica")};

    QString resolvedFamily;
    const QString systemGeneral = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
    if (!systemGeneral.trimmed().isEmpty()) {
        resolvedFamily = systemGeneral;
    }
    if (resolvedFamily.isEmpty()) {
        for (const QString &candidate : preferredFamilies) {
            for (const QString &family : families) {
                if (family.compare(candidate, Qt::CaseInsensitive) == 0) {
                    resolvedFamily = family;
                    break;
                }
            }
            if (!resolvedFamily.isEmpty()) {
                break;
            }
        }
    }
    if (resolvedFamily.isEmpty()) {
        resolvedFamily = QFont().family();
    }

    runtime_like_default_font_family_cache_.insert(cacheKey, resolvedFamily);
    return resolvedFamily;
}

QFont CanvasView::runtimeLikeFont(const NodeModel &node, double pointSize) const
{
    const QString fontField = node.type == "Button" ? "titleFontName" : "fontName";
    const QString family = runtimeLikeFontFamily(node.rawObject.value(fontField).toString(), node.type);
    QFont font;
    if (!family.trimmed().isEmpty()) {
        font.setFamily(family);
    }
    font.setPixelSize(std::max(1, static_cast<int>(std::round(pointSize))));
    font.setStyleStrategy(static_cast<QFont::StyleStrategy>(QFont::PreferAntialias | QFont::NoSubpixelAntialias));
    return font;
}

bool CanvasView::hasAncestorType(const QString &nodeId, const QString &ancestorType) const
{
    if (document_module_ == nullptr || !document_module_->hasOpenDocument() || nodeId.isEmpty()) {
        return false;
    }

    const NodeModel *rootNode = document_module_->rootNodeModel();
    if (rootNode == nullptr) {
        return false;
    }

    QString currentNodeId = nodeId;
    while (!currentNodeId.isEmpty()) {
        const NodeModel *parentNode = findParentNodeById(*rootNode, currentNodeId);
        if (parentNode == nullptr) {
            return false;
        }

        if (parentNode->type.compare(ancestorType, Qt::CaseInsensitive) == 0) {
            return true;
        }

        if (parentNode->nodeId == currentNodeId || parentNode->nodeId == QStringLiteral("root")) {
            return false;
        }

        currentNodeId = parentNode->nodeId;
    }

    return false;
}

int CanvasView::pageViewPreviewChildIndex(const NodeModel &node) const
{
    if (node.type != "PageView" || node.children.isEmpty()) {
        return -1;
    }

    const int childCount = static_cast<int>(node.children.size());
    const int pageIndex = node.rawObject.value("pageIndex").toInt(0);
    return std::clamp(pageIndex, 0, childCount - 1);
}

QString CanvasView::resourcePathForNode(const NodeModel &node) const
{
    if (node.type == "Sprite" || node.type == "ImageView") {
        return node.rawObject.value("resource").toString();
    }

    if (node.type == "Button") {
        return node.rawObject.value("normalResource").toString();
    }

    if (node.type == "Layout") {
        return node.rawObject.value("backgroundResource").toString();
    }
    if (node.type == "LoadingBar") {
        return node.rawObject.value("resource").toString();
    }
    if (node.type == "Slider") {
        return node.rawObject.value("barResource").toString();
    }
    if (node.type == "CheckBox") {
        return node.rawObject.value("backgroundResource").toString();
    }
    if (node.type == "ScrollView") {
        return node.rawObject.value("backgroundResource").toString();
    }
    if (node.type == "ParticleSystem") {
        return node.rawObject.value("plistResource").toString();
    }

    return QString();
}

QString CanvasView::textForNode(const NodeModel &node) const
{
    if (node.type == "Label" || node.type == "RichText") {
        return node.rawObject.value("text").toString();
    }
    if (node.type == "TextField") {
        auto clampToMaxLength = [](const QString &value, int maxLength) -> QString {
            if (maxLength < 0 || value.isEmpty()) {
                return value;
            }

            QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, value);
            int count = 0;
            finder.toStart();
            int boundary = finder.position();
            while (boundary != -1 && count < maxLength) {
                boundary = finder.toNextBoundary();
                if (boundary != -1) {
                    ++count;
                }
            }

            if (boundary < 0) {
                return value;
            }
            return value.left(boundary);
        };

        QString text = node.rawObject.value("text").toString();
        if (boolLikeValue(node.rawObject, "maxLengthEnabled", false)) {
            text = clampToMaxLength(text, std::max(0, node.rawObject.value("maxLength").toInt(0)));
        }
        if (text.isEmpty()) {
            return node.rawObject.value("placeholder").toString();
        }

        if (boolLikeValue(node.rawObject, "passwordEnabled", false)) {
            QString styleText = node.rawObject.value("passwordStyleText").toString();
            if (styleText.isEmpty()) {
                styleText = QString::fromUtf8("\xE2\x80\xA2");
            }
            const int charCount = utf8LikeLength(text);
            QString masked;
            masked.reserve(styleText.size() * charCount);
            for (int i = 0; i < charCount; ++i) {
                masked.append(styleText);
            }
            return masked;
        }

        return text;
    }

    if (node.type == "Button") {
        return node.rawObject.value("titleText").toString();
    }

    return QString();
}

QString CanvasView::hitTest(const QPoint &screenPosition) const
{
    const QVector<HitRegion> regions = buildHitRegions();
    for (auto it = regions.crbegin(); it != regions.crend(); ++it) {
        QPainterPath path;
        path.addPolygon(it->polygon);
        if (path.contains(screenPosition)) {
            return it->nodeId;
        }
    }

    return QString();
}

QRectF CanvasView::boxSelectionRect() const
{
    return QRectF(box_selection_.pressScreenPosition, box_selection_.currentScreenPosition).normalized();
}

QStringList CanvasView::nodeIdsInScreenRect(const QRectF &selectionRect) const
{
    QStringList nodeIds;
    if (!selectionRect.isValid() || selectionRect.isEmpty()) {
        return nodeIds;
    }

    QPainterPath selectionPath;
    selectionPath.addRect(selectionRect);

    const QVector<HitRegion> regions = buildHitRegions();
    for (const HitRegion &region : regions) {
        QPainterPath nodePath;
        nodePath.addPolygon(region.polygon);
        if (selectionPath.intersects(nodePath) || selectionPath.contains(nodePath)) {
            nodeIds.push_back(region.nodeId);
        }
    }

    return nodeIds;
}

QPointF CanvasView::dragPreviewPosition(const QPointF &screenPosition) const
{
    if (!drag_.nodes.isEmpty()) {
        return dragPreviewPositionForNode(screenPosition, drag_.nodes.first());
    }

    DragState::NodeState nodeState;
    nodeState.startNodePosition = drag_.startNodePosition;
    nodeState.parentContentToWorld = drag_.parentContentToWorld;
    return dragPreviewPositionForNode(screenPosition, nodeState);
}

QPointF CanvasView::dragPreviewPositionForNode(const QPointF &screenPosition, const DragState::NodeState &nodeState) const
{
    const QTransform screenToWorld = screenToWorldTransform();
    const QPointF pressWorld = screenToWorld.map(drag_.pressScreenPosition);
    const QPointF currentWorld = screenToWorld.map(screenPosition);
    bool invertible = false;
    const QTransform worldToParentContent = nodeState.parentContentToWorld.inverted(&invertible);
    if (!invertible) {
        const QPointF worldFallback = nodeState.startNodePosition + (currentWorld - pressWorld);
        return sanitizeDraggedPosition(worldFallback, nodeState.startNodePosition);
    }

    const QPointF pressParent = worldToParentContent.map(pressWorld);
    const QPointF currentParent = worldToParentContent.map(currentWorld);
    const QPointF candidate = nodeState.startNodePosition + (currentParent - pressParent);
    if (isReasonablePoint(candidate)) {
        return candidate;
    }

    // Fallback for near-singular transforms: approximate drag in world space.
    const QPointF worldFallback = nodeState.startNodePosition + (currentWorld - pressWorld);
    return sanitizeDraggedPosition(worldFallback, nodeState.startNodePosition);
}

QPointF CanvasView::snappedDragPreviewPosition(const QPointF &previewPosition)
{
    snap_lines_.clear();
    const QPointF sanitizedPreview =
        sanitizeDraggedPosition(previewPosition, drag_.startNodePosition);
    if (document_module_ == nullptr || !drag_.hasCandidate || drag_.nodeId.isEmpty()) {
        return sanitizedPreview;
    }

    const NodeModel *rootNode = document_module_->rootNodeModel();
    if (rootNode == nullptr) {
        return sanitizedPreview;
    }

    const NodeModel *draggedNode = findNodeById(*rootNode, drag_.nodeId);
    const NodeModel *parentNode = findParentNodeById(*rootNode, drag_.nodeId);
    if (draggedNode == nullptr || parentNode == nullptr) {
        return sanitizedPreview;
    }

    double parentWidth = parentNode->width;
    double parentHeight = parentNode->height;
    if (parentNode->nodeId == "root") {
        parentWidth = parentWidth > 0.0 ? parentWidth : document_module_->designWidth();
        parentHeight = parentHeight > 0.0 ? parentHeight : document_module_->designHeight();
    }

    if (parentWidth <= 0.0 || parentHeight <= 0.0) {
        return sanitizedPreview;
    }

    const double threshold = kSnapThresholdScreen / std::max(effectiveZoom(), kMinimumZoom);
    const NodeBounds draggedBounds = boundsForNode(*draggedNode, sanitizedPreview);
    double bestDeltaX = std::numeric_limits<double>::quiet_NaN();
    double bestDeltaY = std::numeric_limits<double>::quiet_NaN();
    double snapLineX = 0.0;
    double snapLineY = 0.0;

    auto considerX = [&](double source, double target) {
        const double delta = target - source;
        if (std::abs(delta) <= threshold &&
            (!std::isfinite(bestDeltaX) || std::abs(delta) < std::abs(bestDeltaX))) {
            bestDeltaX = delta;
            snapLineX = target;
        }
    };

    auto considerY = [&](double source, double target) {
        const double delta = target - source;
        if (std::abs(delta) <= threshold &&
            (!std::isfinite(bestDeltaY) || std::abs(delta) < std::abs(bestDeltaY))) {
            bestDeltaY = delta;
            snapLineY = target;
        }
    };

    const double parentCenterX = parentWidth * 0.5;
    const double parentCenterY = parentHeight * 0.5;
    const double sourceXs[] = {draggedBounds.left, draggedBounds.centerX, draggedBounds.right};
    const double sourceYs[] = {draggedBounds.bottom, draggedBounds.centerY, draggedBounds.top};
    const double parentXs[] = {0.0, parentCenterX, parentWidth};
    const double parentYs[] = {0.0, parentCenterY, parentHeight};

    for (double source : sourceXs) {
        for (double target : parentXs) {
            considerX(source, target);
        }
    }

    for (double source : sourceYs) {
        for (double target : parentYs) {
            considerY(source, target);
        }
    }

    for (const NodeModel &sibling : parentNode->children) {
        if (!sibling.visible || sibling.nodeId == draggedNode->nodeId) {
            continue;
        }

        const NodeBounds siblingBounds = boundsForNode(sibling, QPointF(sibling.x, sibling.y));
        const double siblingXs[] = {siblingBounds.left, siblingBounds.centerX, siblingBounds.right};
        const double siblingYs[] = {siblingBounds.bottom, siblingBounds.centerY, siblingBounds.top};
        for (double source : sourceXs) {
            for (double target : siblingXs) {
                considerX(source, target);
            }
        }

        for (double source : sourceYs) {
            for (double target : siblingYs) {
                considerY(source, target);
            }
        }
    }

    QPointF snappedPosition = sanitizedPreview;
    const QTransform parentToScreen = worldToScreenTransform() * drag_.parentContentToWorld;
    if (std::isfinite(bestDeltaX)) {
        snappedPosition.setX(snappedPosition.x() + bestDeltaX);
        snap_lines_.push_back(QLineF(
            parentToScreen.map(QPointF(snapLineX, 0.0)),
            parentToScreen.map(QPointF(snapLineX, parentHeight))));
    }

    if (std::isfinite(bestDeltaY)) {
        snappedPosition.setY(snappedPosition.y() + bestDeltaY);
        snap_lines_.push_back(QLineF(
            parentToScreen.map(QPointF(0.0, snapLineY)),
            parentToScreen.map(QPointF(parentWidth, snapLineY))));
    }

    return sanitizeDraggedPosition(snappedPosition, drag_.startNodePosition);
}

QPointF CanvasView::screenToDesignPosition(const QPointF &screenPosition) const
{
    return screenToWorldTransform().map(screenPosition);
}

QString CanvasView::resourcePathFromDrop(const QDropEvent &event) const
{
    if (resource_root_path_.isEmpty() || !event.mimeData()->hasUrls()) {
        return QString();
    }

    const QDir resourceRoot(resource_root_path_);
    for (const QUrl &url : event.mimeData()->urls()) {
        if (!url.isLocalFile()) {
            continue;
        }

        const QString absolutePath = QFileInfo(url.toLocalFile()).absoluteFilePath();
        const QString suffix = QFileInfo(absolutePath).suffix().toLower();
        if (!isSupportedImageResource(absolutePath) && suffix != "plist") {
            continue;
        }

        const QString relativePath = resourceRoot.relativeFilePath(absolutePath);
        if (relativePath.startsWith("../") || relativePath == "..") {
            continue;
        }

        QString normalizedPath = QDir::cleanPath(relativePath);
        normalizedPath.replace('\\', '/');
        return normalizedPath;
    }

    return QString();
}

bool CanvasView::isSupportedImageResource(const QString &path) const
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == "png" || suffix == "jpg" || suffix == "jpeg" || suffix == "bmp" || suffix == "webp";
}

NodeModel CanvasView::nodeWithAnimationPreview(const NodeModel &node) const
{
    NodeModel effectiveNode = node;
    const auto overrideIt = animation_preview_overrides_.constFind(node.nodeId);
    if (overrideIt == animation_preview_overrides_.constEnd()) {
        return effectiveNode;
    }

    const QJsonObject properties = *overrideIt;
    if (properties.contains("x")) {
        effectiveNode.x = properties.value("x").toDouble(effectiveNode.x);
    }
    if (properties.contains("y")) {
        effectiveNode.y = properties.value("y").toDouble(effectiveNode.y);
    }
    if (properties.contains("scaleX")) {
        effectiveNode.scaleX = properties.value("scaleX").toDouble(effectiveNode.scaleX);
    }
    if (properties.contains("scaleY")) {
        effectiveNode.scaleY = properties.value("scaleY").toDouble(effectiveNode.scaleY);
    }
    if (properties.contains("rotation")) {
        effectiveNode.rotation = properties.value("rotation").toDouble(effectiveNode.rotation);
    }
    if (properties.contains("opacity")) {
        effectiveNode.opacity = std::clamp(
            static_cast<int>(std::lround(properties.value("opacity").toDouble(static_cast<double>(effectiveNode.opacity)))),
            0,
            255);
    }
    if (properties.contains("visible")) {
        effectiveNode.visible = properties.value("visible").toBool(effectiveNode.visible);
    }
    return effectiveNode;
}
