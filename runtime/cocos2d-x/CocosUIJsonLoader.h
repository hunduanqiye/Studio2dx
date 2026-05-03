#pragma once

#include "CocosUIAnimationRuntime.h"

#include <string>

namespace cocos2d
{
class Node;
}

namespace cocoseditor
{
cocos2d::Node *loadFromJson(const std::string &path);
cocos2d::Node *instantiatePrefab(const std::string &path);
}

cocos2d::Node *loadFromJson(const std::string &path);
cocos2d::Node *instantiatePrefab(const std::string &path);
