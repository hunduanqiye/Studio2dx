#include "ui/inspector_panel.h"

#include <QFrame>
#include <QLayout>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QWidget>

#include "ui/editor_widget_helpers.h"

InspectorPanel::InspectorPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    content_widget_ = new QWidget(this);
    auto *spinWheelGuard = new InspectorSpinWheelGuard(content_widget_);
    spinWheelGuard->attach(content_widget_);

    auto *contentLayout = new QVBoxLayout(content_widget_);
    contentLayout->setContentsMargins(10, 10, 10, 10);
    contentLayout->setSpacing(8);

    sections_container_ = new QWidget(content_widget_);
    sections_layout_ = new QVBoxLayout(sections_container_);
    sections_layout_->setContentsMargins(0, 0, 0, 0);
    sections_layout_->setSpacing(8);

    contentLayout->addWidget(sections_container_);
    contentLayout->addStretch(1);

    auto *scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidget(content_widget_);
    outerLayout->addWidget(scrollArea);
}

QWidget *InspectorPanel::contentWidget() const
{
    return content_widget_;
}

QWidget *InspectorPanel::sectionsContainer() const
{
    return sections_container_;
}

QVBoxLayout *InspectorPanel::sectionsLayout() const
{
    return sections_layout_;
}

void InspectorPanel::resetSections()
{
    if (sections_layout_ == nullptr) {
        return;
    }

    while (QLayoutItem *item = sections_layout_->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        } else if (QLayout *layout = item->layout()) {
            layout->setParent(nullptr);
            layout->deleteLater();
        }
        delete item;
    }
}
