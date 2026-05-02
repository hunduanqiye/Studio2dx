#pragma once

#include <QWidget>

class QVBoxLayout;

class InspectorPanel : public QWidget
{
public:
    explicit InspectorPanel(QWidget *parent = nullptr);

    QWidget *contentWidget() const;
    QWidget *sectionsContainer() const;
    QVBoxLayout *sectionsLayout() const;
    void resetSections();

private:
    QWidget *content_widget_ = nullptr;
    QWidget *sections_container_ = nullptr;
    QVBoxLayout *sections_layout_ = nullptr;
};
