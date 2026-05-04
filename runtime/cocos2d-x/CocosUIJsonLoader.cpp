#include "CocosUIJsonLoader.h"

#include "cocos2d.h"
#include "ui/CocosGUI.h"

#include "rapidjson/document.h"

#include <algorithm>
#include <string>

namespace cocoseditor
{
namespace
{
using JsonValue = rapidjson::Value;

constexpr int kSupportedFormatVersion = 1;

enum class RootAssetType
{
    SceneOrUi,
    Prefab,
};

struct ParsedRootDocument
{
    rapidjson::Document document;
    RootAssetType assetType = RootAssetType::SceneOrUi;
};

template <typename T>
T clampValue(T value, T minValue, T maxValue)
{
    return std::min(std::max(value, minValue), maxValue);
}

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

void logInfo(
    const std::string &file,
    const std::string &nodeName,
    const std::string &type,
    const std::string &field,
    const std::string &value,
    const std::string &message)
{
    CCLOG(
        "[UIJsonLoader][Info] file=%s node=%s type=%s field=%s value=%s message=%s",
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
        static_cast<unsigned char>(clampValue(intValue(*color, "r", fallback.r), 0, 255)),
        static_cast<unsigned char>(clampValue(intValue(*color, "g", fallback.g), 0, 255)),
        static_cast<unsigned char>(clampValue(intValue(*color, "b", fallback.b), 0, 255)));
}

struct EdgeInsets
{
    float left = 0.0F;
    float top = 0.0F;
    float right = 0.0F;
    float bottom = 0.0F;
    bool exists = false;
};

EdgeInsets edgeInsetsValue(const JsonValue &object, const char *field)
{
    const JsonValue *insets = objectValue(object, field);
    if (insets == nullptr) {
        return EdgeInsets{};
    }

    EdgeInsets result;
    result.left = std::max(0.0F, floatValue(*insets, "left", 0.0F));
    result.top = std::max(0.0F, floatValue(*insets, "top", 0.0F));
    result.right = std::max(0.0F, floatValue(*insets, "right", 0.0F));
    result.bottom = std::max(0.0F, floatValue(*insets, "bottom", 0.0F));
    result.exists = true;
    return result;
}

cocos2d::Rect capInsetsRectFromEdges(const EdgeInsets &insets, const cocos2d::Size &textureSize)
{
    if (!insets.exists) {
        return cocos2d::Rect::ZERO;
    }

    // Preserve cocos2d-x default behavior for all-zero capInsets:
    // Scale9Sprite::setCapInsets(Rect::ZERO) falls back to 1/3 slicing.
    if (insets.left == 0.0F && insets.top == 0.0F && insets.right == 0.0F && insets.bottom == 0.0F) {
        return cocos2d::Rect::ZERO;
    }

    if (textureSize.width <= 0.0F || textureSize.height <= 0.0F) {
        return cocos2d::Rect(insets.left, insets.top, insets.right, insets.bottom);
    }

    float left = std::min(insets.left, textureSize.width);
    float right = std::min(insets.right, textureSize.width - left);
    float top = std::min(insets.top, textureSize.height);
    float bottom = std::min(insets.bottom, textureSize.height - top);
    float centerWidth = textureSize.width - left - right;
    float centerHeight = textureSize.height - top - bottom;

    // Keep a minimally valid center rect if authored insets are too aggressive.
    if (centerWidth <= 0.0F) {
        centerWidth = 1.0F;
        if (left >= textureSize.width) {
            left = std::max(0.0F, textureSize.width - 1.0F);
        }
    }
    if (centerHeight <= 0.0F) {
        centerHeight = 1.0F;
        if (bottom >= textureSize.height) {
            bottom = std::max(0.0F, textureSize.height - 1.0F);
        }
    }

    // cocos2d::Rect origin is bottom-left; 'top' is consumed in center height calculation.
    return cocos2d::Rect(left, bottom, centerWidth, centerHeight);
}

cocos2d::Size sizeValue(const JsonValue &object, const char *field, const cocos2d::Size &fallback)
{
    const JsonValue *size = objectValue(object, field);
    if (size == nullptr) {
        return fallback;
    }

    return cocos2d::Size(
        floatValue(*size, "width", fallback.width),
        floatValue(*size, "height", fallback.height));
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

struct TextureReference
{
    std::string resource;
    cocos2d::ui::Widget::TextureResType resourceType = cocos2d::ui::Widget::TextureResType::LOCAL;
    bool valid = false;
};

std::string atlasFieldNameFor(const std::string &resourceFieldName)
{
    return resourceFieldName + "Atlas";
}

std::string frameFieldNameFor(const std::string &resourceFieldName)
{
    return resourceFieldName + "Frame";
}

TextureReference resolveTextureReference(
    const JsonValue &nodeObject,
    const std::string &resourceFieldName,
    const std::string &defaultResourceValue,
    const std::string &file,
    const std::string &nodeName,
    const std::string &type)
{
    TextureReference resolved;

    const std::string atlasField = atlasFieldNameFor(resourceFieldName);
    const std::string frameField = frameFieldNameFor(resourceFieldName);
    const std::string atlasResource = stringValue(nodeObject, atlasField.c_str(), "");
    const std::string frameName = stringValue(nodeObject, frameField.c_str(), "");
    if (!atlasResource.empty() && !frameName.empty()) {
        logMissingResource(file, nodeName, type, atlasField, atlasResource);
        if (resourceExists(atlasResource)) {
            cocos2d::SpriteFrameCache::getInstance()->addSpriteFramesWithFile(atlasResource);
            auto *spriteFrame = cocos2d::SpriteFrameCache::getInstance()->getSpriteFrameByName(frameName);
            if (spriteFrame != nullptr) {
                resolved.resource = frameName;
                resolved.resourceType = cocos2d::ui::Widget::TextureResType::PLIST;
                resolved.valid = true;
                return resolved;
            }

            logError(file, nodeName, type, frameField, frameName, "atlas frame not found");
        }
    }

    const std::string directResource = stringValue(nodeObject, resourceFieldName.c_str(), defaultResourceValue);
    if (!directResource.empty()) {
        logMissingResource(file, nodeName, type, resourceFieldName, directResource);
        resolved.resource = directResource;
        resolved.resourceType = cocos2d::ui::Widget::TextureResType::LOCAL;
        resolved.valid = true;
    }
    return resolved;
}

void diagnoseParticlePlistTexture(
    const std::string &file,
    const std::string &nodeName,
    const std::string &type,
    const std::string &plistResource,
    const std::string &resolvedPlistResource)
{
    if (resolvedPlistResource.empty()) {
        logError(
            file,
            nodeName,
            type,
            "plistResource",
            plistResource,
            "plist path could not be resolved for textureFileName diagnosis");
        return;
    }

    const cocos2d::ValueMap plistDictionary =
        cocos2d::FileUtils::getInstance()->getValueMapFromFile(resolvedPlistResource);
    if (plistDictionary.empty()) {
        logError(
            file,
            nodeName,
            type,
            "plistResource",
            plistResource,
            "plist dictionary is empty, cannot inspect textureFileName");
        return;
    }

    const auto textureFileNameIt = plistDictionary.find("textureFileName");
    if (textureFileNameIt == plistDictionary.end() ||
        textureFileNameIt->second.getType() != cocos2d::Value::Type::STRING) {
        logError(
            file,
            nodeName,
            type,
            "textureFileName",
            "",
            "plist has no valid textureFileName");
        return;
    }

    const std::string textureFileName = textureFileNameIt->second.asString();
    if (textureFileName.empty()) {
        logError(
            file,
            nodeName,
            type,
            "textureFileName",
            "",
            "plist textureFileName is empty");
        return;
    }

    const std::string resolvedTexturePath =
        cocos2d::FileUtils::getInstance()->fullPathFromRelativeFile(textureFileName, resolvedPlistResource);
    if (resolvedTexturePath.empty() || !cocos2d::FileUtils::getInstance()->isFileExist(resolvedTexturePath)) {
        logError(
            file,
            nodeName,
            type,
            "textureFileName",
            textureFileName,
            "plist textureFileName could not be resolved relative to plist file");
        return;
    }

    logInfo(
        file,
        nodeName,
        type,
        "textureFileName",
        textureFileName,
        "plist textureFileName resolved, but runtime particle texture is still missing");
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

cocos2d::ui::ScrollView::Direction scrollDirectionValue(const std::string &direction)
{
    if (direction == "horizontal") {
        return cocos2d::ui::ScrollView::Direction::HORIZONTAL;
    }
    if (direction == "both") {
        return cocos2d::ui::ScrollView::Direction::BOTH;
    }

    return cocos2d::ui::ScrollView::Direction::VERTICAL;
}

cocos2d::ui::ListView::Gravity listGravityValue(const std::string &gravity, const std::string &direction)
{
    if (direction == "horizontal") {
        if (gravity == "left") {
            return cocos2d::ui::ListView::Gravity::LEFT;
        }
        if (gravity == "right") {
            return cocos2d::ui::ListView::Gravity::RIGHT;
        }
        return cocos2d::ui::ListView::Gravity::CENTER_VERTICAL;
    }

    if (gravity == "left") {
        return cocos2d::ui::ListView::Gravity::LEFT;
    }
    if (gravity == "right") {
        return cocos2d::ui::ListView::Gravity::RIGHT;
    }
    return cocos2d::ui::ListView::Gravity::CENTER_HORIZONTAL;
}

cocos2d::ui::PageView::Direction pageDirectionValue(const std::string &direction)
{
    if (direction == "vertical") {
        return cocos2d::ui::PageView::Direction::VERTICAL;
    }

    return cocos2d::ui::PageView::Direction::HORIZONTAL;
}

cocos2d::ui::LoadingBar::Direction loadingBarDirectionValue(const std::string &direction)
{
    if (direction == "rightToLeft") {
        return cocos2d::ui::LoadingBar::Direction::RIGHT;
    }

    return cocos2d::ui::LoadingBar::Direction::LEFT;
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
        const TextureReference textureRef =
            resolveTextureReference(nodeObject, "resource", "", file, name, type);
        cocos2d::Sprite *sprite = nullptr;
        if (textureRef.valid && textureRef.resourceType == cocos2d::ui::Widget::TextureResType::PLIST) {
            auto *spriteFrame = cocos2d::SpriteFrameCache::getInstance()->getSpriteFrameByName(textureRef.resource);
            if (spriteFrame != nullptr) {
                sprite = cocos2d::Sprite::createWithSpriteFrame(spriteFrame);
            }
        } else if (textureRef.valid) {
            sprite = cocos2d::Sprite::create(textureRef.resource);
        }
        if (sprite == nullptr) {
            sprite = cocos2d::Sprite::create();
        }
        sprite->setColor(colorValue(nodeObject, "color", cocos2d::Color3B::WHITE));
        sprite->setFlippedX(boolValue(nodeObject, "flipX", false));
        sprite->setFlippedY(boolValue(nodeObject, "flipY", false));
        return sprite;
    }

    if (type == "ImageView") {
        const TextureReference textureRef =
            resolveTextureReference(nodeObject, "resource", "", file, name, type);
        auto *imageView = cocos2d::ui::ImageView::create();
        if (textureRef.valid) {
            imageView->loadTexture(textureRef.resource, textureRef.resourceType);
        }
        imageView->setScale9Enabled(boolValue(nodeObject, "scale9Enabled", false));
        if (boolValue(nodeObject, "scale9Enabled", false)) {
            const EdgeInsets insets = edgeInsetsValue(nodeObject, "capInsets");
            imageView->setCapInsets(capInsetsRectFromEdges(insets, imageView->getVirtualRendererSize()));
        }
        imageView->setColor(colorValue(nodeObject, "color", cocos2d::Color3B::WHITE));
        return imageView;
    }

    if (type == "Button") {
        TextureReference normalRef = resolveTextureReference(
            nodeObject,
            "normalResource",
            "",
            file,
            name,
            type);
        TextureReference pressedRef = resolveTextureReference(
            nodeObject,
            "pressedResource",
            normalRef.resource,
            file,
            name,
            type);
        TextureReference disabledRef = resolveTextureReference(
            nodeObject,
            "disabledResource",
            normalRef.resource,
            file,
            name,
            type);
        if (!pressedRef.valid && normalRef.valid) {
            pressedRef = normalRef;
        }
        if (!disabledRef.valid && normalRef.valid) {
            disabledRef = normalRef;
        }

        auto *button = cocos2d::ui::Button::create();
        if (normalRef.valid) {
            button->loadTextureNormal(normalRef.resource, normalRef.resourceType);
        }
        if (pressedRef.valid) {
            button->loadTexturePressed(pressedRef.resource, pressedRef.resourceType);
        }
        if (disabledRef.valid) {
            button->loadTextureDisabled(disabledRef.resource, disabledRef.resourceType);
        }
        button->setScale9Enabled(boolValue(nodeObject, "scale9Enabled", false));
        if (boolValue(nodeObject, "scale9Enabled", false)) {
            const EdgeInsets insets = edgeInsetsValue(nodeObject, "capInsets");
            button->setCapInsets(capInsetsRectFromEdges(insets, button->getNormalTextureSize()));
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
        cocos2d::ui::Text *label = nullptr;
        const float fontSize = floatValue(nodeObject, "fontSize", 24.0F);
        if (fontName.empty()) {
            // On desktop preview, make empty fontName deterministic to avoid platform-specific
            // fallback differences (which can look like color mismatches).
            label = cocos2d::ui::Text::create(text, "Arial", fontSize);
        } else {
            label = cocos2d::ui::Text::create(text, fontName, fontSize);
        }
        if (label == nullptr) {
            return nullptr;
        }
        label->setTextHorizontalAlignment(horizontalAlignmentValue(stringValue(nodeObject, "horizontalAlign", "center")));
        label->setTextVerticalAlignment(verticalAlignmentValue(stringValue(nodeObject, "verticalAlign", "center")));
        const cocos2d::Color3B color = colorValue(nodeObject, "color", cocos2d::Color3B::WHITE);
        // Match cocos2d-x TextReader behavior: use JSON color as text fill color only.
        // Keep widget tint at white to avoid unexpected color multiplication on runtime.
        label->setTextColor(cocos2d::Color4B(color));
        label->setColor(cocos2d::Color3B::WHITE);
        return label;
    }

    if (type == "Layout") {
        auto *layout = cocos2d::ui::Layout::create();
        layout->setClippingEnabled(boolValue(nodeObject, "clippingEnabled", false));
        layout->setLayoutType(layoutTypeValue(stringValue(nodeObject, "layoutType", "absolute")));
        const TextureReference backgroundRef =
            resolveTextureReference(nodeObject, "backgroundResource", "", file, name, type);
        if (backgroundRef.valid) {
            layout->setBackGroundImage(backgroundRef.resource, backgroundRef.resourceType);
            layout->setBackGroundImageScale9Enabled(boolValue(nodeObject, "backgroundScale9Enabled", false));
            if (boolValue(nodeObject, "backgroundScale9Enabled", false)) {
                const EdgeInsets insets = edgeInsetsValue(nodeObject, "backgroundCapInsets");
                layout->setBackGroundImageCapInsets(
                    capInsetsRectFromEdges(insets, layout->getBackGroundImageTextureSize()));
            }
        }
        return layout;
    }

    if (type == "ScrollView") {
        auto *scrollView = cocos2d::ui::ScrollView::create();
        scrollView->setDirection(scrollDirectionValue(stringValue(nodeObject, "direction", "vertical")));
        scrollView->setInnerContainerSize(sizeValue(nodeObject, "innerSize", scrollView->getContentSize()));
        scrollView->setBounceEnabled(boolValue(nodeObject, "bounceEnabled", false));
        scrollView->setScrollBarEnabled(boolValue(nodeObject, "scrollBarEnabled", true));
        scrollView->setClippingEnabled(boolValue(nodeObject, "clippingEnabled", true));

        const TextureReference backgroundRef =
            resolveTextureReference(nodeObject, "backgroundResource", "", file, name, type);
        if (backgroundRef.valid) {
            scrollView->setBackGroundImage(backgroundRef.resource, backgroundRef.resourceType);
            const bool backgroundScale9Enabled = boolValue(nodeObject, "backgroundScale9Enabled", false);
            scrollView->setBackGroundImageScale9Enabled(backgroundScale9Enabled);
            if (backgroundScale9Enabled) {
                const EdgeInsets insets = edgeInsetsValue(nodeObject, "backgroundCapInsets");
                scrollView->setBackGroundImageCapInsets(
                    capInsetsRectFromEdges(insets, scrollView->getBackGroundImageTextureSize()));
            }
        }
        return scrollView;
    }

    if (type == "ListView") {
        auto *listView = cocos2d::ui::ListView::create();
        const std::string direction = stringValue(nodeObject, "direction", "vertical");
        listView->setDirection(scrollDirectionValue(direction));
        listView->setGravity(listGravityValue(stringValue(nodeObject, "gravity", "center"), direction));
        listView->setItemsMargin(floatValue(nodeObject, "itemMargin", 0.0F));
        listView->setBounceEnabled(boolValue(nodeObject, "bounceEnabled", false));
        listView->setScrollBarEnabled(boolValue(nodeObject, "scrollBarEnabled", true));
        listView->setClippingEnabled(boolValue(nodeObject, "clippingEnabled", true));
        return listView;
    }

    if (type == "PageView") {
        auto *pageView = cocos2d::ui::PageView::create();
        pageView->setDirection(pageDirectionValue(stringValue(nodeObject, "direction", "horizontal")));
        pageView->setBounceEnabled(boolValue(nodeObject, "bounceEnabled", false));
        pageView->setIndicatorEnabled(boolValue(nodeObject, "indicatorEnabled", false));
        return pageView;
    }

    if (type == "LoadingBar") {
        const TextureReference textureRef =
            resolveTextureReference(nodeObject, "resource", "", file, name, type);
        auto *loadingBar = cocos2d::ui::LoadingBar::create();
        if (textureRef.valid) {
            loadingBar->loadTexture(textureRef.resource, textureRef.resourceType);
        }
        loadingBar->setPercent(floatValue(nodeObject, "percent", 100.0F));
        loadingBar->setDirection(loadingBarDirectionValue(stringValue(nodeObject, "direction", "leftToRight")));
        loadingBar->setScale9Enabled(boolValue(nodeObject, "scale9Enabled", false));
        if (boolValue(nodeObject, "scale9Enabled", false)) {
            const EdgeInsets insets = edgeInsetsValue(nodeObject, "capInsets");
            loadingBar->setCapInsets(capInsetsRectFromEdges(insets, loadingBar->getVirtualRendererSize()));
        }
        loadingBar->setColor(colorValue(nodeObject, "color", cocos2d::Color3B::WHITE));
        return loadingBar;
    }

    if (type == "Slider") {
        auto *slider = cocos2d::ui::Slider::create();
        const TextureReference barRef =
            resolveTextureReference(nodeObject, "barResource", "", file, name, type);
        const TextureReference progressRef =
            resolveTextureReference(nodeObject, "progressResource", "", file, name, type);
        const TextureReference thumbRef =
            resolveTextureReference(nodeObject, "thumbResource", "", file, name, type);
        if (barRef.valid) {
            slider->loadBarTexture(barRef.resource, barRef.resourceType);
        }
        if (progressRef.valid) {
            slider->loadProgressBarTexture(progressRef.resource, progressRef.resourceType);
        }
        if (thumbRef.valid) {
            slider->loadSlidBallTextures(
                thumbRef.resource,
                thumbRef.resource,
                thumbRef.resource,
                thumbRef.resourceType);
        }
        slider->setPercent(intValue(nodeObject, "percent", 50));
        slider->setScale9Enabled(boolValue(nodeObject, "scale9Enabled", false));
        if (boolValue(nodeObject, "scale9Enabled", false)) {
            const EdgeInsets insets = edgeInsetsValue(nodeObject, "capInsets");
            slider->setCapInsets(capInsetsRectFromEdges(insets, slider->getVirtualRendererSize()));
        }
        return slider;
    }

    if (type == "CheckBox") {
        const TextureReference backgroundRef =
            resolveTextureReference(nodeObject, "backgroundResource", "", file, name, type);
        const TextureReference backgroundSelectedRef =
            resolveTextureReference(nodeObject, "backgroundSelectedResource", "", file, name, type);
        const TextureReference crossRef =
            resolveTextureReference(nodeObject, "crossResource", "", file, name, type);
        const TextureReference backgroundDisabledRef =
            resolveTextureReference(nodeObject, "backgroundDisabledResource", "", file, name, type);
        const TextureReference crossDisabledRef =
            resolveTextureReference(nodeObject, "crossDisabledResource", "", file, name, type);

        auto *checkBox = cocos2d::ui::CheckBox::create();
        if (backgroundRef.valid) {
            checkBox->loadTextureBackGround(backgroundRef.resource, backgroundRef.resourceType);
        }
        if (backgroundSelectedRef.valid) {
            checkBox->loadTextureBackGroundSelected(backgroundSelectedRef.resource, backgroundSelectedRef.resourceType);
        }
        if (crossRef.valid) {
            checkBox->loadTextureFrontCross(crossRef.resource, crossRef.resourceType);
        }
        if (backgroundDisabledRef.valid) {
            checkBox->loadTextureBackGroundDisabled(backgroundDisabledRef.resource, backgroundDisabledRef.resourceType);
        }
        if (crossDisabledRef.valid) {
            checkBox->loadTextureFrontCrossDisabled(crossDisabledRef.resource, crossDisabledRef.resourceType);
        }
        checkBox->setSelected(boolValue(nodeObject, "selected", false));
        return checkBox;
    }

    if (type == "TextField") {
        const std::string fontName = stringValue(nodeObject, "fontName", "");
        if (!fontName.empty()) {
            logMissingResource(file, name, type, "fontName", fontName);
        }
        auto *textField = cocos2d::ui::TextField::create(
            stringValue(nodeObject, "placeholder", ""),
            fontName,
            floatValue(nodeObject, "fontSize", 24.0F));
        textField->setString(stringValue(nodeObject, "text", ""));
        const cocos2d::Color3B color = colorValue(nodeObject, "color", cocos2d::Color3B::WHITE);
        textField->setTextColor(cocos2d::Color4B(color));
        textField->setMaxLengthEnabled(boolValue(nodeObject, "maxLengthEnabled", false));
        textField->setMaxLength(intValue(nodeObject, "maxLength", 0));
        textField->setPasswordEnabled(boolValue(nodeObject, "passwordEnabled", false));
        return textField;
    }

    if (type == "RichText") {
        const std::string fontName = stringValue(nodeObject, "fontName", "");
        if (!fontName.empty()) {
            logMissingResource(file, name, type, "fontName", fontName);
        }
        auto *richText = cocos2d::ui::RichText::create();
        richText->pushBackElement(cocos2d::ui::RichElementText::create(
            0,
            colorValue(nodeObject, "color", cocos2d::Color3B::WHITE),
            255,
            stringValue(nodeObject, "text", ""),
            fontName,
            floatValue(nodeObject, "fontSize", 24.0F)));
        return richText;
    }

    if (type == "ParticleSystem") {
        const std::string plistResource = stringValue(nodeObject, "plistResource", "");
        const std::string textureResource = stringValue(nodeObject, "textureResource", "");
        if (plistResource.empty()) {
            logError(file, name, type, "plistResource", "", "plistResource is empty");
        } else {
            logMissingResource(file, name, type, "plistResource", plistResource);
        }
        logMissingResource(file, name, type, "textureResource", textureResource);

        std::string resolvedPlistResource;
        if (!plistResource.empty()) {
            resolvedPlistResource = cocos2d::FileUtils::getInstance()->fullPathForFilename(plistResource);
            if (resolvedPlistResource.empty()) {
                logError(
                    file,
                    name,
                    type,
                    "plistResource",
                    plistResource,
                    "plist path could not be resolved from search paths");
            }
        }

        cocos2d::ParticleSystemQuad *particle = nullptr;
        if (plistResource.empty()) {
            particle = cocos2d::ParticleSystemQuad::create();
        } else {
            const std::string particlePlistPath =
                resolvedPlistResource.empty() ? plistResource : resolvedPlistResource;
            particle = cocos2d::ParticleSystemQuad::create(particlePlistPath);
            if (particle == nullptr) {
                logError(
                    file,
                    name,
                    type,
                    "plistResource",
                    plistResource,
                    "failed to create particle from plistResource");
            }
        }
        if (particle == nullptr) {
            particle = cocos2d::ParticleSystemQuad::create();
        }

        if (!textureResource.empty()) {
            auto *texture = cocos2d::Director::getInstance()->getTextureCache()->addImage(textureResource);
            if (texture != nullptr) {
                particle->setTexture(texture);
            } else {
                logError(
                    file,
                    name,
                    type,
                    "textureResource",
                    textureResource,
                    "failed to load override particle texture");
            }
        }

        if (!plistResource.empty() && particle->getTexture() == nullptr) {
            diagnoseParticlePlistTexture(file, name, type, plistResource, resolvedPlistResource);
        }

        particle->setAutoRemoveOnFinish(boolValue(nodeObject, "autoRemoveOnFinish", false));
        particle->resetSystem();
        return particle;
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
    node->setOpacity(static_cast<unsigned char>(clampValue(intValue(nodeObject, "opacity", 255), 0, 255)));
    node->setCascadeOpacityEnabled(boolValue(nodeObject, "cascadeOpacityEnabled", false));

    const JsonValue *anchor = objectValue(nodeObject, "anchor");
    if (anchor != nullptr) {
        node->setAnchorPoint(cocos2d::Vec2(floatValue(*anchor, "x", 0.5F), floatValue(*anchor, "y", 0.5F)));
    }

    const JsonValue *size = objectValue(nodeObject, "size");
    if (size != nullptr) {
        const cocos2d::Size targetSize(
            floatValue(*size, "width", 0.0F),
            floatValue(*size, "height", 0.0F));

        if (auto *widget = dynamic_cast<cocos2d::ui::Widget *>(node)) {
            widget->ignoreContentAdaptWithSize(false);
            widget->setContentSize(targetSize);
        } else {
            node->setContentSize(targetSize);
        }

        if (auto *text = dynamic_cast<cocos2d::ui::Text *>(node)) {
            text->setTextAreaSize(targetSize);
        } else if (auto *textField = dynamic_cast<cocos2d::ui::TextField *>(node)) {
            textField->setTextAreaSize(targetSize);
        } else if (auto *richText = dynamic_cast<cocos2d::ui::RichText *>(node)) {
            richText->formatText();
        }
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

        if (auto *pageView = dynamic_cast<cocos2d::ui::PageView *>(node)) {
            if (auto *page = dynamic_cast<cocos2d::ui::Widget *>(child)) {
                pageView->addPage(page);
                continue;
            }
        }

        node->addChild(child, intValue(childObject, "zOrder", 0));
    }

    if (auto *pageView = dynamic_cast<cocos2d::ui::PageView *>(node)) {
        const auto &items = pageView->getItems();
        if (!items.empty()) {
            const int requestedPageIndex = intValue(nodeObject, "pageIndex", 0);
            const int maxPageIndex = static_cast<int>(items.size() - 1);
            const ssize_t pageIndex = static_cast<ssize_t>(clampValue(requestedPageIndex, 0, maxPageIndex));
            pageView->setCurrentPageIndex(pageIndex);
        }
    }

    return node;
}

bool parseRootDocument(const std::string &path, bool requirePrefabType, ParsedRootDocument *parsed)
{
    if (parsed == nullptr) {
        return false;
    }

    const std::string jsonText = cocos2d::FileUtils::getInstance()->getStringFromFile(path);
    if (jsonText.empty()) {
        logError(path, "", "", "file", path, "file is empty or cannot be read");
        return false;
    }

    ParsedRootDocument localParsed;
    localParsed.document.Parse(jsonText.c_str());
    if (localParsed.document.HasParseError() || !localParsed.document.IsObject()) {
        logError(path, "", "", "json", "", "JSON parse failed");
        return false;
    }

    const JsonValue &document = localParsed.document;
    if (!document.HasMember("formatVersion") || !document["formatVersion"].IsInt()) {
        logError(path, "", "", "formatVersion", "", "missing or invalid formatVersion");
        return false;
    }

    if (document["formatVersion"].GetInt() != kSupportedFormatVersion) {
        logError(
            path,
            "",
            "",
            "formatVersion",
            std::to_string(document["formatVersion"].GetInt()),
            "unsupported formatVersion");
        return false;
    }

    const std::string rootType = stringValue(document, "type", "");
    localParsed.assetType = rootType == "Prefab" ? RootAssetType::Prefab : RootAssetType::SceneOrUi;
    if (requirePrefabType && localParsed.assetType != RootAssetType::Prefab) {
        logError(path, "", "", "type", rootType, "instantiatePrefab requires top-level type=Prefab");
        return false;
    }

    if (localParsed.assetType == RootAssetType::SceneOrUi &&
        (!document.HasMember("designResolution") || !document["designResolution"].IsObject())) {
        logError(path, "", "", "designResolution", "", "missing or invalid designResolution");
        return false;
    }

    if (!document.HasMember("rootNode") || !document["rootNode"].IsObject()) {
        logError(path, "", "", "rootNode", "", "missing or invalid rootNode");
        return false;
    }

    *parsed = std::move(localParsed);
    return true;
}
}

cocos2d::Node *loadFromJson(const std::string &path)
{
    ParsedRootDocument parsed;
    if (!parseRootDocument(path, false, &parsed)) {
        return nullptr;
    }

    return buildNodeTree(parsed.document["rootNode"], path);
}

cocos2d::Node *instantiatePrefab(const std::string &path)
{
    ParsedRootDocument parsed;
    if (!parseRootDocument(path, true, &parsed)) {
        return nullptr;
    }

    return buildNodeTree(parsed.document["rootNode"], path);
}
}

cocos2d::Node *loadFromJson(const std::string &path)
{
    return cocoseditor::loadFromJson(path);
}

cocos2d::Node *instantiatePrefab(const std::string &path)
{
    return cocoseditor::instantiatePrefab(path);
}
