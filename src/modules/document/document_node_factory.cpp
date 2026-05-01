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
    object.insert("cascadeOpacityEnabled", false);
    object.insert("zOrder", 0);
    object.insert("children", QJsonArray{});
    object.insert("customData", QJsonObject{});
    return object;
}
}

QStringList DocumentNodeFactory::supportedNodeTypes()
{
    return {
        "Node",
        "Sprite",
        "ImageView",
        "Button",
        "Label",
        "Layout",
        "ScrollView",
        "ListView",
        "PageView",
        "LoadingBar",
        "Slider",
        "CheckBox",
        "TextField",
        "RichText",
        "ParticleSystem"};
}

bool DocumentNodeFactory::isSupportedNodeType(const QString &type)
{
    if (supportedNodeTypes().contains(type)) {
        return true;
    }

    return type.startsWith("Custom:") && type.size() > QStringLiteral("Custom:").size();
}

QJsonObject DocumentNodeFactory::createNode(const QString &type)
{
    if (type.startsWith("Custom:")) {
        const QString customType = type.mid(QStringLiteral("Custom:").size()).trimmed();
        QJsonObject object = createBaseNode(customType, customType);
        QJsonObject customData;
        customData.insert("customControl", true);
        customData.insert("registeredType", customType);
        object.insert("customData", customData);
        return object;
    }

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
    } else if (type == "ScrollView") {
        object.insert("size", createSizeObject(300, 300));
        object.insert("innerSize", createSizeObject(300, 600));
        object.insert("direction", "vertical");
        object.insert("bounceEnabled", false);
        object.insert("scrollBarEnabled", true);
        object.insert("clippingEnabled", true);
        object.insert("backgroundResource", "");
    } else if (type == "ListView") {
        object.insert("size", createSizeObject(300, 300));
        object.insert("direction", "vertical");
        object.insert("gravity", "center");
        object.insert("itemMargin", 0);
        object.insert("bounceEnabled", false);
        object.insert("scrollBarEnabled", true);
        object.insert("clippingEnabled", true);
    } else if (type == "PageView") {
        object.insert("size", createSizeObject(300, 300));
        object.insert("direction", "horizontal");
        object.insert("pageIndex", 0);
        object.insert("bounceEnabled", false);
        object.insert("indicatorEnabled", false);
    } else if (type == "LoadingBar") {
        object.insert("size", createSizeObject(200, 24));
        object.insert("resource", "");
        object.insert("percent", 100);
        object.insert("direction", "leftToRight");
        object.insert("scale9Enabled", false);
        object.insert("capInsets", createInsetsObject());
        object.insert("color", createColorObject());
    } else if (type == "Slider") {
        object.insert("size", createSizeObject(240, 32));
        object.insert("barResource", "");
        object.insert("progressResource", "");
        object.insert("thumbResource", "");
        object.insert("percent", 50);
        object.insert("scale9Enabled", false);
        object.insert("capInsets", createInsetsObject());
    } else if (type == "CheckBox") {
        object.insert("size", createSizeObject(32, 32));
        object.insert("backgroundResource", "");
        object.insert("backgroundSelectedResource", "");
        object.insert("crossResource", "");
        object.insert("backgroundDisabledResource", "");
        object.insert("crossDisabledResource", "");
        object.insert("selected", false);
    } else if (type == "TextField") {
        object.insert("size", createSizeObject(240, 40));
        object.insert("text", "");
        object.insert("placeholder", "Input");
        object.insert("fontName", "");
        object.insert("fontSize", 24);
        object.insert("color", createColorObject());
        object.insert("maxLengthEnabled", false);
        object.insert("maxLength", 0);
        object.insert("passwordEnabled", false);
    } else if (type == "RichText") {
        object.insert("size", createSizeObject(300, 80));
        object.insert("text", "RichText");
        object.insert("fontName", "");
        object.insert("fontSize", 24);
        object.insert("color", createColorObject());
    } else if (type == "ParticleSystem") {
        object.insert("size", createSizeObject(120, 120));
        object.insert("plistResource", "");
        object.insert("textureResource", "");
        object.insert("autoRemoveOnFinish", false);
    }

    return object;
}
