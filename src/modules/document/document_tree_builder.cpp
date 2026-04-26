#include "modules/document/document_tree_builder.h"

#include <QJsonArray>

namespace
{
NodeModel buildNode(const QJsonObject &object, const QString &nodeId)
{
    NodeModel model;
    model.nodeId = nodeId;
    model.type = object.value("type").toString("Node");
    model.name = object.value("name").toString(model.type);
    model.id = object.value("id").toString();
    model.tag = object.value("tag").toInt(0);
    const QJsonObject transform = object.value("transform").toObject();
    model.x = transform.value("x").toDouble(0.0);
    model.y = transform.value("y").toDouble(0.0);
    model.scaleX = transform.value("scaleX").toDouble(1.0);
    model.scaleY = transform.value("scaleY").toDouble(1.0);
    model.rotation = transform.value("rotation").toDouble(0.0);
    const QJsonObject size = object.value("size").toObject();
    model.width = size.value("width").toDouble(0.0);
    model.height = size.value("height").toDouble(0.0);
    const QJsonObject anchor = object.value("anchor").toObject();
    model.anchorX = anchor.value("x").toDouble(0.5);
    model.anchorY = anchor.value("y").toDouble(0.5);
    model.visible = object.value("visible").toBool(true);
    model.locked = object.value("locked").toBool(false);
    model.opacity = object.value("opacity").toInt(255);
    model.zOrder = object.value("zOrder").toInt(0);
    model.rawObject = object;

    const QJsonArray children = object.value("children").toArray();
    model.children.reserve(children.size());
    for (int index = 0; index < children.size(); ++index) {
        if (!children.at(index).isObject()) {
            continue;
        }

        model.children.push_back(buildNode(children.at(index).toObject(), QString("%1/%2").arg(nodeId).arg(index)));
    }

    return model;
}
}

NodeModel DocumentTreeBuilder::buildTree(const QJsonObject &rootNodeObject)
{
    return buildNode(rootNodeObject, "root");
}
