#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QDir>
#include <QTextEdit>

#include <algorithm>

#include "app/application_context.h"
#include "modules/document/document_module.h"
#include "modules/document/node_model.h"
#include "modules/project/project_module.h"
#include "ui/output_panel.h"

void MainWindow::updateModuleSummary()
{
    const auto &project = context_.projectModule();
    const auto &document = context_.documentModule();

    QStringList lines;
    lines << QString("ProjectModule: %1")
                 .arg(project.hasOpenProject() ? project.projectRootPath() : "no project loaded");
    if (project.hasOpenProject()) {
        lines << QString("project.json: %1").arg(project.projectConfigPath());
        lines << QString("resourceRoot: %1 (%2)")
                     .arg(project.resourceRootPath(),
                          project.resourceRootAvailable() ? "available" : "missing");
        lines << QString("uiRoot: %1").arg(project.uiRootPath());
        lines << QString("exportRoot: %1 (%2)")
                     .arg(project.exportRootPath(),
                          project.exportRootAvailable() ? "available" : "missing");
    }
    lines << QString("DocumentModule: %1")
                 .arg(document.hasOpenDocument()
                          ? (document.currentFilePath().isEmpty() ? "unsaved document" : document.currentFilePath())
                          : "no document opened");
    if (document.hasOpenDocument()) {
        lines << QString("assetKind: %1").arg(document.isPrefabDocument() ? "Prefab" : "Scene");
        lines << QString("formatVersion: %1").arg(document.formatVersion());
        if (document.isSceneDocument()) {
            lines << QString("designResolution: %1 x %2")
                         .arg(document.designWidth())
                         .arg(document.designHeight());
        }
        lines << QString("animationClips: %1").arg(document.animations().size());
        if (document.selectedNode() != nullptr) {
            lines << QString("selectedNode: %1 [%2]")
                         .arg(document.selectedNode()->name, document.selectedNode()->type);
        }

        if (document.isSceneDocument() &&
            project.hasOpenProject() &&
            project.resourceRootAvailable() &&
            document.rootNodeModel() != nullptr) {
            QVector<MissingResourceRef> missingResources;
            collectMissingResourceRefs(
                *document.rootNodeModel(),
                QDir(project.resourceRootPath()),
                &missingResources);
            lines << QString("missingResources: %1").arg(missingResources.size());
            const int previewCount = std::min(static_cast<int>(missingResources.size()), 5);
            for (int i = 0; i < previewCount; ++i) {
                const MissingResourceRef &missing = missingResources.at(i);
                lines << QString("  missing: %1.%2 -> %3")
                             .arg(missing.nodeId, missing.fieldName, missing.resourcePath);
            }
        }
    }
    lines << QString("Document dirty state: %1")
                 .arg(document.isDirty() ? "dirty" : "clean");

    if (output_panel_ != nullptr && output_panel_->textEdit() != nullptr) {
        output_panel_->textEdit()->setPlainText(lines.join('\n'));
    }
}
