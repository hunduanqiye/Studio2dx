#include "modules/canvas/canvas_view.h"

#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QJsonObject>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QWheelEvent>

#include <algorithm>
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

QVector<NodeModel> sortedChildren(const NodeModel &node)
{
    QVector<NodeModel> children = node.children;
    std::stable_sort(children.begin(), children.end(), [](const NodeModel &left, const NodeModel &right) {
        return left.zOrder < right.zOrder;
    });
    return children;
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

    const QString targetNodeId = hitTest(event->position().toPoint());
    if (!targetNodeId.isEmpty() && replace_resource_handler_) {
        replace_resource_handler_(targetNodeId, resourcePath);
    } else if (targetNodeId.isEmpty() && create_sprite_from_resource_handler_) {
        const QPointF designPosition = screenToDesignPosition(event->position());
        create_sprite_from_resource_handler_(resourcePath, designPosition.x(), designPosition.y());
    }
    event->acceptProposedAction();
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
            drag_.previewNodePosition = dragPreviewPosition(drag_.currentScreenPosition);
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
        if (!nodeId.isEmpty() && select_node_handler_) {
            select_node_handler_(nodeId, event->modifiers().testFlag(Qt::ControlModifier));
        } else if (nodeId.isEmpty() && clear_selection_handler_) {
            const bool additiveSelection = event->modifiers().testFlag(Qt::ControlModifier);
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
        if (drag_.dragging && move_node_handler_) {
            const QPointF finalPosition = dragPreviewPosition(event->position());
            move_node_handler_(drag_.nodeId, finalPosition.x(), finalPosition.y());
        }
        drag_ = DragState{};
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
    drawBoxSelection(&painter);
}

void CanvasView::wheelEvent(QWheelEvent *event)
{
    const double zoomFactor = event->angleDelta().y() > 0 ? 1.1 : 0.9;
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
    transform.scale(zoom_, -zoom_);
    transform.translate(-designWidth * 0.5, -designHeight * 0.5);
    return transform;
}

QTransform CanvasView::screenToWorldTransform() const
{
    return worldToScreenTransform().inverted();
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
        drag_.dragging && drag_.nodeId == node.nodeId
            ? nodeContentToWorld(node, parentContentToWorld, drag_.previewNodePosition)
            : nodeContentToWorld(node, parentContentToWorld);
    if (node.nodeId != "root") {
        HitRegion region;
        region.nodeId = node.nodeId;
        region.polygon = nodeScreenPolygon(node, contentToWorld);
        region.order = (*order)++;
        regions->push_back(region);
    }

    for (const NodeModel &child : sortedChildren(node)) {
        collectHitRegions(regions, child, contentToWorld, order);
    }
}

void CanvasView::drawDocument(QPainter *painter)
{
    if (document_module_ == nullptr || !document_module_->hasOpenDocument()) {
        painter->setPen(QColor(190, 198, 208));
        painter->drawText(rect(), Qt::AlignCenter, tr("Open or create a UI document to show the canvas."));
        return;
    }

    drawDesignBackground(painter);

    const NodeModel *rootNode = document_module_->rootNodeModel();
    if (rootNode == nullptr) {
        return;
    }

    drawNode(painter, *rootNode, QTransform(), 0);
}

void CanvasView::drawDesignBackground(QPainter *painter) const
{
    const QRectF designRect = designScreenRect();
    painter->fillRect(designRect, QColor(246, 248, 250));

    painter->setPen(QPen(QColor(216, 222, 230), 1.0));
    const double gridStep = 64.0 * zoom_;
    if (gridStep >= 8.0) {
        for (double x = designRect.left(); x <= designRect.right(); x += gridStep) {
            painter->drawLine(QPointF(x, designRect.top()), QPointF(x, designRect.bottom()));
        }
        for (double y = designRect.top(); y <= designRect.bottom(); y += gridStep) {
            painter->drawLine(QPointF(designRect.left(), y), QPointF(designRect.right(), y));
        }
    }

    painter->setPen(QPen(QColor(85, 96, 112), 2.0));
    painter->drawRect(designRect);
}

void CanvasView::drawNode(
    QPainter *painter,
    const NodeModel &node,
    const QTransform &parentContentToWorld,
    int depth)
{
    if (!node.visible) {
        return;
    }

    const QTransform contentToWorld = nodeContentToWorld(node, parentContentToWorld);
    const QPolygonF polygon = nodeScreenPolygon(node, contentToWorld);
    const QRectF bounds = nodeScreenBounds(node, polygon, contentToWorld);

    drawNodeBody(painter, node, polygon, bounds);
    drawNodeLabel(painter, node, bounds);
    drawSelection(painter, node, polygon, contentToWorld);

    for (const NodeModel &child : sortedChildren(node)) {
        drawNode(painter, child, contentToWorld, depth + 1);
    }
}

void CanvasView::drawNodeBody(QPainter *painter, const NodeModel &node, const QPolygonF &polygon, const QRectF &bounds) const
{
    if (node.nodeId == "root") {
        painter->setPen(QPen(QColor(60, 130, 205), 1.5, Qt::DashLine));
        painter->setBrush(Qt::NoBrush);
        painter->drawPolygon(polygon);
        return;
    }

    const int alpha = std::clamp(node.opacity, 0, 255);
    QColor outline(73, 91, 118, alpha);
    QColor fill(229, 235, 242, std::max(44, alpha / 3));

    if (node.type == "Layout") {
        fill = QColor(203, 232, 219, std::max(48, alpha / 3));
        outline = QColor(55, 123, 92, alpha);
    } else if (node.type == "Button") {
        fill = QColor(229, 219, 190, std::max(70, alpha / 2));
        outline = QColor(139, 104, 44, alpha);
    } else if (node.type == "Label") {
        fill = QColor(255, 255, 255, std::max(20, alpha / 5));
        outline = QColor(84, 96, 118, alpha);
    } else if (node.type == "Sprite" || node.type == "ImageView") {
        fill = QColor(209, 224, 244, std::max(55, alpha / 3));
        outline = QColor(62, 105, 155, alpha);
    }

    const QString resourcePath = resourcePathForNode(node);
    const QString absoluteResourcePath =
        resourcePath.isEmpty() || resource_root_path_.isEmpty()
            ? QString()
            : QDir(resource_root_path_).filePath(resourcePath);
    const QPixmap pixmap(absoluteResourcePath);

    if (!pixmap.isNull() && bounds.width() > 2.0 && bounds.height() > 2.0) {
        painter->setOpacity(alpha / 255.0);
        painter->drawPixmap(bounds, pixmap, pixmap.rect());
        painter->setOpacity(1.0);
    } else {
        painter->setBrush(fill);
        painter->setPen(QPen(outline, 1.2));
        painter->drawPolygon(polygon);
    }

    if ((node.type == "Sprite" || node.type == "ImageView" || node.type == "Button" || node.type == "Layout") &&
        pixmap.isNull() && !resourcePath.isEmpty() && bounds.width() >= 80.0 && bounds.height() >= 28.0) {
        painter->setPen(QColor(146, 82, 56));
        painter->drawText(bounds.adjusted(6, 4, -6, -4), Qt::AlignCenter | Qt::TextWordWrap, tr("Missing\n%1").arg(QFileInfo(resourcePath).fileName()));
    }
}

void CanvasView::drawNodeLabel(QPainter *painter, const NodeModel &node, const QRectF &bounds) const
{
    if (node.nodeId == "root") {
        return;
    }

    const QString nodeText = textForNode(node);
    if (!nodeText.isEmpty() && bounds.width() >= 24.0 && bounds.height() >= 14.0) {
        QColor textColor = colorFromObject(node.rawObject, node.type == "Button" ? "titleColor" : "color", QColor(32, 42, 56));
        textColor.setAlpha(std::clamp(node.opacity, 0, 255));
        QFont font = painter->font();
        const int modelFontSize = node.rawObject.value(node.type == "Button" ? "titleFontSize" : "fontSize").toInt(14);
        font.setPointSizeF(std::clamp(modelFontSize * zoom_, 7.0, 24.0));
        painter->setFont(font);
        painter->setPen(textColor);
        painter->drawText(bounds.adjusted(4, 2, -4, -2), Qt::AlignCenter | Qt::TextWordWrap, nodeText);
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
    for (const NodeModel &child : node.children) {
        if (parentContentToWorldForNode(child, nodeId, contentToWorld, result)) {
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

    return QString();
}

QString CanvasView::textForNode(const NodeModel &node) const
{
    if (node.type == "Label") {
        return node.rawObject.value("text").toString();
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
    const QTransform screenToWorld = screenToWorldTransform();
    const QPointF pressWorld = screenToWorld.map(drag_.pressScreenPosition);
    const QPointF currentWorld = screenToWorld.map(screenPosition);
    const QTransform worldToParentContent = drag_.parentContentToWorld.inverted();
    const QPointF pressParent = worldToParentContent.map(pressWorld);
    const QPointF currentParent = worldToParentContent.map(currentWorld);
    return drag_.startNodePosition + (currentParent - pressParent);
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
        if (!isSupportedImageResource(absolutePath)) {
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
