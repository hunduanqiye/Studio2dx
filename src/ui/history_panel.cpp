#include "ui/history_panel.h"

#include <QListWidget>
#include <QVBoxLayout>

HistoryPanel::HistoryPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    history_list_ = new QListWidget(this);
    history_list_->setAlternatingRowColors(true);
    layout->addWidget(history_list_);
}

QListWidget *HistoryPanel::historyList() const
{
    return history_list_;
}
