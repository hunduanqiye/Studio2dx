#include "app/application_context.h"

ApplicationContext::ApplicationContext() = default;

ProjectModule &ApplicationContext::projectModule()
{
    return project_module_;
}

const ProjectModule &ApplicationContext::projectModule() const
{
    return project_module_;
}

DocumentModule &ApplicationContext::documentModule()
{
    return document_module_;
}

const DocumentModule &ApplicationContext::documentModule() const
{
    return document_module_;
}
