#pragma once

#include <QWidget>

class QListWidget;
class QPushButton;

class ComponentPanel : public QWidget
{
public:
    explicit ComponentPanel(QWidget *parent = nullptr);

    QPushButton *insertButton() const;
    QPushButton *syncButton() const;
    QListWidget *templateList() const;

private:
    QPushButton *insert_button_ = nullptr;
    QPushButton *sync_button_ = nullptr;
    QListWidget *template_list_ = nullptr;
};
