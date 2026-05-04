#pragma once

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

#include "modules/document/document_module.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_state.h"
#include "modules/document/document_storage.h"
#include "modules/document/node_model.h"
#include "ui/editor_widget_helpers.h"
#include "ui/resource_panel_helpers.h"

constexpr int kWorkspaceStateVersion = 1;
constexpr int kWorkspaceLayoutSchemaVersion = 1;
constexpr int kRuntimePreviewResolutionUpperBound = 32767;
constexpr char kPreviewResolutionModeSettingsKey[] = "preview/runtimeResolutionMode";
constexpr char kPreviewResolutionPresetIdSettingsKey[] = "preview/runtimeResolutionPresetId";
constexpr char kPreviewResolutionPresetWidthSettingsKey[] = "preview/runtimeResolutionPresetWidth";
constexpr char kPreviewResolutionPresetHeightSettingsKey[] = "preview/runtimeResolutionPresetHeight";
constexpr char kPreviewResolutionCustomWidthSettingsKey[] = "preview/runtimeResolutionCustomWidth";
constexpr char kPreviewResolutionCustomHeightSettingsKey[] = "preview/runtimeResolutionCustomHeight";
constexpr char kResourceRightPaneViewModeSettingsKey[] = "resource/rightPaneViewMode";

namespace
{
bool safeModeEnabled()
{
    const QString value = qEnvironmentVariable("COCOSEDITOR_SAFE_MODE").trimmed().toLower();
    return value == "1" || value == "true" || value == "yes" || value == "on";
}

QScrollArea *wrapWithScrollArea(
    QWidget *content,
    QWidget *parent,
    Qt::ScrollBarPolicy horizontalPolicy)
{
    auto *scrollArea = new QScrollArea(parent);
    scrollArea->setWidgetResizable(true);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setHorizontalScrollBarPolicy(horizontalPolicy);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content);
    return scrollArea;
}

constexpr int kTimelineKindRole = Qt::UserRole + 1;
constexpr int kTimelineFrameRole = Qt::UserRole + 2;
constexpr int kTimelineNodeIdRole = Qt::UserRole + 3;
constexpr int kTemplatePathRole = Qt::UserRole + 11;
constexpr int kTemplateKindRole = Qt::UserRole + 12;

bool isProtectedProjectPath(
    const QString &projectRootPath,
    const QString &projectConfigPath,
    const QString &absolutePath)
{
    const QString normalizedProjectRoot = QDir::cleanPath(QFileInfo(projectRootPath).absoluteFilePath());
    const QString normalizedPath = QDir::cleanPath(QFileInfo(absolutePath).absoluteFilePath());
    if (normalizedPath == normalizedProjectRoot) {
        return true;
    }

    const QString relativePath = QDir(normalizedProjectRoot).relativeFilePath(normalizedPath);
    if (relativePath == ".cocoseditor" ||
        relativePath.startsWith(".cocoseditor/") ||
        relativePath.startsWith(".cocoseditor\\")) {
        return true;
    }

    return normalizedPath == QDir::cleanPath(QFileInfo(projectConfigPath).absoluteFilePath());
}

QString createDefaultUiDocumentFile(const QString &targetDirectoryPath)
{
    const QDir targetDirectory(targetDirectoryPath);
    if (!targetDirectory.exists() && !QDir().mkpath(targetDirectory.absolutePath())) {
        return QString();
    }

    QString targetFilePath;
    for (int suffix = 0; suffix < 10000; ++suffix) {
        const QString fileName = suffix == 0
                                     ? QStringLiteral("NewScene.scene.json")
                                     : QString("NewScene_%1.scene.json").arg(suffix);
        const QString candidatePath = targetDirectory.filePath(fileName);
        if (!QFileInfo::exists(candidatePath)) {
            targetFilePath = candidatePath;
            break;
        }
    }

    if (targetFilePath.isEmpty()) {
        return QString();
    }

    QJsonObject designResolution;
    designResolution.insert("width", 1280);
    designResolution.insert("height", 720);

    QJsonObject documentObject;
    documentObject.insert("formatVersion", 1);
    documentObject.insert("designResolution", designResolution);
    documentObject.insert("animations", QJsonArray{});
    documentObject.insert("rootNode", DocumentStorage::createDefaultRootNode(1280, 720));

    QFile targetFile(targetFilePath);
    if (!targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return QString();
    }

    targetFile.write(QJsonDocument(documentObject).toJson(QJsonDocument::Indented));
    targetFile.close();
    return QFileInfo(targetFilePath).absoluteFilePath();
}

QString hierarchyParentNodeId(DocumentModule &documentModule)
{
    const NodeModel *selectedNode = documentModule.selectedNode();
    if (selectedNode != nullptr && !selectedNode->nodeId.trimmed().isEmpty()) {
        return selectedNode->nodeId;
    }

    const NodeModel *rootNode = documentModule.rootNodeModel();
    if (rootNode != nullptr && !rootNode->nodeId.trimmed().isEmpty()) {
        return rootNode->nodeId;
    }

    return QStringLiteral("root");
}

QStringList availableCreateNodeTypes()
{
    QStringList types = DocumentNodeFactory::supportedNodeTypes();
    QSet<QString> knownTypes(types.begin(), types.end());
    const QStringList customTypes = QSettings().value("customControlTypes").toStringList();
    for (const QString &customTypeRaw : customTypes) {
        const QString customType = customTypeRaw.trimmed();
        if (customType.isEmpty()) {
            continue;
        }

        const QString typeKey = QString("Custom:%1").arg(customType);
        if (!knownTypes.contains(typeKey)) {
            types.push_back(typeKey);
            knownTypes.insert(typeKey);
        }
    }

    return types;
}

QString safeTemplateBaseName(QString name)
{
    name = name.trimmed();
    if (name.isEmpty()) {
        name = QStringLiteral("ComponentTemplate");
    }

    for (QChar &character : name) {
        if (!character.isLetterOrNumber() && character != '_' && character != '-') {
            character = '_';
        }
    }

    return name;
}

QString safePrefabBaseName(QString name)
{
    name = name.trimmed();
    if (name.isEmpty()) {
        name = QStringLiteral("Prefab");
    }

    for (QChar &character : name) {
        if (!character.isLetterOrNumber() && character != '_' && character != '-') {
            character = '_';
        }
    }

    return name;
}

QString normalizedProjectRelativePath(const QString &projectRootPath, const QString &filePath)
{
    QString path = QDir(projectRootPath).relativeFilePath(filePath);
    path = QDir::cleanPath(path);
    path.replace('\\', '/');
    return path;
}

QJsonObject nodeObjectWithTemplateInstance(
    QJsonObject nodeObject,
    const QString &sourcePath,
    const QString &templateType,
    int nodeIndex)
{
    QJsonObject instanceObject;
    instanceObject.insert("sourcePath", sourcePath);
    instanceObject.insert("templateType", templateType);
    instanceObject.insert("nodeIndex", nodeIndex);

    QJsonObject customData = nodeObject.value("customData").toObject();
    customData.insert("templateInstance", instanceObject);
    nodeObject.insert("customData", customData);
    return nodeObject;
}

QString workspaceScriptPath(const QString &scriptName)
{
    const QStringList candidates = {
        QDir::current().absoluteFilePath(scriptName),
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QString("../%1").arg(scriptName)),
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QString("../../%1").arg(scriptName))};
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return QFileInfo(candidate).absoluteFilePath();
        }
    }

    return QFileInfo(QDir::current().absoluteFilePath(scriptName)).absoluteFilePath();
}

QString runtimePreviewExecutableName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("CocosRuntimePreview.exe");
#else
    return QStringLiteral("CocosRuntimePreview");
#endif
}

QString runtimePreviewProgramPath()
{
    const QString executableName = runtimePreviewExecutableName();
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QStringList candidates = {
        appDir.filePath(executableName),
        appDir.filePath(QString("../%1").arg(executableName)),
        appDir.filePath(QString("../../%1").arg(executableName))};
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return QFileInfo(candidate).absoluteFilePath();
        }
    }

    return QFileInfo(candidates.front()).absoluteFilePath();
}

const NodeModel *findNodeById(const NodeModel &node, const QString &nodeId)
{
    if (node.nodeId == nodeId) {
        return &node;
    }

    for (const NodeModel &child : node.children) {
        const NodeModel *match = findNodeById(child, nodeId);
        if (match != nullptr) {
            return match;
        }
    }

    return nullptr;
}

const NodeModel *findParentNodeById(const NodeModel &node, const QString &nodeId)
{
    for (const NodeModel &child : node.children) {
        if (child.nodeId == nodeId) {
            return &node;
        }

        const NodeModel *match = findParentNodeById(child, nodeId);
        if (match != nullptr) {
            return match;
        }
    }

    return nullptr;
}

QJsonObject createDefaultAnimationClip()
{
    QJsonObject clip;
    clip.insert("name", "Default");
    clip.insert("fps", 60);
    clip.insert("durationFrames", 120);
    clip.insert("keyframes", QJsonArray{});
    clip.insert("events", QJsonArray{});
    return clip;
}

QString normalizedAnimationCurve(const QString &curve)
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
    const QString trimmedCurve = curve.trimmed();
    if (kSupportedCurves.contains(trimmedCurve)) {
        return trimmedCurve;
    }
    return QStringLiteral("Linear");
}

QJsonObject normalizedAnimationClip(const QJsonObject &source, int index)
{
    QJsonObject clip = source;
    if (!clip.value("name").isString() || clip.value("name").toString().trimmed().isEmpty()) {
        clip.insert("name", index == 0 ? "Default" : QString("Clip %1").arg(index + 1));
    }
    if (!clip.value("fps").isDouble() || clip.value("fps").toInt() <= 0) {
        clip.insert("fps", 60);
    }
    if (!clip.value("durationFrames").isDouble() || clip.value("durationFrames").toInt() <= 0) {
        clip.insert("durationFrames", 120);
    }
    if (!clip.value("keyframes").isArray()) {
        clip.insert("keyframes", QJsonArray{});
    }
    if (!clip.value("events").isArray()) {
        clip.insert("events", QJsonArray{});
    }
    return clip;
}

QJsonArray normalizedAnimations(const QJsonArray &source)
{
    QJsonArray animations;
    for (int index = 0; index < source.size(); ++index) {
        if (source.at(index).isObject()) {
            animations.push_back(normalizedAnimationClip(source.at(index).toObject(), index));
        }
    }

    if (animations.isEmpty()) {
        animations.push_back(createDefaultAnimationClip());
    }
    return animations;
}

QJsonObject animationClipAt(const QJsonArray &animations, int index)
{
    const QJsonArray normalized = normalizedAnimations(animations);
    if (index < 0 || index >= normalized.size()) {
        return normalized.first().toObject();
    }
    return normalized.at(index).toObject();
}

QString timelineItemLabel(const QJsonObject &item, const QString &kind)
{
    const int frame = item.value("frame").toInt(0);
    if (kind == "event") {
        return QString("Frame %1: event %2").arg(frame).arg(item.value("name").toString("event"));
    }

    const QJsonObject properties = item.value("properties").toObject(item.value("transform").toObject());
    return QString("Frame %1: keyframe %2 (%3)")
        .arg(frame)
        .arg(item.value("nodeName").toString(item.value("nodeId").toString()))
        .arg(normalizedAnimationCurve(item.value("curve").toString("Linear"))) +
        QString(" x:%1 y:%2 r:%3")
            .arg(properties.value("x").toDouble(0.0), 0, 'f', 1)
            .arg(properties.value("y").toDouble(0.0), 0, 'f', 1)
            .arg(properties.value("rotation").toDouble(0.0), 0, 'f', 1);
}

QString remapPrefabAnimationNodeId(const QString &nodeId, const QString &prefabRootNodeId)
{
    if (!nodeId.startsWith(prefabRootNodeId)) {
        return QString();
    }

    const QString suffix = nodeId.mid(prefabRootNodeId.size());
    if (suffix.isEmpty()) {
        return QStringLiteral("root");
    }

    if (suffix.startsWith('/')) {
        return QStringLiteral("root/") + suffix.mid(1);
    }

    return QString();
}

QJsonArray remapPrefabAnimationsForRootNode(const QJsonArray &sourceAnimations, const QString &prefabRootNodeId)
{
    QJsonArray remappedAnimations;
    for (const QJsonValue &animationValue : sourceAnimations) {
        if (!animationValue.isObject()) {
            continue;
        }

        QJsonObject animation = animationValue.toObject();
        QJsonArray remappedKeyframes;
        for (const QJsonValue &keyframeValue : animation.value("keyframes").toArray()) {
            if (!keyframeValue.isObject()) {
                continue;
            }

            QJsonObject keyframe = keyframeValue.toObject();
            const QString nodeId = keyframe.value("nodeId").toString();
            const QString remappedNodeId = remapPrefabAnimationNodeId(nodeId, prefabRootNodeId);
            if (remappedNodeId.isEmpty()) {
                continue;
            }

            keyframe.insert("nodeId", remappedNodeId);
            if (keyframe.value("nodeName").toString().isEmpty()) {
                keyframe.insert("nodeName", remappedNodeId);
            }
            remappedKeyframes.push_back(keyframe);
        }

        if (remappedKeyframes.isEmpty()) {
            continue;
        }

        animation.insert("keyframes", remappedKeyframes);
        if (!animation.value("events").isArray()) {
            animation.insert("events", QJsonArray{});
        }
        remappedAnimations.push_back(animation);
    }

    return remappedAnimations;
}

QJsonObject createNodeKeyframe(const NodeModel &node, int frame, const QString &curve)
{
    QJsonObject properties = node.rawObject.value("transform").toObject();
    properties.insert("opacity", node.opacity);
    properties.insert("visible", node.visible);

    QJsonObject keyframe;
    keyframe.insert("frame", frame);
    keyframe.insert("nodeId", node.nodeId);
    keyframe.insert("nodeName", node.name);
    keyframe.insert("curve", normalizedAnimationCurve(curve));
    keyframe.insert("properties", properties);
    return keyframe;
}

QJsonArray sortedKeyframes(QJsonArray keyframes)
{
    QVector<QJsonObject> items;
    items.reserve(keyframes.size());
    for (const QJsonValue &value : keyframes) {
        if (value.isObject()) {
            items.push_back(value.toObject());
        }
    }

    std::sort(items.begin(), items.end(), [](const QJsonObject &left, const QJsonObject &right) {
        const int leftFrame = left.value("frame").toInt(0);
        const int rightFrame = right.value("frame").toInt(0);
        if (leftFrame != rightFrame) {
            return leftFrame < rightFrame;
        }
        return left.value("nodeName").toString(left.value("nodeId").toString()) <
               right.value("nodeName").toString(right.value("nodeId").toString());
    });

    QJsonArray sorted;
    for (const QJsonObject &item : items) {
        sorted.push_back(item);
    }
    return sorted;
}

QJsonArray upsertKeyframe(QJsonArray keyframes, const QJsonObject &keyframe)
{
    QJsonArray next;
    const QString nodeId = keyframe.value("nodeId").toString();
    const int frame = keyframe.value("frame").toInt(0);
    for (const QJsonValue &value : keyframes) {
        if (!value.isObject()) {
            continue;
        }

        const QJsonObject existing = value.toObject();
        if (existing.value("nodeId").toString() == nodeId && existing.value("frame").toInt(0) == frame) {
            continue;
        }
        next.push_back(existing);
    }
    next.push_back(keyframe);
    return sortedKeyframes(next);
}

double curvedProgress(const QString &curve, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    const QString normalizedCurve = normalizedAnimationCurve(curve);
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kBackC1 = 1.70158;
    constexpr double kBackC2 = kBackC1 * 1.525;
    constexpr double kBackC3 = kBackC1 + 1.0;
    const auto outBounce = [](double value) {
        constexpr double n1 = 7.5625;
        constexpr double d1 = 2.75;
        if (value < 1.0 / d1) {
            return n1 * value * value;
        }
        if (value < 2.0 / d1) {
            value -= 1.5 / d1;
            return n1 * value * value + 0.75;
        }
        if (value < 2.5 / d1) {
            value -= 2.25 / d1;
            return n1 * value * value + 0.9375;
        }
        value -= 2.625 / d1;
        return n1 * value * value + 0.984375;
    };
    if (normalizedCurve == "InSine") {
        return 1.0 - std::cos((t * kPi) / 2.0);
    }
    if (normalizedCurve == "OutSine") {
        return std::sin((t * kPi) / 2.0);
    }
    if (normalizedCurve == "InOutSine") {
        return -(std::cos(kPi * t) - 1.0) / 2.0;
    }
    if (normalizedCurve == "InQuad") {
        return t * t;
    }
    if (normalizedCurve == "OutQuad") {
        return 1.0 - (1.0 - t) * (1.0 - t);
    }
    if (normalizedCurve == "InOutQuad") {
        return t < 0.5 ? 2.0 * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
    }
    if (normalizedCurve == "InCubic") {
        return t * t * t;
    }
    if (normalizedCurve == "OutCubic") {
        return 1.0 - std::pow(1.0 - t, 3.0);
    }
    if (normalizedCurve == "InOutCubic") {
        return t < 0.5 ? 4.0 * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0;
    }
    if (normalizedCurve == "InQuart") {
        return t * t * t * t;
    }
    if (normalizedCurve == "OutQuart") {
        return 1.0 - std::pow(1.0 - t, 4.0);
    }
    if (normalizedCurve == "InOutQuart") {
        return t < 0.5 ? 8.0 * t * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 4.0) / 2.0;
    }
    if (normalizedCurve == "InQuint") {
        return t * t * t * t * t;
    }
    if (normalizedCurve == "OutQuint") {
        return 1.0 - std::pow(1.0 - t, 5.0);
    }
    if (normalizedCurve == "InOutQuint") {
        return t < 0.5 ? 16.0 * t * t * t * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 5.0) / 2.0;
    }
    if (normalizedCurve == "InExpo") {
        return t <= 0.0 ? 0.0 : std::pow(2.0, 10.0 * t - 10.0);
    }
    if (normalizedCurve == "OutExpo") {
        return t >= 1.0 ? 1.0 : 1.0 - std::pow(2.0, -10.0 * t);
    }
    if (normalizedCurve == "InOutExpo") {
        if (t <= 0.0) {
            return 0.0;
        }
        if (t >= 1.0) {
            return 1.0;
        }
        return t < 0.5
                   ? std::pow(2.0, 20.0 * t - 10.0) / 2.0
                   : (2.0 - std::pow(2.0, -20.0 * t + 10.0)) / 2.0;
    }
    if (normalizedCurve == "InCirc") {
        return 1.0 - std::sqrt(1.0 - t * t);
    }
    if (normalizedCurve == "OutCirc") {
        return std::sqrt(1.0 - std::pow(t - 1.0, 2.0));
    }
    if (normalizedCurve == "InOutCirc") {
        return t < 0.5
                   ? (1.0 - std::sqrt(1.0 - std::pow(2.0 * t, 2.0))) / 2.0
                   : (std::sqrt(1.0 - std::pow(-2.0 * t + 2.0, 2.0)) + 1.0) / 2.0;
    }
    if (normalizedCurve == "InBack") {
        return kBackC3 * t * t * t - kBackC1 * t * t;
    }
    if (normalizedCurve == "OutBack") {
        return 1.0 + kBackC3 * std::pow(t - 1.0, 3.0) + kBackC1 * std::pow(t - 1.0, 2.0);
    }
    if (normalizedCurve == "InOutBack") {
        return t < 0.5
                   ? (std::pow(2.0 * t, 2.0) * ((kBackC2 + 1.0) * 2.0 * t - kBackC2)) / 2.0
                   : (std::pow(2.0 * t - 2.0, 2.0) * ((kBackC2 + 1.0) * (2.0 * t - 2.0) + kBackC2) + 2.0) / 2.0;
    }
    if (normalizedCurve == "InBounce") {
        return 1.0 - outBounce(1.0 - t);
    }
    if (normalizedCurve == "OutBounce") {
        return outBounce(t);
    }
    if (normalizedCurve == "InOutBounce") {
        return t < 0.5
                   ? (1.0 - outBounce(1.0 - 2.0 * t)) / 2.0
                   : (1.0 + outBounce(2.0 * t - 1.0)) / 2.0;
    }
    if (normalizedCurve == "InElastic") {
        if (t <= 0.0) {
            return 0.0;
        }
        if (t >= 1.0) {
            return 1.0;
        }
        return -std::pow(2.0, 10.0 * t - 10.0) * std::sin((t * 10.0 - 10.75) * ((2.0 * kPi) / 3.0));
    }
    if (normalizedCurve == "OutElastic") {
        if (t <= 0.0) {
            return 0.0;
        }
        if (t >= 1.0) {
            return 1.0;
        }
        return std::pow(2.0, -10.0 * t) * std::sin((t * 10.0 - 0.75) * ((2.0 * kPi) / 3.0)) + 1.0;
    }
    if (normalizedCurve == "InOutElastic") {
        if (t <= 0.0) {
            return 0.0;
        }
        if (t >= 1.0) {
            return 1.0;
        }
        if (t < 0.5) {
            return -(std::pow(2.0, 20.0 * t - 10.0) *
                     std::sin((20.0 * t - 11.125) * ((2.0 * kPi) / 4.5))) /
                   2.0;
        }
        return (std::pow(2.0, -20.0 * t + 10.0) *
                    std::sin((20.0 * t - 11.125) * ((2.0 * kPi) / 4.5))) /
                   2.0 +
               1.0;
    }
    return t;
}

QJsonObject keyframeProperties(const QJsonObject &keyframe)
{
    return keyframe.value("properties").toObject(keyframe.value("transform").toObject());
}

QJsonObject interpolatedProperties(const QJsonObject &from, const QJsonObject &to, int frame)
{
    const int fromFrame = from.value("frame").toInt(0);
    const int toFrame = to.value("frame").toInt(fromFrame);
    if (toFrame <= fromFrame) {
        return keyframeProperties(to);
    }

    const double t = curvedProgress(from.value("curve").toString("Linear"), (frame - fromFrame) / static_cast<double>(toFrame - fromFrame));
    const QJsonObject fromProperties = keyframeProperties(from);
    const QJsonObject toProperties = keyframeProperties(to);
    QJsonObject result = fromProperties;
    for (const QString &field : {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("scaleX"), QStringLiteral("scaleY"), QStringLiteral("rotation"), QStringLiteral("opacity")}) {
        const double a = fromProperties.value(field).toDouble(0.0);
        const double b = toProperties.value(field).toDouble(a);
        result.insert(field, a + (b - a) * t);
    }
    result.insert("visible", t < 1.0 ? fromProperties.value("visible").toBool(true) : toProperties.value("visible").toBool(true));
    return result;
}

QHash<QString, QJsonObject> sampledAnimationOverrides(const QJsonObject &clip, int frame)
{
    QHash<QString, QVector<QJsonObject>> keyframesByNode;
    for (const QJsonValue &value : clip.value("keyframes").toArray()) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject keyframe = value.toObject();
        const QString nodeId = keyframe.value("nodeId").toString();
        if (!nodeId.isEmpty()) {
            keyframesByNode[nodeId].push_back(keyframe);
        }
    }

    QHash<QString, QJsonObject> overrides;
    for (auto it = keyframesByNode.begin(); it != keyframesByNode.end(); ++it) {
        QVector<QJsonObject> keyframes = it.value();
        std::sort(keyframes.begin(), keyframes.end(), [](const QJsonObject &left, const QJsonObject &right) {
            return left.value("frame").toInt(0) < right.value("frame").toInt(0);
        });

        if (keyframes.isEmpty()) {
            continue;
        }
        if (frame <= keyframes.first().value("frame").toInt(0)) {
            overrides.insert(it.key(), keyframeProperties(keyframes.first()));
            continue;
        }
        if (frame >= keyframes.last().value("frame").toInt(0)) {
            overrides.insert(it.key(), keyframeProperties(keyframes.last()));
            continue;
        }

        for (int index = 0; index + 1 < keyframes.size(); ++index) {
            const int fromFrame = keyframes.at(index).value("frame").toInt(0);
            const int toFrame = keyframes.at(index + 1).value("frame").toInt(0);
            if (frame >= fromFrame && frame <= toFrame) {
                overrides.insert(it.key(), interpolatedProperties(keyframes.at(index), keyframes.at(index + 1), frame));
                break;
            }
        }
    }
    return overrides;
}

struct ResourceField
{
    QString fieldName;
    QString resourcePath;
};

struct MissingResourceRef
{
    QString nodeId;
    QString fieldName;
    QString resourcePath;
};

struct PublishBundleResult
{
    int copiedResourceCount = 0;
    int missingResourceCount = 0;
    QStringList copyFailedPaths;
};

struct BundleDocument
{
    QString sourceFilePath;
    QString sourceProjectRelativePath;
    QString bundleRelativeJsonPath;
    DocumentState state;
};

QString normalizeResourcePath(const QString &resourcePath)
{
    QString normalizedPath = QDir::cleanPath(resourcePath.trimmed());
    normalizedPath.replace('\\', '/');
    return normalizedPath;
}

bool isPathOutsideResourceRoot(const QString &resourcePath);

bool isPlistResourcePath(const QString &resourcePath)
{
    return normalizeResourcePath(resourcePath).endsWith(".plist", Qt::CaseInsensitive);
}

bool supportsAtlasForResourceField(const QString &resourceFieldName)
{
    return resourceFieldName == "resource" ||
           resourceFieldName == "normalResource" ||
           resourceFieldName == "pressedResource" ||
           resourceFieldName == "disabledResource" ||
           resourceFieldName == "backgroundResource" ||
           resourceFieldName == "backgroundSelectedResource" ||
           resourceFieldName == "crossResource" ||
           resourceFieldName == "backgroundDisabledResource" ||
           resourceFieldName == "crossDisabledResource" ||
           resourceFieldName == "barResource" ||
           resourceFieldName == "progressResource" ||
           resourceFieldName == "thumbResource";
}

QString atlasFieldNameForResourceField(const QString &resourceFieldName)
{
    if (!supportsAtlasForResourceField(resourceFieldName)) {
        return QString();
    }
    return resourceFieldName + "Atlas";
}

QString frameFieldNameForResourceField(const QString &resourceFieldName)
{
    if (!supportsAtlasForResourceField(resourceFieldName)) {
        return QString();
    }
    return resourceFieldName + "Frame";
}

QString atlasFieldNameForPathField(const QString &pathFieldName)
{
    if (supportsAtlasForResourceField(pathFieldName)) {
        return atlasFieldNameForResourceField(pathFieldName);
    }
    if (pathFieldName.endsWith("Atlas")) {
        return pathFieldName;
    }
    return QString();
}

QString frameFieldNameForPathField(const QString &pathFieldName)
{
    if (supportsAtlasForResourceField(pathFieldName)) {
        return frameFieldNameForResourceField(pathFieldName);
    }
    if (pathFieldName.endsWith("Atlas")) {
        return pathFieldName.left(pathFieldName.size() - QStringLiteral("Atlas").size()) + "Frame";
    }
    return QString();
}

QString textureFileNameFromPlist(const QString &plistAbsolutePath)
{
    QFile file(plistAbsolutePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    const QString content = QString::fromUtf8(file.readAll());
    file.close();

    const QRegularExpression texturePattern(
        "<key>\\s*textureFileName\\s*</key>\\s*<string>\\s*([^<]+?)\\s*</string>",
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = texturePattern.match(content);
    if (!match.hasMatch()) {
        return QString();
    }
    return QDir::cleanPath(match.captured(1).trimmed());
}

QString atlasTextureResourcePath(const QString &resourceRootPath, const QString &atlasResourcePath)
{
    const QString normalizedAtlasPath = normalizeResourcePath(atlasResourcePath);
    if (normalizedAtlasPath.isEmpty() || !isPlistResourcePath(normalizedAtlasPath)) {
        return QString();
    }

    const QString absoluteAtlasPath = QFileInfo(QDir(resourceRootPath).filePath(normalizedAtlasPath)).absoluteFilePath();
    const QString textureFileName = textureFileNameFromPlist(absoluteAtlasPath);
    if (textureFileName.isEmpty()) {
        return QString();
    }

    const QString absoluteTexturePath =
        QFileInfo(QDir(QFileInfo(absoluteAtlasPath).absolutePath()).filePath(textureFileName)).absoluteFilePath();
    QString textureRelativePath = QDir(resourceRootPath).relativeFilePath(absoluteTexturePath);
    textureRelativePath = normalizeResourcePath(textureRelativePath);
    if (textureRelativePath.isEmpty() ||
        QDir::isAbsolutePath(textureRelativePath) ||
        isPathOutsideResourceRoot(textureRelativePath)) {
        return QString();
    }
    return textureRelativePath;
}

void appendAtlasTexturePathIfNeeded(
    const QString &resourceRootPath,
    const QString &normalizedPath,
    QSet<QString> *resourcePaths)
{
    if (resourcePaths == nullptr || resourceRootPath.trimmed().isEmpty()) {
        return;
    }

    if (!isPlistResourcePath(normalizedPath)) {
        return;
    }

    const QString texturePath = atlasTextureResourcePath(resourceRootPath, normalizedPath);
    if (!texturePath.isEmpty()) {
        resourcePaths->insert(texturePath);
    }
}

void appendResourceFieldWithAtlas(
    QVector<ResourceField> *fields,
    const QJsonObject &rawObject,
    const QString &resourceFieldName)
{
    if (fields == nullptr) {
        return;
    }

    fields->push_back({resourceFieldName, rawObject.value(resourceFieldName).toString()});
    const QString atlasFieldName = atlasFieldNameForResourceField(resourceFieldName);
    if (!atlasFieldName.isEmpty()) {
        fields->push_back({atlasFieldName, rawObject.value(atlasFieldName).toString()});
    }
}

bool isPathOutsideResourceRoot(const QString &resourcePath)
{
    const QString normalizedPath = normalizeResourcePath(resourcePath);
    return normalizedPath == ".." || normalizedPath.startsWith("../");
}

bool clearDirectoryContents(const QString &directoryPath, QStringList *failedPaths)
{
    if (failedPaths != nullptr) {
        failedPaths->clear();
    }

    const QDir directory(directoryPath);
    const QFileInfoList entries =
        directory.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries, QDir::DirsFirst | QDir::Name);
    for (const QFileInfo &entry : entries) {
        bool removed = false;
        if (entry.isDir()) {
            removed = QDir(entry.absoluteFilePath()).removeRecursively();
        } else {
            removed = QFile::remove(entry.absoluteFilePath());
        }

        if (!removed && failedPaths != nullptr) {
            failedPaths->push_back(QDir::toNativeSeparators(entry.absoluteFilePath()));
        }
    }

    return failedPaths == nullptr || failedPaths->isEmpty();
}

QString relativePathInsideDirectory(const QString &filePath, const QString &directoryPath)
{
    if (filePath.trimmed().isEmpty() || directoryPath.trimmed().isEmpty()) {
        return QString();
    }

    const QString absoluteFilePath = QFileInfo(filePath).absoluteFilePath();
    QString relativePath = QDir(directoryPath).relativeFilePath(absoluteFilePath);
    relativePath = normalizeResourcePath(relativePath);
    if (relativePath.isEmpty() || QDir::isAbsolutePath(relativePath) || isPathOutsideResourceRoot(relativePath)) {
        return QString();
    }

    return relativePath;
}

QVector<ResourceField> resourceFieldsForNode(const NodeModel &node)
{
    QVector<ResourceField> fields;
    if (node.type == "Sprite" || node.type == "ImageView") {
        appendResourceFieldWithAtlas(&fields, node.rawObject, "resource");
    } else if (node.type == "Button") {
        appendResourceFieldWithAtlas(&fields, node.rawObject, "normalResource");
        appendResourceFieldWithAtlas(&fields, node.rawObject, "pressedResource");
        appendResourceFieldWithAtlas(&fields, node.rawObject, "disabledResource");
        fields.push_back({"titleFontName", node.rawObject.value("titleFontName").toString()});
    } else if (node.type == "Layout" || node.type == "ScrollView" || node.type == "CheckBox") {
        appendResourceFieldWithAtlas(&fields, node.rawObject, "backgroundResource");
        if (node.type == "CheckBox") {
            appendResourceFieldWithAtlas(&fields, node.rawObject, "backgroundSelectedResource");
            appendResourceFieldWithAtlas(&fields, node.rawObject, "crossResource");
            appendResourceFieldWithAtlas(&fields, node.rawObject, "backgroundDisabledResource");
            appendResourceFieldWithAtlas(&fields, node.rawObject, "crossDisabledResource");
        }
    } else if (node.type == "LoadingBar") {
        appendResourceFieldWithAtlas(&fields, node.rawObject, "resource");
    } else if (node.type == "Slider") {
        appendResourceFieldWithAtlas(&fields, node.rawObject, "barResource");
        appendResourceFieldWithAtlas(&fields, node.rawObject, "progressResource");
        appendResourceFieldWithAtlas(&fields, node.rawObject, "thumbResource");
    } else if (node.type == "ParticleSystem") {
        fields.push_back({"plistResource", node.rawObject.value("plistResource").toString()});
        fields.push_back({"textureResource", node.rawObject.value("textureResource").toString()});
    } else if (node.type == "Label" || node.type == "TextField" || node.type == "RichText") {
        fields.push_back({"fontName", node.rawObject.value("fontName").toString()});
    }
    return fields;
}

void collectMissingResourceRefs(
    const NodeModel &node,
    const QDir &resourceRoot,
    QVector<MissingResourceRef> *missingResources)
{
    if (missingResources == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (normalizedPath.isEmpty() || QDir::isAbsolutePath(normalizedPath) || isPathOutsideResourceRoot(normalizedPath)) {
            continue;
        }

        const QFileInfo resourceInfo(resourceRoot.filePath(normalizedPath));
        if (!resourceInfo.exists() || !resourceInfo.isFile()) {
            missingResources->push_back({node.nodeId, field.fieldName, normalizedPath});
        }

        if (isPlistResourcePath(normalizedPath)) {
            const QString texturePath = atlasTextureResourcePath(resourceRoot.absolutePath(), normalizedPath);
            if (!texturePath.isEmpty()) {
                const QFileInfo textureInfo(resourceRoot.filePath(texturePath));
                if (!textureInfo.exists() || !textureInfo.isFile()) {
                    missingResources->push_back({node.nodeId, field.fieldName + ".textureFileName", texturePath});
                }
            }
        }
    }

    for (const NodeModel &child : node.children) {
        collectMissingResourceRefs(child, resourceRoot, missingResources);
    }
}

void collectOutsideResourceRefs(const NodeModel &node, QVector<MissingResourceRef> *outsideResources)
{
    if (outsideResources == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (!normalizedPath.isEmpty() && !QDir::isAbsolutePath(normalizedPath) && isPathOutsideResourceRoot(normalizedPath)) {
            outsideResources->push_back({node.nodeId, field.fieldName, normalizedPath});
        }
    }

    for (const NodeModel &child : node.children) {
        collectOutsideResourceRefs(child, outsideResources);
    }
}

void collectAbsoluteResourceRefs(const NodeModel &node, QVector<MissingResourceRef> *absoluteResources)
{
    if (absoluteResources == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (!normalizedPath.isEmpty() && QDir::isAbsolutePath(normalizedPath)) {
            absoluteResources->push_back({node.nodeId, field.fieldName, normalizedPath});
        }
    }

    for (const NodeModel &child : node.children) {
        collectAbsoluteResourceRefs(child, absoluteResources);
    }
}

void collectReferencedResourcePaths(const NodeModel &node, QSet<QString> *resourcePaths)
{
    if (resourcePaths == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (!normalizedPath.isEmpty() && !QDir::isAbsolutePath(normalizedPath) && !isPathOutsideResourceRoot(normalizedPath)) {
            resourcePaths->insert(normalizedPath);
        }
    }

    for (const NodeModel &child : node.children) {
        collectReferencedResourcePaths(child, resourcePaths);
    }
}

void appendAtlasTexturePathsForReferencedResources(
    const QString &resourceRootPath,
    QSet<QString> *resourcePaths)
{
    if (resourcePaths == nullptr || resourceRootPath.trimmed().isEmpty()) {
        return;
    }

    const QSet<QString> snapshot = *resourcePaths;
    for (const QString &relativePath : snapshot) {
        appendAtlasTexturePathIfNeeded(resourceRootPath, normalizeResourcePath(relativePath), resourcePaths);
    }
}

bool copyFileReplacingExisting(
    const QString &sourceFilePath,
    const QString &targetFilePath,
    QString *errorMessage)
{
    const QString normalizedSource = QDir::cleanPath(QFileInfo(sourceFilePath).absoluteFilePath());
    const QString normalizedTarget = QDir::cleanPath(QFileInfo(targetFilePath).absoluteFilePath());
    if (normalizedSource == normalizedTarget) {
        return true;
    }

    const QFileInfo sourceInfo(sourceFilePath);
    if (!sourceInfo.exists() || !sourceInfo.isFile()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("source file does not exist");
        }
        return false;
    }

    const QFileInfo targetInfo(targetFilePath);
    if (!QDir().mkpath(targetInfo.absolutePath())) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("failed to create target directory");
        }
        return false;
    }

    if (targetInfo.exists() && !QFile::remove(targetFilePath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("failed to replace existing target file");
        }
        return false;
    }

    if (!QFile::copy(sourceFilePath, targetFilePath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("failed to copy file");
        }
        return false;
    }

    return true;
}

PublishBundleResult copyReferencedResourcesToDirectory(
    const QSet<QString> &referencedPaths,
    const QString &resourceRootPath,
    const QString &publishRootPath)
{
    PublishBundleResult result;
    QSet<QString> expandedReferencedPaths = referencedPaths;
    appendAtlasTexturePathsForReferencedResources(resourceRootPath, &expandedReferencedPaths);

    for (QString relativePath : expandedReferencedPaths) {
        relativePath = normalizeResourcePath(relativePath);
        if (relativePath.isEmpty() || QDir::isAbsolutePath(relativePath) || isPathOutsideResourceRoot(relativePath)) {
            continue;
        }

        const QString sourcePath = QFileInfo(QDir(resourceRootPath).filePath(relativePath)).absoluteFilePath();
        const QFileInfo sourceInfo(sourcePath);
        if (!sourceInfo.exists() || !sourceInfo.isFile()) {
            ++result.missingResourceCount;
            continue;
        }

        const QString targetPath = QFileInfo(QDir(publishRootPath).filePath(relativePath)).absoluteFilePath();
        QString copyError;
        if (!copyFileReplacingExisting(sourcePath, targetPath, &copyError)) {
            result.copyFailedPaths.push_back(QString("%1 (%2)").arg(relativePath, copyError));
            continue;
        }

        ++result.copiedResourceCount;
    }

    return result;
}

PublishBundleResult copyReferencedResourcesToDirectory(
    const NodeModel &rootNode,
    const QString &resourceRootPath,
    const QString &publishRootPath)
{
    QSet<QString> referencedPaths;
    collectReferencedResourcePaths(rootNode, &referencedPaths);
    return copyReferencedResourcesToDirectory(referencedPaths, resourceRootPath, publishRootPath);
}

void collectResourceReferenceNodeIds(const NodeModel &node, const QString &resourcePath, QStringList *nodeIds)
{
    if (nodeIds == nullptr) {
        return;
    }

    for (const ResourceField &field : resourceFieldsForNode(node)) {
        const QString normalizedPath = normalizeResourcePath(field.resourcePath);
        if (normalizedPath == resourcePath) {
            nodeIds->push_back(node.nodeId);
            break;
        }
    }

    for (const NodeModel &child : node.children) {
        collectResourceReferenceNodeIds(child, resourcePath, nodeIds);
    }
}

struct NodeNameMatch
{
    QString nodeId;
    QString name;
};

struct TemplateInstanceRef
{
    QString nodeId;
    QString sourcePath;
    int nodeIndex = 0;
    QJsonObject instanceObject;
};

void collectNodeNameMatches(const NodeModel &node, const QString &findText, QVector<NodeNameMatch> *matches)
{
    if (matches == nullptr) {
        return;
    }

    if (node.nodeId != "root" && node.name.contains(findText, Qt::CaseInsensitive)) {
        matches->push_back({node.nodeId, node.name});
    }

    for (const NodeModel &child : node.children) {
        collectNodeNameMatches(child, findText, matches);
    }
}

void collectSelectableNodeIds(const NodeModel &node, QStringList *nodeIds)
{
    if (node.nodeId != "root") {
        nodeIds->push_back(node.nodeId);
    }

    for (const NodeModel &child : node.children) {
        collectSelectableNodeIds(child, nodeIds);
    }
}

void collectTemplateInstanceRefs(
    const NodeModel &node,
    QVector<TemplateInstanceRef> *refs,
    bool ancestorIsTemplateInstance = false)
{
    if (refs == nullptr) {
        return;
    }

    const QJsonObject customData = node.rawObject.value("customData").toObject();
    const QJsonObject instanceObject = customData.value("templateInstance").toObject();
    const QString sourcePath = instanceObject.value("sourcePath").toString();
    const bool isTemplateInstance = node.nodeId != "root" && !sourcePath.trimmed().isEmpty();
    if (isTemplateInstance && !ancestorIsTemplateInstance) {
        refs->push_back(TemplateInstanceRef{
            node.nodeId,
            sourcePath,
            instanceObject.value("nodeIndex").toInt(0),
            instanceObject});
    }

    const bool childAncestorIsTemplateInstance = ancestorIsTemplateInstance || isTemplateInstance;
    for (const NodeModel &child : node.children) {
        collectTemplateInstanceRefs(child, refs, childAncestorIsTemplateInstance);
    }
}
}

