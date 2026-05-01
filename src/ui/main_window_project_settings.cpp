#include "ui/main_window.h"

#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QWidget>

#include "app/application_context.h"
#include "modules/project/project_config.h"
#include "modules/project/project_module.h"

void MainWindow::editProjectSettings()
{
    ProjectModule &projectModule = context_.projectModule();
    if (!projectModule.hasOpenProject()) {
        return;
    }

    const ProjectConfig config = projectModule.currentConfig();
    const QDir projectRoot(projectModule.projectRootPath());

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Project Settings"));
    auto *layout = new QFormLayout(&dialog);

    auto *projectNameEdit = new QLineEdit(config.projectName, &dialog);
    auto *uiRootEdit = new QLineEdit(config.uiRoot, &dialog);
    auto *resourceRootEdit = new QLineEdit(config.resourceRoot, &dialog);
    auto *exportRootEdit = new QLineEdit(config.exportRoot, &dialog);

    auto makePathRow = [&](QLineEdit *edit, const QString &title) {
        auto *row = new QWidget(&dialog);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(6);

        auto *browseButton = new QPushButton(tr("Browse"), row);
        rowLayout->addWidget(edit, 1);
        rowLayout->addWidget(browseButton);

        connect(browseButton, &QPushButton::clicked, this, [this, edit, title, projectRoot]() {
            const QString selectedPath = QFileDialog::getExistingDirectory(
                this,
                title,
                projectRoot.filePath(edit->text()),
                QFileDialog::ShowDirsOnly);
            if (selectedPath.isEmpty()) {
                return;
            }

            if (!isPathInsideDirectory(selectedPath, projectRoot.absolutePath())) {
                QMessageBox::warning(
                    this,
                    tr("Project Settings"),
                    tr("Project paths must stay inside the project root."));
                return;
            }

            QString relativePath = projectRoot.relativeFilePath(QFileInfo(selectedPath).absoluteFilePath());
            relativePath = QDir::cleanPath(relativePath);
            relativePath.replace('\\', '/');
            edit->setText(relativePath);
        });

        return row;
    };

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);

    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(tr("Project Name"), projectNameEdit);
    layout->addRow(tr("UI Root"), makePathRow(uiRootEdit, tr("Select UI Root")));
    layout->addRow(tr("Resource Root"), makePathRow(resourceRootEdit, tr("Select Resource Root")));
    layout->addRow(tr("Export Root"), makePathRow(exportRootEdit, tr("Select Export Root")));
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    ProjectConfig nextConfig;
    nextConfig.projectVersion = config.projectVersion;
    nextConfig.projectName = projectNameEdit->text().trimmed();
    nextConfig.uiRoot = QDir::fromNativeSeparators(uiRootEdit->text().trimmed());
    nextConfig.resourceRoot = QDir::fromNativeSeparators(resourceRootEdit->text().trimmed());
    nextConfig.exportRoot = QDir::fromNativeSeparators(exportRootEdit->text().trimmed());

    const auto isValidRelativeProjectPath = [](const QString &path) {
        return !path.isEmpty() &&
               QDir::isRelativePath(path) &&
               path != "." &&
               path != ".." &&
               !path.startsWith("../") &&
               !path.contains("/../");
    };

    if (nextConfig.projectName.isEmpty() ||
        !isValidRelativeProjectPath(nextConfig.uiRoot) ||
        !isValidRelativeProjectPath(nextConfig.resourceRoot) ||
        !isValidRelativeProjectPath(nextConfig.exportRoot)) {
        QMessageBox::warning(
            this,
            tr("Project Settings"),
            tr("Project name cannot be empty and project paths must be relative paths inside the project root."));
        return;
    }

    handleProjectResult(projectModule.updateProjectConfig(nextConfig), tr("Save Project Settings Failed"));
}
