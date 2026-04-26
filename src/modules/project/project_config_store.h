#pragma once

#include <QString>

#include "modules/project/project_config.h"
#include "modules/project/project_operation_result.h"

class ProjectConfigStore
{
public:
    static QString configDirectoryName();
    static QString configFileName();
    static QString configDirectoryPath(const QString &projectRootPath);
    static QString configFilePath(const QString &projectRootPath);

    static ProjectOperationResult save(const QString &projectRootPath, const ProjectConfig &config);
    static ProjectOperationResult load(const QString &projectRootPath, ProjectConfig *config);

    static QString normalizeRelativePath(const QString &path);
};
