#include "modules/document/document_node_factory.h"

#include <QJsonArray>

namespace
{
QJsonObject createTransformObject()
{
    QJsonObject object;
    object.insert("x", 0.0);
    object.insert("y", 0.0);
    object.insert("scaleX", 1.0);
    object.insert("scaleY", 1.0);
    object.insert("rotation", 0.0);
    return object;
}

QJsonObject createSizeObject(int width = 0, int height = 0)
{
    QJsonObject object;
    object.insert("width", width);
    object.insert("height", height);
    return object;
}

QJsonObject createAnchorObject()
{
    QJsonObject object;
    object.insert("x", 0.5);
    object.insert("y", 0.5);
    return object;
}

QJsonObject createColorObject()
{
    QJsonObject object;
    object.insert("r", 255);
    object.insert("g", 255);
    object.insert("b", 255);
    return object;
}

QJsonObject createInsetsObject()
{
    QJsonObject object;
    object.insert("left", 0);
    object.insert("top", 0);
    object.insert("right", 0);
    object.insert("bottom", 0);
    return object;
}

QJsonObject createBaseNode(const QString &type, const QString &name)
{
    QJsonObject object;
    object.insert("type", type);
    object.insert("name", name);
    object.insert("id", "");
    object.insert("tag", 0);
    object.insert("transform", createTransformObject());
    object.insert("size", createSizeObject());
    object.insert("anchor", createAnchorObject());
    object.insert("visible", true);
    object.insert("locked", false);
    object.insert("opacity", 255);
    object.insert("zOrder", 0);
    object.insert("children", QJsonArray{});
    object.insert("customData", QJsonObject{});
    return object;
}
}

QStringList DocumentNodeFactory::supportedNodeTypes()
{
    return {"Node", "Sprite", "ImageView", "Button", "Label", "Layout"};
}

bool DocumentNodeFactory::isSupportedNodeType(const QString &type)
{
    return supportedNodeTypes().contains(type);
}

QJsonObject DocumentNodeFactory::createNode(const QString &type)
{
    QJsonObject object = createBaseNode(type, type);

    if (type == "Sprite") {
        object.insert("resource", "");
        object.insert("color", createColorObject());
        object.insert("flipX", false);
        object.insert("flipY", false);
    } else if (type == "ImageView") {
        object.insert("resource", "");
        object.insert("scale9Enabled", false);
        object.insert("capInsets", createInsetsObject());
        object.insert("color", createColorObject());
    } else if (type == "Button") {
        object.insert("normalResource", "");
        object.insert("pressedResource", "");
        object.insert("disabledResource", "");
        object.insert("scale9Enabled", false);
        object.insert("capInsets", createInsetsObject());
        object.insert("titleText", "");
        object.insert("titleFontName", "");
        object.insert("titleFontSize", 24);
        object.insert("titleColor", createColorObject());
    } else if (type == "Label") {
        object.insert("name", "Label");
        object.insert("text", "Label");
        object.insert("fontName", "");
        object.insert("fontSize", 24);
        object.insert("horizontalAlign", "center");
        object.insert("verticalAlign", "center");
        object.insert("color", createColorObject());
    } else if (type == "Layout") {
        object.insert("clippingEnabled", false);
        object.insert("backgroundResource", "");
        object.insert("backgroundScale9Enabled", false);
        object.insert("backgroundCapInsets", createInsetsObject());
        object.insert("layoutType", "absolute");
        object.insert("padding", createInsetsObject());
    }

    return object;
}
