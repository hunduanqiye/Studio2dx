#include "ui/main_window.h"
#include "ui/main_window_helpers.h"

#include <QAction>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QActionGroup>
#include <QApplication>
#include <QDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QColor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDrag>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QFrame>
#include <QBrush>
#include <QCheckBox>
#include <QHeaderView>
#include <QChildEvent>
#include <QClipboard>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QSettings>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QSizePolicy>
#include <QSpinBox>
#include <QScrollBar>
#include <QStatusBar>
#include <QStyle>
#include <QStringList>
#include <QSplitter>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

#include "app/application_context.h"
#include "modules/canvas/canvas_view.h"
#include "modules/document/document_node_factory.h"
#include "modules/document/document_state.h"
#include "modules/document/document_storage.h"
#include "modules/document/node_model.h"
#include "modules/document/document_operation_result.h"
#include "modules/project/project_config.h"
#include "modules/project/project_operation_result.h"
#include "ui/animation_panel.h"
#include "ui/component_panel.h"
#include "ui/history_panel.h"
#include "ui/hierarchy_panel.h"
#include "ui/inspector_panel.h"
#include "ui/output_panel.h"
#include "ui/resource_panel.h"

namespace
{
bool safeModeEnabled();
QScrollArea *wrapWithScrollArea(
    QWidget *content,
    QWidget *parent,
    Qt::ScrollBarPolicy horizontalPolicy = Qt::ScrollBarAlwaysOff);
}

MainWindow::MainWindow(ApplicationContext &context, QWidget *parent)
    : QMainWindow(parent), context_(context)
{
    setupWindow();
    setupMenus();
    setupMainToolBar();
    setupStatusBar();
    setupCentralCanvas();
    setupOutputDock();
    setupHistoryDock();
    setupAnimationDock();
    setupComponentDock();
    setupHierarchyDock();
    setupInspectorDock();
    setupResourceDock();
    setupAutoSave();
    initializeFutureWorkspaceHooks();
    if (safeModeEnabled()) {
        applyDefaultWorkspaceLayout(false);
        statusBar()->showMessage(
            tr("Safe mode enabled: skipped editor preferences and workspace layout restore."),
            6000);
    } else {
        applyEditorPreferences();
        restoreWorkspaceLayout();
    }
    refreshUiState();
    updateModuleSummary();
}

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


