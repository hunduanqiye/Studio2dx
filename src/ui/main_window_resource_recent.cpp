#include "ui/main_window.h"

#include <QComboBox>
#include <QSettings>
#include <QStringList>

#include "app/application_context.h"

void MainWindow::applyCurrentRecentResourceToSelectedNode()
{
    if (recent_resource_combo_ == nullptr) {
        return;
    }

    applyRecentResourceToSelectedNode(recent_resource_combo_->currentText());
}

void MainWindow::addRecentResourcePath(const QString &resourcePath)
{
    if (resourcePath.trimmed().isEmpty()) {
        return;
    }

    QSettings settings;
    QStringList recentResources = settings.value("recentResources").toStringList();
    recentResources.removeAll(resourcePath);
    recentResources.push_front(resourcePath);
    while (recentResources.size() > 20) {
        recentResources.removeLast();
    }
    settings.setValue("recentResources", recentResources);
    refreshRecentResources();
}

void MainWindow::refreshRecentResources()
{
    if (recent_resource_combo_ == nullptr) {
        return;
    }

    const QString currentText = recent_resource_combo_->currentText();
    recent_resource_combo_->blockSignals(true);
    recent_resource_combo_->clear();
    recent_resource_combo_->addItem(tr("Recent Resources"));
    const QStringList recentResources = QSettings().value("recentResources").toStringList();
    for (const QString &resourcePath : recentResources) {
        recent_resource_combo_->addItem(resourcePath);
    }
    const int currentIndex = recent_resource_combo_->findText(currentText);
    if (currentIndex >= 0) {
        recent_resource_combo_->setCurrentIndex(currentIndex);
    } else {
        recent_resource_combo_->setCurrentIndex(0);
    }
    recent_resource_combo_->blockSignals(false);

    if (apply_recent_resource_action_ != nullptr) {
        apply_recent_resource_action_->setEnabled(
            context_.documentModule().hasOpenDocument() &&
            context_.documentModule().selectedNode() != nullptr &&
            context_.projectModule().hasOpenProject() &&
            context_.projectModule().resourceRootAvailable() &&
            recent_resource_combo_->currentIndex() > 0);
    }
}
