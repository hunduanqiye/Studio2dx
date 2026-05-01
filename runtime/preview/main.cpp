#include "runtime/cocos2d-x/CocosUIJsonLoader.h"

#include "cocos2d.h"
#include "rapidjson/document.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
constexpr float kReloadPollIntervalSeconds = 0.25F;

struct PreviewLaunchConfig
{
    std::string jsonPath;
    std::string resourceRootPath;
    std::string controlFilePath;
    int designWidth = 1280;
    int designHeight = 720;
    int frameWidth = 1280;
    int frameHeight = 720;
    int animationClipIndex = 0;
    bool animationLoop = true;
};

struct PreviewControlState
{
    PreviewLaunchConfig config;
    long long reloadSequence = 0;
};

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

template <typename T>
T clampValue(T value, T minValue, T maxValue)
{
    return std::min(std::max(value, minValue), maxValue);
}

bool parsePositiveInt(const char *raw, int *value)
{
    if (raw == nullptr || value == nullptr) {
        return false;
    }

    char *end = nullptr;
    errno = 0;
    const long parsed = std::strtol(raw, &end, 10);
    if (errno != 0 || end == raw || (end != nullptr && *end != '\0') || parsed <= 0 || parsed > 32767) {
        return false;
    }

    *value = static_cast<int>(parsed);
    return true;
}

int intValue(const rapidjson::Value &object, const char *field, int fallback)
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsNumber()) {
        return fallback;
    }
    return object[field].GetInt();
}

bool boolValue(const rapidjson::Value &object, const char *field, bool fallback)
{
    if (!object.IsObject() || !object.HasMember(field) || !object[field].IsBool()) {
        return fallback;
    }
    return object[field].GetBool();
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

void printUsage()
{
    std::fprintf(
        stderr,
        "Usage: CocosRuntimePreview --json <path> [--resource-root <path>] [--width <number>] [--height <number>] [--frame-width <number>] [--frame-height <number>] [--control-file <path>]\n");
}

bool parseArguments(int argc, char **argv, PreviewLaunchConfig *config)
{
    if (config == nullptr) {
        return false;
    }

    for (int i = 1; i < argc; ++i) {
        const std::string key = argv[i] != nullptr ? argv[i] : "";
        if (key == "--json") {
            if (i + 1 >= argc || argv[i + 1] == nullptr) {
                return false;
            }
            config->jsonPath = argv[++i];
            continue;
        }

        if (key == "--resource-root") {
            if (i + 1 >= argc || argv[i + 1] == nullptr) {
                return false;
            }
            config->resourceRootPath = argv[++i];
            continue;
        }

        if (key == "--width") {
            if (i + 1 >= argc || !parsePositiveInt(argv[++i], &config->designWidth)) {
                return false;
            }
            continue;
        }

        if (key == "--height") {
            if (i + 1 >= argc || !parsePositiveInt(argv[++i], &config->designHeight)) {
                return false;
            }
            continue;
        }

        if (key == "--control-file") {
            if (i + 1 >= argc || argv[i + 1] == nullptr) {
                return false;
            }
            config->controlFilePath = argv[++i];
            continue;
        }

        if (key == "--frame-width") {
            if (i + 1 >= argc || !parsePositiveInt(argv[++i], &config->frameWidth)) {
                return false;
            }
            continue;
        }

        if (key == "--frame-height") {
            if (i + 1 >= argc || !parsePositiveInt(argv[++i], &config->frameHeight)) {
                return false;
            }
            continue;
        }

        return false;
    }

    if (config->frameWidth <= 0) {
        config->frameWidth = config->designWidth;
    }
    if (config->frameHeight <= 0) {
        config->frameHeight = config->designHeight;
    }

    return !config->jsonPath.empty();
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

double curvedProgress(const std::string &curve, double t)
{
    t = clampValue(t, 0.0, 1.0);
    if (curve == "Ease In") {
        return t * t;
    }
    if (curve == "Ease Out") {
        const double inv = 1.0 - t;
        return 1.0 - inv * inv;
    }
    if (curve == "Ease In Out") {
        if (t < 0.5) {
            return 2.0 * t * t;
        }
        return 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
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

bool parseAnimationClipFromDocument(const rapidjson::Document &document, int clipIndex, AnimationClipData *clipData)
{
    if (clipData == nullptr || !document.IsObject()) {
        return false;
    }
    if (!document.HasMember("animations") || !document["animations"].IsArray()) {
        return false;
    }

    const auto &animations = document["animations"].GetArray();
    if (animations.Empty()) {
        return false;
    }

    const int boundedIndex = clampValue(clipIndex, 0, static_cast<int>(animations.Size() - 1));
    const rapidjson::Value &clipObject = animations[boundedIndex];
    if (!clipObject.IsObject()) {
        return false;
    }

    AnimationClipData clip;
    clip.name = stringValue(clipObject, "name", "Default");
    clip.fps = clampValue(intValue(clipObject, "fps", 60), 1, 240);
    clip.durationFrames = std::max(0, intValue(clipObject, "durationFrames", 120));

    if (clipObject.HasMember("keyframes") && clipObject["keyframes"].IsArray()) {
        for (const auto &value : clipObject["keyframes"].GetArray()) {
            if (!value.IsObject()) {
                continue;
            }

            KeyframeData keyframe;
            keyframe.frame = intValue(value, "frame", 0);
            keyframe.nodeId = stringValue(value, "nodeId");
            if (keyframe.nodeId.empty()) {
                continue;
            }
            keyframe.curve = stringValue(value, "curve", "Linear");
            if (const rapidjson::Value *properties = objectValue(value, "properties")) {
                keyframe.properties = propertiesFromObject(*properties);
            } else if (const rapidjson::Value *transform = objectValue(value, "transform")) {
                keyframe.properties = propertiesFromObject(*transform);
            }
            clip.keyframesByNode[keyframe.nodeId].push_back(std::move(keyframe));
        }
    }

    if (clipObject.HasMember("events") && clipObject["events"].IsArray()) {
        for (const auto &value : clipObject["events"].GetArray()) {
            if (!value.IsObject()) {
                continue;
            }

            EventData eventData;
            eventData.frame = intValue(value, "frame", 0);
            eventData.name = stringValue(value, "name", "event");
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

    *clipData = std::move(clip);
    return true;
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

class RuntimePreviewApplication;

class PreviewReloadController final : public cocos2d::Node
{
public:
    static PreviewReloadController *create(RuntimePreviewApplication *owner, const std::string &controlFilePath)
    {
        auto *controller = new (std::nothrow) PreviewReloadController(owner, controlFilePath);
        if (controller != nullptr && controller->init()) {
            controller->autorelease();
            return controller;
        }

        delete controller;
        return nullptr;
    }

private:
    PreviewReloadController(RuntimePreviewApplication *owner, std::string controlFilePath)
        : owner_(owner), control_file_path_(std::move(controlFilePath))
    {
    }

    bool init() override;
    void poll(float dt);
    void update(float dt) override;

    RuntimePreviewApplication *owner_ = nullptr;
    std::string control_file_path_;
};

class RuntimePreviewApplication final : public cocos2d::Application
{
public:
    explicit RuntimePreviewApplication(PreviewLaunchConfig config)
        : launch_config_(std::move(config))
    {
    }

    bool applicationDidFinishLaunching() override
    {
        auto *director = cocos2d::Director::getInstance();
        auto *glView = director->getOpenGLView();
        if (glView == nullptr) {
            glView = cocos2d::GLViewImpl::create("Cocos Runtime Preview");
            director->setOpenGLView(glView);
        }
        if (glView == nullptr) {
            CCLOG("[RuntimePreview][Error] failed to create GLView.");
            return false;
        }

        active_config_ = launch_config_;
        if (!launch_config_.controlFilePath.empty()) {
            PreviewControlState controlState;
            if (readControlState(launch_config_.controlFilePath, &controlState)) {
                active_config_ = controlState.config;
                applied_reload_sequence_ = controlState.reloadSequence;
            }
        }

        applyRuntimeConfig(active_config_);
        director->setAnimationInterval(1.0F / 60.0F);

        scene_ = cocos2d::Scene::create();
        if (scene_ == nullptr) {
            CCLOG("[RuntimePreview][Error] failed to create scene.");
            return false;
        }
        reloadFromJson(active_config_.jsonPath);
        director->runWithScene(scene_);

        if (!launch_config_.controlFilePath.empty()) {
            if (auto *controller = PreviewReloadController::create(this, launch_config_.controlFilePath)) {
                scene_->addChild(controller);
            }
        }

        return true;
    }

    void applicationDidEnterBackground() override
    {
        cocos2d::Director::getInstance()->stopAnimation();
    }

    void applicationWillEnterForeground() override
    {
        cocos2d::Director::getInstance()->startAnimation();
    }

    void reloadIfNeeded(const std::string &controlFilePath)
    {
        PreviewControlState controlState;
        if (!readControlState(controlFilePath, &controlState)) {
            return;
        }

        if (controlState.reloadSequence == applied_reload_sequence_) {
            return;
        }

        applied_reload_sequence_ = controlState.reloadSequence;
        active_config_ = controlState.config;
        applyRuntimeConfig(active_config_);
        reloadFromJson(active_config_.jsonPath);
    }

    void tickAnimation(float dt)
    {
        if (!animation_playback_enabled_ || frame_duration_ms_ <= 0.0) {
            return;
        }

        playback_accumulated_ms_ += static_cast<double>(dt) * 1000.0;
        int frameSteps = static_cast<int>(std::floor(playback_accumulated_ms_ / frame_duration_ms_));
        if (frameSteps <= 0) {
            return;
        }

        const int maxStepsPerTick = 12;
        frameSteps = std::min(frameSteps, maxStepsPerTick);
        playback_accumulated_ms_ -= frame_duration_ms_ * static_cast<double>(frameSteps);

        const int durationFrames = std::max(0, active_clip_.durationFrames);
        int nextFrame = playback_frame_;
        if (playback_loop_) {
            const int cycleLength = durationFrames + 1;
            nextFrame = cycleLength > 0 ? (nextFrame + frameSteps) % cycleLength : 0;
        } else {
            nextFrame = std::min(durationFrames, nextFrame + frameSteps);
            if (nextFrame >= durationFrames) {
                animation_playback_enabled_ = false;
                CCLOG("[RuntimePreview][Info] Animation playback reached end frame.");
            }
        }

        if (nextFrame != playback_frame_) {
            playback_frame_ = nextFrame;
            applyAnimationFrame(playback_frame_, true);
        }
    }

private:
    static bool readControlState(const std::string &controlFilePath, PreviewControlState *state)
    {
        if (state == nullptr || controlFilePath.empty()) {
            return false;
        }

        auto *fileUtils = cocos2d::FileUtils::getInstance();
        if (fileUtils == nullptr) {
            return false;
        }

        const std::string text = fileUtils->getStringFromFile(controlFilePath);
        if (text.empty()) {
            return false;
        }

        rapidjson::Document document;
        document.Parse(text.c_str());
        if (document.HasParseError() || !document.IsObject()) {
            return false;
        }

        PreviewControlState parsed;
        parsed.config.controlFilePath = controlFilePath;
        if (document.HasMember("jsonPath") && document["jsonPath"].IsString()) {
            parsed.config.jsonPath = document["jsonPath"].GetString();
        }
        if (document.HasMember("resourceRootPath") && document["resourceRootPath"].IsString()) {
            parsed.config.resourceRootPath = document["resourceRootPath"].GetString();
        }
        if (document.HasMember("designWidth") && document["designWidth"].IsInt()) {
            parsed.config.designWidth = document["designWidth"].GetInt();
        }
        if (document.HasMember("designHeight") && document["designHeight"].IsInt()) {
            parsed.config.designHeight = document["designHeight"].GetInt();
        }
        if (document.HasMember("frameWidth") && document["frameWidth"].IsInt()) {
            parsed.config.frameWidth = document["frameWidth"].GetInt();
        }
        if (document.HasMember("frameHeight") && document["frameHeight"].IsInt()) {
            parsed.config.frameHeight = document["frameHeight"].GetInt();
        }
        if (document.HasMember("animationClipIndex") && document["animationClipIndex"].IsInt()) {
            parsed.config.animationClipIndex = std::max(0, document["animationClipIndex"].GetInt());
        }
        if (document.HasMember("animationLoop") && document["animationLoop"].IsBool()) {
            parsed.config.animationLoop = document["animationLoop"].GetBool();
        }

        if (parsed.config.jsonPath.empty() ||
            parsed.config.resourceRootPath.empty() ||
            parsed.config.designWidth <= 0 ||
            parsed.config.designHeight <= 0) {
            return false;
        }
        if (parsed.config.frameWidth <= 0) {
            parsed.config.frameWidth = parsed.config.designWidth;
        }
        if (parsed.config.frameHeight <= 0) {
            parsed.config.frameHeight = parsed.config.designHeight;
        }

        if (document.HasMember("reloadSequence") && document["reloadSequence"].IsString()) {
            const std::string sequenceText = document["reloadSequence"].GetString();
            char *end = nullptr;
            errno = 0;
            const long long parsedSequence = std::strtoll(sequenceText.c_str(), &end, 10);
            if (errno != 0 || end == sequenceText.c_str() || (end != nullptr && *end != '\0')) {
                return false;
            }
            parsed.reloadSequence = parsedSequence;
        } else if (document.HasMember("reloadSequence") && document["reloadSequence"].IsInt64()) {
            parsed.reloadSequence = document["reloadSequence"].GetInt64();
        } else if (document.HasMember("reloadSequence") && document["reloadSequence"].IsInt()) {
            parsed.reloadSequence = document["reloadSequence"].GetInt();
        } else {
            return false;
        }

        *state = parsed;
        return true;
    }

    void applyRuntimeConfig(const PreviewLaunchConfig &config)
    {
        auto *director = cocos2d::Director::getInstance();
        auto *glView = director->getOpenGLView();
        if (glView != nullptr) {
            glView->setFrameSize(
                static_cast<float>(config.frameWidth),
                static_cast<float>(config.frameHeight));
            glView->setDesignResolutionSize(
                static_cast<float>(config.designWidth),
                static_cast<float>(config.designHeight),
                ResolutionPolicy::SHOW_ALL);
        }

        auto *fileUtils = cocos2d::FileUtils::getInstance();
        if (fileUtils != nullptr) {
            std::vector<std::string> searchPaths;
            if (!config.resourceRootPath.empty()) {
                searchPaths.push_back(config.resourceRootPath);
            }
            const std::vector<std::string> existingPaths = fileUtils->getSearchPaths();
            searchPaths.insert(searchPaths.end(), existingPaths.begin(), existingPaths.end());
            fileUtils->setSearchPaths(searchPaths);
        }
    }

    bool loadAnimationClip(const std::string &jsonPath, int clipIndex, AnimationClipData *clipData) const
    {
        if (clipData == nullptr) {
            return false;
        }
        auto *fileUtils = cocos2d::FileUtils::getInstance();
        if (fileUtils == nullptr) {
            return false;
        }

        const std::string jsonText = fileUtils->getStringFromFile(jsonPath);
        if (jsonText.empty()) {
            return false;
        }

        rapidjson::Document document;
        document.Parse(jsonText.c_str());
        if (document.HasParseError() || !document.IsObject()) {
            return false;
        }

        return parseAnimationClipFromDocument(document, clipIndex, clipData);
    }

    void reloadFromJson(const std::string &jsonPath)
    {
        if (scene_ == nullptr) {
            return;
        }

        if (loaded_root_ != nullptr) {
            loaded_root_->removeFromParent();
            loaded_root_ = nullptr;
        }

        loaded_root_ = loadFromJson(jsonPath);
        if (loaded_root_ == nullptr) {
            CCLOG("[RuntimePreview][Error] loadFromJson failed: %s", jsonPath.c_str());
            return;
        }

        scene_->addChild(loaded_root_);
        rebuildRuntimeNodeState();
        configureAnimationPlayback(jsonPath);
        CCLOG("[RuntimePreview][Info] Reloaded preview from: %s", jsonPath.c_str());
    }

    void rebuildRuntimeNodeState()
    {
        runtime_node_states_.clear();
        if (loaded_root_ == nullptr) {
            return;
        }
        collectRuntimeNodeStates(loaded_root_, "root", &runtime_node_states_);
    }

    void configureAnimationPlayback(const std::string &jsonPath)
    {
        active_clip_ = AnimationClipData{};
        playback_frame_ = 0;
        playback_accumulated_ms_ = 0.0;
        frame_duration_ms_ = 1000.0 / 60.0;
        playback_loop_ = active_config_.animationLoop;
        animation_playback_enabled_ = false;

        if (loaded_root_ == nullptr) {
            return;
        }

        AnimationClipData clip;
        if (!loadAnimationClip(jsonPath, active_config_.animationClipIndex, &clip)) {
            CCLOG("[RuntimePreview][Info] No animation clip data available; static preview only.");
            return;
        }

        active_clip_ = std::move(clip);
        frame_duration_ms_ = 1000.0 / static_cast<double>(active_clip_.fps);
        animation_playback_enabled_ = !active_clip_.keyframesByNode.empty() || !active_clip_.events.empty();
        if (!animation_playback_enabled_) {
            CCLOG("[RuntimePreview][Info] Animation clip has no timeline items; static preview only.");
            return;
        }

        for (const auto &track : active_clip_.keyframesByNode) {
            if (runtime_node_states_.find(track.first) == runtime_node_states_.end()) {
                CCLOG(
                    "[RuntimePreview][Warn] Animation keyframe node not found in runtime tree: %s",
                    track.first.c_str());
            }
        }

        applyAnimationFrame(playback_frame_, true);
        CCLOG(
            "[RuntimePreview][Info] Animation playback enabled: clip=%s fps=%d durationFrames=%d loop=%s",
            active_clip_.name.c_str(),
            active_clip_.fps,
            active_clip_.durationFrames,
            playback_loop_ ? "true" : "false");
    }

    void resetNodesToBaseState()
    {
        for (const auto &entry : runtime_node_states_) {
            const RuntimeNodeState &state = entry.second;
            if (state.node == nullptr) {
                continue;
            }
            state.node->setPosition(state.position);
            state.node->setScaleX(state.scaleX);
            state.node->setScaleY(state.scaleY);
            state.node->setRotation(state.rotation);
            state.node->setOpacity(state.opacity);
            state.node->setVisible(state.visible);
        }
    }

    std::unordered_map<std::string, KeyframeProperties> sampleAnimationOverrides(const AnimationClipData &clip, int frame) const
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

    void applyAnimationFrame(int frame, bool logEvents)
    {
        resetNodesToBaseState();

        const auto overrides = sampleAnimationOverrides(active_clip_, frame);
        for (const auto &entry : overrides) {
            auto nodeIt = runtime_node_states_.find(entry.first);
            if (nodeIt == runtime_node_states_.end() || nodeIt->second.node == nullptr) {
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

        if (!logEvents || active_clip_.events.empty()) {
            return;
        }
        for (const EventData &eventData : active_clip_.events) {
            if (eventData.frame == frame) {
                CCLOG(
                    "[RuntimePreview][Info] Animation event frame=%d name=%s",
                    frame,
                    eventData.name.c_str());
            }
        }
    }

    PreviewLaunchConfig launch_config_;
    PreviewLaunchConfig active_config_;
    long long applied_reload_sequence_ = -1;
    cocos2d::Scene *scene_ = nullptr;
    cocos2d::Node *loaded_root_ = nullptr;
    std::unordered_map<std::string, RuntimeNodeState> runtime_node_states_;
    AnimationClipData active_clip_;
    int playback_frame_ = 0;
    double playback_accumulated_ms_ = 0.0;
    double frame_duration_ms_ = 1000.0 / 60.0;
    bool playback_loop_ = true;
    bool animation_playback_enabled_ = false;
};

bool PreviewReloadController::init()
{
    if (!Node::init()) {
        return false;
    }

    schedule(CC_SCHEDULE_SELECTOR(PreviewReloadController::poll), kReloadPollIntervalSeconds);
    scheduleUpdate();
    return true;
}

void PreviewReloadController::poll(float)
{
    if (owner_ != nullptr) {
        owner_->reloadIfNeeded(control_file_path_);
    }
}

void PreviewReloadController::update(float dt)
{
    if (owner_ != nullptr) {
        owner_->tickAnimation(dt);
    }
}
}

int main(int argc, char **argv)
{
    PreviewLaunchConfig config;
    if (!parseArguments(argc, argv, &config)) {
        printUsage();
        return 1;
    }

    RuntimePreviewApplication app(config);
    return cocos2d::Application::getInstance()->run();
}
