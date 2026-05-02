#include "ui/main_window.h"

#include <QFile>
#include <QJsonDocument>
#include <QMessageBox>

#include <algorithm>

#include "app/application_context.h"
#include "modules/document/node_model.h"

void MainWindow::showDocumentChangeDiff()
{
    const auto &documentModule = context_.documentModule();
    if (!documentModule.hasOpenDocument()) {
        return;
    }

    QJsonObject designResolution;
    QJsonObject currentObject;
    currentObject.insert("formatVersion", documentModule.formatVersion());
    if (documentModule.isSceneDocument()) {
        designResolution.insert("width", documentModule.designWidth());
        designResolution.insert("height", documentModule.designHeight());
        currentObject.insert("designResolution", designResolution);
    } else {
        currentObject.insert("type", "Prefab");
        currentObject.insert("name", documentModule.assetName());
    }
    currentObject.insert("animations", documentModule.animations());
    const NodeModel *rootNode = documentModule.rootNodeModel();
    if (rootNode != nullptr) {
        currentObject.insert("rootNode", rootNode->rawObject);
    }
    const QString currentJson = QString::fromUtf8(QJsonDocument(currentObject).toJson(QJsonDocument::Indented));

    QString savedJson;
    if (!documentModule.currentFilePath().isEmpty()) {
        QFile file(documentModule.currentFilePath());
        if (file.open(QIODevice::ReadOnly)) {
            savedJson = QString::fromUtf8(file.readAll());
            file.close();
        }
    }

    const QStringList currentLines = currentJson.split('\n');
    const QStringList savedLines = savedJson.split('\n');
    int changedLines = 0;
    const int lineCount = std::max(currentLines.size(), savedLines.size());
    for (int i = 0; i < lineCount; ++i) {
        const QString currentLine = i < currentLines.size() ? currentLines.at(i) : QString();
        const QString savedLine = i < savedLines.size() ? savedLines.at(i) : QString();
        if (currentLine != savedLine) {
            ++changedLines;
        }
    }

    QMessageBox::information(
        this,
        tr("Document Change Diff"),
        documentModule.currentFilePath().isEmpty()
            ? tr("Current document has not been saved yet. Current JSON lines: %1.").arg(currentLines.size())
            : tr("Changed line slots: %1. Current lines: %2. Saved lines: %3.")
                  .arg(changedLines)
                  .arg(currentLines.size())
                  .arg(savedLines.size()));
}
