#include "modules/document/document_storage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>
#include <utility>

#include "modules/document/document_state.h"
#include "modules/document/document_node_factory.h"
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

QJsonArray normalizedAnimations(const QJsonArray &source)
{
    static const QSet<QString> kSupportedCurves = {
        QStringLiteral("Linear"),
        QStringLiteral("InSine"),
        QStringLiteral("OutSine"),
        QStringLiteral("InOutSine"),
        QStringLiteral("InQuad"),
        QStringLiteral("OutQuad"),
        QStringLiteral("InOutQuad"),
        QStringLiteral("InCubic"),
        QStringLiteral("OutCubic"),
        QStringLiteral("InOutCubic"),
        QStringLiteral("InQuart"),
        QStringLiteral("OutQuart"),
        QStringLiteral("InOutQuart"),
        QStringLiteral("InQuint"),
        QStringLiteral("OutQuint"),
        QStringLiteral("InOutQuint"),
        QStringLiteral("InExpo"),
        QStringLiteral("OutExpo"),
        QStringLiteral("InOutExpo"),
        QStringLiteral("InCirc"),
        QStringLiteral("OutCirc"),
        QStringLiteral("InOutCirc"),
        QStringLiteral("InBack"),
        QStringLiteral("OutBack"),
        QStringLiteral("InOutBack"),
        QStringLiteral("InBounce"),
        QStringLiteral("OutBounce"),
        QStringLiteral("InOutBounce"),
        QStringLiteral("InElastic"),
        QStringLiteral("OutElastic"),
        QStringLiteral("InOutElastic")};
    const auto normalizeCurve = [](const QString &curve) {
        const QString trimmed = curve.trimmed();
        return kSupportedCurves.contains(trimmed) ? trimmed : QStringLiteral("Linear");
    };

    const auto normalizeKeyframes = [&normalizeCurve](const QJsonArray &sourceKeyframes) {
        QJsonArray keyframes;
        for (const QJsonValue &keyframeValue : sourceKeyframes) {
            if (!keyframeValue.isObject()) {
                continue;
            }

            QJsonObject keyframe = keyframeValue.toObject();
            keyframe.insert("curve", normalizeCurve(keyframe.value("curve").toString("Linear")));
            keyframes.push_back(keyframe);
        }
        return keyframes;
    };

    QJsonArray animations;
    for (const QJsonValue &value : source) {
        if (value.isObject()) {
            QJsonObject animation = value.toObject();
            if (animation.value("keyframes").isArray()) {
                animation.insert("keyframes", normalizeKeyframes(animation.value("keyframes").toArray()));
            }
            animations.push_back(animation);
        }
    }
    return animations;
}

QJsonObject normalizedLegacyPrefabRootNode(const QJsonObject &object)
{
    if (object.value("rootNode").isObject()) {
        return object.value("rootNode").toObject();
    }

    const QJsonArray nodes = object.value("nodes").toArray();
    if (!nodes.isEmpty() && nodes.first().isObject()) {
        return nodes.first().toObject();
    }

    if (object.value("type").isString() &&
        DocumentNodeFactory::isSupportedNodeType(object.value("type").toString())) {
        return object;
    }

    return QJsonObject();
}

QString normalizeResourcePathValue(const QString &value)
{
    QString normalized = QDir::cleanPath(value.trimmed());
    normalized.replace('\\', '/');
    return normalized;
}

bool isPathOutsideResourceRoot(const QString &value)
{
    return value == ".." || value.startsWith("../");
}

QStringList resourceFieldNames()
{
    return {
        "resource",
        "resourceAtlas",
        "normalResource",
        "normalResourceAtlas",
        "pressedResource",
        "pressedResourceAtlas",
        "disabledResource",
        "disabledResourceAtlas",
        "backgroundResource",
        "backgroundResourceAtlas",
        "backgroundSelectedResource",
        "backgroundSelectedResourceAtlas",
        "crossResource",
        "crossResourceAtlas",
        "backgroundDisabledResource",
        "backgroundDisabledResourceAtlas",
        "crossDisabledResource",
        "crossDisabledResourceAtlas",
        "barResource",
        "barResourceAtlas",
        "progressResource",
        "progressResourceAtlas",
        "thumbResource",
        "thumbResourceAtlas",
        "plistResource",
        "textureResource"};
}

bool validateResourcePaths(const QJsonObject &nodeObject, const QString &nodeId, QString *errorMessage)
{
    for (const QString &fieldName : resourceFieldNames()) {
        if (!nodeObject.contains(fieldName) || !nodeObject.value(fieldName).isString()) {
            continue;
        }

        const QString normalizedPath = normalizeResourcePathValue(nodeObject.value(fieldName).toString());
        if (normalizedPath.isEmpty()) {
            continue;
        }

        if (QDir::isAbsolutePath(normalizedPath)) {
            if (errorMessage != nullptr) {
                *errorMessage = QString("Node %1 field %2 uses an absolute resource path: %3")
                                    .arg(nodeId, fieldName, normalizedPath);
            }
            return false;
        }

        if (isPathOutsideResourceRoot(normalizedPath)) {
            if (errorMessage != nullptr) {
                *errorMessage = QString("Node %1 field %2 points outside resourceRoot: %3")
                                    .arg(nodeId, fieldName, normalizedPath);
            }
            return false;
        }
    }

    const QJsonArray children = nodeObject.value("children").toArray();
    for (int i = 0; i < children.size(); ++i) {
        if (!children.at(i).isObject()) {
            continue;
        }

        const QString childNodeId = QString("%1/%2").arg(nodeId).arg(i);
        if (!validateResourcePaths(children.at(i).toObject(), childNodeId, errorMessage)) {
            return false;
        }
    }

    return true;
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
    rootNode.insert("cascadeOpacityEnabled", false);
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

    const int formatVersion = object.value("formatVersion").toInt();
    if (formatVersion != kSupportedFormatVersion) {
        return makeFailureResult(QString("Unsupported formatVersion: %1").arg(formatVersion));
    }

    const QString absoluteFilePath = QFileInfo(filePath).absoluteFilePath();
    const QString type = object.value("type").toString();
    const bool isLegacyTemplate = type == "ComponentTemplate" || type == "NodeFragment";
    const bool isPrefab =
        type == "Prefab" ||
        isLegacyTemplate ||
        filePath.endsWith(".prefab.json", Qt::CaseInsensitive) ||
        filePath.endsWith(".component.json", Qt::CaseInsensitive) ||
        filePath.endsWith(".fragment.json", Qt::CaseInsensitive);
    const DocumentAssetKind assetKind = isPrefab ? DocumentAssetKind::Prefab : DocumentAssetKind::Scene;
    const QString assetName = object.value("name").toString(QFileInfo(filePath).completeBaseName());

    int designWidth = 1280;
    int designHeight = 720;
    QJsonArray animations;
    QJsonObject rootNode;

    if (assetKind == DocumentAssetKind::Prefab) {
        const QJsonObject normalizedRootNode = normalizedLegacyPrefabRootNode(object);
        if (normalizedRootNode.isEmpty()) {
            return makeFailureResult("Prefab is missing a valid rootNode.");
        }

        designWidth = object.value("designResolution").toObject().value("width").toInt(1280);
        designHeight = object.value("designResolution").toObject().value("height").toInt(720);
        animations = normalizedAnimations(object.value("animations").toArray());
        rootNode = normalizedRootNode;
    } else {
        if (!object.contains("designResolution") || !object.value("designResolution").isObject()) {
            return makeFailureResult("Document is missing a valid designResolution.");
        }

        if (!object.contains("rootNode") || !object.value("rootNode").isObject()) {
            return makeFailureResult("Document is missing a valid rootNode.");
        }

        const QJsonObject designResolution = object.value("designResolution").toObject();
        if (!designResolution.contains("width") || !designResolution.value("width").isDouble() ||
            !designResolution.contains("height") || !designResolution.value("height").isDouble()) {
            return makeFailureResult("designResolution must contain numeric width and height.");
        }

        designWidth = designResolution.value("width").toInt();
        designHeight = designResolution.value("height").toInt();
        animations = normalizedAnimations(object.value("animations").toArray());
        rootNode = object.value("rootNode").toObject();
    }

    state->isOpen = true;
    state->isDirty = false;
    state->assetKind = assetKind;
    state->currentFilePath = absoluteFilePath;
    state->assetName = assetName;
    state->formatVersion = formatVersion;
    state->designWidth = designWidth;
    state->designHeight = designHeight;
    state->animations = std::move(animations);
    state->rootNode = std::move(rootNode);
    state->rootNodeSnapshot = QJsonDocument(state->rootNode).toJson(QJsonDocument::Compact);
    state->rootNodeModel = DocumentTreeBuilder::buildTree(state->rootNode);
    state->selection = SelectionState{};

    return makeSuccessResult(QString("Document opened: %1").arg(state->currentFilePath));
}

DocumentOperationResult DocumentStorage::save(const QString &filePath, const DocumentState &state)
{
    if (!state.isOpen) {
        return makeFailureResult("There is no open document to save.");
    }

    QString resourceValidationError;
    if (!validateResourcePaths(state.rootNode, "root", &resourceValidationError)) {
        return makeFailureResult(QString("Document contains invalid resource path. %1").arg(resourceValidationError));
    }

    const QFileInfo fileInfo(filePath);
    QDir directory = fileInfo.absoluteDir();
    if (!directory.exists() && !QDir().mkpath(directory.absolutePath())) {
        return makeFailureResult(QString("Failed to create document directory: %1").arg(directory.absolutePath()));
    }

    QJsonObject designResolution;
    designResolution.insert("width", state.designWidth);
    designResolution.insert("height", state.designHeight);

    const QJsonArray normalizedOutputAnimations = normalizedAnimations(state.animations);

    QJsonObject object;
    object.insert("formatVersion", state.formatVersion);
    object.insert("rootNode", state.rootNode);
    if (state.assetKind == DocumentAssetKind::Prefab) {
        object.insert("type", "Prefab");
        object.insert("name", state.assetName.isEmpty() ? QFileInfo(fileInfo.absoluteFilePath()).completeBaseName() : state.assetName);
        object.insert("animations", normalizedOutputAnimations);
        object.insert("designResolution", designResolution);
    } else {
        object.insert("designResolution", designResolution);
        object.insert("animations", normalizedOutputAnimations);
    }

    QFile file(fileInfo.absoluteFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return makeFailureResult(QString("Failed to open document for writing: %1").arg(file.fileName()));
    }

    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    file.close();

    return makeSuccessResult(QString("Document saved: %1").arg(fileInfo.absoluteFilePath()));
}
