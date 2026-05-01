#pragma once

#include <QWidget>

class QListWidget;
class QPushButton;

class ComponentPanel : public QWidget
{
public:
    explicit ComponentPanel(QWidget *parent = nullptr);

    QPushButton *savePrefabButton() const;
    QPushButton *saveTemplateButton() const;
    QPushButton *saveFragmentButton() const;
    QPushButton *insertButton() const;
    QPushButton *syncButton() const;
    QListWidget *templateList() const;

private:
    QPushButton *save_prefab_button_ = nullptr;
    QPushButton *save_template_button_ = nullptr;
    QPushButton *save_fragment_button_ = nullptr;
    QPushButton *insert_button_ = nullptr;
    QPushButton *sync_button_ = nullptr;
    QListWidget *template_list_ = nullptr;
};
