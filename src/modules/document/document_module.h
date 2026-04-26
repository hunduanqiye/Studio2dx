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

    DocumentOperationResult addChildNode(const QString &parentNodeId, const QString &type);
    DocumentOperationResult renameNode(const QString &nodeId, const QString &newName);
    DocumentOperationResult deleteNode(const QString &nodeId);

    bool selectSingleNode(const QString &nodeId);
    void clearSelection();

    void clear();

private:
    bool renameNodeInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth, const QString &newName);
    bool addChildNodeInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth, const QJsonObject &childObject);
    bool deleteNodeInObject(QJsonObject *nodeObject, const QStringList &pathParts, int depth);
    int childCountAtNode(const QJsonObject &nodeObject, const QStringList &pathParts, int depth) const;
    QString parentNodeId(const QString &nodeId) const;
    QString rebuildDocumentTree(const QString &preferredSelectionNodeId = QString());
    bool nodeExists(const QString &nodeId) const;
    const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId) const;
    void initializeSelection();

    DocumentState state_;
};
