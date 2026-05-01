#include "ui/main_window.h"

#include <QLabel>

#include <functional>

#include "modules/document/node_model.h"
#include "ui/inspector_panel.h"

void MainWindow::appendInspectorAbnormalRow(
    const NodeModel *selectedNode,
    const std::function<void(const QString &, QWidget *)> &addInspectorRow)
{
    if (!selectedNode->abnormal) {
        return;
    }

    auto *abnormalLabel = new QLabel(selectedNode->abnormalReason, inspector_panel_->contentWidget());
    abnormalLabel->setWordWrap(true);
    addInspectorRow(tr("Abnormal"), abnormalLabel);
}
