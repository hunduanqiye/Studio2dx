#pragma once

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

private:
    ProjectModule project_module_;
    DocumentModule document_module_;
};
