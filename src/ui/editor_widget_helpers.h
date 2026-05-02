#pragma once

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QChildEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QMimeData>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QWidget>

#include <functional>
#include <utility>

#include "ui/dnd_constants.h"

namespace
{
class HierarchyTreeWidget : public QTreeWidget
{
public:
    explicit HierarchyTreeWidget(QWidget *parent = nullptr)
        : QTreeWidget(parent)
    {
    }

    void setMoveNodeHandler(std::function<void(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex)> handler)
    {
        move_node_handler_ = std::move(handler);
    }

    void setPrefabDropHandler(
        std::function<void(const QMimeData *mimeData, const QString &targetParentNodeId, int targetIndex)> handler)
    {
        prefab_drop_handler_ = std::move(handler);
    }

protected:
    void startDrag(Qt::DropActions supportedActions) override
    {
        Q_UNUSED(supportedActions);
        // Use CopyAction for all hierarchy drags. Actual node reordering is handled
        // by the command layer in dropEvent, so Qt should not clear/remove source items.
        QTreeWidget::startDrag(Qt::CopyAction);
    }

    bool isInternalHierarchyDrag(const QDropEvent *event) const
    {
        if (event == nullptr) {
            return false;
        }
        if (event->mimeData() != nullptr && event->mimeData()->hasFormat(kPrefabExportMimeType)) {
            return true;
        }
        QObject *source = event->source();
        if (source == this) {
            return true;
        }

        const auto *sourceWidget = qobject_cast<const QWidget *>(source);
        return sourceWidget != nullptr && (sourceWidget == this || isAncestorOf(sourceWidget));
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event != nullptr &&
            !isInternalHierarchyDrag(event) &&
            event->mimeData() != nullptr &&
            (event->mimeData()->hasFormat(kPrefabImportMimeType) || event->mimeData()->hasUrls())) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QTreeWidget::dragEnterEvent(event);
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (event != nullptr &&
            !isInternalHierarchyDrag(event) &&
            event->mimeData() != nullptr &&
            (event->mimeData()->hasFormat(kPrefabImportMimeType) || event->mimeData()->hasUrls())) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QTreeWidget::dragMoveEvent(event);
    }

    QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override
    {
        QMimeData *mimeData = QTreeWidget::mimeData(items);
        if (mimeData == nullptr) {
            mimeData = new QMimeData();
        }

        QString primaryNodeId;
        const QTreeWidgetItem *primaryItem = currentItem();
        if (primaryItem != nullptr) {
            primaryNodeId = primaryItem->data(0, Qt::UserRole).toString().trimmed();
        }
        if (primaryNodeId.isEmpty()) {
            for (const QTreeWidgetItem *item : items) {
                if (item == nullptr) {
                    continue;
                }
                primaryNodeId = item->data(0, Qt::UserRole).toString().trimmed();
                if (!primaryNodeId.isEmpty()) {
                    break;
                }
            }
        }

        if (!primaryNodeId.isEmpty()) {
            mimeData->setData(kPrefabExportMimeType, primaryNodeId.toUtf8());
        }
        return mimeData;
    }

    void dropEvent(QDropEvent *event) override
    {
        if (event == nullptr) {
            return;
        }
        const bool internalHierarchyDrag = isInternalHierarchyDrag(event);
        if (!internalHierarchyDrag &&
            prefab_drop_handler_ &&
            event->mimeData() != nullptr &&
            (event->mimeData()->hasFormat(kPrefabImportMimeType) || event->mimeData()->hasUrls())) {
            QTreeWidgetItem *targetItem = itemAt(event->position().toPoint());
            QString targetParentNodeId = QStringLiteral("root");
            int targetIndex = 999999999;
            const auto position = dropIndicatorPosition();
            if (targetItem != nullptr && position == QAbstractItemView::OnItem) {
                targetParentNodeId = targetItem->data(0, Qt::UserRole).toString();
                targetIndex = targetItem->childCount();
            } else if (targetItem != nullptr) {
                QTreeWidgetItem *parentItem = targetItem->parent();
                targetParentNodeId =
                    parentItem != nullptr ? parentItem->data(0, Qt::UserRole).toString() : QStringLiteral("root");
                targetIndex = parentItem != nullptr ? parentItem->indexOfChild(targetItem) : indexOfTopLevelItem(targetItem);
                if (position == QAbstractItemView::BelowItem) {
                    ++targetIndex;
                }
            }

            prefab_drop_handler_(event->mimeData(), targetParentNodeId, targetIndex);
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        if (!internalHierarchyDrag) {
            event->ignore();
            return;
        }

        if (!move_node_handler_) {
            event->ignore();
            return;
        }

        QString sourceNodeId;
        if (event->mimeData() != nullptr && event->mimeData()->hasFormat(kPrefabExportMimeType)) {
            sourceNodeId = QString::fromUtf8(event->mimeData()->data(kPrefabExportMimeType)).trimmed();
        }
        if (sourceNodeId.isEmpty()) {
            const QList<QTreeWidgetItem *> selected = selectedItems();
            if (selected.size() == 1 && selected.value(0) != nullptr) {
                sourceNodeId = selected.value(0)->data(0, Qt::UserRole).toString().trimmed();
            }
        }
        if (sourceNodeId.isEmpty()) {
            event->ignore();
            return;
        }

        QTreeWidgetItem *targetItem = itemAt(event->position().toPoint());
        if (targetItem == nullptr) {
            QTimer::singleShot(0, this, [this, sourceNodeId]() {
                move_node_handler_(sourceNodeId, "root", 999999999);
            });
            event->setDropAction(Qt::CopyAction);
            event->accept();
            return;
        }

        QString targetParentNodeId;
        int targetIndex = 999999999;
        const auto position = dropIndicatorPosition();
        if (position == QAbstractItemView::OnItem) {
            targetParentNodeId = targetItem->data(0, Qt::UserRole).toString();
            targetIndex = targetItem->childCount();
        } else {
            QTreeWidgetItem *parentItem = targetItem->parent();
            targetParentNodeId =
                parentItem != nullptr ? parentItem->data(0, Qt::UserRole).toString() : QStringLiteral("root");
            targetIndex = parentItem != nullptr ? parentItem->indexOfChild(targetItem) : indexOfTopLevelItem(targetItem);
            if (position == QAbstractItemView::BelowItem) {
                ++targetIndex;
            }
        }

        QTimer::singleShot(0, this, [this, sourceNodeId, targetParentNodeId, targetIndex]() {
            move_node_handler_(sourceNodeId, targetParentNodeId, targetIndex);
        });
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }

private:
    std::function<void(const QString &sourceNodeId, const QString &targetParentNodeId, int targetIndex)> move_node_handler_;
    std::function<void(const QMimeData *mimeData, const QString &targetParentNodeId, int targetIndex)>
        prefab_drop_handler_;
};

class InspectorSpinWheelGuard : public QObject
{
public:
    using QObject::QObject;

    void attach(QObject *root)
    {
        if (root == nullptr || tracked_objects_.contains(root)) {
            return;
        }

        tracked_objects_.insert(root);
        root->installEventFilter(this);
        if (auto *spin = qobject_cast<QAbstractSpinBox *>(root)) {
            spin->setFocusPolicy(Qt::StrongFocus);
        }

        for (QObject *child : root->children()) {
            attach(child);
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event != nullptr && event->type() == QEvent::ChildAdded) {
            auto *childEvent = static_cast<QChildEvent *>(event);
            attach(childEvent->child());
        }

        if (event != nullptr && event->type() == QEvent::Wheel) {
            QAbstractSpinBox *spin = spinBoxForObject(watched);
            if (spin != nullptr && !isSpinBoxFocusActive(spin)) {
                event->ignore();
                return true;
            }
        }

        return QObject::eventFilter(watched, event);
    }

private:
    static QAbstractSpinBox *spinBoxForObject(QObject *object)
    {
        QObject *cursor = object;
        while (cursor != nullptr) {
            if (auto *spin = qobject_cast<QAbstractSpinBox *>(cursor)) {
                return spin;
            }
            cursor = cursor->parent();
        }
        return nullptr;
    }

    static bool isSpinBoxFocusActive(const QAbstractSpinBox *spin)
    {
        if (spin == nullptr) {
            return false;
        }

        QWidget *focusWidget = QApplication::focusWidget();
        return focusWidget != nullptr &&
               (focusWidget == spin || spin->isAncestorOf(focusWidget));
    }

    QSet<QObject *> tracked_objects_;
};
}
