#include "modules/document/document_storage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include "modules/document/document_state.h"
#include "modules/document/document_tree_builder.h"

namespace
{
constexpr int kSupportedFormatVersion = 1;

DocumentOperationResult makeFailureResult(const QString &message)
{
    DocumentOperationResult result;
    result.success = false;
    result.message = message;
    return result;
}

DocumentOperationResult makeSuccessResult(const QString &message)
{
    DocumentOperationResult result;
    result.success = true;
    result.message = message;
    return result;
}

QJsonObject createPaddingObject()
{
    QJsonObject object;
    object.insert("left", 0);
    object.insert("top", 0);
    object.insert("right", 0);
    object.insert("bottom", 0);
    return object;
}
}

QJsonObject DocumentStorage::createDefaultRootNode(int width, int height)
{
    QJsonObject transform;
    transform.insert("x", width / 2.0);
    transform.insert("y", height / 2.0);
    transform.insert("scaleX", 1.0);
    transform.insert("scaleY", 1.0);
    transform.insert("rotation", 0.0);

    QJsonObject size;
    size.insert("width", width);
    size.insert("height", height);

    QJsonObject anchor;
    anchor.insert("x", 0.5);
    anchor.insert("y", 0.5);

    QJsonObject rootNode;
    rootNode.insert("type", "Layout");
    rootNode.insert("name", "RootLayout");
    rootNode.insert("id", "root");
    rootNode.insert("tag", 0);
    rootNode.insert("transform", transform);
    rootNode.insert("size", size);
    rootNode.insert("anchor", anchor);
    rootNode.insert("visible", true);
    rootNode.insert("locked", false);
    rootNode.insert("opacity", 255);
    rootNode.insert("zOrder", 0);
    rootNode.insert("clippingEnabled", false);
    rootNode.insert("layoutType", "absolute");
    rootNode.insert("padding", createPaddingObject());
    rootNode.insert("children", QJsonArray{});
    rootNode.insert("customData", QJsonObject{});
    return rootNode;
}

DocumentOperationResult DocumentStorage::load(const QString &filePath, DocumentState *state)
{
    if (state == nullptr) {
        return makeFailureResult("DocumentState output pointer is null.");
    }

    QFile file(filePath);
    if (!file.exists()) {
        return makeFailureResult(QString("Document file not found: %1").arg(filePath));
    }

    if (!file.open(QIODevice::ReadOnly)) {
        return makeFailureResult(QString("Failed to open document file: %1").arg(filePath));
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();

    if (parseError.error != QJsonParseError::NoError) {
        return makeFailureResult(QString("Failed to parse document JSON: %1").arg(parseError.errorString()));
    }

    if (!document.isObject()) {
        return makeFailureResult("Document root must be a JSON object.");
    }

    const QJsonObject object = document.object();
    if (!object.contains("formatVersion") || !object.value("formatVersion").isDouble()) {
        return makeFailureResult("Document is missing a valid formatVersion.");
    }

    if (!object.contains("designResolution") || !object.value("designResolution").isObject()) {
        return makeFailureResult("Document is missing a valid designResolution.");
    }

    if (!object.contains("rootNode") || !object.value("rootNode").isObject()) {
        return makeFailureResult("Document is missing a valid rootNode.");
    }

    const int formatVersion = object.value("formatVersion").toInt();
    if (formatVersion != kSupportedFormatVersion) {
        return makeFailureResult(QString("Unsupported formatVersion: %1").arg(formatVersion));
    }

    const QJsonObject designResolution = object.value("designResolution").toObject();
    if (!designResolution.contains("width") || !designResolution.value("width").isDouble() ||
        !designResolution.contains("height") || !designResolution.value("height").isDouble()) {
        return makeFailureResult("designResolution must contain numeric width and height.");
    }

    DocumentState loadedState;
    loadedState.isOpen = true;
    loadedState.isDirty = false;
    loadedState.currentFilePath = QFileInfo(filePath).absoluteFilePath();
    loadedState.formatVersion = formatVersion;
    loadedState.designWidth = designResolution.value("width").toInt();
    loadedState.designHeight = designResolution.value("height").toInt();
    loadedState.animations = object.value("animations").toArray();
    loadedState.rootNode = object.value("rootNode").toObject();
    loadedState.rootNodeModel = DocumentTreeBuilder::buildTree(loadedState.rootNode);

    *state = loadedState;
    return makeSuccessResult(QString("Document opened: %1").arg(loadedState.currentFilePath));
}

DocumentOperationResult DocumentStorage::save(const QString &filePath, const DocumentState &state)
{
    if (!state.isOpen) {
        return makeFailureResult("There is no open document to save.");
    }

    const QFileInfo fileInfo(filePath);
    QDir directory = fileInfo.absoluteDir();
    if (!directory.exists() && !QDir().mkpath(directory.absolutePath())) {
        return makeFailureResult(QString("Failed to create document directory: %1").arg(directory.absolutePath()));
    }

    QJsonObject designResolution;
    designResolution.insert("width", state.designWidth);
    designResolution.insert("height", state.designHeight);

    QJsonObject object;
    object.insert("formatVersion", state.formatVersion);
    object.insert("designResolution", designResolution);
    object.insert("animations", state.animations);
    object.insert("rootNode", state.rootNode);

    QFile file(fileInfo.absoluteFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return makeFailureResult(QString("Failed to open document for writing: %1").arg(file.fileName()));
    }

    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    file.close();

    return makeSuccessResult(QString("Document saved: %1").arg(fileInfo.absoluteFilePath()));
}
