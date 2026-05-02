#include "ui/component_panel.h"

#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

ComponentPanel::ComponentPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *buttonRow = new QHBoxLayout();
    save_prefab_button_ = new QPushButton(tr("Save Prefab"), this);
    insert_button_ = new QPushButton(tr("Insert Prefab"), this);
    sync_button_ = new QPushButton(tr("Sync Prefab"), this);
    buttonRow->addWidget(save_prefab_button_);
    buttonRow->addWidget(insert_button_);
    buttonRow->addWidget(sync_button_);

    template_list_ = new QListWidget(this);
    template_list_->setAlternatingRowColors(true);

    layout->addLayout(buttonRow);
    layout->addWidget(template_list_);
}

QPushButton *ComponentPanel::savePrefabButton() const
{
    return save_prefab_button_;
}

QPushButton *ComponentPanel::insertButton() const
{
    return insert_button_;
}

QPushButton *ComponentPanel::syncButton() const
{
    return sync_button_;
}

QListWidget *ComponentPanel::templateList() const
{
    return template_list_;
}
