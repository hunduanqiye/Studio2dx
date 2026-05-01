#include "ui/main_window.h"

#include <QAction>
#include <QFileInfo>
#include <QMenu>
#include <QSettings>
#include <QStringList>

void MainWindow::addRecentProjectPath(const QString &projectRootPath)
{
    if (projectRootPath.isEmpty()) {
        return;
    }

    const QString absolutePath = QFileInfo(projectRootPath).absoluteFilePath();
    QSettings settings;
    QStringList recentProjects = settings.value("recentProjects").toStringList();
    recentProjects.removeAll(absolutePath);
    recentProjects.push_front(absolutePath);
    while (recentProjects.size() > 10) {
        recentProjects.removeLast();
    }

    settings.setValue("recentProjects", recentProjects);
    refreshRecentProjectsMenu();
}

void MainWindow::refreshRecentProjectsMenu()
{
    if (recent_projects_menu_ == nullptr) {
        return;
    }

    recent_projects_menu_->clear();

    QSettings settings;
    const QStringList recentProjects = settings.value("recentProjects").toStringList();
    for (const QString &projectRootPath : recentProjects) {
        QAction *action = recent_projects_menu_->addAction(projectRootPath);
        connect(action, &QAction::triggered, this, [this, projectRootPath]() {
            openRecentProject(projectRootPath);
        });
    }

    recent_projects_menu_->setEnabled(!recentProjects.isEmpty());
}

void MainWindow::refreshFavoriteProjectsMenu()
{
    if (favorite_projects_menu_ == nullptr) {
        return;
    }

    favorite_projects_menu_->clear();

    QSettings settings;
    const QStringList favoriteProjects = settings.value("favoriteProjects").toStringList();
    for (const QString &projectRootPath : favoriteProjects) {
        QAction *action = favorite_projects_menu_->addAction(projectRootPath);
        connect(action, &QAction::triggered, this, [this, projectRootPath]() {
            openFavoriteProject(projectRootPath);
        });
    }

    favorite_projects_menu_->setEnabled(!favoriteProjects.isEmpty());
}

bool MainWindow::isProjectFavorite(const QString &projectRootPath) const
{
    if (projectRootPath.isEmpty()) {
        return false;
    }

    const QString absolutePath = QFileInfo(projectRootPath).absoluteFilePath();
    QSettings settings;
    return settings.value("favoriteProjects").toStringList().contains(absolutePath);
}
