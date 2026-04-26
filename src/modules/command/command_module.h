#pragma once

#include <QString>

#include "modules/document/document_operation_result.h"

class DocumentModule;

class CommandModule
{
public:
    explicit CommandModule(DocumentModule &documentModule);

    DocumentOperationResult moveNode(const QString &nodeId, double x, double y);

private:
    DocumentModule &document_module_;
};
