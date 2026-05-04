#include "runtime/cocos2d-x/CocosUIAnimationRuntime.h"
#include "runtime/cocos2d-x/CocosUIJsonLoader.h"

#include "cocos2d.h"
#include "rapidjson/document.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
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
        if (animation_player_ == nullptr || !animation_player_->isPlaying()) {
            return;
        }

        animation_player_->advance(dt);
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

    void reloadFromJson(const std::string &jsonPath)
    {
        if (scene_ == nullptr) {
            return;
        }

        if (animation_player_ != nullptr) {
            animation_player_->removeFromParent();
            animation_player_ = nullptr;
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

        animation_player_ = cocoseditor::createAnimationPlayer(loaded_root_, jsonPath);
        if (animation_player_ != nullptr) {
            loaded_root_->addChild(animation_player_);
            animation_player_->setAutoAdvanceEnabled(false);
            animation_player_->setEventCallback([](const cocoseditor::UIAnimationEvent &event) {
                CCLOG(
                    "[RuntimePreview][Info] Animation event clip=%s frame=%d name=%s payload=%s",
                    event.clipName.c_str(),
                    event.frame,
                    event.name.c_str(),
                    event.payloadJson.c_str());
            });
            if (animation_player_->play(active_config_.animationClipIndex, active_config_.animationLoop)) {
                CCLOG(
                    "[RuntimePreview][Info] Animation playback started clipIndex=%d loop=%s",
                    active_config_.animationClipIndex,
                    active_config_.animationLoop ? "true" : "false");
            } else {
                CCLOG("[RuntimePreview][Info] No playable animation clip data; static preview only.");
            }
        } else {
            CCLOG("[RuntimePreview][Info] Animation player unavailable; static preview only.");
        }

        CCLOG("[RuntimePreview][Info] Reloaded preview from: %s", jsonPath.c_str());
    }

    PreviewLaunchConfig launch_config_;
    PreviewLaunchConfig active_config_;
    long long applied_reload_sequence_ = -1;
    cocos2d::Scene *scene_ = nullptr;
    cocos2d::Node *loaded_root_ = nullptr;
    cocoseditor::UIAnimationPlayer *animation_player_ = nullptr;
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
