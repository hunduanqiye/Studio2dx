#include "ui/inspector_property_builders.h"

#include <QFormLayout>
#include <QLayout>
#include <QSizePolicy>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include "ui/inspector_panel.h"

void clearLayoutItems(QLayout *layout)
{
    if (layout == nullptr) {
        return;
    }

    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        } else if (QLayout *childLayout = item->layout()) {
            clearLayoutItems(childLayout);
            childLayout->setParent(nullptr);
            childLayout->deleteLater();
        }
        delete item;
    }
}

std::pair<QWidget *, QFormLayout *> createInspectorSection(
    InspectorPanel *panel,
    const QString &title,
    const QString &key,
    bool defaultExpanded)
{
    auto *section = new QWidget(panel->sectionsContainer());
    auto *sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(0);

    auto *header = new QToolButton(section);
    header->setObjectName("InspectorSectionHeader");
    header->setText(title);
    header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    header->setArrowType(Qt::DownArrow);

    auto *body = new QWidget(section);
    body->setObjectName("InspectorSectionBody");
    auto *bodyLayout = new QFormLayout(body);
    bodyLayout->setContentsMargins(10, 8, 10, 8);
    bodyLayout->setHorizontalSpacing(10);
    bodyLayout->setVerticalSpacing(6);
    bodyLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    Q_UNUSED(key);
    Q_UNUSED(defaultExpanded);

    sectionLayout->addWidget(header);
    sectionLayout->addWidget(body);
    panel->sectionsLayout()->addWidget(section);
    return std::pair<QWidget *, QFormLayout *>(section, bodyLayout);
}
