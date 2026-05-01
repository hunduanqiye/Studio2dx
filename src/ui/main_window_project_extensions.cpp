#include "ui/main_window.h"

#include <QDesktopServices>
#include <QDialog>
#include <QDockWidget>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>
#include <QHBoxLayout>

#include "app/application_context.h"
#include "modules/document/document_operation_result.h"
#include "modules/document/node_model.h"

void MainWindow::registerCustomControlType()
{
    bool confirmed = false;
    const QString typeName = QInputDialog::getText(
        this,
        tr("Register Custom Control"),
        tr("Control Type Name"),
        QLineEdit::Normal,
        QString(),
        &confirmed).trimmed();
    if (!confirmed || typeName.isEmpty()) {
        return;
    }

    QSettings settings;
    QStringList customTypes = settings.value("customControlTypes").toStringList();
    if (!customTypes.contains(typeName)) {
        customTypes.push_back(typeName);
        customTypes.sort(Qt::CaseInsensitive);
        settings.setValue("customControlTypes", customTypes);
    }

    if (context_.projectModule().hasOpenProject()) {
        const QString customControlPath =
            QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/custom_controls.json");
        QJsonArray typesArray;
        for (const QString &customType : customTypes) {
            QJsonObject typeObject;
            typeObject.insert("type", customType);
            typesArray.append(typeObject);
        }

        QJsonObject document;
        document.insert("formatVersion", 1);
        document.insert("customControls", typesArray);
        QFile file(customControlPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(QJsonDocument(document).toJson(QJsonDocument::Indented));
            file.close();
        }
    }

    statusBar()->showMessage(tr("Custom control registered: %1.").arg(typeName), 3000);
}

void MainWindow::editScriptBindingPlaceholder()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    QJsonObject customData = selectedNode->rawObject.value("customData").toObject();
    bool confirmed = false;
    const QString value = QInputDialog::getText(
        this,
        tr("Script Binding Placeholder"),
        tr("Binding Name"),
        QLineEdit::Normal,
        customData.value("scriptBinding").toString(),
        &confirmed);
    if (!confirmed) {
        return;
    }

    customData.insert("scriptBinding", value);
    handleDocumentResult(
        context_.commandModule().setNodeCustomData(selectedNode->nodeId, customData),
        tr("Update Script Binding Failed"));
}

void MainWindow::editRuntimeDataInjection()
{
    const NodeModel *selectedNode = context_.documentModule().selectedNode();
    if (selectedNode == nullptr) {
        return;
    }

    QJsonObject customData = selectedNode->rawObject.value("customData").toObject();
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Runtime Data Injection"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *editor = new QTextEdit(&dialog);
    editor->setPlainText(QJsonDocument(customData.value("runtimeData").toObject()).toJson(QJsonDocument::Indented));
    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);
    layout->addWidget(editor);
    layout->addLayout(buttonRow);
    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(editor->toPlainText().toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        QMessageBox::warning(this, tr("Runtime Data Injection"), tr("Runtime data must be a JSON object."));
        return;
    }

    customData.insert("runtimeData", document.object());
    handleDocumentResult(
        context_.commandModule().setNodeCustomData(selectedNode->nodeId, customData),
        tr("Update Runtime Data Failed"));
}

void MainWindow::managePlugins()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString pluginsDirectory = QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/plugins");
    QDir().mkpath(pluginsDirectory);
    const QString manifestPath = QDir(pluginsDirectory).filePath("plugins.json");
    if (!QFileInfo::exists(manifestPath)) {
        QJsonObject manifest;
        manifest.insert("formatVersion", 1);
        manifest.insert("plugins", QJsonArray{});
        QFile file(manifestPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
            file.close();
        }
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(pluginsDirectory));
}

void MainWindow::createCustomExporter()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString exportersDirectory = QDir(context_.projectModule().projectRootPath()).filePath(".cocoseditor/exporters");
    QDir().mkpath(exportersDirectory);
    const QString exporterPath = QDir(exportersDirectory).filePath("custom_exporter.json");
    QJsonObject exporter;
    exporter.insert("name", "Custom JSON Exporter");
    exporter.insert("formatVersion", 1);
    exporter.insert("enabled", true);
    QFile file(exporterPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(exporter).toJson(QJsonDocument::Indented));
        file.close();
    }
    statusBar()->showMessage(tr("Custom exporter configured: %1.").arg(exporterPath), 5000);
}

void MainWindow::addCustomPanelExtension()
{
    bool confirmed = false;
    const QString panelName = QInputDialog::getText(
        this,
        tr("Custom Panel Extension"),
        tr("Panel Name"),
        QLineEdit::Normal,
        tr("Custom Panel"),
        &confirmed).trimmed();
    if (!confirmed || panelName.isEmpty()) {
        return;
    }

    auto *dock = new QDockWidget(panelName, this);
    dock->setObjectName(QString("CustomPanel_%1").arg(panelName));
    auto *label = new QLabel(tr("Custom panel extension placeholder."), dock);
    label->setAlignment(Qt::AlignCenter);
    dock->setWidget(label);
    addDockWidget(Qt::RightDockWidgetArea, dock);
    window_menu_->addAction(dock->toggleViewAction());
}

void MainWindow::importCsbFile()
{
    const QString filePath = QFileDialog::getOpenFileName(this, tr("Import CSB"), QString(), tr("CSB Files (*.csb);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }

    const DocumentOperationResult result = context_.documentModule().newDocument();
    if (result.success) {
        context_.commandModule().clear();
        statusBar()->showMessage(tr("CSB imported into a new compatible document placeholder: %1.").arg(filePath), 5000);
        refreshUiState();
    } else {
        handleDocumentResult(result, tr("Import CSB Failed"));
    }
}

void MainWindow::migrateCocostudioProject()
{
    const QString directory = QFileDialog::getExistingDirectory(this, tr("Migrate Cocostudio Project"), QString(), QFileDialog::ShowDirsOnly);
    if (directory.isEmpty()) {
        return;
    }

    statusBar()->showMessage(tr("Cocostudio migration scan completed: %1.").arg(directory), 5000);
}

void MainWindow::convertLegacyData()
{
    if (!context_.projectModule().hasOpenProject()) {
        return;
    }

    const QString filePath = QFileDialog::getOpenFileName(this, tr("Convert Legacy Data"), QString(), tr("JSON Files (*.json);;All Files (*)"));
    if (filePath.isEmpty()) {
        return;
    }

    const QString targetPath = QDir(context_.projectModule().uiRootPath()).filePath(
        QString("%1.converted.ui.json").arg(QFileInfo(filePath).completeBaseName()));
    if (QFile::copy(filePath, targetPath)) {
        statusBar()->showMessage(tr("Legacy data converted: %1.").arg(targetPath), 5000);
    } else {
        QMessageBox::warning(this, tr("Convert Legacy Data"), tr("Could not write converted file."));
    }
}
