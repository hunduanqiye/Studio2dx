#include "ui/main_window.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>

void MainWindow::editEditorPreferences()
{
    QSettings settings;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Editor Preferences"));
    auto *layout = new QFormLayout(&dialog);

    auto *autoSaveEnabledCheck = new QCheckBox(tr("Enable auto-save"), &dialog);
    autoSaveEnabledCheck->setChecked(settings.value("preferences/autoSaveEnabled", false).toBool());

    auto *autoSaveSpin = new QSpinBox(&dialog);
    autoSaveSpin->setRange(5, 600);
    autoSaveSpin->setValue(settings.value("preferences/autoSaveSeconds", 30).toInt());
    autoSaveSpin->setEnabled(autoSaveEnabledCheck->isChecked());
    connect(autoSaveEnabledCheck, &QCheckBox::toggled, autoSaveSpin, &QSpinBox::setEnabled);

    auto *themeCombo = new QComboBox(&dialog);
    themeCombo->addItem(tr("System"), "system");
    themeCombo->addItem(tr("Light"), "light");
    themeCombo->addItem(tr("Dark"), "dark");
    themeCombo->setCurrentIndex(themeCombo->findData(settings.value("preferences/theme", "system").toString()));

    auto *languageCombo = new QComboBox(&dialog);
    languageCombo->addItem(tr("System"), "system");
    languageCombo->addItem("English", "en");
    languageCombo->addItem(QString::fromUtf8("简体中文"), "zh_CN");
    languageCombo->setCurrentIndex(languageCombo->findData(settings.value("preferences/language", "system").toString()));

    auto *saveShortcutEdit = new QKeySequenceEdit(
        QKeySequence(settings.value("shortcuts/save", QKeySequence(QKeySequence::Save).toString()).toString()),
        &dialog);
    auto *quickPreviewShortcutEdit = new QKeySequenceEdit(
        QKeySequence(settings.value("shortcuts/quickPreview", QKeySequence(Qt::Key_F5).toString()).toString()),
        &dialog);

    auto *buttonRow = new QHBoxLayout();
    auto *okButton = new QPushButton(tr("OK"), &dialog);
    auto *cancelButton = new QPushButton(tr("Cancel"), &dialog);
    buttonRow->addStretch();
    buttonRow->addWidget(okButton);
    buttonRow->addWidget(cancelButton);
    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    layout->addRow(QString(), autoSaveEnabledCheck);
    layout->addRow(tr("Auto-save seconds"), autoSaveSpin);
    layout->addRow(tr("Theme"), themeCombo);
    layout->addRow(tr("Language"), languageCombo);
    layout->addRow(tr("Save shortcut"), saveShortcutEdit);
    layout->addRow(tr("Quick preview shortcut"), quickPreviewShortcutEdit);
    layout->addRow(buttonRow);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    settings.setValue("preferences/autoSaveEnabled", autoSaveEnabledCheck->isChecked());
    settings.setValue("preferences/autoSaveSeconds", autoSaveSpin->value());
    settings.setValue("preferences/theme", themeCombo->currentData().toString());
    settings.setValue("preferences/language", languageCombo->currentData().toString());
    settings.setValue("shortcuts/save", saveShortcutEdit->keySequence().toString());
    settings.setValue("shortcuts/quickPreview", quickPreviewShortcutEdit->keySequence().toString());
    applyEditorPreferences();
    statusBar()->showMessage(tr("Editor preferences saved."), 3000);
}

void MainWindow::applyEditorPreferences()
{
    QSettings settings;
    if (auto_save_timer_ != nullptr) {
        auto_save_timer_->setInterval(settings.value("preferences/autoSaveSeconds", 30).toInt() * 1000);
        const bool autoSaveEnabled = settings.value("preferences/autoSaveEnabled", false).toBool();
        if (autoSaveEnabled) {
            auto_save_timer_->start();
        } else {
            auto_save_timer_->stop();
        }
    }

    const QString theme = settings.value("preferences/theme", "system").toString();
    if (theme == "dark") {
        qApp->setStyleSheet(
            "QWidget { background-color: #1e222b; color: #d9e1ee; }"
            "QMainWindow::separator { width: 1px; height: 1px; background: #323946; }"
            "QMenuBar, QMenu { background-color: #1b1f27; color: #d9e1ee; }"
            "QMenu::item:selected { background-color: #2e3645; }"
            "QStatusBar { background-color: #1b1f27; border-top: 1px solid #323946; }"
            "QToolBar { background-color: #1b1f27; border-bottom: 1px solid #323946; spacing: 4px; }"
            "QDockWidget { titlebar-close-icon: none; titlebar-normal-icon: none; }"
            "QDockWidget::title { background: #262c38; color: #d9e1ee; padding: 6px 8px; border-bottom: 1px solid #323946; }"
            "QLineEdit, QTextEdit, QTreeView, QTreeWidget, QListWidget, QListView, QSpinBox, QDoubleSpinBox, QComboBox {"
            " background-color: #171b22; border: 1px solid #3a4252; color: #dfe7f3; selection-background-color: #35507a; }"
            "QLineEdit:focus, QTextEdit:focus, QTreeView:focus, QTreeWidget:focus, QListWidget:focus, QListView:focus,"
            "QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border: 1px solid #5f8fd8; }"
            "QPushButton, QToolButton { background-color: #2a303d; border: 1px solid #3c4658; padding: 4px 8px; border-radius: 3px; }"
            "QPushButton:hover, QToolButton:hover { background-color: #323b4a; }"
            "QPushButton:pressed, QToolButton:pressed, QToolButton:checked { background-color: #3a4860; border-color: #5f8fd8; }"
            "QPushButton:disabled, QToolButton:disabled { color: #7f899a; background-color: #242935; border-color: #313948; }"
            "QTabWidget::pane { border: 1px solid #323946; }"
            "QTabBar::tab { background: #262c38; border: 1px solid #323946; padding: 5px 10px; margin-right: 2px; }"
            "QTabBar::tab:selected { background: #2f3746; border-color: #3f4a5f; }"
            "QHeaderView::section { background: #262c38; color: #c9d4e5; border: 0; border-right: 1px solid #323946; padding: 4px 6px; }"
            "QScrollBar:vertical { background: #1b1f27; width: 10px; margin: 2px; }"
            "QScrollBar::handle:vertical { background: #3a4252; min-height: 24px; border-radius: 4px; }"
            "QScrollBar:horizontal { background: #1b1f27; height: 10px; margin: 2px; }"
            "QScrollBar::handle:horizontal { background: #3a4252; min-width: 24px; border-radius: 4px; }"
            "QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: transparent; border: 0; }"
            "#InspectorSectionHeader { background-color: #232936; border: 1px solid #323946; padding: 4px 8px; text-align: left; }"
            "#InspectorSectionBody { background-color: #1b1f27; border: 1px solid #323946; border-top: 0; }");
    } else if (theme == "light") {
        qApp->setStyleSheet("");
    } else {
        qApp->setStyleSheet("");
    }

    if (save_action_ != nullptr) {
        save_action_->setShortcut(QKeySequence(settings.value("shortcuts/save", QKeySequence(QKeySequence::Save).toString()).toString()));
    }
    if (quick_preview_action_ != nullptr) {
        quick_preview_action_->setShortcut(QKeySequence(settings.value("shortcuts/quickPreview", QKeySequence(Qt::Key_F5).toString()).toString()));
    }
}
