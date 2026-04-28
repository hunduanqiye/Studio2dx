#pragma once

#include <QString>

struct ProjectConfig
{
    int projectVersion = 1;
    QString projectName;
    QString resourceRoot = "res";
    QString uiRoot = "res";
    QString exportRoot = "export";
};
