#pragma once

#include "cocos2d.h"

#include <functional>
#include <string>

namespace cocoseditor
{
struct UIAnimationEvent
{
    std::string clipName;
    int frame = 0;
    std::string name;
    std::string payloadJson;
};

class UIAnimationPlayer;

UIAnimationPlayer *createAnimationPlayer(cocos2d::Node *rootNode, const std::string &jsonPath);

class UIAnimationPlayer : public cocos2d::Node
{
public:
    using EventCallback = std::function<void(const UIAnimationEvent &)>;

    static UIAnimationPlayer *create(cocos2d::Node *rootNode, const std::string &jsonPath);
    ~UIAnimationPlayer() override;

    bool play(int clipIndex, bool loop);
    bool play(const std::string &clipName, bool loop);
    void pause();
    void resume();
    void stop(bool resetToBaseState = true);
    bool seek(int frame);
    void advance(float dt);
    void setAutoAdvanceEnabled(bool enabled);
    bool isAutoAdvanceEnabled() const;

    bool isPlaying() const;
    bool isPaused() const;
    int currentFrame() const;
    int currentClipIndex() const;
    const std::string &currentClipName() const;

    void setEventCallback(EventCallback callback);

private:
    UIAnimationPlayer() = default;
    bool initWithConfig(cocos2d::Node *rootNode, const std::string &jsonPath);
    void update(float dt) override;
};
}
