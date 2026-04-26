#include "CocosUIJsonLoader.h"

#include "cocos2d.h"
#include "ui/CocosGUI.h"

#include "json/document.h"

#include <algorithm>
#include <string>

namespace cocoseditor
{
namespace
{
using JsonValue = rapidjson::Value;

constexpr int kSupportedFormatVersion = 1;

void logError(
    const std::string &file,
    const std::string &nodeName,
    const std::string &type,
    const std::string &field,
    const std::string &value,
    const std::string &message)
{
    CCLOG(
        "[UIJsonLoader][Error] file=%s node=%s type=%s field=%s value=%s message=%s",
        file.c_str(),
        nodeName.c_str(),
        type.c_str(),
        field.c_str(),
        value.c_str(),
        message.c_str());
}

std::string stringValue(const JsonValue &object, const char *field, const std::string &fallback = {})
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsString()) {
        return fallback;
    }

    return object[field].GetString();
}

int intValue(const JsonValue &object, const char *field, int fallback)
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsNumber()) {
        return fallback;
    }

    return object[field].GetInt();
}

float floatValue(const JsonValue &object, const char *field, float fallback)
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsNumber()) {
        return fallback;
    }

    return object[field].GetFloat();
}

bool boolValue(const JsonValue &object, const char *field, bool fallback)
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsBool()) {
        return fallback;
    }

    return object[field].GetBool();
}

const JsonValue *objectValue(const JsonValue &object, const char *field)
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsObject()) {
        return nullptr;
    }

    return &object[field];
}

cocos2d::Color3B colorValue(const JsonValue &object, const char *field, const cocos2d::Color3B &fallback)
{
    const JsonValue *color = objectValue(object, field);
    if (color == nullptr) {
        return fallback;
    }

    return cocos2d::Color3B(
        static_cast<unsigned char>(std::clamp(intValue(*color, "r", fallback.r), 0, 255)),
        static_cast<unsigned char>(std::clamp(intValue(*color, "g", fallback.g), 0, 255)),
        static_cast<unsigned char>(std::clamp(intValue(*color, "b", fallback.b), 0, 255)));
}

cocos2d::Rect rectValue(const JsonValue &object, const char *field)
{
    const JsonValue *rect = objectValue(object, field);
    if (rect == nullptr) {
        return cocos2d::Rect::ZERO;
    }

    return cocos2d::Rect(
        floatValue(*rect, "left", 0.0F),
        floatValue(*rect, "top", 0.0F),
        floatValue(*rect, "right", 0.0F),
        floatValue(*rect, "bottom", 0.0F));
}

bool resourceExists(const std::string &resource)
{
    return resource.empty() || cocos2d::FileUtils::getInstance()->isFileExist(resource);
}

void logMissingResource(
    const std::string &file,
    const std::string &nodeName,
    const std::string &type,
    const std::string &field,
    const std::string &resource)
{
    if (!resourceExists(resource)) {
        logError(file, nodeName, type, field, resource, "resource not found");
    }
}

cocos2d::ui::Layout::Type layoutTypeValue(const std::string &layoutType)
{
    if (layoutType == "horizontal") {
        return cocos2d::ui::Layout::Type::HORIZONTAL;
    }
    if (layoutType == "vertical") {
        return cocos2d::ui::Layout::Type::VERTICAL;
    }

    return cocos2d::ui::Layout::Type::ABSOLUTE;
}

cocos2d::TextHAlignment horizontalAlignmentValue(const std::string &value)
{
    if (value == "left") {
        return cocos2d::TextHAlignment::LEFT;
    }
    if (value == "right") {
        return cocos2d::TextHAlignment::RIGHT;
    }

    return cocos2d::TextHAlignment::CENTER;
}

cocos2d::TextVAlignment verticalAlignmentValue(const std::string &value)
{
    if (value == "top") {
        return cocos2d::TextVAlignment::TOP;
    }
    if (value == "bottom") {
        return cocos2d::TextVAlignment::BOTTOM;
    }

    return cocos2d::TextVAlignment::CENTER;
}

cocos2d::Node *createNodeForType(const JsonValue &nodeObject, const std::string &file)
{
    const std::string type = stringValue(nodeObject, "type", "Node");
    const std::string name = stringValue(nodeObject, "name", "");

    if (type == "Node") {
        return cocos2d::Node::create();
    }

    if (type == "Sprite") {
        const std::string resource = stringValue(nodeObject, "resource", "");
        logMissingResource(file, name, type, "resource", resource);
        cocos2d::Sprite *sprite = resource.empty() ? cocos2d::Sprite::create() : cocos2d::Sprite::create(resource);
        if (sprite == nullptr) {
            sprite = cocos2d::Sprite::create();
        }
        sprite->setColor(colorValue(nodeObject, "color", cocos2d::Color3B::WHITE));
        sprite->setFlippedX(boolValue(nodeObject, "flipX", false));
        sprite->setFlippedY(boolValue(nodeObject, "flipY", false));
        return sprite;
    }

    if (type == "ImageView") {
        const std::string resource = stringValue(nodeObject, "resource", "");
        logMissingResource(file, name, type, "resource", resource);
        auto *imageView = cocos2d::ui::ImageView::create(resource);
        imageView->setScale9Enabled(boolValue(nodeObject, "scale9Enabled", false));
        if (boolValue(nodeObject, "scale9Enabled", false)) {
            imageView->setCapInsets(rectValue(nodeObject, "capInsets"));
        }
        imageView->setColor(colorValue(nodeObject, "color", cocos2d::Color3B::WHITE));
        return imageView;
    }

    if (type == "Button") {
        const std::string normalResource = stringValue(nodeObject, "normalResource", "");
        const std::string pressedResource = stringValue(nodeObject, "pressedResource", normalResource);
        const std::string disabledResource = stringValue(nodeObject, "disabledResource", normalResource);
        logMissingResource(file, name, type, "normalResource", normalResource);
        logMissingResource(file, name, type, "pressedResource", pressedResource);
        logMissingResource(file, name, type, "disabledResource", disabledResource);
        auto *button = cocos2d::ui::Button::create(normalResource, pressedResource, disabledResource);
        button->setScale9Enabled(boolValue(nodeObject, "scale9Enabled", false));
        if (boolValue(nodeObject, "scale9Enabled", false)) {
            button->setCapInsets(rectValue(nodeObject, "capInsets"));
        }

        const std::string titleText = stringValue(nodeObject, "titleText", "");
        button->setTitleText(titleText);
        if (!titleText.empty()) {
            const std::string titleFontName = stringValue(nodeObject, "titleFontName", "");
            if (!titleFontName.empty()) {
                logMissingResource(file, name, type, "titleFontName", titleFontName);
                button->setTitleFontName(titleFontName);
            }
            button->setTitleFontSize(floatValue(nodeObject, "titleFontSize", 24.0F));
            button->setTitleColor(cocos2d::Color3B(colorValue(nodeObject, "titleColor", cocos2d::Color3B::WHITE)));
        }
        return button;
    }

    if (type == "Label") {
        const std::string text = stringValue(nodeObject, "text", "");
        const std::string fontName = stringValue(nodeObject, "fontName", "");
        if (!fontName.empty()) {
            logMissingResource(file, name, type, "fontName", fontName);
        }
        auto *label = cocos2d::ui::Text::create(text, fontName, floatValue(nodeObject, "fontSize", 24.0F));
        label->setTextHorizontalAlignment(horizontalAlignmentValue(stringValue(nodeObject, "horizontalAlign", "center")));
        label->setTextVerticalAlignment(verticalAlignmentValue(stringValue(nodeObject, "verticalAlign", "center")));
        label->setColor(colorValue(nodeObject, "color", cocos2d::Color3B::WHITE));
        return label;
    }

    if (type == "Layout") {
        auto *layout = cocos2d::ui::Layout::create();
        layout->setClippingEnabled(boolValue(nodeObject, "clippingEnabled", false));
        layout->setLayoutType(layoutTypeValue(stringValue(nodeObject, "layoutType", "absolute")));
        const std::string backgroundResource = stringValue(nodeObject, "backgroundResource", "");
        if (!backgroundResource.empty()) {
            logMissingResource(file, name, type, "backgroundResource", backgroundResource);
            layout->setBackGroundImage(backgroundResource);
            layout->setBackGroundImageScale9Enabled(boolValue(nodeObject, "backgroundScale9Enabled", false));
            if (boolValue(nodeObject, "backgroundScale9Enabled", false)) {
                layout->setBackGroundImageCapInsets(rectValue(nodeObject, "backgroundCapInsets"));
            }
        }
        return layout;
    }

    logError(file, name, type, "type", type, "unknown control type, using placeholder Node");
    return cocos2d::Node::create();
}

void applyCommonProperties(cocos2d::Node *node, const JsonValue &nodeObject)
{
    const std::string name = stringValue(nodeObject, "name", "");
    node->setName(name);
    node->setTag(intValue(nodeObject, "tag", 0));
    node->setVisible(boolValue(nodeObject, "visible", true));
    node->setOpacity(static_cast<unsigned char>(std::clamp(intValue(nodeObject, "opacity", 255), 0, 255)));

    const JsonValue *anchor = objectValue(nodeObject, "anchor");
    if (anchor != nullptr) {
        node->setAnchorPoint(cocos2d::Vec2(floatValue(*anchor, "x", 0.5F), floatValue(*anchor, "y", 0.5F)));
    }

    const JsonValue *size = objectValue(nodeObject, "size");
    if (size != nullptr) {
        node->setContentSize(cocos2d::Size(floatValue(*size, "width", 0.0F), floatValue(*size, "height", 0.0F)));
    }

    const JsonValue *transform = objectValue(nodeObject, "transform");
    if (transform != nullptr) {
        node->setPosition(floatValue(*transform, "x", 0.0F), floatValue(*transform, "y", 0.0F));
        node->setScaleX(floatValue(*transform, "scaleX", 1.0F));
        node->setScaleY(floatValue(*transform, "scaleY", 1.0F));
        node->setRotation(floatValue(*transform, "rotation", 0.0F));
    }
}

cocos2d::Node *buildNodeTree(const JsonValue &nodeObject, const std::string &file)
{
    if (!nodeObject.IsObject()) {
        logError(file, "", "", "node", "", "node is not an object");
        return nullptr;
    }

    cocos2d::Node *node = createNodeForType(nodeObject, file);
    if (node == nullptr) {
        return nullptr;
    }

    applyCommonProperties(node, nodeObject);

    if (!nodeObject.HasMember("children")) {
        return node;
    }

    if (!nodeObject["children"].IsArray()) {
        logError(
            file,
            stringValue(nodeObject, "name", ""),
            stringValue(nodeObject, "type", ""),
            "children",
            "",
            "children is not an array");
        return node;
    }

    for (const JsonValue &childObject : nodeObject["children"].GetArray()) {
        cocos2d::Node *child = buildNodeTree(childObject, file);
        if (child == nullptr) {
            continue;
        }
        node->addChild(child, intValue(childObject, "zOrder", 0));
    }

    return node;
}
}

cocos2d::Node *loadFromJson(const std::string &path)
{
    const std::string jsonText = cocos2d::FileUtils::getInstance()->getStringFromFile(path);
    if (jsonText.empty()) {
        logError(path, "", "", "file", path, "file is empty or cannot be read");
        return nullptr;
    }

    rapidjson::Document document;
    document.Parse(jsonText.c_str());
    if (document.HasParseError() || !document.IsObject()) {
        logError(path, "", "", "json", "", "JSON parse failed");
        return nullptr;
    }

    if (!document.HasMember("formatVersion") || !document["formatVersion"].IsInt()) {
        logError(path, "", "", "formatVersion", "", "missing or invalid formatVersion");
        return nullptr;
    }

    if (document["formatVersion"].GetInt() != kSupportedFormatVersion) {
        logError(path, "", "", "formatVersion", std::to_string(document["formatVersion"].GetInt()), "unsupported formatVersion");
        return nullptr;
    }

    if (!document.HasMember("designResolution") || !document["designResolution"].IsObject()) {
        logError(path, "", "", "designResolution", "", "missing or invalid designResolution");
        return nullptr;
    }

    if (!document.HasMember("rootNode") || !document["rootNode"].IsObject()) {
        logError(path, "", "", "rootNode", "", "missing or invalid rootNode");
        return nullptr;
    }

    return buildNodeTree(document["rootNode"], path);
}
}

cocos2d::Node *loadFromJson(const std::string &path)
{
    return cocoseditor::loadFromJson(path);
}
