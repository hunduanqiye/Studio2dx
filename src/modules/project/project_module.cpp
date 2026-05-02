#include "modules/project/project_module.h"

#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

#include "modules/document/document_storage.h"
#include "modules/project/project_config.h"
#include "modules/project/project_config_store.h"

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

ProjectOperationResult makeSuccessResult(const QString &message, bool warningOnly = false)
{
    ProjectOperationResult result;
    result.success = true;
    result.message = message;
    result.warningOnly = warningOnly;
    return result;
}

bool isValidRelativeProjectPath(const QString &path)
{
    return !path.isEmpty() &&
           QDir::isRelativePath(path) &&
           path != "." &&
           path != ".." &&
           !path.startsWith("../") &&
           !path.contains("/../");
}

ProjectOperationResult createDefaultProjectTemplate(const QString &projectRootPath)
{
    const QDir projectRoot(projectRootPath);
    const QString templateFilePath = projectRoot.filePath("res/scenes/main.scene.json");
    if (QFileInfo::exists(templateFilePath)) {
        return makeSuccessResult(QString("Default project template already exists: %1").arg(templateFilePath));
    }

    const QString templateDirectory = QFileInfo(templateFilePath).absolutePath();
    if (!QDir().mkpath(templateDirectory)) {
        return makeFailureResult(QString("Failed to create default scene directory: %1").arg(templateDirectory));
    }

    QJsonObject designResolution;
    designResolution.insert("width", 1280);
    designResolution.insert("height", 720);

    QJsonObject documentObject;
    documentObject.insert("formatVersion", kSupportedProjectVersion);
    documentObject.insert("designResolution", designResolution);
    documentObject.insert("rootNode", DocumentStorage::createDefaultRootNode(1280, 720));

    QFile templateFile(templateFilePath);
    if (!templateFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return makeFailureResult(QString("Failed to create default scene template: %1").arg(templateFilePath));
    }

    templateFile.write(QJsonDocument(documentObject).toJson(QJsonDocument::Indented));
    templateFile.close();

    return makeSuccessResult(QString("Default scene template created: %1").arg(templateFilePath));
}
}

ProjectModule::ProjectModule() = default;

ProjectOperationResult ProjectModule::createProject(const QString &projectRootPath)
{
    const QFileInfo rootInfo(projectRootPath);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        return makeFailureResult(QString("Project root does not exist: %1").arg(projectRootPath));
    }

    const QString absoluteRootPath = rootInfo.absoluteFilePath();
    const QString configPath = ProjectConfigStore::configFilePath(absoluteRootPath);
    if (QFileInfo::exists(configPath)) {
        return makeFailureResult("This directory is already a CocosEditor project. Use Open Project instead.");
    }

    const QStringList requiredDirectories = {
        ProjectConfigStore::configDirectoryPath(absoluteRootPath),
        QDir(absoluteRootPath).filePath("res"),
        QDir(absoluteRootPath).filePath("res/scenes"),
        QDir(absoluteRootPath).filePath("res/ui"),
        QDir(absoluteRootPath).filePath("export")
    };

    for (const QString &directoryPath : requiredDirectories) {
        if (!QDir().mkpath(directoryPath)) {
            return makeFailureResult(QString("Failed to create project directory: %1").arg(directoryPath));
        }
    }

    ProjectConfig config;
    config.projectVersion = kSupportedProjectVersion;
    config.projectName = rootInfo.fileName();
    config.resourceRoot = "res";
    config.uiRoot = "res";
    config.exportRoot = "export";

    const ProjectOperationResult saveResult = ProjectConfigStore::save(absoluteRootPath, config);
    if (!saveResult.success) {
        return saveResult;
    }

    const ProjectOperationResult templateResult = createDefaultProjectTemplate(absoluteRootPath);
    if (!templateResult.success) {
        return templateResult;
    }

    return openProject(absoluteRootPath);
}

ProjectOperationResult ProjectModule::openProject(const QString &projectRootPath)
{
    const QFileInfo rootInfo(projectRootPath);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        return makeFailureResult(QString("Project root does not exist: %1").arg(projectRootPath));
    }

    const QString absoluteRootPath = rootInfo.absoluteFilePath();
    ProjectConfig config;
    const ProjectOperationResult loadResult = ProjectConfigStore::load(absoluteRootPath, &config);
    if (!loadResult.success) {
        return loadResult;
    }

    const ProjectState nextState = buildState(absoluteRootPath, config);
    state_ = nextState;

    QStringList warnings;
    if (!QDir(state_.uiRootPath).exists()) {
        warnings << QString("uiRoot is missing: %1").arg(state_.uiRootPath);
    }
    if (!state_.resourceRootAvailable) {
        warnings << QString("resourceRoot is missing: %1").arg(state_.resourceRootPath);
    }
    if (!state_.exportRootAvailable) {
        warnings << QString("exportRoot is missing: %1").arg(state_.exportRootPath);
    }

    if (!warnings.isEmpty()) {
        return makeSuccessResult(
            QString("Project opened with warnings. %1").arg(warnings.join(" | ")),
            true);
    }

    return makeSuccessResult(QString("Project opened: %1").arg(state_.projectName));
}

ProjectOperationResult ProjectModule::updateProjectConfig(const ProjectConfig &config)
{
    if (!state_.isOpen) {
        return makeFailureResult("There is no open project.");
    }

    ProjectConfig nextConfig = config;
    nextConfig.resourceRoot = ProjectConfigStore::normalizeRelativePath(nextConfig.resourceRoot);
    nextConfig.uiRoot = ProjectConfigStore::normalizeRelativePath(nextConfig.uiRoot);
    nextConfig.exportRoot = ProjectConfigStore::normalizeRelativePath(nextConfig.exportRoot);

    if (nextConfig.projectName.trimmed().isEmpty()) {
        return makeFailureResult("Project config projectName cannot be empty.");
    }

    if (!isValidRelativeProjectPath(nextConfig.resourceRoot) ||
        !isValidRelativeProjectPath(nextConfig.uiRoot) ||
        !isValidRelativeProjectPath(nextConfig.exportRoot)) {
        return makeFailureResult("Project paths must be relative paths inside the project root.");
    }

    const QString projectRootPath = state_.projectRootPath;
    const ProjectOperationResult saveResult = ProjectConfigStore::save(projectRootPath, nextConfig);
    if (!saveResult.success) {
        return saveResult;
    }

    ProjectOperationResult reopenResult = openProject(projectRootPath);
    if (!reopenResult.success) {
        return reopenResult;
    }

    reopenResult.message = reopenResult.warningOnly
                                ? QString("Project settings saved with warnings. %1").arg(reopenResult.message)
                                : QString("Project settings saved.");
    return reopenResult;
}

const ProjectState &ProjectModule::state() const
{
    return state_;
}

ProjectConfig ProjectModule::currentConfig() const
{
    ProjectConfig config;
    if (!state_.isOpen) {
        return config;
    }

    const QDir projectRoot(state_.projectRootPath);
    config.projectVersion = kSupportedProjectVersion;
    config.projectName = state_.projectName;
    config.resourceRoot = ProjectConfigStore::normalizeRelativePath(projectRoot.relativeFilePath(state_.resourceRootPath));
    config.uiRoot = ProjectConfigStore::normalizeRelativePath(projectRoot.relativeFilePath(state_.uiRootPath));
    config.exportRoot = ProjectConfigStore::normalizeRelativePath(projectRoot.relativeFilePath(state_.exportRootPath));
    return config;
}

bool ProjectModule::hasOpenProject() const
{
    return state_.isOpen;
}

QString ProjectModule::projectName() const
{
    return state_.projectName;
}

QString ProjectModule::projectRootPath() const
{
    return state_.projectRootPath;
}

QString ProjectModule::projectConfigPath() const
{
    return state_.projectConfigPath;
}

QString ProjectModule::resourceRootPath() const
{
    return state_.resourceRootPath;
}

QString ProjectModule::uiRootPath() const
{
    return state_.uiRootPath;
}

QString ProjectModule::exportRootPath() const
{
    return state_.exportRootPath;
}

bool ProjectModule::resourceRootAvailable() const
{
    return state_.resourceRootAvailable;
}

bool ProjectModule::exportRootAvailable() const
{
    return state_.exportRootAvailable;
}

void ProjectModule::clear()
{
    state_ = ProjectState{};
}

ProjectState ProjectModule::buildState(const QString &projectRootPath, const ProjectConfig &config) const
{
    ProjectState state;
    state.isOpen = true;
    state.projectName = config.projectName;
    state.projectRootPath = projectRootPath;
    state.projectConfigPath = ProjectConfigStore::configFilePath(projectRootPath);
    state.resourceRootPath = QDir(projectRootPath).filePath(config.resourceRoot);
    state.uiRootPath = QDir(projectRootPath).filePath(config.uiRoot);
    state.exportRootPath = QDir(projectRootPath).filePath(config.exportRoot);
    state.resourceRootAvailable = QDir(state.resourceRootPath).exists();
    state.exportRootAvailable = QDir(state.exportRootPath).exists();
    return state;
}
