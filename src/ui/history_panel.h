#pragma once

#include <QWidget>

class QListWidget;

class HistoryPanel : public QWidget
{
public:
    explicit HistoryPanel(QWidget *parent = nullptr);

    QListWidget *historyList() const;

private:
    QListWidget *history_list_ = nullptr;
};
