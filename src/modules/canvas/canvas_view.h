#pragma once

#include <QPoint>
#include <QPointF>
#include <QPolygonF>
#include <QHash>
#include <QJsonObject>
#include <QLineF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QTransform>
#include <QVector>
#include <QWidget>

#include <functional>

class DocumentModule;
class QMouseEvent;
class QPainter;
class QPainterPath;
class QPaintEvent;
class QFont;
class QPixmap;
class QDragEnterEvent;
class QDropEvent;
class QWheelEvent;
struct NodeModel;
struct AtlasFrameMimePayload;

class CanvasView : public QWidget
{
public:
    enum class FitMode
    {
        Free,
        FitWindow,
        FitWidth,
        FitHeight
    };

    explicit CanvasView(QWidget *parent = nullptr);

    void setDocumentModule(DocumentModule *documentModule);
    void setResourceRootPath(const QString &resourceRootPath);
    void setFitMode(FitMode fitMode);
    FitMode fitMode() const;
    void setSafeAreaPreviewEnabled(bool enabled);
    bool safeAreaPreviewEnabled() const;
    void setRulersVisible(bool visible);
    bool rulersVisible() const;
    void setReferenceLinesVisible(bool visible);
    bool referenceLinesVisible() const;
    void setParentLinksVisible(bool visible);
    bool parentLinksVisible() const;
    void setNodeLabelsVisible(bool visible);
    bool nodeLabelsVisible() const;
    void setSelectionHandlers(
        std::function<void(const QString &nodeId, bool toggleSelection)> selectNodeHandler,
        std::function<void(const QStringList &nodeIds, const QString &primaryNodeId)> selectNodesHandler,
        std::function<void()> clearSelectionHandler);
    void setMoveNodeHandler(std::function<void(const QString &nodeId, double x, double y)> moveNodeHandler);
    void setMoveNodesHandler(
        std::function<void(const QVector<QString> &nodeIds, const QVector<QPointF> &positions)> moveNodesHandler);
    void setDuplicateNodeHandler(
        std::function<void(const QString &nodeId, const QPointF &position)> duplicateNodeHandler);
    void setCreateSpriteFromResourceHandler(
        std::function<void(const QString &resourcePath, double x, double y)> createSpriteFromResourceHandler);
    void setReplaceResourceHandler(
        std::function<void(const QString &nodeId, const QString &resourcePath)> replaceResourceHandler);
    void setReplaceAtlasFrameHandler(
        std::function<void(const QString &nodeId, const QString &atlasPath, const QString &frameName)>
            replaceAtlasFrameHandler);
    void setAnimationPreviewOverrides(const QHash<QString, QJsonObject> &overrides, const QString &label);
    void clearAnimationPreviewOverrides();
    void refresh();
    QPixmap debugAtlasFrameForTest(
        const QString &resourceRootPath,
        const QString &atlasPath,
        const QString &frameName,
        const QString &documentFilePath) const;

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    struct ContainerPreviewState
    {
        QVector<NodeModel> orderedChildren;
        QTransform childParentContentToWorld;
    };

    struct HitRegion
    {
        QString nodeId;
        QPolygonF polygon;
        int order = 0;
    };

    struct DragState
    {
        struct NodeState
        {
            QString nodeId;
            QPointF startNodePosition;
            QPointF previewNodePosition;
            QTransform parentContentToWorld;
        };

        QString nodeId;
        QPointF pressScreenPosition;
        QPointF currentScreenPosition;
        QPointF startNodePosition;
        QPointF previewNodePosition;
        QTransform parentContentToWorld;
        QVector<NodeState> nodes;
        bool hasCandidate = false;
        bool dragging = false;
    };

    struct BoxSelectionState
    {
        QPointF pressScreenPosition;
        QPointF currentScreenPosition;
        bool hasCandidate = false;
        bool selecting = false;
        bool additive = false;
    };

    QTransform worldToScreenTransform() const;
    QTransform screenToWorldTransform() const;
    double effectiveZoom() const;
    QRectF designScreenRect() const;
    QVector<HitRegion> buildHitRegions() const;
    void collectHitRegions(
        QVector<HitRegion> *regions,
        const NodeModel &node,
        const QTransform &parentContentToWorld,
        int *order) const;
    void drawDocument(QPainter *painter);
    void drawDesignBackground(QPainter *painter) const;
    void drawRulers(QPainter *painter) const;
    void drawReferenceLines(QPainter *painter) const;
    void drawSafeAreaPreview(QPainter *painter, const QRectF &designRect) const;
    void drawNode(
        QPainter *painter,
        const NodeModel &node,
        const QTransform &parentContentToWorld,
        int depth,
        int inheritedOpacity = 255);
    void drawNodeBody(QPainter *painter, const NodeModel &node, const QPolygonF &polygon, const QRectF &bounds) const;
    void drawNodeLabel(QPainter *painter, const NodeModel &node, const QRectF &bounds) const;
    void drawSelection(
        QPainter *painter,
        const NodeModel &node,
        const QPolygonF &polygon,
        const QTransform &contentToWorld) const;
    void drawPageViewIndicator(
        QPainter *painter,
        const NodeModel &node,
        const QTransform &contentToWorld,
        const QRectF &bounds) const;
    void drawBoxSelection(QPainter *painter) const;
    void drawSnapLines(QPainter *painter) const;
    QTransform nodeContentToWorld(const NodeModel &node, const QTransform &parentContentToWorld) const;
    QTransform nodeContentToWorld(
        const NodeModel &node,
        const QTransform &parentContentToWorld,
        const QPointF &positionOverride) const;
    bool parentContentToWorldForNode(
        const NodeModel &node,
        const QString &nodeId,
        const QTransform &parentContentToWorld,
        QTransform *result) const;
    const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId) const;
    const NodeModel *findParentNodeById(const NodeModel &node, const QString &nodeId) const;
    bool dragPreviewPositionForNode(const QString &nodeId, QPointF *position) const;
    QPolygonF nodeScreenPolygon(const NodeModel &node, const QTransform &contentToWorld) const;
    QRectF nodeScreenBounds(const NodeModel &node, const QPolygonF &polygon, const QTransform &contentToWorld) const;
    QString resourcePathForNode(const NodeModel &node) const;
    QString textForNode(const NodeModel &node) const;
    QString hitTest(const QPoint &screenPosition) const;
    QRectF boxSelectionRect() const;
    QStringList nodeIdsInScreenRect(const QRectF &selectionRect) const;
    QPointF dragPreviewPosition(const QPointF &screenPosition) const;
    QPointF dragPreviewPositionForNode(const QPointF &screenPosition, const DragState::NodeState &nodeState) const;
    QPointF snappedDragPreviewPosition(const QPointF &previewPosition);
    QPointF screenToDesignPosition(const QPointF &screenPosition) const;
    QString resourcePathFromDrop(const QDropEvent &event) const;
    bool atlasFrameFromDrop(const QDropEvent &event, AtlasFrameMimePayload *payload) const;
    bool isSupportedImageResource(const QString &path) const;
    NodeModel nodeWithAnimationPreview(const NodeModel &node) const;
    bool shouldClipChildren(const NodeModel &node) const;
    QPainterPath clipPathForNode(const QPolygonF &polygon, const QRectF &bounds) const;
    ContainerPreviewState buildContainerPreviewState(
        const NodeModel &node,
        const QTransform &contentToWorld) const;
    QString runtimeLikeFontFamily(const QString &fontName, const QString &nodeType) const;
    QFont runtimeLikeFont(const NodeModel &node, double pointSize) const;
    bool hasAncestorType(const QString &nodeId, const QString &ancestorType) const;
    int pageViewPreviewChildIndex(const NodeModel &node) const;

    DocumentModule *document_module_ = nullptr;
    QString resource_root_path_;
    double zoom_ = 0.75;
    FitMode fit_mode_ = FitMode::Free;
    bool safe_area_preview_enabled_ = false;
    bool rulers_visible_ = false;
    bool reference_lines_visible_ = false;
    bool parent_links_visible_ = false;
    bool node_labels_visible_ = false;
    QPointF pan_;
    bool panning_ = false;
    QPointF last_mouse_position_;
    DragState drag_;
    BoxSelectionState box_selection_;
    QVector<QLineF> snap_lines_;
    QHash<QString, QJsonObject> animation_preview_overrides_;
    mutable QHash<QString, QString> loaded_font_family_cache_;
    mutable QHash<QString, QString> runtime_like_default_font_family_cache_;
    QString animation_preview_label_;
    std::function<void(const QString &nodeId, bool toggleSelection)> select_node_handler_;
    std::function<void(const QStringList &nodeIds, const QString &primaryNodeId)> select_nodes_handler_;
    std::function<void()> clear_selection_handler_;
    std::function<void(const QString &nodeId, double x, double y)> move_node_handler_;
    std::function<void(const QVector<QString> &nodeIds, const QVector<QPointF> &positions)> move_nodes_handler_;
    std::function<void(const QString &nodeId, const QPointF &position)> duplicate_node_handler_;
    std::function<void(const QString &resourcePath, double x, double y)> create_sprite_from_resource_handler_;
    std::function<void(const QString &nodeId, const QString &resourcePath)> replace_resource_handler_;
    std::function<void(const QString &nodeId, const QString &atlasPath, const QString &frameName)>
        replace_atlas_frame_handler_;
};
