#include "ui/inspector_property_builders.h"

#include <QFormLayout>
#include <QLayout>
#include <QSettings>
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
        if (QLayout *childLayout = item->layout()) {
            clearLayoutItems(childLayout);
            delete childLayout;
        } else if (QWidget *widget = item->widget()) {
            delete widget;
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
    header->setCheckable(true);
    header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *body = new QWidget(section);
    body->setObjectName("InspectorSectionBody");
    auto *bodyLayout = new QFormLayout(body);
    bodyLayout->setContentsMargins(10, 8, 10, 8);
    bodyLayout->setHorizontalSpacing(10);
    bodyLayout->setVerticalSpacing(6);
    bodyLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    const QString settingsKey = QString("inspector/section/%1").arg(key);
    const bool expanded = QSettings().value(settingsKey, defaultExpanded).toBool();
    header->setChecked(expanded);
    header->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    body->setVisible(expanded);

    QObject::connect(header, &QToolButton::toggled, body, [header, body, settingsKey](bool checked) {
        body->setVisible(checked);
        header->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
        QSettings().setValue(settingsKey, checked);
    });

    sectionLayout->addWidget(header);
    sectionLayout->addWidget(body);
    section->setVisible(false);
    panel->sectionsLayout()->addWidget(section);
    return std::pair<QWidget *, QFormLayout *>(section, bodyLayout);
}
