#include "app/application_context.h"

ApplicationContext::ApplicationContext()
    : command_module_(document_module_)
{
}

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

CommandModule &ApplicationContext::commandModule()
{
    return command_module_;
}

const CommandModule &ApplicationContext::commandModule() const
{
    return command_module_;
}
