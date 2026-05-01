#pragma once

#include <utility>

class QFormLayout;
class QLayout;
class QString;
class QWidget;
class InspectorPanel;

void clearLayoutItems(QLayout *layout);

std::pair<QWidget *, QFormLayout *> createInspectorSection(
    InspectorPanel *panel,
    const QString &title,
    const QString &key,
    bool defaultExpanded);
