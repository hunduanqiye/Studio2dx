#include "ui/main_window.h"

#include <QCloseEvent>
#include <QDir>
#include <QFileInfo>

void MainWindow::setupWindow()
{
    resize(1280, 800);
    setMinimumSize(960, 640);
    updateWindowTitle();
}

bool MainWindow::isPathInsideDirectory(const QString &filePath, const QString &directoryPath) const
{
    const QString absoluteFilePath = QFileInfo(filePath).absoluteFilePath();
    const QDir directory(directoryPath);
    const QString relativePath = directory.relativeFilePath(absoluteFilePath);
    return !relativePath.startsWith("../") && relativePath != "..";
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    stopRuntimePreviewProcess();
    saveWorkspaceLayout();
    QMainWindow::closeEvent(event);
}
