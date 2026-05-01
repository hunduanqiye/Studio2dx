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
    save_template_button_ = new QPushButton(tr("New Template"), this);
    save_fragment_button_ = new QPushButton(tr("Save Fragment"), this);
    insert_button_ = new QPushButton(tr("Insert"), this);
    sync_button_ = new QPushButton(tr("Sync"), this);
    buttonRow->addWidget(save_prefab_button_);
    buttonRow->addWidget(save_template_button_);
    buttonRow->addWidget(save_fragment_button_);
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

QPushButton *ComponentPanel::saveTemplateButton() const
{
    return save_template_button_;
}

QPushButton *ComponentPanel::saveFragmentButton() const
{
    return save_fragment_button_;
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
