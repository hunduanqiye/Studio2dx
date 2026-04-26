#pragma once

#include <QString>

struct ProjectState
{
    bool isOpen = false;
    QString projectName;
    QString projectRootPath;
    QString projectConfigPath;
    QString resourceRootPath;
    QString uiRootPath;
    QString exportRootPath;
    bool resourceRootAvailable = false;
    bool exportRootAvailable = false;
};
