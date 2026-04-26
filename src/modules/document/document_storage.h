#pragma once

#include <QJsonObject>
#include <QString>

#include "modules/document/document_operation_result.h"

struct DocumentState;

class DocumentStorage
{
public:
    static QJsonObject createDefaultRootNode(int width, int height);

    static DocumentOperationResult load(const QString &filePath, DocumentState *state);
    static DocumentOperationResult save(const QString &filePath, const DocumentState &state);
};
