#pragma once

#include <QString>

#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"
#include "modules/document/selection_state.h"
#include "modules/document/document_state.h"

class DocumentModule
{
public:
    DocumentModule();

    DocumentOperationResult newDocument();
    DocumentOperationResult openDocument(const QString &filePath);
    DocumentOperationResult saveDocument(const QString &filePath = QString());

    const DocumentState &state() const;
    bool hasOpenDocument() const;
    bool isDirty() const;
    QString currentFilePath() const;
    int formatVersion() const;
    int designWidth() const;
    int designHeight() const;
    QString displayName() const;
    const NodeModel *rootNodeModel() const;
    const NodeModel *selectedNode() const;
    const SelectionState &selection() const;

    bool selectSingleNode(const QString &nodeId);
    void clearSelection();

    void clear();

private:
    const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId) const;
    void initializeSelection();

    DocumentState state_;
};
