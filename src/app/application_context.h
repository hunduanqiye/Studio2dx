#pragma once

#include "modules/command/command_module.h"
#include "modules/document/document_module.h"
#include "modules/project/project_module.h"

class ApplicationContext
{
public:
    ApplicationContext();

    ProjectModule &projectModule();
    const ProjectModule &projectModule() const;

    DocumentModule &documentModule();
    const DocumentModule &documentModule() const;

    CommandModule &commandModule();
    const CommandModule &commandModule() const;

private:
    ProjectModule project_module_;
    DocumentModule document_module_;
    CommandModule command_module_;
};
