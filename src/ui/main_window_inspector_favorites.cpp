#include "ui/main_window.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
#include <QSettings>
#include <QStringList>

#include <functional>

#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

namespace {

QString favoritePropertyValue(const NodeModel *selectedNode, const QString &propertyName)
{
    const QString normalized = propertyName.trimmed().toLower();
    if (normalized == "name") {
        return selectedNode->name;
    }
    if (normalized == "type") {
        return selectedNode->type;
    }
    if (normalized == "id" || normalized == "business id") {
        return selectedNode->id;
    }
    if (normalized == "tag") {
        return QString::number(selectedNode->tag);
    }
    if (normalized == "zorder" || normalized == "z order") {
        return QString::number(selectedNode->zOrder);
    }
    if (normalized == "x") {
        return QString::number(selectedNode->x);
    }
    if (normalized == "y") {
        return QString::number(selectedNode->y);
    }
    if (normalized == "width") {
        return QString::number(selectedNode->width);
    }
    if (normalized == "height") {
        return QString::number(selectedNode->height);
    }
    if (normalized == "opacity") {
        return QString::number(selectedNode->opacity);
    }
    if (normalized == "cascade opacity" || normalized == "cascadeopacity" ||
        normalized == "cascade opacity enabled" || normalized == "cascadeopacityenabled") {
        return selectedNode->cascadeOpacityEnabled ? QStringLiteral("true") : QStringLiteral("false");
    }

    if (selectedNode->rawObject.contains(propertyName)) {
        const QJsonValue value = selectedNode->rawObject.value(propertyName);
        if (value.isString()) {
            return value.toString();
        }
        if (value.isDouble()) {
            return QString::number(value.toDouble());
        }
        if (value.isBool()) {
            return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
        }
        if (value.isObject()) {
            return QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
        }
    }

    return QStringLiteral("-");
}

} // namespace

void MainWindow::appendInspectorFavoriteRows(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow)
{
    const QStringList favoriteProperties = QSettings()
                                               .value(
                                                   "inspector/favoriteProperties",
                                                   QStringList{"Name", "X", "Y", "Width", "Height"})
                                               .toStringList();
    if (favoriteProperties.isEmpty()) {
        return;
    }

    auto *favoritesLabel = new QLabel(tr("Configured in File > Favorite Properties"), inspector_panel_->contentWidget());
    favoritesLabel->setWordWrap(true);
    addInspectorRow(tr("Favorites"), favoritesLabel);

    for (const QString &propertyName : favoriteProperties) {
        addInspectorRow(
            tr("Favorite %1").arg(propertyName),
            new QLabel(favoritePropertyValue(selectedNode, propertyName), inspector_panel_->contentWidget()));
    }
}
