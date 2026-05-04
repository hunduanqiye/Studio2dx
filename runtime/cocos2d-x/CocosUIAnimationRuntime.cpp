#include "CocosUIAnimationRuntime.h"

#include "cocos2d.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cocoseditor
{
namespace
{
template <typename T>
T clampValue(T value, T minValue, T maxValue)
{
    return std::min(std::max(value, minValue), maxValue);
}

int intValue(const rapidjson::Value &object, const char *field, int fallback)
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsNumber()) {
        return fallback;
    }
    return object[field].GetInt();
}

std::string stringValue(const rapidjson::Value &object, const char *field, const std::string &fallback = {})
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsString()) {
        return fallback;
    }
    return object[field].GetString();
}

const rapidjson::Value *objectValue(const rapidjson::Value &object, const char *field)
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsObject()) {
        return nullptr;
    }
    return &object[field];
}

std::string jsonToString(const rapidjson::Value &value)
{
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    value.Accept(writer);
    return buffer.GetString();
}

struct KeyframeProperties
{
    bool hasX = false;
    bool hasY = false;
    bool hasScaleX = false;
    bool hasScaleY = false;
    bool hasRotation = false;
    bool hasOpacity = false;
    bool hasVisible = false;
    double x = 0.0;
    double y = 0.0;
    double scaleX = 0.0;
    double scaleY = 0.0;
    double rotation = 0.0;
    double opacity = 0.0;
    bool visible = true;
};

struct KeyframeData
{
    int frame = 0;
    std::string nodeId;
    std::string curve = "Linear";
    KeyframeProperties properties;
};

struct EventData
{
    int frame = 0;
    std::string name = "event";
    std::string payloadJson = "{}";
};

struct AnimationClipData
{
    std::string name = "Default";
    int fps = 60;
    int durationFrames = 120;
    std::unordered_map<std::string, std::vector<KeyframeData>> keyframesByNode;
    std::vector<EventData> events;
};

struct RuntimeNodeState
{
    cocos2d::Node *node = nullptr;
    cocos2d::Vec2 position = cocos2d::Vec2::ZERO;
    float scaleX = 1.0F;
    float scaleY = 1.0F;
    float rotation = 0.0F;
    unsigned char opacity = 255;
    bool visible = true;
};

struct AnimationRuntimeState
{
    cocos2d::Node *rootNode = nullptr;
    std::string jsonPath;
    std::vector<AnimationClipData> clips;
    std::unordered_map<std::string, RuntimeNodeState> runtimeNodeStates;

    bool playing = false;
    bool paused = false;
    bool loop = true;
    int currentClipIndex = -1;
    int playbackFrame = 0;
    int lastFrameApplied = -1;
    double playbackAccumulatedMs = 0.0;
    double frameDurationMs = 1000.0 / 60.0;
    bool autoAdvanceEnabled = true;
    UIAnimationPlayer::EventCallback eventCallback;
};

std::unordered_map<const UIAnimationPlayer *, AnimationRuntimeState> g_runtimeStates;

AnimationRuntimeState *stateFor(const UIAnimationPlayer *player)
{
    auto it = g_runtimeStates.find(player);
    if (it == g_runtimeStates.end()) {
        return nullptr;
    }
    return &it->second;
}

void clearStateFor(const UIAnimationPlayer *player)
{
    g_runtimeStates.erase(player);
}

KeyframeProperties propertiesFromObject(const rapidjson::Value &propertiesObject)
{
    KeyframeProperties result;
    if (!propertiesObject.IsObject()) {
        return result;
    }

    if (propertiesObject.HasMember("x") && propertiesObject["x"].IsNumber()) {
        result.hasX = true;
        result.x = propertiesObject["x"].GetDouble();
    }
    if (propertiesObject.HasMember("y") && propertiesObject["y"].IsNumber()) {
        result.hasY = true;
        result.y = propertiesObject["y"].GetDouble();
    }
    if (propertiesObject.HasMember("scaleX") && propertiesObject["scaleX"].IsNumber()) {
        result.hasScaleX = true;
        result.scaleX = propertiesObject["scaleX"].GetDouble();
    }
    if (propertiesObject.HasMember("scaleY") && propertiesObject["scaleY"].IsNumber()) {
        result.hasScaleY = true;
        result.scaleY = propertiesObject["scaleY"].GetDouble();
    }
    if (propertiesObject.HasMember("rotation") && propertiesObject["rotation"].IsNumber()) {
        result.hasRotation = true;
        result.rotation = propertiesObject["rotation"].GetDouble();
    }
    if (propertiesObject.HasMember("opacity") && propertiesObject["opacity"].IsNumber()) {
        result.hasOpacity = true;
        result.opacity = propertiesObject["opacity"].GetDouble();
    }
    if (propertiesObject.HasMember("visible") && propertiesObject["visible"].IsBool()) {
        result.hasVisible = true;
        result.visible = propertiesObject["visible"].GetBool();
    }

    return result;
}

std::string normalizedAnimationCurve(const std::string &curve)
{
    if (curve == "Linear" ||
        curve == "InSine" ||
        curve == "OutSine" ||
        curve == "InOutSine" ||
        curve == "InQuad" ||
        curve == "OutQuad" ||
        curve == "InOutQuad" ||
        curve == "InCubic" ||
        curve == "OutCubic" ||
        curve == "InOutCubic" ||
        curve == "InQuart" ||
        curve == "OutQuart" ||
        curve == "InOutQuart" ||
        curve == "InQuint" ||
        curve == "OutQuint" ||
        curve == "InOutQuint" ||
        curve == "InExpo" ||
        curve == "OutExpo" ||
        curve == "InOutExpo" ||
        curve == "InCirc" ||
        curve == "OutCirc" ||
        curve == "InOutCirc" ||
        curve == "InBack" ||
        curve == "OutBack" ||
        curve == "InOutBack" ||
        curve == "InBounce" ||
        curve == "OutBounce" ||
        curve == "InOutBounce" ||
        curve == "InElastic" ||
        curve == "OutElastic" ||
        curve == "InOutElastic") {
        return curve;
    }
    return "Linear";
}

double curvedProgress(const std::string &curve, double t)
{
    t = clampValue(t, 0.0, 1.0);
    const std::string normalizedCurve = normalizedAnimationCurve(curve);

    constexpr double kPi = 3.14159265358979323846;
    constexpr double kBackC1 = 1.70158;
    constexpr double kBackC2 = kBackC1 * 1.525;
    constexpr double kBackC3 = kBackC1 + 1.0;
    const auto outBounce = [](double value) {
        constexpr double n1 = 7.5625;
        constexpr double d1 = 2.75;
        if (value < 1.0 / d1) {
            return n1 * value * value;
        }
        if (value < 2.0 / d1) {
            value -= 1.5 / d1;
            return n1 * value * value + 0.75;
        }
        if (value < 2.5 / d1) {
            value -= 2.25 / d1;
            return n1 * value * value + 0.9375;
        }
        value -= 2.625 / d1;
        return n1 * value * value + 0.984375;
    };
    if (normalizedCurve == "InSine") {
        return 1.0 - std::cos((t * kPi) / 2.0);
    }
    if (normalizedCurve == "OutSine") {
        return std::sin((t * kPi) / 2.0);
    }
    if (normalizedCurve == "InOutSine") {
        return -(std::cos(kPi * t) - 1.0) / 2.0;
    }
    if (normalizedCurve == "InQuad") {
        return t * t;
    }
    if (normalizedCurve == "OutQuad") {
        const double inv = 1.0 - t;
        return 1.0 - inv * inv;
    }
    if (normalizedCurve == "InOutQuad") {
        if (t < 0.5) {
            return 2.0 * t * t;
        }
        return 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
    }
    if (normalizedCurve == "InCubic") {
        return t * t * t;
    }
    if (normalizedCurve == "OutCubic") {
        return 1.0 - std::pow(1.0 - t, 3.0);
    }
    if (normalizedCurve == "InOutCubic") {
        if (t < 0.5) {
            return 4.0 * t * t * t;
        }
        return 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0;
    }
    if (normalizedCurve == "InQuart") {
        return t * t * t * t;
    }
    if (normalizedCurve == "OutQuart") {
        return 1.0 - std::pow(1.0 - t, 4.0);
    }
    if (normalizedCurve == "InOutQuart") {
        if (t < 0.5) {
            return 8.0 * t * t * t * t;
        }
        return 1.0 - std::pow(-2.0 * t + 2.0, 4.0) / 2.0;
    }
    if (normalizedCurve == "InQuint") {
        return t * t * t * t * t;
    }
    if (normalizedCurve == "OutQuint") {
        return 1.0 - std::pow(1.0 - t, 5.0);
    }
    if (normalizedCurve == "InOutQuint") {
        if (t < 0.5) {
            return 16.0 * t * t * t * t * t;
        }
        return 1.0 - std::pow(-2.0 * t + 2.0, 5.0) / 2.0;
    }
    if (normalizedCurve == "InExpo") {
        return t <= 0.0 ? 0.0 : std::pow(2.0, 10.0 * t - 10.0);
    }
    if (normalizedCurve == "OutExpo") {
        return t >= 1.0 ? 1.0 : 1.0 - std::pow(2.0, -10.0 * t);
    }
    if (normalizedCurve == "InOutExpo") {
        if (t <= 0.0) {
            return 0.0;
        }
        if (t >= 1.0) {
            return 1.0;
        }
        return t < 0.5
                   ? std::pow(2.0, 20.0 * t - 10.0) / 2.0
                   : (2.0 - std::pow(2.0, -20.0 * t + 10.0)) / 2.0;
    }
    if (normalizedCurve == "InCirc") {
        return 1.0 - std::sqrt(1.0 - t * t);
    }
    if (normalizedCurve == "OutCirc") {
        return std::sqrt(1.0 - std::pow(t - 1.0, 2.0));
    }
    if (normalizedCurve == "InOutCirc") {
        return t < 0.5
                   ? (1.0 - std::sqrt(1.0 - std::pow(2.0 * t, 2.0))) / 2.0
                   : (std::sqrt(1.0 - std::pow(-2.0 * t + 2.0, 2.0)) + 1.0) / 2.0;
    }
    if (normalizedCurve == "InBack") {
        return kBackC3 * t * t * t - kBackC1 * t * t;
    }
    if (normalizedCurve == "OutBack") {
        return 1.0 + kBackC3 * std::pow(t - 1.0, 3.0) + kBackC1 * std::pow(t - 1.0, 2.0);
    }
    if (normalizedCurve == "InOutBack") {
        return t < 0.5
                   ? (std::pow(2.0 * t, 2.0) * ((kBackC2 + 1.0) * 2.0 * t - kBackC2)) / 2.0
                   : (std::pow(2.0 * t - 2.0, 2.0) * ((kBackC2 + 1.0) * (2.0 * t - 2.0) + kBackC2) + 2.0) / 2.0;
    }
    if (normalizedCurve == "InBounce") {
        return 1.0 - outBounce(1.0 - t);
    }
    if (normalizedCurve == "OutBounce") {
        return outBounce(t);
    }
    if (normalizedCurve == "InOutBounce") {
        return t < 0.5
                   ? (1.0 - outBounce(1.0 - 2.0 * t)) / 2.0
                   : (1.0 + outBounce(2.0 * t - 1.0)) / 2.0;
    }
    if (normalizedCurve == "InElastic") {
        if (t <= 0.0) {
            return 0.0;
        }
        if (t >= 1.0) {
            return 1.0;
        }
        return -std::pow(2.0, 10.0 * t - 10.0) * std::sin((t * 10.0 - 10.75) * ((2.0 * kPi) / 3.0));
    }
    if (normalizedCurve == "OutElastic") {
        if (t <= 0.0) {
            return 0.0;
        }
        if (t >= 1.0) {
            return 1.0;
        }
        return std::pow(2.0, -10.0 * t) * std::sin((t * 10.0 - 0.75) * ((2.0 * kPi) / 3.0)) + 1.0;
    }
    if (normalizedCurve == "InOutElastic") {
        if (t <= 0.0) {
            return 0.0;
        }
        if (t >= 1.0) {
            return 1.0;
        }
        if (t < 0.5) {
            return -(std::pow(2.0, 20.0 * t - 10.0) *
                     std::sin((20.0 * t - 11.125) * ((2.0 * kPi) / 4.5))) /
                   2.0;
        }
        return (std::pow(2.0, -20.0 * t + 10.0) *
                    std::sin((20.0 * t - 11.125) * ((2.0 * kPi) / 4.5))) /
                   2.0 +
               1.0;
    }
    return t;
}

KeyframeProperties interpolatedProperties(const KeyframeData &from, const KeyframeData &to, int frame)
{
    const int fromFrame = from.frame;
    const int toFrame = to.frame;
    if (toFrame <= fromFrame) {
        return to.properties;
    }

    const double progress = curvedProgress(
        from.curve,
        static_cast<double>(frame - fromFrame) / static_cast<double>(toFrame - fromFrame));

    KeyframeProperties result = from.properties;

    const auto interpolateField = [progress](bool fromHas, double fromValue, bool toHas, double toValue, bool *hasOut, double *valueOut) {
        const double a = fromHas ? fromValue : 0.0;
        const double b = toHas ? toValue : a;
        *hasOut = true;
        *valueOut = a + (b - a) * progress;
    };

    interpolateField(
        from.properties.hasX,
        from.properties.x,
        to.properties.hasX,
        to.properties.x,
        &result.hasX,
        &result.x);
    interpolateField(
        from.properties.hasY,
        from.properties.y,
        to.properties.hasY,
        to.properties.y,
        &result.hasY,
        &result.y);
    interpolateField(
        from.properties.hasScaleX,
        from.properties.scaleX,
        to.properties.hasScaleX,
        to.properties.scaleX,
        &result.hasScaleX,
        &result.scaleX);
    interpolateField(
        from.properties.hasScaleY,
        from.properties.scaleY,
        to.properties.hasScaleY,
        to.properties.scaleY,
        &result.hasScaleY,
        &result.scaleY);
    interpolateField(
        from.properties.hasRotation,
        from.properties.rotation,
        to.properties.hasRotation,
        to.properties.rotation,
        &result.hasRotation,
        &result.rotation);
    interpolateField(
        from.properties.hasOpacity,
        from.properties.opacity,
        to.properties.hasOpacity,
        to.properties.opacity,
        &result.hasOpacity,
        &result.opacity);

    result.hasVisible = true;
    if (progress < 1.0) {
        result.visible = from.properties.hasVisible ? from.properties.visible : true;
    } else {
        result.visible = to.properties.hasVisible ? to.properties.visible : true;
    }

    return result;
}

bool parseAnimationClipsFromDocument(const rapidjson::Document &document, std::vector<AnimationClipData> *clips)
{
    if (clips == nullptr || !document.IsObject()) {
        return false;
    }
    if (!document.HasMember("animations") || !document["animations"].IsArray()) {
        return false;
    }

    std::vector<AnimationClipData> parsedClips;
    for (const auto &clipValue : document["animations"].GetArray()) {
        if (!clipValue.IsObject()) {
            continue;
        }

        AnimationClipData clip;
        clip.name = stringValue(clipValue, "name", "Default");
        clip.fps = clampValue(intValue(clipValue, "fps", 60), 1, 240);
        clip.durationFrames = std::max(0, intValue(clipValue, "durationFrames", 120));

        if (clipValue.HasMember("keyframes") && clipValue["keyframes"].IsArray()) {
            for (const auto &value : clipValue["keyframes"].GetArray()) {
                if (!value.IsObject()) {
                    continue;
                }

                KeyframeData keyframe;
                keyframe.frame = intValue(value, "frame", 0);
                keyframe.nodeId = stringValue(value, "nodeId");
                if (keyframe.nodeId.empty()) {
                    continue;
                }
                keyframe.curve = normalizedAnimationCurve(stringValue(value, "curve", "Linear"));
                if (const rapidjson::Value *properties = objectValue(value, "properties")) {
                    keyframe.properties = propertiesFromObject(*properties);
                } else if (const rapidjson::Value *transform = objectValue(value, "transform")) {
                    keyframe.properties = propertiesFromObject(*transform);
                }
                clip.keyframesByNode[keyframe.nodeId].push_back(std::move(keyframe));
            }
        }

        if (clipValue.HasMember("events") && clipValue["events"].IsArray()) {
            for (const auto &value : clipValue["events"].GetArray()) {
                if (!value.IsObject()) {
                    continue;
                }

                EventData eventData;
                eventData.frame = intValue(value, "frame", 0);
                eventData.name = stringValue(value, "name", "event");
                if (const rapidjson::Value *payload = objectValue(value, "payload")) {
                    eventData.payloadJson = jsonToString(*payload);
                }
                clip.events.push_back(std::move(eventData));
            }
        }

        for (auto &track : clip.keyframesByNode) {
            auto &keyframes = track.second;
            std::sort(keyframes.begin(), keyframes.end(), [](const KeyframeData &left, const KeyframeData &right) {
                return left.frame < right.frame;
            });
        }
        std::sort(clip.events.begin(), clip.events.end(), [](const EventData &left, const EventData &right) {
            return left.frame < right.frame;
        });

        parsedClips.push_back(std::move(clip));
    }

    *clips = std::move(parsedClips);
    return !clips->empty();
}

void collectRuntimeNodeStates(
    cocos2d::Node *node,
    const std::string &nodeId,
    std::unordered_map<std::string, RuntimeNodeState> *states)
{
    if (node == nullptr || states == nullptr) {
        return;
    }

    RuntimeNodeState state;
    state.node = node;
    state.position = node->getPosition();
    state.scaleX = node->getScaleX();
    state.scaleY = node->getScaleY();
    state.rotation = node->getRotation();
    state.opacity = node->getOpacity();
    state.visible = node->isVisible();
    states->insert_or_assign(nodeId, state);

    const auto &children = node->getChildren();
    const ssize_t childCount = children.size();
    for (ssize_t index = 0; index < childCount; ++index) {
        cocos2d::Node *child = children.at(index);
        collectRuntimeNodeStates(child, nodeId + "/" + std::to_string(static_cast<long long>(index)), states);
    }
}

void resetNodesToBaseState(const AnimationRuntimeState &state)
{
    for (const auto &entry : state.runtimeNodeStates) {
        const RuntimeNodeState &nodeState = entry.second;
        if (nodeState.node == nullptr) {
            continue;
        }
        nodeState.node->setPosition(nodeState.position);
        nodeState.node->setScaleX(nodeState.scaleX);
        nodeState.node->setScaleY(nodeState.scaleY);
        nodeState.node->setRotation(nodeState.rotation);
        nodeState.node->setOpacity(nodeState.opacity);
        nodeState.node->setVisible(nodeState.visible);
    }
}

std::unordered_map<std::string, KeyframeProperties> sampleAnimationOverrides(const AnimationClipData &clip, int frame)
{
    std::unordered_map<std::string, KeyframeProperties> overrides;
    for (const auto &track : clip.keyframesByNode) {
        const std::vector<KeyframeData> &keyframes = track.second;
        if (keyframes.empty()) {
            continue;
        }

        if (frame <= keyframes.front().frame) {
            overrides.insert_or_assign(track.first, keyframes.front().properties);
            continue;
        }
        if (frame >= keyframes.back().frame) {
            overrides.insert_or_assign(track.first, keyframes.back().properties);
            continue;
        }

        for (size_t index = 0; index + 1 < keyframes.size(); ++index) {
            const int fromFrame = keyframes[index].frame;
            const int toFrame = keyframes[index + 1].frame;
            if (frame >= fromFrame && frame <= toFrame) {
                overrides.insert_or_assign(
                    track.first,
                    interpolatedProperties(keyframes[index], keyframes[index + 1], frame));
                break;
            }
        }
    }
    return overrides;
}

void dispatchFrameEvents(const AnimationRuntimeState &state, const AnimationClipData &clip, int frame)
{
    if (!state.eventCallback) {
        return;
    }
    for (const EventData &eventData : clip.events) {
        if (eventData.frame == frame) {
            UIAnimationEvent event;
            event.clipName = clip.name;
            event.frame = frame;
            event.name = eventData.name;
            event.payloadJson = eventData.payloadJson;
            state.eventCallback(event);
        }
    }
}

void dispatchEventsBetweenFrames(const AnimationRuntimeState &state, const AnimationClipData &clip, int fromFrame, int toFrame)
{
    if (!state.eventCallback || fromFrame == toFrame) {
        return;
    }
    if (fromFrame < toFrame) {
        for (int frame = fromFrame + 1; frame <= toFrame; ++frame) {
            dispatchFrameEvents(state, clip, frame);
        }
        return;
    }

    const int maxFrame = std::max(0, clip.durationFrames);
    for (int frame = fromFrame + 1; frame <= maxFrame; ++frame) {
        dispatchFrameEvents(state, clip, frame);
    }
    for (int frame = 0; frame <= toFrame; ++frame) {
        dispatchFrameEvents(state, clip, frame);
    }
}

void applyAnimationFrame(AnimationRuntimeState *state, int frame, bool emitEvents)
{
    if (state == nullptr || state->currentClipIndex < 0 || state->currentClipIndex >= static_cast<int>(state->clips.size())) {
        return;
    }
    const AnimationClipData &clip = state->clips.at(state->currentClipIndex);

    resetNodesToBaseState(*state);
    const auto overrides = sampleAnimationOverrides(clip, frame);
    for (const auto &entry : overrides) {
        auto nodeIt = state->runtimeNodeStates.find(entry.first);
        if (nodeIt == state->runtimeNodeStates.end() || nodeIt->second.node == nullptr) {
            CCLOG("[UIAnimationRuntime][Warn] keyframe node not found: %s", entry.first.c_str());
            continue;
        }

        cocos2d::Node *node = nodeIt->second.node;
        const KeyframeProperties &properties = entry.second;
        if (properties.hasX) {
            node->setPositionX(static_cast<float>(properties.x));
        }
        if (properties.hasY) {
            node->setPositionY(static_cast<float>(properties.y));
        }
        if (properties.hasScaleX) {
            node->setScaleX(static_cast<float>(properties.scaleX));
        }
        if (properties.hasScaleY) {
            node->setScaleY(static_cast<float>(properties.scaleY));
        }
        if (properties.hasRotation) {
            node->setRotation(static_cast<float>(properties.rotation));
        }
        if (properties.hasOpacity) {
            node->setOpacity(static_cast<unsigned char>(clampValue(
                static_cast<int>(std::lround(properties.opacity)),
                0,
                255)));
        }
        if (properties.hasVisible) {
            node->setVisible(properties.visible);
        }
    }

    if (emitEvents) {
        dispatchFrameEvents(*state, clip, frame);
    }
}
}

UIAnimationPlayer *createAnimationPlayer(cocos2d::Node *rootNode, const std::string &jsonPath)
{
    return UIAnimationPlayer::create(rootNode, jsonPath);
}

UIAnimationPlayer *UIAnimationPlayer::create(cocos2d::Node *rootNode, const std::string &jsonPath)
{
    auto *player = new (std::nothrow) UIAnimationPlayer();
    if (player != nullptr && player->initWithConfig(rootNode, jsonPath)) {
        player->autorelease();
        return player;
    }
    delete player;
    return nullptr;
}

UIAnimationPlayer::~UIAnimationPlayer()
{
    clearStateFor(this);
}

bool UIAnimationPlayer::initWithConfig(cocos2d::Node *rootNode, const std::string &jsonPath)
{
    if (!Node::init() || rootNode == nullptr || jsonPath.empty()) {
        return false;
    }

    auto *fileUtils = cocos2d::FileUtils::getInstance();
    if (fileUtils == nullptr) {
        return false;
    }
    const std::string jsonText = fileUtils->getStringFromFile(jsonPath);
    if (jsonText.empty()) {
        CCLOG("[UIAnimationRuntime][Error] failed to read json: %s", jsonPath.c_str());
        return false;
    }

    rapidjson::Document document;
    document.Parse(jsonText.c_str());
    if (document.HasParseError() || !document.IsObject()) {
        CCLOG("[UIAnimationRuntime][Error] failed to parse json: %s", jsonPath.c_str());
        return false;
    }

    AnimationRuntimeState state;
    state.rootNode = rootNode;
    state.jsonPath = jsonPath;
    collectRuntimeNodeStates(rootNode, "root", &state.runtimeNodeStates);
    parseAnimationClipsFromDocument(document, &state.clips);

    g_runtimeStates.insert_or_assign(this, std::move(state));
    return true;
}

bool UIAnimationPlayer::play(int clipIndex, bool loop)
{
    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr || state->clips.empty()) {
        return false;
    }

    const int bounded = clampValue(clipIndex, 0, static_cast<int>(state->clips.size() - 1));
    state->currentClipIndex = bounded;
    state->loop = loop;
    state->playing = true;
    state->paused = false;
    state->playbackFrame = 0;
    state->lastFrameApplied = 0;
    state->playbackAccumulatedMs = 0.0;
    state->frameDurationMs = 1000.0 / static_cast<double>(state->clips.at(bounded).fps);
    if (state->autoAdvanceEnabled) {
        scheduleUpdate();
    } else {
        unscheduleUpdate();
    }
    applyAnimationFrame(state, state->playbackFrame, false);
    return true;
}

bool UIAnimationPlayer::play(const std::string &clipName, bool loop)
{
    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr || state->clips.empty()) {
        return false;
    }
    for (int index = 0; index < static_cast<int>(state->clips.size()); ++index) {
        if (state->clips.at(index).name == clipName) {
            return play(index, loop);
        }
    }
    return false;
}

void UIAnimationPlayer::pause()
{
    cocos2d::Node::pause();

    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr || !state->playing) {
        return;
    }
    state->paused = true;
    unscheduleUpdate();
}

void UIAnimationPlayer::resume()
{
    cocos2d::Node::resume();

    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr || !state->playing) {
        return;
    }
    state->paused = false;
    if (state->autoAdvanceEnabled) {
        scheduleUpdate();
    }
}

void UIAnimationPlayer::stop(bool resetToBaseState)
{
    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr) {
        return;
    }

    state->playing = false;
    state->paused = false;
    state->playbackFrame = 0;
    state->lastFrameApplied = -1;
    state->playbackAccumulatedMs = 0.0;
    unscheduleUpdate();
    if (resetToBaseState) {
        resetNodesToBaseState(*state);
    }
}

bool UIAnimationPlayer::seek(int frame)
{
    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr || state->currentClipIndex < 0 || state->currentClipIndex >= static_cast<int>(state->clips.size())) {
        return false;
    }

    const int maxFrame = std::max(0, state->clips.at(state->currentClipIndex).durationFrames);
    state->playbackFrame = clampValue(frame, 0, maxFrame);
    state->lastFrameApplied = state->playbackFrame;
    state->playbackAccumulatedMs = 0.0;
    applyAnimationFrame(state, state->playbackFrame, false);
    return true;
}

bool UIAnimationPlayer::isPlaying() const
{
    const AnimationRuntimeState *state = stateFor(this);
    return state != nullptr && state->playing && !state->paused;
}

bool UIAnimationPlayer::isPaused() const
{
    const AnimationRuntimeState *state = stateFor(this);
    return state != nullptr && state->playing && state->paused;
}

int UIAnimationPlayer::currentFrame() const
{
    const AnimationRuntimeState *state = stateFor(this);
    return state != nullptr ? state->playbackFrame : 0;
}

int UIAnimationPlayer::currentClipIndex() const
{
    const AnimationRuntimeState *state = stateFor(this);
    return state != nullptr ? state->currentClipIndex : -1;
}

const std::string &UIAnimationPlayer::currentClipName() const
{
    static const std::string kEmpty;
    const AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr || state->currentClipIndex < 0 || state->currentClipIndex >= static_cast<int>(state->clips.size())) {
        return kEmpty;
    }
    return state->clips.at(state->currentClipIndex).name;
}

void UIAnimationPlayer::setEventCallback(EventCallback callback)
{
    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr) {
        return;
    }
    state->eventCallback = std::move(callback);
}

void UIAnimationPlayer::setAutoAdvanceEnabled(bool enabled)
{
    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr) {
        return;
    }

    state->autoAdvanceEnabled = enabled;
    if (!enabled) {
        unscheduleUpdate();
        return;
    }

    if (state->playing && !state->paused) {
        scheduleUpdate();
    }
}

bool UIAnimationPlayer::isAutoAdvanceEnabled() const
{
    const AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr) {
        return false;
    }
    return state->autoAdvanceEnabled;
}

void UIAnimationPlayer::update(float dt)
{
    advance(dt);
}

void UIAnimationPlayer::advance(float dt)
{
    AnimationRuntimeState *state = stateFor(this);
    if (state == nullptr || !state->playing || state->paused || state->currentClipIndex < 0 ||
        state->currentClipIndex >= static_cast<int>(state->clips.size()) || state->frameDurationMs <= 0.0) {
        return;
    }

    const AnimationClipData &clip = state->clips.at(state->currentClipIndex);
    state->playbackAccumulatedMs += static_cast<double>(dt) * 1000.0;
    int frameSteps = static_cast<int>(std::floor(state->playbackAccumulatedMs / state->frameDurationMs));
    if (frameSteps <= 0) {
        return;
    }

    frameSteps = std::min(frameSteps, 12);
    state->playbackAccumulatedMs -= state->frameDurationMs * static_cast<double>(frameSteps);
    const int maxFrame = std::max(0, clip.durationFrames);
    const int previousFrame = state->playbackFrame;
    int nextFrame = previousFrame;

    if (state->loop) {
        const int cycleLength = maxFrame + 1;
        nextFrame = cycleLength > 0 ? (previousFrame + frameSteps) % cycleLength : 0;
    } else {
        nextFrame = std::min(maxFrame, previousFrame + frameSteps);
        if (nextFrame >= maxFrame) {
            state->playing = false;
            state->paused = false;
        }
    }

    if (nextFrame == previousFrame) {
        return;
    }

    dispatchEventsBetweenFrames(*state, clip, previousFrame, nextFrame);
    state->playbackFrame = nextFrame;
    state->lastFrameApplied = nextFrame;
    applyAnimationFrame(state, nextFrame, false);
}
}
