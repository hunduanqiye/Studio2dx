#include "runtime/cocos2d-x/CocosUIJsonLoader.h"

#include "cocos2d.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace
{
struct PreviewLaunchConfig
{
    std::string jsonPath;
    std::string resourceRootPath;
    int designWidth = 1280;
    int designHeight = 720;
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

std::string directoryPathFromFilePath(const std::string &path)
{
    const std::string::size_type slashIndex = path.find_last_of("/\\");
    if (slashIndex == std::string::npos) {
        return std::string();
    }

    return path.substr(0, slashIndex);
}

void printUsage()
{
    std::fprintf(
        stderr,
        "Usage: CocosRuntimePreview --json <path> [--resource-root <path>] [--width <number>] [--height <number>]\n");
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

        return false;
    }

    return !config->jsonPath.empty();
}

class RuntimePreviewApplication final : public cocos2d::Application
{
public:
    explicit RuntimePreviewApplication(PreviewLaunchConfig config)
        : config_(std::move(config))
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
        glView->setDesignResolutionSize(
            static_cast<float>(config_.designWidth),
            static_cast<float>(config_.designHeight),
            ResolutionPolicy::SHOW_ALL);

        auto *fileUtils = cocos2d::FileUtils::getInstance();
        if (fileUtils != nullptr) {
            std::vector<std::string> searchPaths;
            if (!config_.resourceRootPath.empty()) {
                searchPaths.push_back(config_.resourceRootPath);
            }
            const std::string jsonDirectory = directoryPathFromFilePath(config_.jsonPath);
            if (!jsonDirectory.empty() && jsonDirectory != config_.resourceRootPath) {
                searchPaths.push_back(jsonDirectory);
            }

            const std::vector<std::string> existingPaths = fileUtils->getSearchPaths();
            searchPaths.insert(searchPaths.end(), existingPaths.begin(), existingPaths.end());
            fileUtils->setSearchPaths(searchPaths);
        }

        director->setAnimationInterval(1.0F / 60.0F);

        auto *scene = cocos2d::Scene::create();
        cocos2d::Node *root = loadFromJson(config_.jsonPath);
        if (root != nullptr) {
            scene->addChild(root);
        } else {
            CCLOG("[RuntimePreview][Error] loadFromJson failed: %s", config_.jsonPath.c_str());
        }

        director->runWithScene(scene);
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

private:
    PreviewLaunchConfig config_;
};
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
