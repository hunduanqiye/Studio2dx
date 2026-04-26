#include "modules/project/project_config_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace
{
constexpr int kSupportedProjectVersion = 1;

ProjectOperationResult makeFailureResult(const QString &message)
{
    ProjectOperationResult result;
    result.success = false;
    result.message = message;
    return result;
}

ProjectOperationResult makeSuccessResult(const QString &message)
{
    ProjectOperationResult result;
    result.success = true;
    result.message = message;
    return result;
}

bool isRelativeProjectPath(const QString &path)
{
    return !path.isEmpty() && QDir::isRelativePath(path);
}
}

QString ProjectConfigStore::configDirectoryName()
{
    return ".cocoseditor";
}

QString ProjectConfigStore::configFileName()
{
    return "project.json";
}

QString ProjectConfigStore::configDirectoryPath(const QString &projectRootPath)
{
    return QDir(projectRootPath).filePath(configDirectoryName());
}

QString ProjectConfigStore::configFilePath(const QString &projectRootPath)
{
    return QDir(configDirectoryPath(projectRootPath)).filePath(configFileName());
}

ProjectOperationResult ProjectConfigStore::save(const QString &projectRootPath, const ProjectConfig &config)
{
    const QString configDirectory = configDirectoryPath(projectRootPath);
    QDir rootDir(projectRootPath);
    if (!rootDir.exists()) {
        return makeFailureResult(QString("Project root does not exist: %1").arg(projectRootPath));
    }

    if (!QDir().mkpath(configDirectory)) {
        return makeFailureResult(QString("Failed to create config directory: %1").arg(configDirectory));
    }

    QJsonObject object;
    object.insert("projectVersion", config.projectVersion);
    object.insert("projectName", config.projectName);
    object.insert("resourceRoot", normalizeRelativePath(config.resourceRoot));
    object.insert("uiRoot", normalizeRelativePath(config.uiRoot));
    object.insert("exportRoot", normalizeRelativePath(config.exportRoot));

    QFile file(configFilePath(projectRootPath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return makeFailureResult(QString("Failed to open project config for writing: %1").arg(file.fileName()));
    }

    const QJsonDocument document(object);
    file.write(document.toJson(QJsonDocument::Indented));
    file.close();

    return makeSuccessResult(QString("Project config saved: %1").arg(file.fileName()));
}

ProjectOperationResult ProjectConfigStore::load(const QString &projectRootPath, ProjectConfig *config)
{
    if (config == nullptr) {
        return makeFailureResult("ProjectConfig output pointer is null.");
    }

    QFile file(configFilePath(projectRootPath));
    if (!file.exists()) {
        return makeFailureResult(QString("Project config not found: %1").arg(file.fileName()));
    }

    if (!file.open(QIODevice::ReadOnly)) {
        return makeFailureResult(QString("Failed to open project config: %1").arg(file.fileName()));
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();

    if (parseError.error != QJsonParseError::NoError) {
        return makeFailureResult(
            QString("Failed to parse project config: %1").arg(parseError.errorString()));
    }

    if (!document.isObject()) {
        return makeFailureResult("Project config root must be a JSON object.");
    }

    const QJsonObject object = document.object();
    if (!object.contains("projectVersion") || !object.value("projectVersion").isDouble()) {
        return makeFailureResult("Project config is missing a valid projectVersion.");
    }

    if (!object.contains("projectName") || !object.value("projectName").isString()) {
        return makeFailureResult("Project config is missing a valid projectName.");
    }

    if (!object.contains("resourceRoot") || !object.value("resourceRoot").isString()) {
        return makeFailureResult("Project config is missing a valid resourceRoot.");
    }

    if (!object.contains("uiRoot") || !object.value("uiRoot").isString()) {
        return makeFailureResult("Project config is missing a valid uiRoot.");
    }

    if (!object.contains("exportRoot") || !object.value("exportRoot").isString()) {
        return makeFailureResult("Project config is missing a valid exportRoot.");
    }

    ProjectConfig loadedConfig;
    loadedConfig.projectVersion = object.value("projectVersion").toInt();
    loadedConfig.projectName = object.value("projectName").toString();
    loadedConfig.resourceRoot = normalizeRelativePath(object.value("resourceRoot").toString());
    loadedConfig.uiRoot = normalizeRelativePath(object.value("uiRoot").toString());
    loadedConfig.exportRoot = normalizeRelativePath(object.value("exportRoot").toString());

    if (loadedConfig.projectVersion != kSupportedProjectVersion) {
        return makeFailureResult(
            QString("Unsupported projectVersion: %1").arg(loadedConfig.projectVersion));
    }

    if (loadedConfig.projectName.trimmed().isEmpty()) {
        return makeFailureResult("Project config projectName cannot be empty.");
    }

    if (loadedConfig.uiRoot.trimmed().isEmpty()) {
        return makeFailureResult("Project config uiRoot cannot be empty.");
    }

    if (loadedConfig.resourceRoot.trimmed().isEmpty()) {
        return makeFailureResult("Project config resourceRoot cannot be empty.");
    }

    if (loadedConfig.exportRoot.trimmed().isEmpty()) {
        return makeFailureResult("Project config exportRoot cannot be empty.");
    }

    if (!isRelativeProjectPath(loadedConfig.resourceRoot)) {
        return makeFailureResult("Project config resourceRoot must be a relative path.");
    }

    if (!isRelativeProjectPath(loadedConfig.uiRoot)) {
        return makeFailureResult("Project config uiRoot must be a relative path.");
    }

    if (!isRelativeProjectPath(loadedConfig.exportRoot)) {
        return makeFailureResult("Project config exportRoot must be a relative path.");
    }

    *config = loadedConfig;
    return makeSuccessResult(QString("Project config loaded: %1").arg(file.fileName()));
}

QString ProjectConfigStore::normalizeRelativePath(const QString &path)
{
    QString normalized = QDir::fromNativeSeparators(path.trimmed());
    while (normalized.startsWith("./")) {
        normalized.remove(0, 2);
    }
    while (normalized.endsWith('/')) {
        normalized.chop(1);
    }
    return normalized;
}
