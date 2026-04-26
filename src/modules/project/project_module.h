#pragma once

#include <QString>

#include "modules/project/project_config.h"
#include "modules/project/project_operation_result.h"
#include "modules/project/project_state.h"

class ProjectModule
{
public:
    ProjectModule();

    ProjectOperationResult createProject(const QString &projectRootPath);
    ProjectOperationResult openProject(const QString &projectRootPath);
    ProjectOperationResult updateProjectConfig(const ProjectConfig &config);

    const ProjectState &state() const;
    ProjectConfig currentConfig() const;
    bool hasOpenProject() const;
    QString projectName() const;
    QString projectRootPath() const;
    QString projectConfigPath() const;
    QString resourceRootPath() const;
    QString uiRootPath() const;
    QString exportRootPath() const;
    bool resourceRootAvailable() const;
    bool exportRootAvailable() const;

    void clear();

private:
    ProjectState buildState(const QString &projectRootPath, const ProjectConfig &config) const;

    ProjectState state_;
};
