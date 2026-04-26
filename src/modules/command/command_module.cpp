#include "modules/command/command_module.h"

#include "modules/document/document_module.h"

CommandModule::CommandModule(DocumentModule &documentModule)
    : document_module_(documentModule)
{
}

DocumentOperationResult CommandModule::moveNode(const QString &nodeId, double x, double y)
{
    return document_module_.setNodePosition(nodeId, x, y);
}
